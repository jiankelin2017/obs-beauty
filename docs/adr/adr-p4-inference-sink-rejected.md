---
doc_type: adr
title: ADR · P4 推理下沉 GPU / DirectML 正式否决
version: 0.1.0
last_updated: 2027-01-01
applies_to: 3.3.14
repo_baseline: 914f388
maintainer: Jian
status: Active
supersedes: 无
---

# ADR · P4 推理下沉 GPU / DirectML 正式否决

> **结论**：在保持当前随包 ONNX Runtime 1.20.1 的前提下，P4（把人脸 / 关键点推理下沉 GPU 或改用 DirectML）
> **不可行**，正式否决，不再作为待办；只有换用带 DirectML EP 的 ORT 构建或自写 D3D12 推理后端时才重新评估。
> **决策状态**：已接受（3.3.14，P2-2）。
> **适用条件**：随包 `onnxruntime.dll` 1.20.1（ORT_API_VERSION 20）+ 当前 YuNet（2026may）/ OpenSeeFace `lm_model0_opt.onnx` + 本机 RTX 5060 Laptop 实测。
> **失效说明**：替换 `onnxruntime.dll` 为启用 DirectML EP 的发行版、或改走自定义 D3D12 Compute 推理时，本结论失效，须重做收益 / 成本评估。

## 上下文

- 调研报告 P4 提议把 YuNet 推理下沉 GPU / DirectML，目标是消掉检测 CPU 时间与 640×640 缩略图回读。
- P1-2 之后单帧推理成本盘点（CPU 推理）：YuNet 640 / 480 / 320 = **7.05 / 3.95 / 1.85 ms**（P0-1 实测）；
  稠密关键点 lm 224×224 = **mean 3.62 / p95 3.87 ms**（CPU 单线程，`05_验证/out/eval_landmarks_p12.json`）。
- 随包 `onnxruntime.dll` 11,569,696 B（版本串 1.20.20241119.10.5c1b7cc，API 20）。

## 决策

1. **随包 ORT 没有 DirectML EP**，P4 原地不可实现；按实测证据正式否决，不保留为待办。
2. 探针实测（`workspace/p22_probe.cpp`，2027-01-01，链接随包 `onnxruntime.dll`）：
   - `GetAvailableProviders()` 只返回 `AzureExecutionProvider`、`CPUExecutionProvider`；
   - `GetExecutionProviderApi("DML")` 失败（not supported）；
   - `SessionOptionsAppendExecutionProvider("DML")` 同样失败；
   - 随包 `onnxruntime.dll` **没有** `OrtSessionOptionsAppendExecutionProvider_DML` 导出；
   - 系统 `C:/Windows/System32/DirectML.dll` 10,239,288 B 存在，但 ORT 构建未编入 DML EP；
   - CPU `CreateSession` 17.96 ms；P0-2 起 8 槽共享同一份会话，不会每实例重复建会话。
3. **收益 / 成本不成比例**：GPU 生产链整帧往返 S0 3.3.13 实测 0.735 / 0.645 / 1.775 ms（720p / 1080p / 4K，
   `05_验证/S0_baseline_3313.json`），其中引擎 0.24 / 0.40 / 1.35 ms；检测本身走异步 + 运动自适应节流
   （静止 8 帧一检，`BEAUTY_DET_ADAPT`），而推理单次个位数毫秒。把推理搬上 GPU 要么随包多分发一个 GPU EP 版 ORT
   （数十 MB 级）或自写推理内核，要么自写 D3D12 compute 推理，代价远超可省下的毫秒级 CPU。
4. **保留的替代手段**：P0-2 共享会话（`BEAUTY_SHARE_MODEL`）；运动自适应降检测频率（`BEAUTY_DET_ADAPT`）；
   降检测输入边长（`BEAUTY_FACE_INPUT` 480/320 更快，但小脸检出下限从 95 px 升到约 150 px，故默认仍 640）；
   P1-2 稠密关键点默认关（开启时 +3.8 ms CPU 单线程）。

## 备选方案（均未采用）

| 方案 | 内容 | 为何不采用 |
|---|---|---|
| A | 换用启用 DirectML EP 的 ORT 发行版 | 安装包显著变大；需为无 DirectML / 旧驱动机器保留 CPU 回退路径并做双份验收；收益仅约 7 ms/次检测（已节流） |
| B | 自写 D3D12 Compute 推理（YuNet / lm） | 需自行实现卷积等算子并与模型版本绑定，模型升级即失效；维护成本高 |
| C | 仅把 YuNet 输入 640 降为 480 | P0-1 实测 7.05 → 3.95 ms，但小脸检出下限 95 → 约 150 px，不能作为默认 |
| D | **维持现状（已接受）** | 共享会话 + 检测节流 + 默认 640；P1-2 仅显式开启时增加 3.8 ms CPU 单线程 |

## 后果 / 影响面

- 从待办移除 P4；[`../reference/reference-limits.md`](../reference/reference-limits.md)「快动跟脸」与
  [`../README.md`](../README.md)「下次开发从这里开始」同步更新。
- 默认路径零改动（不动版本号以外的运行行为）。
- 如果将来换 ORT 发行版或自写推理后端，重跑：`py -3.12 05_验证/eval_landmarks.py`、`05_验证/s0_lock.py` 与
  `05_验证/gate.py`，再依据新数据重新评审。

## 证据留档

- 探针：`workspace/p22_probe.cpp`（本机工作区，链接随包 ORT 1.20.1 实测上述 5 项输出）；
- 推理耗时：`05_验证/out/eval_landmarks_p12.json`（latency 段）；
- 整帧基线：`05_验证/S0_baseline_3313.json`；
- P0-1 检测输入边长实测：`CHANGELOG.md` 3.3.13 节。
