#pragma once
// ---------------------------------------------------------------------------
// beauty_landmark —— OpenSeeFace 稠密关键点（66 点，lm_model0_opt.onnx）
//
// 模型：OpenSeeFace（BSD-2-Clause，https://github.com/emilianavt/OpenSeeFace）
//   lm_model0_opt.onnx，输入 1x3x224x224（RGB，ImageNet 归一化），
//   输出 1x198x28x28 = 66 组 (conf, dx, dy) 热图。
// 解码口径与上游 tracker.py 的 landmarks() 逐式一致（实测坐标落点与 YuNet 对齐）：
//   c0=66(conf) c1=132(off1) c2=198(off2)，out_res=27，res=223，logit factor=16
//   idx = argmax(conf[p]); row = idx/28; col = idx%28
//   x = cx1 + sx * (res*col/27 + res*logit(off1[p][idx]))
//   y = cy1 + sy * (res*row/27 + res*logit(off2[p][idx]))
//   sx=(cx2-cx1)/223, sy=(cy2-cy1)/223
// 裁剪框也沿用上游：x 方向外扩 10% 脸宽、y 方向外扩 12.5% 脸高（再 clamp 到图内）。
//
// 另附 One Euro Filter（Casiez/Roussel/Vogel, CHI 2012）二维实现：
// 一阶低通 + 自适应截止频率（低速强平滑、高速自动放宽减滞后），用于关键点抖动。
// ---------------------------------------------------------------------------

#include <string>
#include <vector>

namespace beautycore {

struct DenseLandmarks {
    float x[66];
    float y[66];
    float conf[66];
    float score;    // 66 点平均置信度
    bool ok;
    DenseLandmarks() : score(0.0f), ok(false) {}
};

class LandmarkDetector {
public:
    ~LandmarkDetector();
    bool load(const char* modelPath, std::string& err);
    bool loaded() const;
    void release();

    // rgba: 检测输入帧（RGBA 或 BGR? 约定 RGBA：stride=4，字节序 R,G,B,A）
    // box: {x, y, w, h} 该帧坐标。out 返回 66 点（同一坐标帧）。
    bool detect(const unsigned char* rgba, int w, int h, int stride,
                const float box[4], DenseLandmarks& out, std::string& err);

    double lastMs() const { return lastMs_; }

private:
    void* model_ = nullptr;      // OnnxModel*
    bool shared_ = false;
    std::vector<float> input_;   // 1x3x224x224
    double lastMs_ = 0.0;
};

class OneEuro2D {
public:
    OneEuro2D();
    void setParams(float minCutoff, float beta, float dCutoff);
    void reset();
    bool active() const { return has_; }
    void filter(float x, float y, float dt, float& ox, float& oy);

private:
    float minCutoff_, beta_, dCutoff_;
    bool has_;
    float px_, py_, pdx_, pdy_;
    static float alpha(float cutoff, float dt);
};

}  // namespace beautycore
