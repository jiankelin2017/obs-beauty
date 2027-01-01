#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""无头真实 OBS 像素 + 时域回归测试（P2-1）。

设计来源：调研报告 §3.5 —— Polish 在真实 OBS（无人工操作）里跑一组行为断言；
本项目此前只有 check_release（产物/文档一致性）、smooth_selfcheck_probe（单行自检）
与六配置采集对比（人工看表），缺一个「一键 PASS/FAIL」的回归入口。本脚本补上：

    1) 全 0 参数直通 == 滤镜禁用（maxdiff=0）；
    2) 仅磨皮 / 仅清晰 / 仅美白+红润 / 仅美型 各自生效且改动范围符合语义；
    3) BEAUTY_TONE_MASK=1 时背景/衣服不变、过渡带无可见硬阶跃；
    4) 时域：静态场景连续多帧输出稳定（无闪烁/无漂移/无黑帧）。

实现全部复用既有验证基建（verify_s1_correct 的画布同步 / 启动 / 清理滤镜 /
程序截图），不新造一套启动器，也不改产品代码。

用法:
    py -3.12 05_验证/run_pixel_tests.py
    py -3.12 05_验证/run_pixel_tests.py --tag nightly --settle 3.0

产物:
    05_验证/out/pixel_tests_<tag>/<case>.png
    05_验证/out/pixel_tests_<tag>.json   （逐项断言与原始数值）

退出码: 0 = 全部 PASS，1 = 有 FAIL。
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import verify_s1_correct as V   # noqa: E402
import obsctl                    # noqa: E402

COLL = "beauty_static"
CANVAS = (1280, 720)
OUT = os.path.join(HERE, "out")

# 掩码边界额外阶跃阈值：dL 梯度相对整帧施加基线的增量上限（灰阶）。
# 内容硬边（发丝/眼白/高光）对整帧与掩码同时存在，用差值抵消；
# 硬掩码实测 11.2；软掩码二版流程应 <= 4（详见 docs/reference/reference-limits.md P1-1）。
STEP_MAX = 4.0


def load_rgb(path):
    with Image.open(path) as im:
        return np.asarray(im.convert("RGB"), dtype=np.int16)


def lum(rgb):
    return (0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]).astype(np.float32)


def diff_stats(a, b):
    if a.shape != b.shape:
        return {"shape_mismatch": [list(a.shape), list(b.shape)]}
    d = np.abs(a - b)
    per = d.reshape(-1, d.shape[-1])
    changed = per.max(axis=1) > 0
    ys, xs = np.where(changed.reshape(d.shape[0], d.shape[1]))
    total = per.shape[0]
    out = {
        "maxdiff": int(d.max()),
        "mean_abs": round(float(d.mean()), 4),
        "changed_pixels": int(changed.sum()),
        "changed_pct": round(100.0 * float(changed.sum()) / total, 3),
    }
    if len(xs):
        out["bbox"] = [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())]
    return out


def unchanged_region(shot, base, x0, y0, x1, y1):
    """区域 [x0,x1)x[y0,y1) 是否逐像素不变。"""
    d = np.abs(shot[y0:y1, x0:x1] - base[y0:y1, x0:x1])
    return int(d.max()) == 0, int(d.max())


class Recorder:
    def __init__(self, tag):
        self.tag = tag
        self.rows = []

    def check(self, name, ok, detail):
        self.rows.append({"test": name, "ok": bool(ok), "detail": detail})
        print("  [%s] %-28s %s" % ("PASS" if ok else "FAIL", name, detail))

    def summary(self):
        bad = [r for r in self.rows if not r["ok"]]
        return len(self.rows), len(bad)


def _prepare_client(c):
    """清多余滤镜 + 把源摆到画布原点 1:1（与 verify_s1_correct 同一套）。"""
    for where in (V.SRC, "Main"):
        try:
            for f in c.filters(where):
                nm = f.get("filterName")
                if nm != V.FILT:
                    c.req("RemoveFilter", {"sourceName": where, "filterName": nm})
        except Exception:
            pass
    try:
        sid = None
        for it in c.scene_items("Main"):
            if it.get("sourceName") == V.SRC:
                sid = it.get("sceneItemId")
                break
        if sid is not None:
            c.set_item_transform("Main", sid, {
                "positionX": 0.0, "positionY": 0.0,
                "scaleX": 1.0, "scaleY": 1.0,
                "rotation": 0.0, "alignment": 5,
                "boundsType": "OBS_BOUNDS_NONE",
            })
            time.sleep(0.6)
    except Exception as e:
        print("  !! 位置归一失败: %s" % e)


def _session(env, prepare=True):
    if not V.close_obs():
        sys.exit("关不掉正在运行的 OBS")
    if prepare:   # 预热：让 OBS 按最终画布把集合归一化（避免首张黑边竞态）
        V.start_obs(COLL, canvas=CANVAS)
        time.sleep(7)
        V.close_obs()
    proc, snap = V.start_obs(COLL, extra_env=env or None, canvas=CANVAS)
    c = obsctl.wait_ready(wait=90)
    time.sleep(2.5)
    _prepare_client(c)
    return proc, snap, c


def run_pixel_suite(rec, outdir, settle):
    """会话 1：默认环境。直通 / 单效果 / 区域约束 / 时域稳定。"""
    proc, snap, c = _session({})
    try:
        def shot(name, cfg, st=None):
            V.set_config(c, cfg)
            p = os.path.join(outdir, name + ".png")
            V.prog_shot(c, p, settle=settle if st is None else st)
            return p

        p_off = shot("off", None)
        p_zero = shot("allzero", {})
        p_blur = shot("blur", {"blur_level": 80})
        p_clar = shot("clarity", {"clarity": 80})
        p_white = shot("whiten", {"color_level": 60, "red_level": 50})
        p_shape = shot("shape", {"thin_face": 0.6, "big_eye": 0.6,
                                 "chin": 0.6, "face_threed": 0.5})

        # 时域：保持 blur=80，连拍 5 帧（每帧间隔 0.8s），看是否稳定
        V.set_config(c, {"blur_level": 80})
        time.sleep(1.0)
        temporal = []
        for i in range(5):
            p = os.path.join(outdir, "temporal_%d.png" % i)
            V.prog_shot(c, p, settle=0.8)
            temporal.append(p)

        V.set_config(c, {})
        c.close()
    finally:
        V.close_obs()
    log = V.newest_log(snap)

    off = load_rgb(p_off)
    az = load_rgb(p_zero)
    r_az = diff_stats(az, off)
    rec.check("passthrough_zero", r_az["maxdiff"] == 0,
              "全0直通 vs 滤镜禁用 maxdiff=%s changed=%s%%" %
              (r_az["maxdiff"], r_az["changed_pct"]))
    mean_off = float(lum(off).mean())

    blur = load_rgb(p_blur)
    r_blur = diff_stats(blur, off)
    left_ok, left_d = unchanged_region(blur, off, 0, 0, 200, 720)
    top_ok, top_d = unchanged_region(blur, off, 0, 0, 1280, 180)
    rec.check("blur_effective", r_blur["changed_pct"] > 1.0 and r_blur["changed_pct"] < 40.0,
              "磨皮80 变化 %.2f%%（预期 1~40%%：只在皮肤掩码）" % r_blur["changed_pct"])
    rec.check("blur_locality", left_ok and top_ok,
              "左200列/上180行不变 left_maxdiff=%d top_maxdiff=%d" % (left_d, top_d))

    clar = load_rgb(p_clar)
    r_clar = diff_stats(clar, off)
    rec.check("clarity_effective", r_clar["changed_pct"] > 0.5,
              "清晰80 变化 %.2f%%" % r_clar["changed_pct"])
    rec.check("clarity_global_semantic", r_clar["changed_pct"] > 80.0,
              "清晰默认整帧（toneGlobal=1）：变化 %.2f%% 应 >80%%" % r_clar["changed_pct"])

    white = load_rgb(p_white)
    r_white = diff_stats(white, off)
    mean_white = float(lum(white).mean())
    rec.check("whiten_effective", r_white["changed_pct"] > 1.0 and mean_white > mean_off + 0.5,
              "美白60+红润50 变化 %.2f%% 亮度 %.2f -> %.2f" %
              (r_white["changed_pct"], mean_off, mean_white))

    shape = load_rgb(p_shape)
    r_shape = diff_stats(shape, off)
    corner_ok, corner_d = unchanged_region(shape, off, 0, 0, 160, 160)
    rec.check("shape_effective", 0.2 < r_shape["changed_pct"] < 20.0,
              "五官60 变化 %.2f%%（预期 0.2~20%%：只在脸附近）" % r_shape["changed_pct"])
    rec.check("shape_locality", corner_ok, "左上160x160 不变 maxdiff=%d" % corner_d)

    # 时域：连续帧两两 maxdiff；静态图在 settle 后应稳定。
    # 阈值：maxdiff <= 1 且变化像素 <= 0.05%。首帧偶发 1-2 个像素的 1 LSB 差
    # （掩码对齐/几何刷新落在首拍），不是闪烁；成片变化或 >=2 灰阶才是漂移。
    frames = [load_rgb(p) for p in temporal]
    worst = 0
    worst_pct = 0.0
    means = []
    for i, f in enumerate(frames):
        means.append(float(lum(f).mean()))
        for j in range(i):
            dd = diff_stats(frames[j], f)
            worst = max(worst, dd["maxdiff"])
            worst_pct = max(worst_pct, dd["changed_pct"])
    rec.check("temporal_stable", worst <= 1 and worst_pct <= 0.05,
              "连拍5帧两两 maxdiff=%d 最大变化 %.4f%%（阈值 maxdiff<=1 且变化<=0.05%%）"
              % (worst, worst_pct))
    rec.check("temporal_no_black", min(means) > 8.0,
              "5帧均值 min=%.2f max=%.2f" % (min(means), max(means)))
    return log, {"off": off, "whiten": white}


def _grad(dL):
    gx = np.abs(np.diff(dL, axis=1, prepend=dL[:, :1]))
    gy = np.abs(np.diff(dL, axis=0, prepend=dL[:1, :]))
    return np.maximum(gx, gy)


def run_tone_mask_suite(rec, outdir, settle):
    """会话 2/3：BEAUTY_TONE_MASK=1（仅肤色美白）对照 TONE_MASK=0（整帧美白）。

    mask 边界的「硬阶跃」= 掩码产生的额外边缘能量。直接对 dL 求梯度会把图像内容
    自身的硬边（发丝 / 睫毛 / 眼白 / 高光：整帧美白在同样位置梯度就有 11+ 灰阶）
    误判成掩码边界；因此必须减去同一帧整帧施加时的梯度基线，只看增量：
        excess = max(0, g_masked - g_full)
    硬掩码在平滑皮肤轮廓处 g_full≈0 而 g_masked≈9..11 -> excess≈11（可见色界）；
    软掩码逐像素平滑衰减 -> excess 应 <= STEP_MAX。
    """
    proc, snap, c = _session({"BEAUTY_TONE_MASK": "1"})
    try:
        V.set_config(c, None)
        p_off = os.path.join(outdir, "tm_off.png")
        V.prog_shot(c, p_off, settle=settle)
        V.set_config(c, {"color_level": 60})
        p_on = os.path.join(outdir, "tm_whiten.png")
        V.prog_shot(c, p_on, settle=settle)
        V.set_config(c, {})
        c.close()
    finally:
        V.close_obs()
    log = V.newest_log(snap)

    # 会话 3：整帧对照（TONE_MASK=0），同一帧、同一参数，只改变施加范围
    proc3, snap3, c3 = _session({"BEAUTY_TONE_MASK": "0"})
    try:
        V.set_config(c3, None)
        p_f_off = os.path.join(outdir, "tg_off.png")
        V.prog_shot(c3, p_f_off, settle=settle)
        V.set_config(c3, {"color_level": 60})
        p_f_on = os.path.join(outdir, "tg_on.png")
        V.prog_shot(c3, p_f_on, settle=settle)
        V.set_config(c3, {})
        c3.close()
    finally:
        V.close_obs()
    log3 = V.newest_log(snap3)

    off = load_rgb(p_off)
    on = load_rgb(p_on)
    r = diff_stats(on, off)
    # 面部掩码包围盒在 720p 下约 x>=300, y>=200（见日志「掩码路径…roi=」）
    left_ok, left_d = unchanged_region(on, off, 0, 0, 280, 720)
    top_ok, top_d = unchanged_region(on, off, 0, 0, 1280, 190)
    rec.check("tone_mask_only_skin", 1.0 < r["changed_pct"] < 45.0,
              "TONE_MASK=1 美白变化 %.2f%%（预期只在皮肤区 1~45%%）" % r["changed_pct"])
    rec.check("tone_mask_background", left_ok and top_ok,
              "左280列/上190行不变 left_maxdiff=%d top_maxdiff=%d" % (left_d, top_d))

    # 掩码边界额外阶跃（相对整帧施加）
    # ⚠ ch 必须是 bool：uint8 数组索引会被 numpy 当成整数下标（曾因此假通过）。
    off_f = load_rgb(p_f_off)
    on_f = load_rgb(p_f_on)
    r_f = diff_stats(on_f, off_f)
    g_full = _grad(lum(on_f) - lum(off_f))
    dL = lum(on) - lum(off)
    ch = np.abs(on - off).max(axis=2) > 0
    pad = np.pad(ch, 1, mode="constant")
    dil = np.zeros_like(ch)
    for dy in range(3):
        for dx in range(3):
            dil |= pad[dy:dy + ch.shape[0], dx:dx + ch.shape[1]]
    edge = dil & ~ch   # 改动区外的第一圈
    g = _grad(dL)
    zone = ch | edge
    excess = np.maximum(0.0, g - g_full)
    ex_zone = excess[zone] if zone.any() else np.zeros(1)
    step_max = float(ex_zone.max())
    step_p99 = float(np.percentile(ex_zone, 99))
    raw_max = float(g[zone].max()) if zone.any() else 0.0
    content_max = float(g_full.max())
    rec.check("tone_mask_boundary_step", step_max <= STEP_MAX,
              "掩码边界额外阶跃 max=%.2f p99=%.2f（阈值 <=%.1f；整帧自身内容硬边 max=%.2f，"
              "原始 max=%.2f）" % (step_max, step_p99, STEP_MAX, content_max, raw_max))
    return log, {"changed_pct": r["changed_pct"], "step_max": step_max,
                 "step_p99": step_p99, "raw_max": raw_max,
                 "content_edge_max": content_max,
                 "full_changed_pct": r_f["changed_pct"],
                 "excess_over2": int((ex_zone > 2.0).sum())}, log3


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", default=time.strftime("%Y%m%d_%H%M%S"))
    ap.add_argument("--settle", type=float, default=3.0,
                    help="切参数后等掩码/EMA 稳定的秒数（默认 3.0）")
    ap.add_argument("--skip-tone-mask", action="store_true",
                    help="跳过 TONE_MASK=1 会话（省一次 OBS 启动）")
    args = ap.parse_args(argv)

    outdir = os.path.join(OUT, "pixel_tests_" + args.tag)
    os.makedirs(outdir, exist_ok=True)
    rec = Recorder(args.tag)
    res = {"tag": args.tag, "dll": {
        "path": V.dll_runtime(),
        "version": V.dll_version(V.dll_runtime()),
        "size": os.path.getsize(V.dll_runtime()),
    }, "obs": V.OBS_EXE, "settle": args.settle}

    print("=" * 68)
    print("真实 OBS 像素/时域回归  tag=%s  dll=%s" % (args.tag, res["dll"]["version"]))
    print("=" * 68)
    print("\n--- 会话 1：默认环境（直通 / 单效果 / 区域 / 时域）---")
    log1, _ = run_pixel_suite(rec, outdir, args.settle)
    res["log1"] = log1
    res["tone_mask"] = None
    res["log3"] = None
    if not args.skip_tone_mask:
        print("\n--- 会话 2/3：TONE_MASK=1 仅肤色 对照 TONE_MASK=0 整帧（边界阶跃）---")
        log2, tm, log3 = run_tone_mask_suite(rec, outdir, args.settle)
        res["log2"] = log2
        res["log3"] = log3
        res["tone_mask"] = tm

    n, bad = rec.summary()
    res["rows"] = rec.rows
    res["summary"] = {"total": n, "failed": bad}
    dst = os.path.join(OUT, "pixel_tests_%s.json" % args.tag)
    with open(dst, "w", encoding="utf-8") as fh:
        json.dump(res, fh, ensure_ascii=False, indent=2)
    print("\n结果: %d 项，FAIL %d 项；已写 %s" % (n, bad, dst))
    return 0 if bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
