// beauty_freq.cpp —— 高低频分离磨皮实现

#include "beauty_freq.h"
#include "beauty_pool.h"

#include "beauty_guide.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

namespace beautycore {

namespace {

int effThreads(int threads, int rows) {
    if (threads == 1) return 1;
    int n = threads;
    if (n <= 0) {
        const unsigned hc = std::thread::hardware_concurrency();
        n = hc ? (int)hc : 4;
        if (n > 8) n = 8;
    }
    if (n < 1) n = 1;
    if (rows < 32) return 1;
    const int byRows = rows / 16;
    if (n > byRows) n = byRows;
    return (n < 1) ? 1 : n;
}

void buildKernel(std::vector<float>& k, int radius, float sigma) {
    const int n = radius * 2 + 1;
    k.assign((size_t)n, 0.0f);
    const float inv = (sigma > 0.0f) ? 1.0f / (2.0f * sigma * sigma) : 0.0f;
    float sum = 0.0f;
    for (int i = 0; i < n; i++) {
        const int d = i - radius;
        const float v = std::exp(-(float)(d * d) * inv);
        k[(size_t)i] = v;
        sum += v;
    }
    if (sum > 0.0f) {
        for (int i = 0; i < n; i++) k[(size_t)i] /= sum;
    }
}

// 并行按行跑一段区间
template <typename Fn>
void runRows(int y0, int y1, int threads, Fn fn) {
    const int rows = y1 - y0;
    const int nt = effThreads(threads, rows);
    if (nt <= 1) {
        fn(y0, y1);
        return;
    }
    beautycore::parallelRows(y0, y1, nt, [&fn](int b, int e) { fn(b, e); });
}

inline int clampi(int v, int lo, int hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

}  // namespace

void gaussBlurRgba(const unsigned char* src, unsigned char* dst,
                   int w, int h, int radius, float sigma,
                   const RoiRect& roi, int threads,
                   std::vector<unsigned char>& scratch) {
    if (!src || !dst || w <= 0 || h <= 0) return;
    if (roi.empty()) return;
    if (radius < 1) {
        // 半径 0：低频 = 原图
        for (int y = roi.y0; y < roi.y1; y++) {
            const size_t off = (size_t)y * w * 4;
            memcpy(dst + off + (size_t)roi.x0 * 4, src + off + (size_t)roi.x0 * 4,
                   (size_t)roi.width() * 4);
        }
        return;
    }

    std::vector<float> ker;
    buildKernel(ker, radius, sigma);
    const int taps = radius * 2 + 1;

    const size_t need = (size_t)w * h * 4;
    if (scratch.size() < need) scratch.resize(need);
    unsigned char* mid = &scratch[0];

    // 水平 pass：只做「垂直 pass 会读到」的那些行（roi 上下各外扩 radius）。
    // 不做整图 —— 1080p 整图水平模糊要多花 3~4 倍时间，而 ROI 外的低频没人用。
    const int hy0 = clampi(roi.y0 - radius, 0, h);
    const int hy1 = clampi(roi.y1 + radius, 0, h);
    runRows(hy0, hy1, threads, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            const unsigned char* row = src + (size_t)y * w * 4;
            unsigned char* out = mid + (size_t)y * w * 4;
            for (int x = 0; x < w; x++) {
                float a0 = 0, a1 = 0, a2 = 0;
                for (int t = 0; t < taps; t++) {
                    const int sx = clampi(x + t - radius, 0, w - 1);
                    const float kv = ker[(size_t)t];
                    const unsigned char* p = row + (size_t)sx * 4;
                    a0 += p[0] * kv;
                    a1 += p[1] * kv;
                    a2 += p[2] * kv;
                }
                unsigned char* o = out + (size_t)x * 4;
                o[0] = (unsigned char)(a0 + 0.5f);
                o[1] = (unsigned char)(a1 + 0.5f);
                o[2] = (unsigned char)(a2 + 0.5f);
                o[3] = row[(size_t)x * 4 + 3];
            }
        }
    });

    // 垂直 pass：只写 roi 内的行，x 覆盖 roi 宽度
    runRows(roi.y0, roi.y1, threads, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            unsigned char* out = dst + (size_t)y * w * 4;
            for (int x = roi.x0; x < roi.x1; x++) {
                float a0 = 0, a1 = 0, a2 = 0;
                for (int t = 0; t < taps; t++) {
                    const int sy = clampi(y + t - radius, 0, h - 1);
                    const float kv = ker[(size_t)t];
                    const unsigned char* p = mid + ((size_t)sy * w + x) * 4;
                    a0 += p[0] * kv;
                    a1 += p[1] * kv;
                    a2 += p[2] * kv;
                }
                unsigned char* o = out + (size_t)x * 4;
                o[0] = (unsigned char)(a0 + 0.5f);
                o[1] = (unsigned char)(a1 + 0.5f);
                o[2] = (unsigned char)(a2 + 0.5f);
                o[3] = src[((size_t)y * w + x) * 4 + 3];
            }
        }
    });
}

void freqComposite(const unsigned char* src, const unsigned char* low,
                   unsigned char* dst, int w, int h,
                   float strength, float magLo, float magHi, float grain,
                   const RoiRect& roi, int threads) {
    if (!src || !low || !dst || w <= 0 || h <= 0 || roi.empty()) return;
    if (strength <= 0.0f) {
        for (int y = roi.y0; y < roi.y1; y++) {
            const size_t off = (size_t)y * w * 4;
            memcpy(dst + off + (size_t)roi.x0 * 4, src + off + (size_t)roi.x0 * 4,
                   (size_t)roi.width() * 4);
        }
        return;
    }
    if (magHi <= magLo) magHi = magLo + 1.0f;

    runRows(roi.y0, roi.y1, threads, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            for (int x = roi.x0; x < roi.x1; x++) {
                const size_t o = ((size_t)y * w + x) * 4;
                int d0 = (int)src[o + 0] - (int)low[o + 0];
                int d1 = (int)src[o + 1] - (int)low[o + 1];
                int d2 = (int)src[o + 2] - (int)low[o + 2];

                // 颗粒回填（lumina 的 smoothGrain）。
                // 双边迭代会留下"阶梯感"——平坦区被压成平台，平台之间出现新台阶，
                // 实测「小幅度高频」反而从 105% 涨到 113%。做法是把 4 邻域尺度的
                // 极细颗粒从要磨掉的量里扣回来：(src-low) - (src-around)*grain。
                // 这样只磨中频瑕疵，最细的皮肤纹理原样留着。
                if (grain > 0.0f) {
                    const int xm = (x > 0) ? (x - 1) : 0;
                    const int xp = (x + 1 < w) ? (x + 1) : (w - 1);
                    const int ym = (y > 0) ? (y - 1) : 0;
                    const int yp = (y + 1 < h) ? (y + 1) : (h - 1);
                    const size_t oxm = ((size_t)y * w + xm) * 4;
                    const size_t oxp = ((size_t)y * w + xp) * 4;
                    const size_t oym = ((size_t)ym * w + x) * 4;
                    const size_t oyp = ((size_t)yp * w + x) * 4;
                    const int g0 = (src[oxm] + src[oxp] + src[oym] + src[oyp]) / 4;
                    const int g1 = (src[oxm+1] + src[oxp+1] + src[oym+1] + src[oyp+1]) / 4;
                    const int g2 = (src[oxm+2] + src[oxp+2] + src[oym+2] + src[oyp+2]) / 4;
                    d0 -= (int)((src[o+0] - g0) * grain);
                    d1 -= (int)((src[o+1] - g1) * grain);
                    d2 -= (int)((src[o+2] - g2) * grain);
                }
                int mag = d0 < 0 ? -d0 : d0;
                int t = d1 < 0 ? -d1 : d1;
                if (t > mag) mag = t;
                t = d2 < 0 ? -d2 : d2;
                if (t > mag) mag = t;

                // atten = strength · (1 - smoothstep(magLo, magHi, mag))
                float a;
                if ((float)mag <= magLo) {
                    a = strength;
                } else if ((float)mag >= magHi) {
                    a = 0.0f;
                } else {
                    const float u = ((float)mag - magLo) / (magHi - magLo);
                    a = strength * (1.0f - u * u * (3.0f - 2.0f * u));
                }
                if (a <= 0.0f) {
                    dst[o + 0] = src[o + 0];
                    dst[o + 1] = src[o + 1];
                    dst[o + 2] = src[o + 2];
                } else {
                    dst[o + 0] = (unsigned char)(src[o + 0] - d0 * a + 0.5f);
                    dst[o + 1] = (unsigned char)(src[o + 1] - d1 * a + 0.5f);
                    dst[o + 2] = (unsigned char)(src[o + 2] - d2 * a + 0.5f);
                }
                dst[o + 3] = src[o + 3];
            }
        }
    });
}

// clarity：大半径局部对比回填。
//
// out = dst + (L - box(L, r)) × gain × gate(|L - box(L,r)|) × mask
//
// 三个刻意的选择：
//   1) 只在**亮度**上算，把同一个增量加到 RGB 三通道 —— 保持色相与饱和度不变，
//      三通道各算各的会把颜色边缘放大成彩边。
//   2) gate 用软膝而不是硬阈值：硬阈值会在阈值边界处留下「加/不加」的分界线，
//      看起来像一圈圈的等高线。
//   3) 输入是 dst（磨皮之后的图），不是 src —— 我们要增强的是最终画面的结构，
//      拿原图算会把刚磨掉的瑕疵重新加回来一半。
static inline float claritySmoothStep(float a, float b, float x) {
    if (b <= a) return (x < a) ? 0.0f : 1.0f;
    float t = (x - a) / (b - a);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

void clarityRgb(unsigned char* dst, int w, int h, const unsigned char* mask,
                const RoiRect& roi, const ClarityParams& p, int threads,
                std::vector<float>& scratch) {
    if (!dst || !mask || w <= 0 || h <= 0 || roi.empty()) return;
    if (p.gain <= 0.0f) return;

    LowFreqBuf lf = boxLumaRoi(dst, w, h, p.radius, roi, threads, scratch);
    if (!lf.valid()) return;

    const float lo = p.kneeLo;
    const float hi = (p.kneeHi > lo) ? p.kneeHi : (lo + 1.0f);

    runRows(roi.y0, roi.y1, threads, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            const int ly = y - lf.y0;
            for (int x = roi.x0; x < roi.x1; x++) {
                const unsigned char m = mask[(size_t)y * w + x];
                if (m == 0) continue;                 // 掩码外一个字节都不动
                const int lx = x - lf.x0;
                if (lx < 0 || ly < 0 || lx >= lf.bw || ly >= lf.bh) continue;
                const size_t o = ((size_t)y * w + x) * 4;

                const float L = 0.299f * dst[o + 0] + 0.587f * dst[o + 1] +
                                0.114f * dst[o + 2];
                const float mid = L - lf.r[(size_t)ly * lf.bw + lx];
                const float am = std::fabs(mid);
                const float gate = 1.0f - claritySmoothStep(lo, hi, am);
                if (gate <= 0.0f) continue;

                const float k = p.gain * gate * ((float)m * (1.0f / 255.0f));
                const float add = mid * k;
                if (add > -0.5f && add < 0.5f) continue;   // 增量小于半个灰阶：不动

                for (int c = 0; c < 3; c++) {
                    float v = (float)dst[o + c] + add;
                    if (v < 0.0f) v = 0.0f;
                    if (v > 255.0f) v = 255.0f;
                    dst[o + c] = (unsigned char)(v + 0.5f);
                }
            }
        }
    });
}

// 与上面同构，但低频来自浮点平面。合成的算术一个字都没改 —— 变的只是
// `src - low` 里的 low 保持浮点精度（不再先压回 uint8，少一次量化）。
void freqCompositePlanes(const unsigned char* src, unsigned char* dst,
                         int w, int h, const LowFreqBuf& low,
                         float strength, float magLo, float magHi, float grain,
                         const RoiRect& roi, int threads) {
    if (!src || !dst || w <= 0 || h <= 0 || roi.empty() || !low.valid()) return;
    if (strength <= 0.0f) {
        for (int y = roi.y0; y < roi.y1; y++) {
            const size_t off = (size_t)y * w * 4;
            memcpy(dst + off + (size_t)roi.x0 * 4, src + off + (size_t)roi.x0 * 4,
                   (size_t)roi.width() * 4);
        }
        return;
    }
    if (magHi <= magLo) magHi = magLo + 1.0f;

    runRows(roi.y0, roi.y1, threads, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            const int ly = y - low.y0;
            for (int x = roi.x0; x < roi.x1; x++) {
                const int lx = x - low.x0;
                if (lx < 0 || ly < 0 || lx >= low.bw || ly >= low.bh) continue;
                const size_t li = (size_t)ly * low.bw + lx;
                const size_t o = ((size_t)y * w + x) * 4;

                float d0 = (float)src[o + 0] - low.r[li];
                float d1 = (float)src[o + 1] - low.g[li];
                float d2 = (float)src[o + 2] - low.b[li];

                // 颗粒回填：与 freqComposite 完全一致（在 uint8 源上取 4 邻域）
                if (grain > 0.0f) {
                    const int xm = (x > 0) ? (x - 1) : 0;
                    const int xp = (x + 1 < w) ? (x + 1) : (w - 1);
                    const int ym = (y > 0) ? (y - 1) : 0;
                    const int yp = (y + 1 < h) ? (y + 1) : (h - 1);
                    const size_t oxm = ((size_t)y * w + xm) * 4;
                    const size_t oxp = ((size_t)y * w + xp) * 4;
                    const size_t oym = ((size_t)ym * w + x) * 4;
                    const size_t oyp = ((size_t)yp * w + x) * 4;
                    const int g0 = (src[oxm] + src[oxp] + src[oym] + src[oyp]) / 4;
                    const int g1 = (src[oxm+1] + src[oxp+1] + src[oym+1] + src[oyp+1]) / 4;
                    const int g2 = (src[oxm+2] + src[oxp+2] + src[oym+2] + src[oyp+2]) / 4;
                    d0 -= ((float)src[o+0] - (float)g0) * grain;
                    d1 -= ((float)src[o+1] - (float)g1) * grain;
                    d2 -= ((float)src[o+2] - (float)g2) * grain;
                }

                float mag = std::fabs(d0);
                const float t1 = std::fabs(d1), t2 = std::fabs(d2);
                if (t1 > mag) mag = t1;
                if (t2 > mag) mag = t2;

                float a;
                if (mag <= magLo) {
                    a = strength;
                } else if (mag >= magHi) {
                    a = 0.0f;
                } else {
                    const float u = (mag - magLo) / (magHi - magLo);
                    a = strength * (1.0f - u * u * (3.0f - 2.0f * u));
                }
                if (a <= 0.0f) {
                    dst[o + 0] = src[o + 0];
                    dst[o + 1] = src[o + 1];
                    dst[o + 2] = src[o + 2];
                } else {
                    const float v0 = (float)src[o + 0] - d0 * a;
                    const float v1 = (float)src[o + 1] - d1 * a;
                    const float v2 = (float)src[o + 2] - d2 * a;
                    dst[o + 0] = (unsigned char)(v0 < 0 ? 0 : (v0 > 255 ? 255 : v0) + 0.5f);
                    dst[o + 1] = (unsigned char)(v1 < 0 ? 0 : (v1 > 255 ? 255 : v1) + 0.5f);
                    dst[o + 2] = (unsigned char)(v2 < 0 ? 0 : (v2 > 255 ? 255 : v2) + 0.5f);
                }
                dst[o + 3] = src[o + 3];
            }
        }
    });
}

void highLowSmooth(const unsigned char* src, unsigned char* dst,
                   int w, int h, const FreqParams& p,
                   const RoiRect& roi, int threads,
                   std::vector<unsigned char>& lowBuf,
                   std::vector<unsigned char>& scratch,
                   std::vector<float>& guideScratch) {
    if (!src || !dst || w <= 0 || h <= 0 || roi.empty()) return;

    // 路线 C（lowPath == 3）：盒式迭代低通，不保边。
    //
    // 与上面两条路线的根本差别：低频层**不保边**。边缘处 (src − low) 幅度自然变大，
    // 由后面的幅度门控统一拦住；而痘印/鼻翼阴影/唇纹幅度中等，会被削掉。
    // 之前「双边保边 + 门控保边」两道叠在一起，等于把瑕疵也一起放过了 —— 实测
    // 脸颊细纹理只削 14%，参考实现削 37%（C14）。
    if (p.lowPath == 3) {
        BoxLowParams bp;
        bp.radius = (p.boxRadius > 0) ? p.boxRadius : 4;
        bp.iters = (p.boxIters > 0) ? p.boxIters : 3;
        LowFreqBuf lf = boxRgbRoi(src, w, h, bp, roi, threads, guideScratch);
        if (lf.valid()) {
            freqCompositePlanes(src, dst, w, h, lf,
                                (float)p.strength / 100.0f, p.magLo, p.magHi,
                                p.grain, roi, threads);
            return;
        }
    }

    // 路线 A（lowPath > 0）：浮点双边 + 可选低频参照。
    // 上面 lowMode 那条是「换算法」，这条是「换权重判据 + 换精度」，
    // 两者互斥，这里优先走新路线。
    if (p.lowPath > 0) {
        BilateralRefParams bp;
        bp.radius = (p.radius > 0) ? p.radius : 2;
        bp.sigmaSpace = p.sigmaSpace;
        bp.sigmaColor = p.sigmaColor;
        bp.iters = (p.iters < 1) ? 1 : p.iters;
        bp.refRadius = (p.lowPath >= 2) ? p.refRadius : 0;
        // guideScratch 复用为浮点平面缓冲（9 个 bw×bh 平面），避免再加一个成员
        LowFreqBuf lf = lowFreqRefRoi(src, w, h, bp, roi, threads, guideScratch);
        if (lf.valid()) {
            freqCompositePlanes(src, dst, w, h, lf,
                                (float)p.strength / 100.0f, p.magLo, p.magHi,
                                p.grain, roi, threads);
            return;
        }
        // 分配失败等极端情况：落回下面的旧路线，宁可比原来丑也不能不出效果
    }

    const size_t need = (size_t)w * h * 4;
    if (lowBuf.size() < need) lowBuf.resize(need);
    if (scratch.size() < need) scratch.resize(need);

    // 低频层用**双边迭代**而不是大半径高斯。两个原因：
    //   1) 保边：高斯是各向同性的，会把边缘也糊进低频，导致 (src-low) 在边缘
    //      处出现大差值，幅度门控只能部分救回来（实测大幅度区掉到 92%）；
    //      双边在边缘处几乎不平均，(src-low) 本来就接近 0。
    //   2) 便宜：r=2 的双边已经优化过（ROI + 多线程），迭代几次仍比 σ=3 的
    //      19-tap 可分离高斯便宜得多（实测高斯 1080p 要 34 ms，超预算）。
    // 迭代 N 次把等效半径推到 N×r，同时每次都不跨边缘。
    if (p.lowMode == 1) {
        // 引导滤波低频：O(1)/像素，半径与成本无关，且输出是局部线性的
        // （q = a·I + b），不会像双边迭代那样把平坦区压成平台再出现台阶。
        GuideParams gp;
        gp.radius = p.guideRadius;
        gp.eps = p.guideEps;
        guidedSmoothRoi(src, &lowBuf[0], w, h, gp, roi, threads, guideScratch);
        freqComposite(src, &lowBuf[0], dst, w, h,
                      (float)p.strength / 100.0f, p.magLo, p.magHi, p.grain,
                      roi, threads);
        return;
    }

    const int iters = (p.iters < 1) ? 1 : p.iters;
    const int r = (p.radius > 0) ? p.radius : 2;

    // 每一轮迭代都会把「有效区域」向外扩 r 像素（边缘像素的邻域要读到外面）。
    // 所以迭代 N 轮必须用外扩 N×r 的 ROI 跑，否则第 2 轮开始就会在边界读到
    // 上一轮没写过的残留数据 —— 实测 ROI 内边界会出现 maxdiff=7 的偏差。
    // 最后只在原始 roi 内合成，多算的那一圈对外不可见。
    RoiRect wide = roi;
    const int grow = r * iters;
    wide.x0 = (roi.x0 - grow < 0) ? 0 : roi.x0 - grow;
    wide.y0 = (roi.y0 - grow < 0) ? 0 : roi.y0 - grow;
    wide.x1 = (roi.x1 + grow > w) ? w : roi.x1 + grow;
    wide.y1 = (roi.y1 + grow > h) ? h : roi.y1 + grow;

    bilateralRgbaRoi(src, &lowBuf[0], w, h, r, p.sigmaSpace,
                     p.sigmaColor, wide, threads);
    unsigned char* cur = &lowBuf[0];
    unsigned char* alt = &scratch[0];
    for (int i = 1; i < iters; i++) {
        bilateralRgbaRoi(cur, alt, w, h, r, p.sigmaSpace, p.sigmaColor,
                         wide, threads);
        std::swap(cur, alt);
    }
    freqComposite(src, cur, dst, w, h,
                  (float)p.strength / 100.0f, p.magLo, p.magHi, p.grain,
                  roi, threads);
}

}  // namespace beautycore

namespace beautycore {

// ---------------------------------------------------------------------------
// 清晰 / 美白 / 红润：照抄原生 参考实现的逐通道传递函数（2026-10-30）
// ---------------------------------------------------------------------------
// 数据来源：06_离线验证\全项对齐_20261030\tone_curve.py
//   把 panel 全置 0，用 BEAUTY_EXTRA_PARAMS_FILE 直接下发单个参考实现参数
//   （绕开本工程 3.x 用 CPU 顶替的那几项），在 3 张真机帧的肤色掩码内
//   按输入灰阶分箱统计输出。箱内 σ：clarity 0.08~0.27、color_level
//   0.36~1.24、red_level 0.73 —— 只有零点几灰阶，说明它们是**纯颜色变换**。
//
// 结论（推翻两条旧认知）：
//   ① 「清晰」不是局部对比/中频增益，是 S 形对比曲线 + 轻微暖调（96→92、
//      160→170、200→210）。原来那套 12px 中频回填在语义上就是错的。
//   ② 「红润」不是加红，是**只压绿通道**（峰值 -5 @96~128 灰阶，
//      224 灰阶以上归零），R 基本不动、B 微升。旧实现加 R 压 B 是另一种观感。
//
// 表：5 档（面板 0/25/50/75/100）× 3 通道 × 17 锚点（输入 0,16,...,240,255）。
// 档位与输入值都线性插值。锚点外的区间夹到端点。
static const unsigned char kClarityLut5[5][3][17] = {
    { /* panel 0 = identity */
      {  0, 16, 32, 48, 64, 80, 96,112,128,144,160,176,192,208,224,240,255},
      {  0, 16, 32, 48, 64, 80, 96,112,128,144,160,176,192,208,224,240,255},
      {  0, 16, 32, 48, 64, 80, 96,112,128,144,160,176,192,208,224,240,255},
    },
    { /* 0.25 */
      {  0, 16, 32, 47, 62, 78, 95,112,129,146,162,179,195,210,225,241,255},
      {  0, 16, 31, 46, 62, 79, 95,112,129,146,163,179,194,209,224,240,255},
      {  0, 16, 31, 46, 62, 79, 95,112,129,146,163,179,195,209,225,240,255},
    },
    { /* 0.5 */
      {  0, 16, 32, 46, 60, 77, 94,112,129,147,165,182,198,212,227,241,255},
      {  0, 16, 29, 44, 60, 77, 95,113,131,149,166,182,195,211,225,240,255},
      {  0, 16, 29, 44, 60, 77, 95,112,131,149,166,182,197,211,226,240,255},
    },
    { /* 0.75 */
      {  0, 16, 32, 45, 58, 75, 93,111,130,149,167,185,200,215,229,241,255},
      {  0, 16, 28, 42, 58, 76, 94,113,133,151,169,185,197,212,225,241,255},
      {  0, 16, 28, 42, 58, 76, 94,113,132,151,169,185,200,212,227,241,255},
    },
    { /* 1.0 */
      {  0, 16, 32, 43, 56, 74, 92,111,131,151,170,188,203,217,230,242,255},
      {  0, 16, 26, 40, 56, 74, 94,114,134,154,172,188,199,214,226,241,255},
      {  0, 16, 26, 41, 56, 74, 93,113,133,153,171,188,203,214,228,241,255},
    },
};

static const unsigned char kWhitenLut5[5][3][17] = {
    { /* panel 0 = identity */
      {  0, 16, 32, 48, 64, 80, 96,112,128,144,160,176,192,208,224,240,255},
      {  0, 16, 32, 48, 64, 80, 96,112,128,144,160,176,192,208,224,240,255},
      {  0, 16, 32, 48, 64, 80, 96,112,128,144,160,176,192,208,224,240,255},
    },
    { /* 0.25 */
      {  0, 16, 32, 49, 65, 82, 99,115,132,148,164,179,195,210,225,241,255},
      {  0, 16, 33, 49, 66, 82, 99,116,132,148,163,179,194,209,225,241,255},
      {  0, 16, 32, 49, 66, 83,100,116,133,149,164,179,195,210,225,240,255},
    },
    { /* 0.5 */
      {  0, 16, 32, 50, 67, 85,102,119,136,152,167,182,197,212,227,241,255},
      {  0, 16, 33, 51, 68, 85,103,119,136,152,167,182,196,211,225,241,255},
      {  0, 16, 32, 51, 68, 86,104,121,137,153,168,182,198,211,227,241,255},
    },
    { /* 0.75 */
      {  0, 16, 32, 50, 68, 87,105,122,140,156,171,185,200,214,228,242,254},
      {  0, 16, 34, 52, 69, 87,106,123,140,156,170,185,197,212,226,242,255},
      {  0, 16, 32, 52, 70, 89,108,125,142,158,172,186,201,213,228,241,255},
    },
    { /* 1.0 */
      {  0, 16, 32, 51, 70, 89,108,126,144,160,174,188,203,216,230,242,254},
      {  0, 16, 35, 54, 71, 90,109,126,143,159,174,187,199,214,227,242,255},
      {  0, 16, 32, 53, 72, 92,112,129,146,162,176,189,204,215,230,242,255},
    },
};

// 红润：只有绿通道被压（面板 100 档实测），R 不动、B 微升。
static const signed char kRosyG17[17] = {0,0,-4,-4,-5,-5,-5,-5,-4,-4,-3,-3,-1,-1,0,0,0};
static const signed char kRosyB17[17] = {0,0, 2, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1,0,0};

namespace {

// 17 锚点表（步长 16，最后一点 255）线性插值。
inline float lut17(const unsigned char* t, float v) {
    const float p = v * (1.0f / 16.0f);
    if (p >= 16.0f) return (float)t[16];
    if (p <= 0.0f) return (float)t[0];
    const int i = (int)p;
    const float f = p - (float)i;
    return (float)t[i] + ((float)t[i + 1] - (float)t[i]) * f;
}

inline float dlt17(const signed char* t, float v) {
    const float p = v * (1.0f / 16.0f);
    if (p >= 16.0f) return (float)t[16];
    if (p <= 0.0f) return (float)t[0];
    const int i = (int)p;
    const float f = p - (float)i;
    return (float)t[i] + ((float)t[i + 1] - (float)t[i]) * f;
}

// 档位插值：0..1 → 表索引 0..4
struct Lv5 {
    int i0;
    float f;
    explicit Lv5(float a) {
        float x = a * 4.0f;
        if (x < 0.0f) x = 0.0f;
        if (x > 3.999f) x = 3.999f;
        i0 = (int)x;
        f = x - (float)i0;
    }
    inline float at(const unsigned char t[5][3][17], int c, float v) const {
        const float a = lut17(t[i0][c], v);
        const float b = lut17(t[i0 + 1][c], v);
        return a + (b - a) * f;
    }
};

}  // namespace

namespace {

// 色彩三段的作用范围（3.3.7 起拆分）：
//   * 清晰 —— 整帧施加（复刻 SDK 口径）；BEAUTY_TONE_GLOBAL=0 回退为只在掩码内。
//   * 美白 / 红润 —— 3.3.7 起可只在皮肤掩码内施加；3.3.8 回退整帧；
//     **3.3.14（P1-1）起默认重新打开仅肤色**：改走「软色调掩码」
//     （1/4 分辨率 3 趟盒式大羽化 × YCbCr 肤色软窗），边界不再是硬阶跃。
//     BEAUTY_TONE_MASK=0 回退整帧。
// 放在这里而不是每次调用 getenv：色调每帧都跑，getenv 字符串比较会有可测开销。
bool toneGlobal() {
    static const bool v = [] {
        const char* e = std::getenv("BEAUTY_TONE_GLOBAL");
        return !(e && e[0] == '0');
    }();
    return v;
}

bool toneMasked() {
    static const bool v = [] {
        const char* e = std::getenv("BEAUTY_TONE_MASK");
        return !(e && e[0] == '0');   // 3.3.14 起默认开（软掩码），=0 回退整帧
    }();
    return v;
}

// ---- P1-1：软色调掩码（美白/红润专用）-------------------------------------
// 与 tone.hlsl 的 skinToneWindow / PS_SoftDown / PS_SoftBlurH / PS_SoftBlurV
// 同式：1/4 分辨率 4×4 整数降采样 → 3 趟 H/V 整数盒式（半径 r）→ 上采样为
// 每 4×4 像素取同一格的值；再乘逐像素肤色软窗。
// 为什么全用整数：CPU 与 GPU 必须在同一份掩码上得到逐字节相同的结果
// （GPU 把 UNORM8 读回整数再做同样的滑动和/整数除法）。
inline float toneSmoothWin(float a, float b, float x) {
    float t = (x - a) / (b - a);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

float toneSkinWindow(float r, float g, float b) {
    const float Y  = 0.299f * r + 0.587f * g + 0.114f * b;
    const float Cb = 0.5f - 0.168736f * r - 0.331264f * g + 0.5f * b;
    const float Cr = 0.5f + 0.5f * r - 0.418688f * g - 0.081312f * b;
    return toneSmoothWin(0.26f, 0.31f, Cb) * (1.0f - toneSmoothWin(0.50f, 0.55f, Cb)) *
           toneSmoothWin(0.515f, 0.545f, Cr) * (1.0f - toneSmoothWin(0.68f, 0.72f, Cr)) *
           toneSmoothWin(0.10f, 0.20f, Y);
}

void buildToneSoftMask(const unsigned char* mask, const unsigned char* rgba,
                       int w, int h, const RoiRect& roi,
                       std::vector<unsigned char>& q,
                       std::vector<unsigned char>& tmp, int threads) {
    const int qw = (w + 3) / 4;
    const int qh = (h + 3) / 4;
    q.assign((size_t)qw * (size_t)qh, 0);
    tmp.assign((size_t)qw * (size_t)qh, 0);
    if (qw <= 0 || qh <= 0 || !rgba) return;
    const int mn = (w < h) ? w : h;
    int R = (mn * 5 + 50) / 100;       // 全分辨率总羽化半径 ≈ 0.05 × 短边
    if (R < 4) R = 4;
    if (R > 96) R = 96;
    // 3 趟盒式（每趟 H+V）总扩散 ≈ 3*r 个 1/4 像素 = 12r 个全分辨率像素，
    // 所以 r = R / 12（而不是 R / 4 —— 那样 720p 总扩散会到 ±108px，美白渗出脸部上百像素）。
    int r = (R + 6) / 12;              // 1/4 分辨率盒式半径
    if (r < 1) r = 1;
    // 1) 逐像素积 = 皮肤掩码 × 肤色软窗（0..255），4×4 整数均值降到 1/4 分辨率。
    //    只在掩码包围盒覆盖到的格子算（盒外 mask 恒 0 → 积恒 0，与 GPU 全算一致）。
    int qx0 = roi.x0 / 4, qx1 = (roi.x1 + 3) / 4;
    int qy0 = roi.y0 / 4, qy1 = (roi.y1 + 3) / 4;
    if (qx0 < 0) qx0 = 0;
    if (qy0 < 0) qy0 = 0;
    if (qx1 > qw) qx1 = qw;
    if (qy1 > qh) qy1 = qh;
    for (int qy = qy0; qy < qy1; qy++) {
        for (int qx = qx0; qx < qx1; qx++) {
            int s = 0;
            for (int j = 0; j < 4; j++) {
                int py = qy * 4 + j;
                if (py >= h) py = h - 1;
                const unsigned char* mrow = mask + (size_t)py * (size_t)w;
                const unsigned char* prow = rgba + (size_t)py * (size_t)w * 4;
                for (int i = 0; i < 4; i++) {
                    int px = qx * 4 + i;
                    if (px >= w) px = w - 1;
                    const int mv = mrow[px];
                    if (mv <= 0) continue;
                    const unsigned char* pp = prow + (size_t)px * 4;
                    const float wsk = toneSkinWindow((float)pp[0] / 255.0f,
                                                     (float)pp[1] / 255.0f,
                                                     (float)pp[2] / 255.0f);
                    const float wf = ((float)mv * (1.0f / 255.0f)) * wsk;
                    int v = (int)(wf * 255.0f + 0.5f);
                    if (v < 0) v = 0;
                    if (v > 255) v = 255;
                    s += v;
                }
            }
            q[(size_t)qy * (size_t)qw + (size_t)qx] = (unsigned char)((s + 8) / 16);
        }
    }
    const int n = 2 * r + 1;
    const int half = n / 2;
    for (int it = 0; it < 3; it++) {
        runRows(0, qh, threads, [&](int yb, int ye) {
            for (int y = yb; y < ye; y++) {
                const unsigned char* srow = &q[(size_t)y * (size_t)qw];
                unsigned char* drow = &tmp[(size_t)y * (size_t)qw];
                int sum = 0;
                for (int k = -r; k <= r; k++) sum += srow[clampi(k, 0, qw - 1)];
                for (int x = 0; x < qw; x++) {
                    drow[x] = (unsigned char)((sum + half) / n);
                    sum += (int)srow[clampi(x + r + 1, 0, qw - 1)];
                    sum -= (int)srow[clampi(x - r, 0, qw - 1)];
                }
            }
        });
        beautycore::parallelRows(0, qw, effThreads(threads, qw),
                                 [&](int xb, int xe) {
            for (int x = xb; x < xe; x++) {
                int sum = 0;
                for (int k = -r; k <= r; k++)
                    sum += tmp[(size_t)clampi(k, 0, qh - 1) * (size_t)qw +
                               (size_t)x];
                for (int y = 0; y < qh; y++) {
                    q[(size_t)y * (size_t)qw + (size_t)x] =
                        (unsigned char)((sum + half) / n);
                    sum += tmp[(size_t)clampi(y + r + 1, 0, qh - 1) *
                               (size_t)qw + (size_t)x];
                    sum -= tmp[(size_t)clampi(y - r, 0, qh - 1) *
                               (size_t)qw + (size_t)x];
                }
            }
        });
    }
}

}  // namespace

void toneColor(unsigned char* dst, int w, int h,
               const unsigned char* mask, const RoiRect& roi,
               float clarity, float whiten, float rosy, int threads) {
    if (!dst || !mask || w <= 0 || h <= 0 || roi.empty()) return;
    if (clarity < 0.0f) clarity = 0.0f;
    if (clarity > 1.0f) clarity = 1.0f;
    if (whiten < 0.0f) whiten = 0.0f;
    if (whiten > 1.0f) whiten = 1.0f;
    if (rosy < 0.0f) rosy = 0.0f;
    if (rosy > 1.0f) rosy = 1.0f;
    if (clarity <= 0.0f && whiten <= 0.0f && rosy <= 0.0f) return;

    const bool doClar = (clarity > 0.0f);
    const bool doWhiten = (whiten > 0.0f);
    const bool doRosy = (rosy > 0.0f);
    const Lv5 lc(clarity), lw(whiten);

    /* 2026-11-05（复刻 SDK）：色彩三段是**纯色彩 LUT，没有空间掩码**。
     *
     * 证据：SDK 的 p34/p57/p58/p139 里，`shader_main_s_color_custom_shader_whitten`
     * 直接对传进来的像素做 3D-LUT 采样，不读 tex_mask；同一份着色器里的
     * `surfaceblur_mix` 才读 `tex_mask.a`（皮肤软掩码）。用真值对
     * `out_white_off/on.raw`（640×394）实测：美白开关的差值铺满整条视频区
     * （x172–466、y0–393，含头发/衣服/背景），P95 只有 0 附近 —— 不存在
     * "脸部边界"这回事。
     *
     * 我们原来是「LUT 结果 × 掩码」，于是掩码边界（椭圆/裁切框/脖子矩形）直接
     * 变成一条可见色界：歪头时椭圆的半轴变大，这条色界跟着外扩，这就是
     * 「美白边界不贴脸」的真正原因。toneGlobal() 打开时跳过掩码与 ROI，
     * 与 SDK 一致地对整帧施加；磨皮不受影响（它本来就该按皮肤掩码走）。
     *
     * 回退：BEAUTY_TONE_GLOBAL=0 恢复旧的「掩码内施加」。
     *
     * 3.3.7 起拆开：清晰仍按 toneGlobal() 整帧；美白/红润改按 toneMasked()
     * 只在皮肤掩码内施加。但 3.3.7 实测仅肤色会看到掩码边界，3.3.8 已把默认
     * 回退为整帧（toneMasked() 默认 false），待软掩码落地后再打开。 */
    const bool globalClar = toneGlobal();   // 清晰是否整帧
    const bool maskedTone = toneMasked();   // 美白/红润是否只在皮肤掩码内
    // 只要有一段需要整帧，ROI 就放开成全帧；否则沿用掩码 ROI（省掉整帧扫描）。
    const bool needFull = (doClar && globalClar) ||
                          ((doWhiten || doRosy) && !maskedTone);
    int ry0 = needFull ? 0 : roi.y0;
    int ry1 = needFull ? h : roi.y1;
    int rx0 = needFull ? 0 : roi.x0;
    int rx1 = needFull ? w : roi.x1;

    /* 2026-11-05：把 17 锚点表**预展开成 256 项查表**（每通道一张）。
     *
     * 为什么必须做：SDK 把色彩三段当整帧 LUT 用（见上面 global 的说明），而
     * 我们原来每像素要跑 2 次 lut17（两次档位插值）× 3 通道，4K 全帧实测
     * **+63 ms**（29→92 ms，单线程），根本付不起。输入本来就是 0..255 的整数，
     * 所以预展开在数学上与原式**逐位等价**：lut17 只是对整数 v 求值，缓存下来
     * 值不变。实测 4K 全帧从 63 ms 降到个位数（见文档）。
     * 表只在每次调用重建一次（768 次求值），相对整帧可以忽略。 */
    float tC[3][256], tW[3][256], tG[256], tB[256];
    if (doClar)
        for (int v = 0; v < 256; ++v)
            for (int c = 0; c < 3; ++c) tC[c][v] = lc.at(kClarityLut5, c, (float)v);
    if (doWhiten)
        for (int v = 0; v < 256; ++v)
            for (int c = 0; c < 3; ++c) tW[c][v] = lw.at(kWhitenLut5, c, (float)v);
    if (doRosy)
        for (int v = 0; v < 256; ++v) {
            tG[v] = dlt17(kRosyG17, (float)v);
            tB[v] = dlt17(kRosyB17, (float)v);
        }

    // 查表 + 小数线性插值。17 锚点表在每 16 级内线性，所以本式与 lut17(v)
    // 逐位等价（v 可以是清晰级联后的非整数）。
    auto tab = [](const float* t, float v) {
        if (v <= 0.0f) return t[0];
        if (v >= 255.0f) return t[255];
        const int i = (int)v;
        const float f = v - (float)i;
        return t[i] + (t[i + 1] - t[i]) * f;
    };

    // 3.3.14（P1-1）：美白/红润改走软色调掩码（blur(mask) × 肤色软窗）。
    // 只在真的要用时构建（whiten/rosy 至少一个非 0）。
    // ⚠ 存缓冲必须是「主线程对象 + 传本地指针」：tq 若是 static thread_local，
    // 下方 [&] lambda 不会捕获它，而是由每个 worker 线程读自己那份（空 vector）
    // —— 3.3.14 首版就是这么崩的（AV in obs-beauty.dll）。
    static thread_local std::vector<unsigned char> tqStore, ttmpStore;
    int tqw = 0, tqh = 0;
    const bool useSoft = maskedTone && (doWhiten || doRosy);
    if (useSoft) {
        buildToneSoftMask(mask, dst, w, h, roi, tqStore, ttmpStore, threads);
        tqw = (w + 3) / 4;
        tqh = (h + 3) / 4;
    }
    const unsigned char* tqp = useSoft ? tqStore.data() : nullptr;
    // P1-1：软掩码的羽化（3 趟半径 r 的盒式）会蔓延到硬掩码 ROI 之外，
    // 遍历范围必须同步外扩 —— 否则 ROI 边界把羽化硬切掉，实测在 roi.x0 处
    // 出现 3.7 灰阶竖线（GPU 路径整帧绘制，本来就没有这个问题）。
    if (useSoft) {
        const int mn = (w < h) ? w : h;
        int R = (mn * 5 + 50) / 100;
        if (R < 4) R = 4;
        if (R > 96) R = 96;
        int r = (R + 6) / 12;   // 与 buildToneSoftMask 同一公式（总扩散 = 12r 全分辨率像素）
        if (r < 1) r = 1;
        const int pad = 3 * r * 4 + 4;
        if (!needFull) {
            rx0 = (rx0 > pad) ? (rx0 - pad) : 0;
            ry0 = (ry0 > pad) ? (ry0 - pad) : 0;
            rx1 = (rx1 + pad < w) ? (rx1 + pad) : w;
            ry1 = (ry1 + pad < h) ? (ry1 + pad) : h;
        }
    }

    runRows(ry0, ry1, threads, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            const size_t rowOff = (size_t)y * w;
            for (int x = rx0; x < rx1; x++) {
                const unsigned char mv = mask[rowOff + x];
                // 3.3.7：清晰与美白/红润各用自己的权重（与 tone.hlsl 的 skC / skT 一一对应）。
                const float skC = globalClar ? 1.0f
                                             : (float)mv * (1.0f / 255.0f);
                const size_t o = (rowOff + x) * 4;

                float r = (float)dst[o + 0];
                float g = (float)dst[o + 1];
                float b = (float)dst[o + 2];

                // 3.3.14（P1-1）：美白/红润走软掩码 = 大羽化(mask × 肤色软窗)。
                // 与 tone.hlsl 的 skT 同式（GPU 那边软掩码由 tone.hlsl 的软 mask pass 生成）。
                float skT = 1.0f;
                if (maskedTone) {
                    if (useSoft) {
                        int qx = x >> 2;
                        int qy = y >> 2;
                        if (qx >= tqw) qx = tqw - 1;
                        if (qy >= tqh) qy = tqh - 1;
                        skT = (float)tqp[(size_t)qy * (size_t)tqw +
                                         (size_t)qx] / 255.0f;
                    } else {
                        skT = (float)mv * (1.0f / 255.0f);
                    }
                }
                // 本像素两段都不作用：一个字节都不动（与 GPU 的早退同义）
                if ((!doClar || skC <= 0.0f) &&
                    ((!(doWhiten || doRosy)) || skT <= 0.0f))
                    continue;

                // 顺序：清晰 → 美白 → 红润。参考实现侧没取到三段的确切顺序，
                // 这个顺序保证「清晰抬对比不会把美白抬亮压平」（先结构后提亮）。
                // 查表用「整数项 + 小数线性插值」：17 锚点表在每 16 级内本来就是
                // 线性的，所以这与直接算 lut17(v) **逐位等价**（含清晰级联后的
                // 非整数值），不是近似。
                if (doClar && skC > 0.0f) {
                    r += (tab(tC[0], r) - r) * skC;
                    g += (tab(tC[1], g) - g) * skC;
                    b += (tab(tC[2], b) - b) * skC;
                }
                if (doWhiten && skT > 0.0f) {
                    r += (tab(tW[0], r) - r) * skT;
                    g += (tab(tW[1], g) - g) * skT;
                    b += (tab(tW[2], b) - b) * skT;
                }
                if (doRosy && skT > 0.0f) {
                    g += tab(tG, g) * rosy * skT;
                    b += tab(tB, b) * rosy * skT;
                }

                dst[o + 0] = (unsigned char)(r < 0 ? 0 : (r > 255.0f ? 255.0f : r + 0.5f));
                dst[o + 1] = (unsigned char)(g < 0 ? 0 : (g > 255.0f ? 255.0f : g + 0.5f));
                dst[o + 2] = (unsigned char)(b < 0 ? 0 : (b > 255.0f ? 255.0f : b + 0.5f));
            }
        }
    });
}

void toneWhitenRosy(unsigned char* dst, int w, int h,
                    const unsigned char* mask, const RoiRect& roi,
                    float whiten, float rosy, int threads) {
    toneColor(dst, w, h, mask, roi, 0.0f, whiten, rosy, threads);
}

}  // namespace beautycore
