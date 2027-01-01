---
doc_type: README
title: OBS 美颜 GPU 版
version: 0.3.7
last_updated: 2027-01-01
applies_to: 1.0.0
repo_baseline: 914f388
maintainer: Jian
status: Active
supersedes: 04_文档/README.md（已归档）
---

# OBS 美颜 GPU 版

把五段人脸美颜（磨皮 / 美白 / 美型 / 清晰 / 润色）搬到 GPU 的 OBS 视频滤镜，源 ID `obs_beauty_filter`。
当前版本 **1.0.0** · 8 路并发 · 装完即用。

## 亮点

- **全 GPU 美颜链**：720p 往返 **0.74 ms**、1080p **0.65 ms**、4K **1.78 ms**（旧版本线实测基线）。
- **美白/红润只作用于皮肤且无硬边**：色调软掩码，边界额外阶跃 **≤1.89** 灰阶（硬掩码 11.22），背景/衣服逐像素不变。
- **可选 66 点稠密关键点 + One Euro**（`BEAUTY_TRK_LM=1`，默认关）：抖动 4.64 → **3.08 px**（−33.7%）；默认路径逐字节不变。
- **多实例友好**：8 槽共享一份 YuNet/ORT 会话；上限 8 路并发。
- **质量可验证**：六配置像素 **maxdiff=0**；无头真实 OBS 回归 **13/13 PASS**；发布闸门 **15 PASS**。

## 安装

双击 `07_安装包/Setup.exe` 即装即用，再双击卸载（插件、面板、注册表一并清除）。
也可从 [Releases v1.0.0](https://github.com/jiankelin2017/obs-beauty-gpu/releases/tag/v1.0.0) 下载 `OBS-Beauty-Setup-1.0.0.exe`（同一文件、同一 MD5）。
当前包 **1.0.0**，15,257,600 B，MD5 `A652E20D035C6A96C5E0F1317C92DACC`，
自带 `onnxruntime.dll`、YuNet、可选 66 点模型与顶部「美颜」参数面板。
版本号规则：`主.中.末`（末位 0–9 逐次 +1，9 后进中位；中位 0–999，999 后进首位；首位仅大更新 / 不兼容才 +1）。
本仓库自 **1.0.0** 起为新版本线基线（版本号整体重置，旧 3.x 只保留在 CHANGELOG 归档节）。

启用：源 → 滤镜 → `+` → **Beauty (GPU)**；顶部菜单栏「美颜」为参数面板入口。

## 使用须知

- OBS 32.x 只从 `%PROGRAMDATA%\obs-studio\plugins\obs-beauty\bin\64bit\` 加载。
- **一源一滤镜**：同一源串联多个美颜滤镜会因 GPU 链尾直绘互相覆盖。
- 默认路径不修改磨皮公式/质感，不新增 UI 控件；开关与回退见下方文档。

## 构建与验收

```bat
powershell -ExecutionPolicy Bypass -File 02_构建\build_gpu.ps1   :: 滤镜 dll
powershell -ExecutionPolicy Bypass -File 02_构建\build_ui.ps1    :: 顶部菜单面板
powershell -ExecutionPolicy Bypass -File 03_装机\7_install_gpu.ps1
powershell -ExecutionPolicy Bypass -File 07_安装包\build_setup.ps1
py -3.12 05_验证\check_release.py --strict
py -3.12 05_验证\run_pixel_tests.py --tag release    :: 无头像素/时域回归（13 项）
```

- 装机前须关闭 OBS；本机一律用 `py -3.12`。
- 发布前：闸门 **15 PASS / 0 FAIL**，`run_pixel_tests.py` **13/13 PASS**（需 OBS/GPU，不并入闸门）。
- 版本号唯一出处：`01_源码/beauty_params.h` 的 `BEAUTY_BUILD_STR`；硬约束：不改磨皮质感、不新增 UI 控件。

## 文档与许可

| 想知道 | 去哪 |
|---|---|
| 全库总表 | [`INDEX.md`](INDEX.md) |
| 每版改了什么 | [`CHANGELOG.md`](CHANGELOG.md) |
| 已知限制与回退 | [`reference/reference-limits.md`](reference/reference-limits.md) |
| 开关默认值与含义 | [`reference/reference-switches.md`](reference/reference-switches.md) |
| 开发流程 / 验证踩坑 | [`guides/`](guides/) |
| 设计稿与决策（ADR） | [`design/`](design/)、[`adr/`](adr/) |

**GPL-2.0 only**：可自由使用、修改、再分发（含商用）；分发修改版须同样以 GPL-2.0 开源并保留版权与无担保声明。
`LICENSE` 为 FSF 原文逐字节副本；版权口径见 [`COPYRIGHT.md`](../COPYRIGHT.md)；
第三方组件（ONNX Runtime / YuNet 等 MIT，OpenSeeFace BSD-2）见 [`THIRD-PARTY-NOTICES.md`](../THIRD-PARTY-NOTICES.md)。
本插件为独立第三方插件，与 OBS Project 无隶属或背书关系。
