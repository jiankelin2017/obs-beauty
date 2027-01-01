---
doc_type: INDEX
title: 文档总表
version: 0.1.17
last_updated: 2027-01-01
applies_to: 1.0.0
repo_baseline: 914f388
maintainer: Jian
status: Active
---

# 文档总表（唯一入口）

> **结论**：主目录每类只留当前版；历史记录已清理（原 `archive/` 已删除）。
> 任何「当前版本 / 当前性能 / 当前开关」以 [`README.md`](README.md) + 源码为准。
> 本表同时是旧 N 编号的唯一映射表（§4）。

## 1. 当前版总表

| 主题 | 路径 | 类型 | 状态 | 适用版本 | 维护人 | 最后核对 | 替代 / 归档 |
|---|---|---|---|---|---|---|---|
| 现状入口 | [`README.md`](README.md) | README | Active | 1.0.0 | Jian | 2027-01-01 | 替代根 `README.md`、`04_文档/README.md` |
| 变更记录 | [`CHANGELOG.md`](CHANGELOG.md) | CHANGELOG | Active | 1.0.0 | Jian | 2027-01-01 | 顶部为最新版本变更（3.x 为归档节） |
| 第三方组件与许可 | [`../THIRD-PARTY-NOTICES.md`](../THIRD-PARTY-NOTICES.md) | NOTICES | Active | 3.3.14 | Jian | 2027-01-01 | 登记 ONNX Runtime / YuNet / OpenSeeFace / BiSeNet / MediaPipe / 手部模型的许可、入库与分发状态 |
| 开发流程与计划 | [`guides/guide-development.md`](guides/guide-development.md) | guides | Active | 3.2.2 | Jian | 2026-11-05 | 原 `04_文档/开发流程与优化计划.md` |
| 引擎 id 与 GPU 管线判读 | [`reference/reference-engine-id.md`](reference/reference-engine-id.md) | reference | Active | 3.2.2 | Jian | 2026-11-05 | 原根 `GPU_CPU_对比报告.md` |
| 开关总表 | [`reference/reference-switches.md`](reference/reference-switches.md) | reference | Active | 1.0.0 | Jian | 2027-01-01 | 原 `04_文档/开关总表.md` |
| 已知限制 | [`reference/reference-limits.md`](reference/reference-limits.md) | reference | Active | 1.0.0 | Jian | 2027-01-01 | 新建：由 `README.md` §3 迁出（主题名未改，承接旧 N1–N24 映射） |
| 验证工具与坑 | [`guides/guide-verification.md`](guides/guide-verification.md) | guides | Active | 3.2.2 | Jian | 2026-11-05 | 原 `05_验证/README.md` |
| 离线回归 | [`guides/guide-offline-regression.md`](guides/guide-offline-regression.md) | guides | Active | 3.2.2 | Jian | 2026-11-05 | 原 `06_离线验证/README.md` |
| 基线测量规程（历史） | [`reference/reference-baseline.md`](reference/reference-baseline.md) | reference | Active（历史参考） | 3.2.2 | Jian | 2026-11-05 | 原 `04_文档/Phase0_基线测量规程.md` |
| 掩码上 GPU 设计 | [`design/design-mask-gpu.md`](design/design-mask-gpu.md) | design | Active | 3.2.2 | Jian | 2026-11-05 | 原 `04_文档/方案A_5b2_掩码上GPU设计.md` |
| 五官段 GPU 设计 | [`design/design-region-gpu.md`](design/design-region-gpu.md) | design | Active | 3.2.2 | Jian | 2026-11-05 | 原 `04_文档/方案A_五官GPU设计.md` |
| 输入旋转 | [`design/design-input-rotation.md`](design/design-input-rotation.md) | design | Active | 3.2.2 | Jian | 2026-11-06 | 原 `04_文档/方案B_输入旋转开发计划.md`；§10 记 3.2.0 自动方向认定 |
| 运动判定搬 GPU | [`design/design-motion-gpu.md`](design/design-motion-gpu.md) | design | Active | 3.2.2 | Jian | 2026-11-05 | 原 `04_文档/方案C_运动判定搬GPU设计.md` |
| 遮挡感知掩码（Draft） | [`design/design-occlusion-mask.md`](design/design-occlusion-mask.md) | design | Active（Draft · 未接线） | 3.2.2 | Jian | 2026-11-05 | 原 `04_文档/方案D_遮挡感知掩码设计.md` |
| SDK 更优设计移植（Draft） | [`design/design-sdk-port.md`](design/design-sdk-port.md) | design | Active（Draft · 未接线） | 3.2.2 | Jian | 2026-11-05 | 原 `04_文档/方案E_SDK更优设计移植开发方案.md` |
| 美白整帧色彩变换 | [`design/design-tone-global.md`](design/design-tone-global.md) | design | Active | 3.2.2 | Jian | 2026-11-05 | 原 `04_文档/复刻SDK_美白整帧色彩变换_20261105.md` |
| 多实例引擎槽决策 | [`adr/adr-multi-instance-slots.md`](adr/adr-multi-instance-slots.md) | adr | Active | 3.2.2 | Jian | 2026-11-06 | 3.0.0 / 3.0.1 决策 + 3.2.2 worker 重启加固；证据见 `CHANGELOG.md` |
| 安装路径与闸门决策 | [`adr/adr-setup-programdata.md`](adr/adr-setup-programdata.md) | adr | Active | 3.2.3 | Jian | 2026-11-06 | 3.0.1 决策；3.2.2 补端到端安装 / 卸载实跑记录与「载荷缺失」同类缺陷；3.2.3 补卸载残留（菜单模块）清理 |
| 分割不用于遮挡决策 | [`adr/adr-seg-not-for-occlusion.md`](adr/adr-seg-not-for-occlusion.md) | adr | Active | 3.2.2 | Jian | 2026-11-05 | 替代 `04_文档/结论_分割对手遮脸无效_20261105.md`（原文已归档） |
| P4 推理下沉正式否决 | [`adr/adr-p4-inference-sink-rejected.md`](adr/adr-p4-inference-sink-rejected.md) | adr | Active | 3.3.14 | Jian | 2027-01-01 | 新建（P2-2）：随包 ORT 1.20.1 无 DirectML EP，按实测证据否决 P4 |
| CPU/GPU 共用 faceGeom | [`adr/adr-cpu-gpu-same-mask.md`](adr/adr-cpu-gpu-same-mask.md) | adr | Active（归纳 · 待人工确认） | 3.2.2 | Jian | 2026-11-05 | 归纳自 3 篇修复记录，**非原始决策** |

> 批 2 起上表全部为 Active；批 3 起 `design/` 7 篇纳入总表，其中方案 D / E 是
> **Draft · 未接线**，不可作为当前实现依据。`05_验证/`、`06_离线验证/` 下的脚本与数据仍在原目录，文档只是归位。
>
> **2026-11-06 版本口径**：适用版本列统一改为 3.2.2（3.2.x 只新增检测方向认定、一行日志、
> 删滤镜再加回来的 worker 重启修复，未改动这些主题的主体实现）；`最后核对` 列保留各文档
> **实际复核**的日期 —— 仍写 2026-11-05 的表示本次只做了版本口径对齐、未逐字复核。
>
> **2026-11-06 新增两篇待登记**：`06_离线验证/_slot_cycle_probe.py`（3.2.2 槽位循环判据，
> 见 [`guides/guide-offline-regression.md`](guides/guide-offline-regression.md)）、
> `adr/adr-multi-instance-slots.md` §决策补 3.2.2 worker 重启条目。

> 原 §2（archive 索引）与 §3（PROGRESS §9.x 映射）已随 `docs/archive/` 清理删除（2026-12-29，D1 精简）。

## 4. 旧 N 编号 → 新章节映射

原根 `README.md` 的 N 编号有重复（N6 / N7 各出现两次）。重写后 §3 改为按主题分组；
2026-11-10 README 极简化，该节整节迁到 [`reference/reference-limits.md`](reference/reference-limits.md)，
**主题名一字未改**，故下表只需换路径、无需换锚点：

| 旧编号 | 原位置 | 去处 |
|---|---|---|
| N1 | §3.1 输入旋转静默失效 | **已修（2.13.1）** → `CHANGELOG.md` |
| N2 | §3.1 五官段默认拿不到 | **已解决（2.14.0）** → `CHANGELOG.md` |
| N3 | §3.1 多脸收益归零 | [`reference-limits.md`](reference/reference-limits.md)「多脸」 |
| N4 | §3.1 开箱即改画面 | [`reference-limits.md`](reference/reference-limits.md)「开箱行为」 |
| N5 | §3.1 竖屏观感像拉伸 | [`reference-limits.md`](reference/reference-limits.md)「构图」 |
| N6a | §3.1 输入方向设置不当 | [`reference-limits.md`](reference/reference-limits.md)「输入方向」 |
| N6b | §3.2 S3 双缓冲 opt-in | `（历史记录已删）`（按 §9.16 检索） |
| N7a | §3.1 掩码跟脸转等价未对拍 | [`reference-limits.md`](reference/reference-limits.md)「掩码」 |
| N7b | §3.2 4K 帧环 M1 1 灰阶差 | `（历史记录已删）`（按 §9.5 检索） |
| N8 | §3.2 `tskip` 偶发 | `（历史记录已删）`（按 §9.5.4 检索） |
| N9 | §3.2 S5 通道打包否决 | `（历史记录已删）`（按 §9.12.2 检索）；决策在 `CHANGELOG.md` |
| N10 | §3.2 S6 去两趟 Copy | **已完成（2.14.1）** → `CHANGELOG.md` |
| N11 | §3.2 缩小检测输入已实现 | `（历史记录已删）`（按 §9.5.3 / §9.29 检索） |
| N11b | §3.2 方案C 收益依赖场景 | [`reference-limits.md`](reference/reference-limits.md)「性能妥协」 |
| N12 | §3.3 二进制不入库 | [`reference-limits.md`](reference/reference-limits.md)「工程」 |
| N13 | §3.3 安装包与构建产物脱节 | **已修（闸门 + 3.0.1 路径修复）** → `CHANGELOG.md` |
| N14 | §3.3 边界带闪烁立项不成立 | [`reference-limits.md`](reference/reference-limits.md)「立项否决」 |
| N15 | §3.3 工具不校验 dll 版本 | **已修（闸门）** → `CHANGELOG.md` |
| N16 / N17 | §3.3 UI 独立 dll / CPU 与 UI 源码不在本仓库 | [`reference-limits.md`](reference/reference-limits.md)「工程」 |
| N18–N24 | §3.4 验证工具 7 条坑 | [`reference-limits.md`](reference/reference-limits.md)「工具坑」；逐条展开见 [`guides/guide-verification.md`](guides/guide-verification.md) |

## 5. 治理批次进度

| 批 | 聚类 | 状态 |
|---|---|---|
| 1 | G1/G2 骨架 + 入口 | **已落地**（commit `914f388`） |
| 2 | G3/G9 参考与工具 | **已落地**（commit `f68d716`） |
| 3 | G4/G5/G6 设计稿 | **已落地**（单独 commit） |
| 4 | G7/G8 决策与变更 | **已落地**（单独 commit） |
| 5 | G10 过程日志与回档快照归档 | **已落地**（单独 commit） |
| 6 | 防腐化机制建议 | **已落地**：6.1 模板 + 6.2 元数据规范（commit `24aeaf6`）；6.3 提交闸门 + 6.4 定期巡检（单独 commit，见 §6） |

## 6. 维护规则（模板、元数据、提交闸门与巡检）

- 固定分类：`README` / `design` / `guides` / `reference` / `CHANGELOG` / `adr`；
  主目录每类只留当前版，同一主题不许两份并存。
- 命名 `类型-主题.md`；禁止 `final_v3_副本` 一类命名。
- 每篇必须有 YAML 头：`version` / `last_updated` / `applies_to` / `maintainer` / `status` / `supersedes`。
- 新文档只能放规定位置；改「当前结论」必须同步本表与 `CHANGELOG.md`。
- `05_验证/check_release.py` 第 6 项的语料扫描包含 `docs/`。
- `design/` 中的 Draft 稿不扩 `status` 枚举：仍写 `Active`，但文首必须醒目标注
  「**Draft · 未接线，不可作为当前实现依据**」，并写明适用条件与失效说明。
- `adr/` 命名 `adr-<主题>.md`，**不带日期**，一事一篇。归纳性而非原始决策的 ADR
  必须在头部标注「归纳、待人工确认」，不得冒充已接受决策。
- 产品版本号规则（1.0.0 起）：`主.中.末` —— 末位 0–9 逐次 +1（9 后再升进中位）；
  中位 0–999（999 后再升进首位）；首位仅大更新 / 不兼容才 +1。唯一出处是
  `01_源码/beauty_params.h` 的 `BEAUTY_BUILD_STR`，`check_release.py` 会校验格式与位宽。
- `05_验证/out/logs/` 是脚本输出目录，新报告属运行时产物、不进 `docs/`。

### 6.1 文档模板（新建 / 重写时复制）

> **结论**：所有 Active 文档共用一套骨架，ADR 与归档件只做局部替换，不另起顶层文件。
> 骨架里的占位文字必须替换干净，不允许把「待补」「TODO」留在主目录。

通用骨架（适用于 `README` / `design` / `guides` / `reference` / `CHANGELOG`）：

```markdown
---
doc_type: <README|design|guides|reference|CHANGELOG|adr>
title: <一句话标题>
version: 0.1.0
last_updated: <YYYY-MM-DD>
applies_to: 3.0.1
repo_baseline: 914f388
maintainer: Jian
status: Active
supersedes: <被替代的旧文档；无则写「无」>
---

# <标题>

> **结论**：<一句话，读者只看这句就能做决定>
> **适用条件**：<版本 / 场景 / 开关前提>
> **失效说明**：<何时不适用、历史数字是否代表当前实测>

## 当前有效结论
<只写当前成立的结论，逐条可执行；不确定处标「待人工确认」>

## 操作 / 参考细节
<步骤、命令、路径、判据；本机命令统一 py -3.12>

## 关键变更记录
<只留影响读者使用的里程碑，不写流水账>

## 失效内容与待人工确认
<已废弃做法、未验证项、原文归档位置>
```

ADR 骨架：沿用上述 YAML 头（`doc_type: adr`，文件名 `adr-<主题>.md` 不带日期），把
「当前有效结论」替换为「决策状态 / 备选方案 / 后果」三段；归纳性而非原始决策的 ADR
必须在头部标注「归纳、待人工确认」，不得冒充已接受决策。

### 6.2 元数据规范

| 字段 | 何时改 | 规则 |
|---|---|---|
| `version` | 该文档每次改动 | 普通修订 +0.0.1；与插件版本号无关 |
| `last_updated` | 该文档每次改动 | 实际改动日期 `YYYY-MM-DD` |
| `applies_to` | 产品发版时 | 同步「当前版本」口径的那一批。当前 1.0.0 同步了 README / CHANGELOG / INDEX / reference-limits / reference-switches 共五篇；历史 design / adr / guides 保留各自编写时的值，不随版批量改写 |
| `repo_baseline` | 产品发版时 | **文档治理 commit 不推进**；当前恒为 `914f388` |
| `status` | 归档时 | 只用 `Active` / `Deprecated`；Draft 走文首标注，不扩枚举 |
| `supersedes` | 归档 / 合并时 | 必填，形成可追溯链；无替代写「无」 |
| `maintainer` | — | 统一 `Jian` |

禁止事项（与上文各条规则同时生效）：

- 把历史性能数字润色成当前实测；须原样标「2.14.x 基线实测，3.0.1 未重测」或「当时快照，不代表 3.0.1 实测」。
- 臆造当前结论；不确定处必须标「待人工确认」。
- `final_v3` / `副本` / 带日期的 ADR 命名；同一主题在主目录出现第 2 份。
- 改归档件正文、改源码注释里的 `§9.x`（B1）、让文档治理触发版本升级或重编译 / 装机 / 实机复验（A1）。

### 6.3 提交前 4 项自检（提交闸门）

> **结论**：文档类提交前固定跑下面 4 项，任一项不过就先修再提交。目的是让不合规文档进不了仓，
> 而不是等巡检时再补救。4 项全为只读检查，不产生新文件、不改代码。

| # | 自检项 | 判据 / 命令 | 不通过时 |
|---|---|---|---|
| 1 | 元数据与版本 | 改过的每篇 Active 文档 YAML 头齐全；`version` 按 §6.2 递增、`last_updated` 为当天；`applies_to` / `repo_baseline` / `maintainer` 未被误改；归档件正文 `git diff` 为空 | 补齐字段 / 升修订位，只增不减、不跳号 |
| 2 | 骨架与命名 | 新建或重写件套 §6.1 骨架且无「待补 / TODO」残留；命名 `类型-主题.md`；ADR 不带日期；Draft 有文首标注；主目录同主题只有 1 份 | 回 §6.1 重套骨架或改名 |
| 3 | 总表与链接 | 新增 / 移动 / 归档的文档已登记进 §1 或 §2；§5 批次状态与实物一致；`docs/` 主动区相对链接断链 0 | 先补本表，再提交 |
| 4 | 发布闸门 | `py -3.12 05_验证/check_release.py --strict` 必须 **15 PASS / 0 WARN / 0 FAIL**；开关表 68 条与源码双向一致 | 定位 FAIL 来源；不得靠删断言过关 |

提交动作：用 `git add -u` + 显式 `git add -- docs/...`，**不用 `git add -A`**（仓库存在大量历史
未跟踪产物，全量暂存会把它们卷进来）。按 A1，改 `check_release.py` 属文档治理配套：不动插件版本、
不触发 dll / `Setup.exe` / 装机 / 实机复验链；按 B1，源码注释里的 19 处 `§9.x` 不改。

### 6.4 定期巡检（存量不漂移）

> **结论**：模板管「写时不跑偏」、闸门管「进不了仓」，巡检管「存量不漂移」。
> 固定两个人工触发点，结论只写一行到 `CHANGELOG.md`，**不新建巡检报告文件、不预设自动化任务**。

触发点：① 产品发版前必做；② 每月一次（人工）。维护人 `Jian`。

| 巡检项 | 判据 |
|---|---|
| 总表对账 | `docs/` 主动区 `.md` 数量与 §1 / §2 登记数一致，没有未登记的 Active 文档 |
| 元数据一致 | 所有 Active 文档 `repo_baseline` 同为 `914f388`（发版时统一推进）、`applies_to` 一致；无「改了内容却没升 `version`」 |
| 链接与归档区 | 主动区相对链接断链 0；运行时产物没被误放进 `docs/` |
| 闸门复跑 | `--strict` 15 PASS；开关表 68 条仍与源码双向一致 |
| 未跟踪产物 | 只记录数量与位置变化，**不自动清理**；确需清理另行列清单确认 |

发现漂移：回到 §6.1 / §6.2 修正，在 `CHANGELOG.md` 记一行「巡检日期 + 结论 + 例外」，并在 §5 补一笔；
是否做成定时自动化另行决定，本表不预设。
