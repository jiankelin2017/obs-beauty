#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""P1-2 稠密关键点离线评估（OpenSeeFace lm_model0_opt + One Euro）。

目的：在不依赖真实 OBS 录制的前提下，用与 C++ 相同的裁剪/解码/滤波口径，
量化评估「只用 YuNet 5 点」→「YuNet 5 点 + 66 点细化」→「再加 One Euro」：

    1) 合成运动序列（基于 assets/face_720p_single.png，已知精确仿射变换）：
       5 个特征点相对真值的 RMSE（px）、二阶差分抖动（px）；
    2) 遮挡恢复：合成序列中段遮挡脸部，统计丢检帧数与遮挡结束后恢复帧数；
    3) 真实素材 move_fast / move_occl / tilt_cycle：检出帧率、二阶差分抖动、
       细化前后位移幅度；
    4) 耗时：ONNX Runtime CPU 单线程下 224x224 推理毫秒数。

实现要点（性能/健壮性）：
    · 三条流水线（yunet / lm_raw / lm_euro）在**同一遍**里推进：每帧只做
      1 次 YuNet 检测 + 1 次关键点推理，三者共享（结果与分开跑逐字节相同）；
    · 视频用生成器流式读取，不把 1080p 全部帧堆在内存里；
    · 模型/视频的 ASCII 临时副本放在本次运行独有的临时目录（退出即清），
      不再复用 %TEMP% 下可被他人预置的固定目录。

用法:
    py -3.12 05_验证/eval_landmarks.py
产物:
    05_验证/out/eval_landmarks_p12.json
"""
from __future__ import annotations

import argparse
import atexit
import json
import math
import os
import shutil
import sys
import tempfile
import time

import cv2
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
YUNET = os.path.join(ROOT, "06_离线验证", "models", "yunet.onnx")
LMODEL = os.path.join(ROOT, "06_离线验证", "models", "lm_model0_opt.onnx")
ASSETS = os.path.join(HERE, "assets")
OUT = os.path.join(HERE, "out", "eval_landmarks_p12.json")

# 与 01_源码/beauty_landmark.cpp 保持一致
KMPX = 224
KPTS = 66
GRID = 28
RES = 223.0
OUT_RES = 27.0
LOGIT_F = 16.0
MEAN = np.array([0.485, 0.456, 0.406], dtype=np.float32)
STD = np.array([0.229, 0.224, 0.225], dtype=np.float32)

MODES = ("yunet", "lm_raw", "lm_euro")
N_SYNTH = 75
OCCL_A, OCCL_B = 35, 50


_tmp_dir = None


def tmp_dir():
    """本次运行独占的 ASCII 临时目录；进程退出自动删除（含模型/视频副本）。"""
    global _tmp_dir
    if _tmp_dir is None:
        _tmp_dir = tempfile.mkdtemp(prefix="beauty_eval_")
        atexit.register(shutil.rmtree, _tmp_dir, ignore_errors=True)
    return _tmp_dir


def ascii_model(src, name):
    """模型放 ASCII 临时路径（中文路径下 cv2/ORT 可能打不开）。"""
    if not os.path.isfile(src):
        raise SystemExit("缺少模型文件：%s" % src)
    dst = os.path.join(tmp_dir(), name)
    if os.path.exists(dst) and os.path.getsize(dst) == os.path.getsize(src):
        return dst
    shutil.copyfile(src, dst)
    return dst


def imread_any(path):
    if not os.path.isfile(path):
        raise SystemExit("缺少素材：%s" % path)
    data = np.fromfile(path, dtype=np.uint8)
    return cv2.imdecode(data, cv2.IMREAD_COLOR)


def make_yunet():
    det = cv2.FaceDetectorYN.create(ascii_model(YUNET, "yunet.onnx"), "", (320, 320), 0.45, 0.3, 5000)

    def detect(bgr):
        h, w = bgr.shape[:2]
        det.setInputSize((w, h))
        _, faces = det.detect(bgr)
        if faces is None or len(faces) == 0:
            return None
        f = max(faces, key=lambda r: r[2] * r[3])
        # cv2 返回：x,y,w,h, 右眼/左眼/鼻尖/右嘴角/左嘴角 (xy), score
        kps = np.array([[f[4], f[5]], [f[6], f[7]], [f[8], f[9]], [f[10], f[11]], [f[12], f[13]]], dtype=np.float32)
        return {"box": np.array(f[:4], dtype=np.float32), "kps": kps, "score": float(f[14])}

    return detect


_lm_session = None
_lm_input = None


def lm_session():
    global _lm_session, _lm_input
    if _lm_session is None:
        try:
            import onnxruntime as ort
        except ImportError as e:
            raise SystemExit("缺少 onnxruntime（py -3.12 -m pip install onnxruntime）：%s" % e)
        if not os.path.isfile(LMODEL):
            raise SystemExit("缺少模型文件：%s" % LMODEL)
        so = ort.SessionOptions()
        so.intra_op_num_threads = 1
        so.inter_op_num_threads = 1
        _lm_session = ort.InferenceSession(ascii_model(LMODEL, "lm_model0_opt.onnx"), so,
                                           providers=["CPUExecutionProvider"])
        _lm_input = _lm_session.get_inputs()[0].name
    return _lm_session, _lm_input


def lm_detect(bgr, box):
    """与 beauty_landmark.cpp detect() 同口径：裁剪外扩 + 双线性 224 + ImageNet 归一 + logit 解码。"""
    h, w = bgr.shape[:2]
    x, y, bw, bh = [float(v) for v in box]
    ex = int(bw * 0.1)
    ey = int(bh * 0.125)
    x1 = max(0, int(math.floor(x)) - ex)
    y1 = max(0, int(math.floor(y)) - ey)
    x2 = min(w, int(math.floor(x + bw)) + ex)
    y2 = min(h, int(math.floor(y + bh)) + ey)
    if x2 - x1 < 8 or y2 - y1 < 8:
        return None
    crop = cv2.resize(bgr[y1:y2, x1:x2], (KMPX, KMPX), interpolation=cv2.INTER_LINEAR)
    rgb = cv2.cvtColor(crop, cv2.COLOR_BGR2RGB).astype(np.float32) / 255.0
    rgb = (rgb - MEAN) / STD
    inp = np.transpose(rgb, (2, 0, 1))[None, ...].astype(np.float32)
    sess, inp_name = lm_session()
    t0 = time.perf_counter()
    out = sess.run(None, {inp_name: inp})[0]
    ms = (time.perf_counter() - t0) * 1000.0
    # 通道按块排布：0..65 置信度，66..131 偏移1，132..197 偏移2（与 C++ 一致）
    out = out.reshape(3, KPTS, GRID, GRID)
    conf = out[0]
    off1 = out[1]
    off2 = out[2]
    xs = np.zeros(KPTS, dtype=np.float32)
    ys = np.zeros(KPTS, dtype=np.float32)
    cs = np.zeros(KPTS, dtype=np.float32)
    cw, ch = x2 - x1, y2 - y1
    sx = cw / RES
    sy = ch / RES
    for p in range(KPTS):
        best = int(np.argmax(conf[p]))
        bc = float(conf[p].flat[best])
        def logit(v):
            v = min(max(float(v), 1e-7), 1.0 - 1e-7)
            return math.log(v / (1.0 - v)) / LOGIT_F
        ox = RES * logit(off1[p].flat[best])
        oy = RES * logit(off2[p].flat[best])
        row, col = divmod(best, GRID)
        xs[p] = x1 + sx * (RES * col / OUT_RES + ox)
        ys[p] = y1 + sy * (RES * row / OUT_RES + oy)
        cs[p] = bc
    return {"x": xs, "y": ys, "conf": cs, "score": float(cs.mean()), "ms": ms}


class OneEuro:
    def __init__(self, min_cutoff=1.2, beta=0.02, d_cutoff=1.0):
        self.mc, self.beta, self.dc = min_cutoff, beta, d_cutoff
        self.has = False
        self.px = self.py = self.pdx = self.pdy = 0.0

    @staticmethod
    def alpha(cutoff, dt):
        if cutoff <= 0:
            return 1.0
        tau = 1.0 / (2.0 * math.pi * cutoff)
        return 1.0 / (1.0 + tau / dt)

    def filter(self, x, y, dt):
        dt = min(max(dt, 0.004), 0.5)
        if not self.has:
            self.px, self.py, self.pdx, self.pdy, self.has = x, y, 0.0, 0.0, True
            return x, y
        dx = (x - self.px) / dt
        dy = (y - self.py) / dt
        ad = self.alpha(self.dc, dt)
        edx = ad * dx + (1 - ad) * self.pdx
        edy = ad * dy + (1 - ad) * self.pdy
        ax = self.alpha(self.mc + self.beta * abs(edx), dt)
        ay = self.alpha(self.mc + self.beta * abs(edy), dt)
        ox = ax * x + (1 - ax) * self.px
        oy = ay * y + (1 - ay) * self.py
        self.px, self.py, self.pdx, self.pdy = ox, oy, edx, edy
        return ox, oy

    def reset(self):
        self.has = False


def refine_yunet_kps(lm, ykps):
    """与 C++ refineFacesWithLandmarks 同口径：置信度加权眼中心/嘴角/鼻尖，最近邻派槽位。"""
    conf = lm["conf"]
    x = lm["x"]
    y = lm["y"]
    w = np.maximum(conf, 0.2)

    def meanpts(a, b):
        ww = w[a:b + 1]
        return float((x[a:b + 1] * ww).sum() / ww.sum()), float((y[a:b + 1] * ww).sum() / ww.sum())

    e0 = meanpts(36, 41)
    e1 = meanpts(42, 47)
    eye_d = math.hypot(e0[0] - e1[0], e0[1] - e1[1])
    if eye_d <= 4.0:
        return None
    nose = (float(x[30]), float(y[30]))
    m0 = (float(x[48]), float(y[48]))
    m1 = (float(x[54]), float(y[54]))
    out = np.array(ykps, dtype=np.float32).copy()
    d2 = lambda a, b: (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2
    if d2(e1, out[0]) < d2(e0, out[0]):
        out[0], out[1] = e1, e0
    else:
        out[0], out[1] = e0, e1
    out[2] = nose
    if d2(m1, out[3]) < d2(m0, out[3]):
        out[3], out[4] = m1, m0
    else:
        out[3], out[4] = m0, m1
    return out


class Pipeline:
    """一条评估流水线：yunet / lm_raw / lm_euro。

    step() 吃的是**已经算好的**检测结果 d 与关键点结果 lm，本类不再重复跑模型；
    三条流水线共享同一份推理结果（原实现每条各自跑一遍）。
    """

    def __init__(self, mode):
        self.mode = mode
        self.euro = [OneEuro() for _ in range(5)]
        self.last_t = None
        self.last_c = None
        self.last_valid = False

    def step(self, d, lm, t=None):
        if d is None:
            if self.mode != "yunet":
                self.last_valid = False
            return None, None
        kps = d["kps"]
        lm_ms = None
        if self.mode != "yunet":
            lm_ms = lm["ms"] if lm is not None else None
            if lm is not None and lm["score"] >= 0.45:
                r = refine_yunet_kps(lm, kps)
                if r is not None:
                    bx, by, bw, bh = d["box"]
                    cx, cy = bx + bw * 0.5, by + bh * 0.5
                    reset = (not self.last_valid) or self.last_t is None or (t is not None and t - self.last_t > 0.5)
                    if not reset and self.last_c is not None:
                        if abs(cx - self.last_c[0]) > 0.25 * bw or abs(cy - self.last_c[1]) > 0.25 * bh:
                            reset = True
                    if self.mode == "lm_euro":
                        dt = (t - self.last_t) if (t is not None and self.last_t is not None) else 1.0 / 30.0
                        if reset:
                            for e in self.euro:
                                e.reset()
                        pts = np.zeros_like(r)
                        for i in range(5):
                            px, py = self.euro[i].filter(float(r[i, 0]), float(r[i, 1]), max(dt, 1.0 / 30.0))
                            pts[i] = (px, py)
                        kps = pts
                    else:
                        kps = r
                    self.last_valid = True
                    self.last_t = t
                    self.last_c = (cx, cy)
        return kps, lm_ms


def rmse(pred, gt):
    d = np.linalg.norm(np.asarray(pred) - np.asarray(gt), axis=1)
    return float(np.sqrt((d ** 2).mean()))


def jitter(seq):
    """二阶差分抖动：mean(|p[t+1]-2p[t]+p[t-1]|)，只统计连续三帧都有点的段。"""
    acc = []
    for t in range(1, len(seq) - 1):
        a, b, c = seq[t - 1], seq[t], seq[t + 1]
        if a is None or b is None or c is None:
            continue
        acc.append(np.linalg.norm(c - 2 * b + a, axis=1).mean())
    return float(np.mean(acc)) if acc else 0.0


def make_affine(base_kps, dx, dy, ang, sc, center):
    rad = math.radians(ang)
    ca, sa = math.cos(rad) * sc, math.sin(rad) * sc
    M = np.array([[ca, -sa, 0.0], [sa, ca, 0.0]], dtype=np.float32)
    cx, cy = center
    M[0, 2] = cx - (ca * cx - sa * cy) + dx
    M[1, 2] = cy - (sa * cx + ca * cy) + dy
    M = np.vstack([M, [0, 0, 1]])
    pts = np.concatenate([base_kps, np.ones((len(base_kps), 1), dtype=np.float32)], axis=1)
    return pts @ M.T


def synth_pose(i):
    u = i / 30.0
    dx = 50.0 * math.sin(2 * math.pi * 0.5 * u)
    dy = 22.0 * math.sin(2 * math.pi * 0.4 * u + 0.6)
    ang = 10.0 * math.sin(2 * math.pi * 0.35 * u)
    sc = 1.0 + 0.06 * math.sin(2 * math.pi * 0.3 * u + 1.1)
    return dx, dy, ang, sc


def synth_setup():
    img = imread_any(os.path.join(ASSETS, "face_720p_single.png"))
    if img is None:
        raise SystemExit("合成素材解码失败")
    det = make_yunet()
    base = det(img)
    if base is None:
        raise SystemExit("合成素材未检出人脸")
    lm = lm_detect(img, base["box"])
    if lm is None:
        raise SystemExit("合成素材关键点裁剪失败")
    ref = refine_yunet_kps(lm, base["kps"])
    if ref is None:
        raise SystemExit("合成素材关键点细化失败")
    cx, cy = base["box"][0] + base["box"][2] * 0.5, base["box"][1] + base["box"][3] * 0.5
    return img, cx, cy, ref


def synth_frames(img, cx, cy, n=N_SYNTH):
    """逐帧生成合成运动序列（生成器：同一时刻内存里只有一帧）。"""
    h, w = img.shape[:2]
    for i in range(n):
        dx, dy, ang, sc = synth_pose(i)
        rad = math.radians(ang)
        ca, sa = math.cos(rad) * sc, math.sin(rad) * sc
        M = np.array([[ca, -sa, 0.0], [sa, ca, 0.0]], dtype=np.float32)
        M[0, 2] = cx - (ca * cx - sa * cy) + dx
        M[1, 2] = cy - (sa * cx + ca * cy) + dy
        yield cv2.warpAffine(img, M, (w, h), flags=cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)


def synth_gts(ref, cx, cy, n=N_SYNTH):
    out = []
    for i in range(n):
        dx, dy, ang, sc = synth_pose(i)
        out.append(make_affine(ref, dx, dy, ang, sc, (cx, cy))[:, :2])
    return out


def iter_video(path, max_frames=180):
    """流式读视频；中文路径打不开时回退到 ASCII 临时副本。"""
    if not os.path.isfile(path):
        raise SystemExit("缺少素材：%s" % path)
    cap = cv2.VideoCapture(path)
    if not cap.isOpened():
        cap.release()
        dst = os.path.join(tmp_dir(), os.path.basename(path))
        if not os.path.exists(dst) or os.path.getsize(dst) != os.path.getsize(path):
            shutil.copyfile(path, dst)
        cap = cv2.VideoCapture(dst)
    try:
        if not cap.isOpened():
            raise SystemExit("打不开视频：%s" % path)
        n = 0
        while n < max_frames:
            ok, fr = cap.read()
            if not ok:
                break
            n += 1
            yield fr
    finally:
        cap.release()


def evaluate_sequence(frames, det, with_time=False, occl=None):
    """单遍流式评估三条流水线：每帧 1 次 YuNet + 1 次关键点推理，共享给三者。

    occl=(a, b) 时把第 [a, b) 帧整脸盖掉（遮挡恢复测试），不额外复制整段帧列表。
    返回 {mode: [kps...]}, {mode: [lm_ms...]}, {"frames": n, "size": [w, h]}。
    """
    pipes = {m: Pipeline(m) for m in MODES}
    ks = {m: [] for m in MODES}
    ms = {m: [] for m in MODES}
    meta = {"frames": 0, "size": []}
    t = 0.0
    for idx, f in enumerate(frames):
        if occl is not None and occl[0] <= idx < occl[1]:
            f = f.copy()
            f[150:700, 380:1020] = 16
        if idx == 0:
            meta["size"] = [int(f.shape[1]), int(f.shape[0])]
        meta["frames"] = idx + 1
        d = det(f)
        lm = lm_detect(f, d["box"]) if d is not None else None
        for m in MODES:
            k, v = pipes[m].step(d, lm, t if (with_time and m != "yunet") else None)
            ks[m].append(k)
            ms[m].append(v)
        t += 1.0 / 30.0
    return ks, ms, meta


def sum_kps_metrics(ks, gts=None):
    out = {"frames": len(ks), "detected": sum(1 for k in ks if k is not None),
           "jitter_px": round(jitter(ks), 4)}
    if gts is not None:
        errs = [np.linalg.norm(k - g, axis=1) for k, g in zip(ks, gts) if k is not None]
        if errs:
            e = np.concatenate(errs)
            out["rmse_px"] = round(float(np.sqrt((e ** 2).mean())), 4)
            out["p95_px"] = round(float(np.percentile(e, 95)), 4)
            out["max_px"] = round(float(e.max()), 4)
    return out


def recovery(ks, a, b):
    """遮挡段 [a,b) 内检出帧数，以及遮挡结束后第几帧恢复检出（-1=一直没恢复）。"""
    in_det = sum(1 for i in range(a, min(b, len(ks))) if ks[i] is not None)
    rec = -1
    for i in range(b, len(ks)):
        if ks[i] is not None:
            rec = i - b
            break
    return in_det, rec


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", default="eval_landmarks_p12")
    args = ap.parse_args(argv)

    t_start = time.perf_counter()
    det = make_yunet()
    img, cx, cy, ref = synth_setup()
    gts = synth_gts(ref, cx, cy, N_SYNTH)
    res = {"synth": {}, "occl": {}, "videos": {}, "latency": {}}

    # --- 单帧推理耗时（先做：预热 ORT 会话，且在 OpenCV 线程抢核之前采样）---
    warm = next(synth_frames(img, cx, cy, 1))
    wd = det(warm)
    if wd is not None:
        for _ in range(5):
            lm_detect(warm, wd["box"])
        ts = []
        for _ in range(60):
            r = lm_detect(warm, wd["box"])
            ts.append(r["ms"])
        res["latency"]["lm_single_thread"] = {
            "n": len(ts), "mean_ms": round(float(np.mean(ts)), 2),
            "p95_ms": round(float(np.percentile(ts, 95)), 2),
            "model_mb": round(os.path.getsize(LMODEL) / 1024.0 / 1024.0, 2)}
        lm0 = lm_detect(warm, wd["box"])
        d0 = det(warm)
        if lm0 is not None and d0 is not None:
            res["sample_frame0"] = {
                "yunet_kps": [[round(float(x), 1), round(float(y), 1)] for x, y in d0["kps"]],
                "lm_pts_30_48_54": [[round(float(lm0["x"][p]), 1), round(float(lm0["y"][p]), 1)]
                                    for p in (30, 48, 54)],
                "lm_score": round(float(lm0["score"]), 3),
            }

    # --- 合成运动（无遮挡）：三条流水线同一遍 ---
    ks, ms, _ = evaluate_sequence(synth_frames(img, cx, cy, N_SYNTH), det, with_time=True)
    for mode in MODES:
        res["synth"][mode] = sum_kps_metrics(ks[mode], gts)
    vals = [m for m in ms["lm_raw"] if m is not None]
    if vals:
        lat = {"n": len(vals), "mean_ms": round(float(np.mean(vals)), 2),
               "p95_ms": round(float(np.percentile(vals, 95)), 2)}
        res["latency"]["lm_lm_raw"] = dict(lat)
        res["latency"]["lm_lm_euro"] = dict(lat)

    # --- 遮挡序列：同一生成器加 occl 区间，不另存一份帧副本 ---
    ks_o, _, _ = evaluate_sequence(synth_frames(img, cx, cy, N_SYNTH), det, with_time=True,
                                   occl=(OCCL_A, OCCL_B))
    for mode in MODES:
        indet, rec = recovery(ks_o[mode], OCCL_A, OCCL_B)
        m = sum_kps_metrics([k if i < OCCL_A or i >= OCCL_B else None
                             for i, k in enumerate(ks_o[mode])],
                            [g if i < OCCL_A or i >= OCCL_B else None
                             for i, g in enumerate(gts)])
        m["occl_detected_frames"] = indet
        m["recover_frame_after_occl"] = rec
        res["occl"][mode] = m

    # --- 真实素材：流式一遍，位移直接和同一遍的 yunet 结果比 ---
    for name in ("move_fast", "move_occl", "tilt_cycle"):
        path = os.path.join(ASSETS, name + ".mp4")
        ks_v, ms_v, meta = evaluate_sequence(iter_video(path, 180), det, with_time=True)
        vm = {"frames": meta["frames"], "size": meta["size"]}
        base_ks = ks_v["yunet"]
        for mode in MODES:
            m = sum_kps_metrics(ks_v[mode])
            if mode != "yunet":
                vals = [x for x in ms_v[mode] if x is not None]
                if vals:
                    m["lm_ms_mean"] = round(float(np.mean(vals)), 2)
                # 细化位移：与同帧 yunet 的距离（同一遍里就有，无需重跑）
                ds = [float(np.linalg.norm(a - b, axis=1).mean())
                      for a, b in zip(ks_v[mode], base_ks) if a is not None and b is not None]
                m["shift_vs_yunet_px"] = round(float(np.mean(ds)), 3) if ds else None
            vm[mode] = m
        res["videos"][name] = vm

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as f:
        json.dump(res, f, ensure_ascii=False, indent=1)

    print("=== 合成运动序列（75 帧，已知真值） ===")
    for mode in MODES:
        m = res["synth"][mode]
        print("  %-8s 检出 %d/%d  RMSE %.3f px  p95 %.3f  max %.2f  抖动 %.4f px" %
              (mode, m["detected"], m["frames"], m["rmse_px"], m["p95_px"], m["max_px"], m["jitter_px"]))
    print("=== 遮挡段（帧 35..49 整脸遮挡） ===")
    for mode in MODES:
        m = res["occl"][mode]
        print("  %-8s 遮挡内检出 %d 帧  遮挡结束恢复帧 %s  遮挡外 RMSE %.3f 抖动 %.4f" %
              (mode, m["occl_detected_frames"], m["recover_frame_after_occl"],
               m["rmse_px"], m["jitter_px"]))
    print("=== 真实素材 ===")
    for name, vm in res["videos"].items():
        print("  [" + name + "] %d 帧 %s" % (vm["frames"], vm["size"]))
        for mode in MODES:
            m = vm[mode]
            extra = ""
            if "lm_ms_mean" in m:
                extra += "  lm %.2fms" % m["lm_ms_mean"]
            if m.get("shift_vs_yunet_px") is not None:
                extra += "  位移 %.2fpx" % m["shift_vs_yunet_px"]
            print("    %-8s 检出 %d/%d 抖动 %.4f px%s" %
                  (mode, m["detected"], m["frames"], m["jitter_px"], extra))
    print("=== 单帧耗时（CPU 单线程，224x224） ===")
    st = res["latency"].get("lm_single_thread")
    if st:
        print("  mean %.2f ms  p95 %.2f ms  模型 %.2f MB" %
              (st["mean_ms"], st["p95_ms"], st["model_mb"]))
    print("结果写入: " + OUT)
    print("总耗时: %.2f s" % (time.perf_counter() - t_start))
    return 0


if __name__ == "__main__":
    sys.exit(main())
