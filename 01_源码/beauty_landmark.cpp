// beauty_landmark.cpp —— OpenSeeFace 稠密关键点实现（前处理 + 推理 + 解码）
#include "beauty_landmark.h"

#include "beauty_onnx.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace beautycore {

namespace {

const int kInputPx = 224;       // 模型固定输入 224x224
const int kPoints = 66;
const int kGrid = 28;           // 输出网格 28x28
const float kRes = 223.0f;      // 224 - 1
const float kOutRes = 27.0f;    // 上游 out_res
const float kLogitFactor = 16.0f;
const int kInferThreads = 1;    // 单脸 224x224：单线程足够（避免挤占磨皮/编码）

// ImageNet 归一化（与上游 tracker.py 的 mean/std 完全一致）
const float kMean[3] = {0.485f, 0.456f, 0.406f};
const float kStd[3] = {0.229f, 0.224f, 0.225f};

double nowMs() {
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)freq.QuadPart;
}

inline float logitP(float p) {
    if (p < 0.0000001f) p = 0.0000001f;
    if (p > 0.9999999f) p = 0.9999999f;
    return logf(p / (1.0f - p)) / kLogitFactor;
}

// 双线性裁剪缩放到 224x224，RGB，ImageNet 归一化，写入 NCHW。
void cropResize224(const unsigned char* rgba, int w, int h, int stride,
                   int x1, int y1, int x2, int y2, float* dst) {
    (void)h;   // 高度由调用方裁剪保证；这里只按 y1..y2 取行
    const int cw = x2 - x1;
    const int ch = y2 - y1;
    const float scx = (float)cw / (float)kInputPx;
    const float scy = (float)ch / (float)kInputPx;
    const int plane = kInputPx * kInputPx;
    for (int y = 0; y < kInputPx; y++) {
        float fy = ((float)y + 0.5f) * scy - 0.5f;
        if (fy < 0.0f) fy = 0.0f;
        if (fy > (float)(ch - 1)) fy = (float)(ch - 1);
        const int iy0 = (int)floorf(fy);
        const int iy1 = (iy0 + 1 < ch) ? (iy0 + 1) : iy0;
        const float wy = fy - (float)iy0;
        const int sy0 = y1 + iy0;
        const int sy1 = y1 + iy1;
        for (int x = 0; x < kInputPx; x++) {
            float fx = ((float)x + 0.5f) * scx - 0.5f;
            if (fx < 0.0f) fx = 0.0f;
            if (fx > (float)(cw - 1)) fx = (float)(cw - 1);
            const int ix0 = (int)floorf(fx);
            const int ix1 = (ix0 + 1 < cw) ? (ix0 + 1) : ix0;
            const float wx = fx - (float)ix0;
            const int sx0 = x1 + ix0;
            const int sx1 = x1 + ix1;
            const unsigned char* p00 = rgba + (size_t)sy0 * (size_t)w * stride + (size_t)sx0 * stride;
            const unsigned char* p10 = rgba + (size_t)sy0 * (size_t)w * stride + (size_t)sx1 * stride;
            const unsigned char* p01 = rgba + (size_t)sy1 * (size_t)w * stride + (size_t)sx0 * stride;
            const unsigned char* p11 = rgba + (size_t)sy1 * (size_t)w * stride + (size_t)sx1 * stride;
            const size_t o = (size_t)y * (size_t)kInputPx + (size_t)x;
            for (int k = 0; k < 3; k++) {
                const float a = p00[k] * (1.0f - wx) + p10[k] * wx;
                const float b = p01[k] * (1.0f - wx) + p11[k] * wx;
                const float v = a * (1.0f - wy) + b * wy;
                const float n = ((v / 255.0f) - kMean[k]) / kStd[k];
                dst[(size_t)k * (size_t)plane + o] = n;
            }
        }
    }
}

}  // namespace

LandmarkDetector::~LandmarkDetector() { release(); }

bool LandmarkDetector::loaded() const { return model_ != nullptr; }

void LandmarkDetector::release() {
    if (model_) {
        if (shared_)
            releaseSharedModel((OnnxModel*)model_);
        else
            delete (OnnxModel*)model_;
    }
    model_ = nullptr;
    shared_ = false;
    input_.clear();
}

bool LandmarkDetector::load(const char* modelPath, std::string& err) {
    release();
    if (!modelPath || !modelPath[0]) {
        err = "关键点模型路径为空";
        return false;
    }
    const char* shareEnv = getenv("BEAUTY_SHARE_MODEL");
    const bool share = !(shareEnv && shareEnv[0] == '0');
    OnnxModel* m = nullptr;
    if (share) {
        m = acquireSharedModel(modelPath, err, kInferThreads);
        if (!m) return false;
    } else {
        m = new OnnxModel();
        if (!m->load(modelPath, err, kInferThreads)) {
            delete m;
            return false;
        }
    }
    const std::vector<int64_t>& sh = m->inputShape();
    if (sh.size() != 4 || sh[1] != 3 || sh[2] != kInputPx || sh[3] != kInputPx) {
        err = "关键点模型输入不是 1x3x224x224";
        if (share)
            releaseSharedModel(m);
        else
            delete m;
        return false;
    }
    shared_ = share;
    model_ = m;
    input_.assign((size_t)3 * (size_t)kInputPx * (size_t)kInputPx, 0.0f);
    return true;
}

bool LandmarkDetector::detect(const unsigned char* rgba, int w, int h, int stride,
                              const float box[4], DenseLandmarks& out, std::string& err) {
    out.ok = false;
    if (!model_ || !rgba || w <= 0 || h <= 0 || stride < 3 || !box)
        return false;
    if (!std::isfinite(box[0]) || !std::isfinite(box[1]) ||
        !std::isfinite(box[2]) || !std::isfinite(box[3]))
        return false;
    if (box[2] <= 0.0f || box[3] <= 0.0f)
        return false;
    if (box[0] < -1.0e6f || box[1] < -1.0e6f ||
        box[2] > 1.0e6f || box[3] > 1.0e6f)
        return false;
    // 与上游一致的裁剪：外扩 10% 宽 / 12.5% 高，再 clamp 到图内
    const int ex = (int)(box[2] * 0.1f);
    const int ey = (int)(box[3] * 0.125f);
    int x1 = (int)floorf(box[0]) - ex;
    int y1 = (int)floorf(box[1]) - ey;
    int x2 = (int)floorf(box[0] + box[2]) + ex;
    int y2 = (int)floorf(box[1] + box[3]) + ey;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > w) x2 = w;
    if (y2 > h) y2 = h;
    if (x2 - x1 < 8 || y2 - y1 < 8) {
        err = "关键点裁剪框太小";
        return false;
    }
    const double t0 = nowMs();
    cropResize224(rgba, w, h, stride, x1, y1, x2, y2, input_.data());

    std::vector<int64_t> shape{1, 3, kInputPx, kInputPx};
    std::vector<OnnxTensor> outs;
    if (!((OnnxModel*)model_)->run(input_.data(), shape, outs, err))
        return false;
    if (outs.empty()) {
        err = "关键点模型无输出";
        return false;
    }
    const OnnxTensor& t = outs[0];
    // 期望形状：{1,198,28,28} 或 {198,28,28}
    const size_t total = t.data.size();
    if (total != (size_t)kPoints * 3u * (size_t)kGrid * (size_t)kGrid) {
        err = "关键点模型输出通道数不符（期望 198x28x28）";
        return false;
    }
    const int plane = kGrid * kGrid;
    const float* base = t.data.data();
    const float* pConf = base;
    const float* pOff1 = base + (size_t)kPoints * (size_t)plane;
    const float* pOff2 = base + (size_t)kPoints * 2 * (size_t)plane;
    const int cw = x2 - x1;
    const int ch = y2 - y1;
    const float sx = (float)cw / kRes;
    const float sy = (float)ch / kRes;
    float sumConf = 0.0f;
    for (int p = 0; p < kPoints; p++) {
        const float* hc = pConf + (size_t)p * (size_t)plane;
        int best = 0;
        float bc = hc[0];
        for (int i = 1; i < plane; i++) {
            if (hc[i] > bc) { bc = hc[i]; best = i; }
        }
        const float ox = kRes * logitP(pOff1[(size_t)p * (size_t)plane + (size_t)best]);
        const float oy = kRes * logitP(pOff2[(size_t)p * (size_t)plane + (size_t)best]);
        const int row = best / kGrid;
        const int col = best % kGrid;
        const float px = (float)x1 + sx * (kRes * (float)col / kOutRes + ox);
        const float py = (float)y1 + sy * (kRes * (float)row / kOutRes + oy);
        if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(bc)) {
            out.x[p] = out.y[p] = 0.0f;
            out.conf[p] = 0.0f;
        } else {
            out.x[p] = px;
            out.y[p] = py;
            out.conf[p] = bc;
        }
        sumConf += out.conf[p];
    }
    out.score = sumConf / (float)kPoints;
    out.ok = true;
    lastMs_ = nowMs() - t0;
    return true;
}

// ---------------------------------------------------------------- One Euro

OneEuro2D::OneEuro2D()
    : minCutoff_(1.2f), beta_(0.02f), dCutoff_(1.0f),
      has_(false), px_(0.0f), py_(0.0f), pdx_(0.0f), pdy_(0.0f) {}

void OneEuro2D::setParams(float minCutoff, float beta, float dCutoff) {
    if (minCutoff > 0.0f) minCutoff_ = minCutoff;
    if (beta >= 0.0f) beta_ = beta;
    if (dCutoff > 0.0f) dCutoff_ = dCutoff;
}

void OneEuro2D::reset() {
    has_ = false;
    px_ = py_ = pdx_ = pdy_ = 0.0f;
}

float OneEuro2D::alpha(float cutoff, float dt) {
    if (cutoff <= 0.0f) return 1.0f;
    const float tau = 1.0f / (2.0f * 3.14159265358979f * cutoff);
    return 1.0f / (1.0f + tau / dt);
}

void OneEuro2D::filter(float x, float y, float dt, float& ox, float& oy) {
    if (dt < 0.004f) dt = 0.004f;
    if (dt > 0.5f) dt = 0.5f;
    if (!has_) {
        px_ = x; py_ = y; pdx_ = 0.0f; pdy_ = 0.0f; has_ = true;
        ox = x; oy = y;
        return;
    }
    const float dx = (x - px_) / dt;
    const float dy = (y - py_) / dt;
    const float ad = alpha(dCutoff_, dt);
    const float edx = ad * dx + (1.0f - ad) * pdx_;
    const float edy = ad * dy + (1.0f - ad) * pdy_;
    const float cutx = minCutoff_ + beta_ * fabsf(edx);
    const float cuty = minCutoff_ + beta_ * fabsf(edy);
    const float ax = alpha(cutx, dt);
    const float ay = alpha(cuty, dt);
    ox = ax * x + (1.0f - ax) * px_;
    oy = ay * y + (1.0f - ay) * py_;
    px_ = ox; py_ = oy;
    pdx_ = edx; pdy_ = edy;
}

}  // namespace beautycore
