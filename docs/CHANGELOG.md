---
doc_type: CHANGELOG
title: 用户可见变更
version: 0.2.19
last_updated: 2027-01-01
applies_to: 1.0.0
repo_baseline: 914f388
maintainer: Jian
status: Active
---

# 用户可见变更

> 只记**影响读者使用的变更**：装到哪、行为变没变、怎么回退。
> 版本号唯一出处是 `01_源码/beauty_params.h` 的 `BEAUTY_BUILD_STR`。

## 1.0.0（2027-01-01 · 首个版本）

**全 GPU 美颜链**：磨皮 / 美白 / 美型 / 清晰 / 润色五段全部在 GPU 上完成；8 路并发、自动输入方向、1~4 人同框；美白/红润默认只作用于皮肤（色调软掩码，边界额外阶跃 **≤1.89 灰阶**）；可选 66 点稠密关键点 + One Euro（`BEAUTY_TRK_LM=1`，默认关）。

| 改动 | 说明 | 行为变化 |
|---|---|---|
| **源码与验证脚本审查加固** | `beauty_onnx.cpp` 补 ORT API 返回值 / 状态释放 / 默认分配器判空 / 形状溢出检查与模型 512 MB 上限，一次性初始化改线程安全；`beauty_pool.cpp` 线程池忙计数改按实际块数（修复块数 < 线程数时死锁）；`beauty_face.cpp` 补 `stride >= 3` 校验与检测分数 NaN 防护；清理未用变量与空操作告警；`05_验证` 6 个脚本固定 `%TEMP%` 文件名改私有临时目录；面板帮助文本去掉硬编码过时字样 | 无新增开关，默认画面逐字节不变 |
| **版本号规则** | `主.中.末`（末位 0–9 逐次 +1，9 后进中位；中位 0–999，999 后进首位；首位仅大更新 / 不兼容才 +1）；`check_release.py` 校验三段格式与位宽，非法直接 FAIL | 发布口径 |

**验证**：发布闸门 `check_release.py --strict` = **15 PASS / 0 WARN / 0 FAIL**；`run_pixel_tests.py` 默认路径 **13/13 PASS**、`BEAUTY_TRK_LM=1` **13/13 PASS**；六配置逐像素 **maxdiff 全 0**（blur 14.618% / clarity 99.786% / whiten 20.399% / shape 3.133% 均生效）；磨皮自检（`BEAUTY_GPU_MASK=0`）maxdiff=1 / 平均偏差 0.010881 / 掩码覆盖 16.167% 判定通过；日志 `init OK (v1.0.0, engine=gpu/2.0.0)`。

**产物**：`obs-beauty.dll` 677,376 B `DCF495C48455C5E4C0FB0DB3F50ADD96`；`obs-beauty-ui.dll` 218,624 B `31E05FE2310428407310B6ED72700526`；`Setup.exe` 15,257,600 B `A652E20D035C6A96C5E0F1317C92DACC`。

**回退**：无新增开关；开关回退见 `reference/reference-switches.md`（如 `BEAUTY_TONE_MASK=0`、`BEAUTY_TRK_LM=0`、`BEAUTY_SMOOTH_ROI=0`）。
