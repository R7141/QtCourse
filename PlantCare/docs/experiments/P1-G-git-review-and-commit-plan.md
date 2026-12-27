# PlantCare P1-G-REV Git 提交方案调整报告

| 项目 | 内容 |
|---|---|
| 阶段 | **P1-G-REV：Git 提交方案调整（只读核对）**；本文件在 P1-G/P1-G-FINAL 报告基础上更新为 **5 次提交**方案 |
| 报告日期 | 2026-12-27 |
| 唯一工作区 | `A:\QtCourse\PlantCare` |
| 唯一 Git 仓库 | `A:\QtCourse`（父仓库，分支 `main`） |
| 审查方式 | 只读 Git 查询 + 文件清单/覆盖校验；**未执行任何 Git 写操作**；除更新本报告外，未创建/修改/删除/移动任何文件 |
| 本阶段建议提交次数 | **5 次**（由 P1-G 的 23 次按功能价值合并为少量有实际意义的提交） |
| 建议提交文件 | **77 个**（每个文件只属于一个提交组，互斥、完整覆盖） |
| 不提交文件 | 非忽略 **4 个** 0 字节 stdout 日志（不提交、不删除）；被 `.gitignore` 忽略 **72 个**构建产物/日志（不提交、不复制） |
| 全项目累计目标 | 不少于 20 次有效提交（目标保持不变）；本阶段完成 5 次，剩余 ≥15 次留待 P2+ 后续阶段，不要求本阶段完成、不凑数拆分 |
| 当前状态 | 调整方案已完成；**等待用户审阅并授权后再执行 `git add` / `git commit`（`git push` 另行授权）** |

---

## 0. P1-G-REV 调整结论摘要

1. **方案由 23 次调整为 5 次**，以原 P1-G-FINAL 已核对的 **77 个建议提交文件**为唯一基础重新分组，不增不减文件：
   - 提交 1（P0）：1 个文件 —— P0 审查报告。
   - 提交 2（P0-B）：3 个文件 —— 探针工程源码（`.pro`、`main.cpp`）+ P0-B 部署与 Git 归属报告；探针说明 `README.md` 归入文档组（提交 5）。
   - 提交 3（P1/P1-R）：25 个文件 —— 完整应用实现、MQTT 通信、设备状态、传感器语义修正、构建/测试代码、本地 Broker 配置与目录占位。
   - 提交 4（P1/P1-R）：38 个文件 —— P1 证据 19 个 + P1-R 证据 19 个（测试输出、构建日志、集成运行、UI 截图/日志、Broker 日志、测试配置）。
   - 提交 5（P0-B/P1/P1-R/P1-G）：10 个文件 —— 探针 README、根 README、6 份项目文档、P1 阶段报告、本 P1-G-REV 报告。
   - 合计：1 + 3 + 25 + 38 + 10 = **77 个文件**，每个文件仅出现在一个提交组中；4 个空 stdout 日志与 72 个忽略文件未进入任何组。
2. **核对结果**：逐文件比对 `git ls-files --others --exclude-standard -- PlantCare`（81 个非忽略文件）与 5 个提交组：77 个建议提交文件全部被覆盖且互斥，4 个空 stdout 日志未覆盖（符合要求），无遗漏、无重复、无额外文件。
3. **落实 P1-G-REV 约束**：
   - 不重建 P1 历史快照；15 个跨阶段文件按最终版本归入提交 3（7 个代码/测试/脚本）或提交 5（8 个文档），每个文件仅一次。
   - 4 个 0 字节 stdout 日志：不提交、不删除。
   - 72 个被忽略构建产物/日志：不提交、不复制（含 P0-B 探针 `build/logs`）。
   - 7 个重复证据副本（6 个 P1-R compile logs + P1-R `broker-test.conf`）：按此前确认方案保留，随提交 4 纳入，并继续标注“无独立证据增量”。
   - 不修改源码、测试、配置、其他项目文档、P0/P0-B 历史报告与 `.gitignore`；不进入 P2。
4. **Git 状态复核无变化**：`main` / HEAD `9a6f3b272f0f04ea430d826f07877291d227a82b`；暂存区为空；已跟踪文件修改 0；未跟踪非忽略 81 个（含本报告）；忽略文件 72 个；磁盘总数 153 个；无嵌套仓库/gitlink；`.gitignore` 未修改；未执行任何 Git 写操作。

---

## 1. Git 状态复核（P1-G-REV）

| 检查项 | P1-G-FINAL 复核时 | **P1-G-REV 复核时** |
|---|---|---|
| 仓库根 | `A:\QtCourse` | `A:\QtCourse` |
| 当前分支 | `main` | `main` |
| HEAD 完整 SHA | `9a6f3b272f0f04ea430d826f07877291d227a82b` | `9a6f3b272f0f04ea430d826f07877291d227a82b`（未变） |
| HEAD 提交 | `fix(lab4): 修复连接首包丢失并放大服务器日志字号`（2026-12-07） | 同左 |
| 上游/同步 | `origin/main`；相对本地 `origin/main` 0 ahead / 0 behind | 同左（只读；**未执行 `git fetch`**，未验证远端实时状态） |
| 已跟踪文件修改 | 无 | **无**（`git diff --stat` 无输出） |
| 暂存区 | 空 | **空**（`git diff --cached --stat` 无输出） |
| 未跟踪且非忽略文件 | 81 个（含本报告） | **81 个**（全部位于 `?? PlantCare/`，含本报告） |
| 被 `.gitignore` 忽略的 PlantCare 文件 | 72 个 | **72 个** |
| PlantCare 磁盘文件总数 | 153 个 | **153 个** |
| 嵌套仓库 / gitlink | 无 | 无（`PlantCare` 内无 `.git`/`.gitmodules`；索引无 `160000`；无子模块 path/url/branch 配置） |
| `.gitignore` | 未修改；SHA-256 `9e51e38b3cda411da4a92ec172bb8ebbcfcce5d96ba7b24df79a370929ee1e92` | **未修改**，哈希一致（`git diff --quiet -- .gitignore` 退出码 0） |
| P0、P0-B 报告 | 未修改（SHA-256 前缀 `250f354a47cca00a` / `4ce5cb79b9274c2e`） | **未修改**，哈希一致 |
| PurrWatch（只读） | 干净 | 干净（`git status --porcelain` 行数 0）；未修改 |
| Git 写操作 | 0 次 | **0 次**（无 add/commit/push/reset/clean/checkout/restore/fetch/tag/branch/PR） |

> 本报告更新仅改变 `docs/experiments/P1-G-git-review-and-commit-plan.md` 的文本内容（仍为未跟踪文件），文件数量与路径均未变化。更新前本报告 SHA-256 为 `ada936a94a9dfa5b316de8816f054767d1ee3f1fab326f8c9063ba676729f834`；当前最终版以工作区内容为准。

---

## 2. 文件清点与阶段归属

### 2.1 清点口径与总览

- **清点范围**：`A:\QtCourse\PlantCare` 下磁盘上的全部 **153 个文件**（含 72 个被忽略构建产物、含本报告）。
- **阶段归属口径**：
  - `P0`：环境与旧 MQTT 代码复用审查（1 个报告，未修改）。
  - `P0-B`：Qt MQTT 5.15.2 部署验证、最小探针与 Git 归属处理（报告 + 探针 3 文件 + 忽略的探针 build/）。
  - `P1`：P1 创建且 P1-R 未改的文件（非忽略 39 = 37 建议提交 + 2 空 stdout 日志）。
  - `P1-R`：P1-R 新证据（非忽略 21 = 19 建议提交 + 2 空 stdout 日志）。
  - `P1 / P1-R（跨阶段）`：P1 创建、P1-R 修改的 15 个文件；按最终版本一次归组（见 2.2）。
  - `P1-G`：本报告（1 个）。
- **分组口径**：按 P1-G-REV 指定的 5 组重新归类，不改变“建议提交/不提交”的既有判定：建议提交 77 个、不提交的非忽略 4 个、忽略 72 个。

| 统计维度 | 数量 | 说明 |
|---|---:|---|
| PlantCare 文件总数（磁盘，含本报告） | 153 | 81 非忽略 + 72 忽略 |
| 未跟踪且非忽略文件 | 81 | 含本报告；`git status` 折叠显示为 `?? PlantCare/` |
| **建议提交文件（77 个，5 个提交组）** | **77** | 提交 1：1；提交 2：3；提交 3：25；提交 4：38；提交 5：10 |
| 非忽略但不提交 | 4 | 0 字节 stdout 日志（P1 2 个 + P1-R 2 个） |
| 被 `.gitignore` 忽略（不提交） | 72 | `desktop/build/` 20、`desktop/tests/build/` 27、`docs/experiments/qt-mqtt-probe/build/` 25 |
| 非忽略：P0 | 1 | 提交 1 |
| 非忽略：P0-B | 4 | 探针源码/工程 2 + 探针 README 1 + P0-B 报告 1 → 提交 2（3）+ 提交 5（1） |
| 非忽略：P1（唯一归属） | 39 | 建议提交 37（提交 3：代码/配置/测试/占位 18；提交 4：P1 证据 19；提交 5：0）+ 2 空 stdout 日志不提交 |
| 非忽略：P1 / P1-R（跨阶段） | 15 | 提交 3：7 个代码/测试/脚本；提交 5：8 个文档；全部建议提交、每文件一次 |
| 非忽略：P1-R 新证据 | 21 | 建议提交 19（全部提交 4）+ 2 空 stdout 日志不提交 |
| 非忽略：P1-G | 1 | 提交 5（本报告） |
| 忽略：探针 `build/`（P0-B） | 25 | 不提交、不复制、不删除 |
| 忽略：`desktop/build/`（P1/P1-R 重建） | 20 | 不提交、不删除，可重建 |
| 忽略：`desktop/tests/build/`（P1/P1-R 重建） | 27 | 不提交、不删除，可重建 |
| **合计** | **153** | 77 建议提交 + 4 非忽略不提交 + 72 忽略 |

> 加总校验：非忽略 1+4+39+15+21+1 = **81**；建议提交 37（P1 唯一归属）+ 4（P0-B）+ 15（跨阶段）+ 19（P1-R 证据）+ 1（P0）+ 1（P1-G）= **77**；不提交 4；忽略 72；磁盘 81+72 = **153**。

### 2.2 跨阶段文件最终归属（按最终版本，不重建历史快照）

15 个跨阶段文件（P1 创建、P1-R 修改）在 5 次方案中全部归入提交 3（代码/测试/脚本 7 个）或提交 5（文档 8 个），每个文件仅出现一次：

| 文件（相对 PlantCare） | P1 → P1-R 历史变更 | 最终归入 |
|---|---|---:|
| `desktop/mqtt/mqttprotocol.h` / `.cpp` | v1 Topic/JSON 信封解析 → 增加 `air_humidity`/`soil_moisture` 独立校验、旧 `humidity` 拒绝、硬件禁止 `soil_moisture`、可选字段范围 | **提交 3** |
| `desktop/models/devicestate.h` | 基础设备状态 → 增加温度/空气湿度/光照/土壤湿度字段与存在标志 | **提交 3** |
| `desktop/models/devicestatusmanager.cpp` | 在线/心跳超时/旧序号过滤 → telemetry 刷新四字段、缺失不补值 | **提交 3** |
| `desktop/ui/mainwindow.cpp` | 最小主窗口/日志/7 列设备表 → 10 列最新遥测表、暂无数据、语义说明、传感器摘要 | **提交 3** |
| `desktop/tests/unit_tests/tst_mqtt.cpp` | P1 协议/状态单测 → 字段改名、传感器语义/旧 humidity/硬件土壤湿度/独立存储等新用例 | **提交 3** |
| `desktop/tests/integration/run_integration.py` | P1 集成脚本（30 项、`p1-test-artifacts`） → P1-R 数据/断言/证据目录（37 项、`p1r-test-artifacts`） | **提交 3** |
| `README.md` | P1 说明 → 增加 P1-R 传感器语义、证据目录说明 | **提交 5** |
| `docs/requirements.md`、`docs/architecture.md` | P1 需求/架构 → P1-R 数据边界、传感器字段、UI 数据流、验收更新 | **提交 5** |
| `docs/mqtt-protocol.md`、`docs/hardware-test.md` | P1 协议/硬件边界 → P1-R 字段、校验规则、硬件无土壤湿度传感器 | **提交 5** |
| `docs/test-report.md`、`docs/ai-usage.md`、`docs/experiments/P1-mqtt-foundation-report.md` | P1 测试/使用/阶段报告 → P1-R 当前结果置顶 + 原 P1 留档、追加 AI 记录、末尾追加第 13 节 | **提交 5** |

### 2.3 未忽略文件完整清单（81 个，含本报告）

> 文件路径均相对于 `A:\QtCourse\PlantCare`；“归入提交”写在各行原因中。建议提交 77 个，不提交 4 个（0 字节 stdout 日志）。

| # | 文件路径 | 阶段归属 | 文件性质 | 建议提交 | 原因/归属 |
|---:|---|---|---|---|---|
| 1 | `README.md` | P1 / P1-R（跨阶段） | 源码 | 是 | P1 创建、P1-R 更新传感器语义/测试说明；跨阶段文件按最终版本一次归入提交 5，不重建历史快照、不重复计数 |
| 2 | `broker/mosquitto.conf` | P1 | 配置 | 是 | 本地开发 Broker 配置（本机回环 127.0.0.1:1883 与 Docker 容器内配置，仅课程本地开发）；随应用/工程配置归入提交 3 |
| 3 | `broker/mosquitto.docker.conf` | P1 | 配置 | 是 | 本地开发 Broker 配置（本机回环 127.0.0.1:1883 与 Docker 容器内配置，仅课程本地开发）；随应用/工程配置归入提交 3 |
| 4 | `desktop/PlantCare.pro` | P1 | 构建配置 | 是 | Qt Widgets + Qt MQTT qmake 工程文件（P1 创建，P1-R 未改）；随应用实现归入提交 3 |
| 5 | `desktop/database/.gitkeep` | P1 | 占位 | 是 | 预留目录占位（services/database/resources/firmware/simulator），随工程骨架归入提交 3 |
| 6 | `desktop/main.cpp` | P1 | 源码 | 是 | 应用入口与命令行参数（P1 创建，P1-R 未改）；随应用实现归入提交 3 |
| 7 | `desktop/models/devicestate.h` | P1 / P1-R（跨阶段） | 源码 | 是 | P1 创建、P1-R 增加传感器字段与存在标志；跨阶段文件按最终版本一次归入提交 3，不重建历史快照、不重复计数 |
| 8 | `desktop/models/devicestatusmanager.cpp` | P1 / P1-R（跨阶段） | 源码 | 是 | P1 创建、P1-R 增加 telemetry 字段刷新/缺失不补值；跨阶段文件按最终版本一次归入提交 3，不重建历史快照、不重复计数 |
| 9 | `desktop/models/devicestatusmanager.h` | P1 | 源码 | 是 | 设备状态管理接口（P1 创建，P1-R 未改）；随应用实现归入提交 3 |
| 10 | `desktop/mqtt/mqttclient.cpp` | P1 | 源码 | 是 | MQTT 消息类型/客户端封装（P1 创建，P1-R 未改）；随应用实现归入提交 3 |
| 11 | `desktop/mqtt/mqttclient.h` | P1 | 源码 | 是 | MQTT 消息类型/客户端封装（P1 创建，P1-R 未改）；随应用实现归入提交 3 |
| 12 | `desktop/mqtt/mqttmessage.cpp` | P1 | 源码 | 是 | MQTT 消息类型/客户端封装（P1 创建，P1-R 未改）；随应用实现归入提交 3 |
| 13 | `desktop/mqtt/mqttmessage.h` | P1 | 源码 | 是 | MQTT 消息类型/客户端封装（P1 创建，P1-R 未改）；随应用实现归入提交 3 |
| 14 | `desktop/mqtt/mqttprotocol.cpp` | P1 / P1-R（跨阶段） | 源码 | 是 | P1 创建、P1-R 增加 air_humidity/soil_moisture 独立校验、旧 humidity 拒绝、硬件禁止 soil_moisture、数值范围校验；跨阶段文件按最终版本一次归入提交 3，不重建历史快照、不重复计数 |
| 15 | `desktop/mqtt/mqttprotocol.h` | P1 / P1-R（跨阶段） | 源码 | 是 | P1 创建、P1-R 更新校验注释/最终语义；跨阶段文件按最终版本一次归入提交 3，不重建历史快照、不重复计数 |
| 16 | `desktop/resources/.gitkeep` | P1 | 占位 | 是 | 预留目录占位（services/database/resources/firmware/simulator），随工程骨架归入提交 3 |
| 17 | `desktop/services/.gitkeep` | P1 | 占位 | 是 | 预留目录占位（services/database/resources/firmware/simulator），随工程骨架归入提交 3 |
| 18 | `desktop/tests/integration/run_integration.py` | P1 / P1-R（跨阶段） | 测试 | 是 | P1 创建、P1-R 更新数据/断言/证据目录；跨阶段文件按最终版本一次归入提交 3，不重建历史快照、不重复计数 |
| 19 | `desktop/tests/test_publisher/main.cpp` | P1 | 测试 | 是 | 外部测试发布器（独立进程/Client ID，集成测试必需；P1 创建，P1-R 未改）；随测试代码归入提交 3 |
| 20 | `desktop/tests/test_publisher/test_publisher.pro` | P1 | 测试 | 是 | 外部测试发布器（独立进程/Client ID，集成测试必需；P1 创建，P1-R 未改）；随测试代码归入提交 3 |
| 21 | `desktop/tests/unit_tests/tst_mqtt.cpp` | P1 / P1-R（跨阶段） | 测试 | 是 | P1 创建、P1-R 更新数据并新增传感器语义/旧 humidity/硬件土壤湿度用例；跨阶段文件按最终版本一次归入提交 3，不重建历史快照、不重复计数 |
| 22 | `desktop/tests/unit_tests/unit_tests.pro` | P1 | 测试 | 是 | 单元测试构建配置（P1 创建，P1-R 未改）；随测试代码归入提交 3 |
| 23 | `desktop/ui/mainwindow.cpp` | P1 / P1-R（跨阶段） | 源码 | 是 | P1 创建、P1-R 扩展 10 列遥测表/暂无数据/语义说明/传感器日志；跨阶段文件按最终版本一次归入提交 3，不重建历史快照、不重复计数 |
| 24 | `desktop/ui/mainwindow.h` | P1 | 源码 | 是 | 主窗口接口（P1 创建，P1-R 未改）；随应用实现归入提交 3 |
| 25 | `docs/ai-usage.md` | P1 / P1-R（跨阶段） | 文档 | 是 | P1 创建、P1-R 追加 AI 使用记录；跨阶段文件按最终版本一次归入提交 5，不重建历史快照、不重复计数 |
| 26 | `docs/architecture.md` | P1 / P1-R（跨阶段） | 文档 | 是 | P1 创建、P1-R 更新传感器字段/UI 数据流；跨阶段文件按最终版本一次归入提交 5，不重建历史快照、不重复计数 |
| 27 | `docs/experiments/P0-B-qt-mqtt-and-git-report.md` | P0-B | 文档 | 是 | P0-B 历史部署与 Git 归属报告，必须保留（未修改、未脱敏）；归入提交 2 |
| 28 | `docs/experiments/P0-environment-and-mqtt-audit.md` | P0 | 文档 | 是 | P0 历史审查报告，必须保留（未修改、未脱敏）；归入提交 1 |
| 29 | `docs/experiments/P1-G-git-review-and-commit-plan.md` | P1-G | 文档 | 是 | 本 P1-G-REV 调整版报告（5 次提交方案），归入提交 5 |
| 30 | `docs/experiments/P1-mqtt-foundation-report.md` | P1 / P1-R（跨阶段） | 文档 | 是 | P1 报告原文 + 末尾追加 P1-R 第 13 节；跨阶段文件按最终版本一次归入提交 5，不重建历史快照、不重复计数 |
| 31 | `docs/experiments/p1-test-artifacts/broker-session1.log` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 32 | `docs/experiments/p1-test-artifacts/broker-test.conf` | P1 | 证据（测试配置） | 是 | 隔离测试 Broker 配置（仅 127.0.0.1:18883 测试用，无凭据），规范副本；随提交 4 提交 |
| 33 | `docs/experiments/p1-test-artifacts/broker-unit-tests.log` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 34 | `docs/experiments/p1-test-artifacts/broker.log` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 35 | `docs/experiments/p1-test-artifacts/compile-logs/app-make.log` | P1 | 证据（构建日志） | 是 | P1 首轮构建命令/链接记录（0 error/0 warning），同名 compile log 的规范副本；随提交 4 提交 |
| 36 | `docs/experiments/p1-test-artifacts/compile-logs/app-qmake.log` | P1 | 证据（构建日志） | 是 | P1 首轮构建命令/链接记录（0 error/0 warning），同名 compile log 的规范副本；随提交 4 提交 |
| 37 | `docs/experiments/p1-test-artifacts/compile-logs/publisher-make.log` | P1 | 证据（构建日志） | 是 | P1 首轮构建命令/链接记录（0 error/0 warning），同名 compile log 的规范副本；随提交 4 提交 |
| 38 | `docs/experiments/p1-test-artifacts/compile-logs/publisher-qmake.log` | P1 | 证据（构建日志） | 是 | P1 首轮构建命令/链接记录（0 error/0 warning），同名 compile log 的规范副本；随提交 4 提交 |
| 39 | `docs/experiments/p1-test-artifacts/compile-logs/unit-tests-make.log` | P1 | 证据（构建日志） | 是 | P1 首轮构建命令/链接记录（0 error/0 warning），同名 compile log 的规范副本；随提交 4 提交 |
| 40 | `docs/experiments/p1-test-artifacts/compile-logs/unit-tests-qmake.log` | P1 | 证据（构建日志） | 是 | P1 首轮构建命令/链接记录（0 error/0 warning），同名 compile log 的规范副本；随提交 4 提交 |
| 41 | `docs/experiments/p1-test-artifacts/integration-run.log` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 42 | `docs/experiments/p1-test-artifacts/integration-summary.txt` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 43 | `docs/experiments/p1-test-artifacts/p1-ui-mainwindow.png` | P1 | 证据（UI 截图） | 是 | P1 实际运行截图（P1 与 P1-R 截图内容不同），展示连接状态/设备表/日志，随提交 4 提交 |
| 44 | `docs/experiments/p1-test-artifacts/publisher-reconnect-transcript.log` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 45 | `docs/experiments/p1-test-artifacts/publisher-transcript.log` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 46 | `docs/experiments/p1-test-artifacts/ui-messaging.log` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 47 | `docs/experiments/p1-test-artifacts/ui-messaging.stdout.log` | P1 | 证据（stdout 捕获） | 否 | 0 字节空 stdout 捕获，无验收证据价值；完整日志见 --log-file 生成的 ui-*.log；按 P1-G-REV 要求不提交、不删除 |
| 48 | `docs/experiments/p1-test-artifacts/ui-reconnect.log` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 49 | `docs/experiments/p1-test-artifacts/ui-reconnect.stdout.log` | P1 | 证据（stdout 捕获） | 否 | 0 字节空 stdout 捕获，无验收证据价值；完整日志见 --log-file 生成的 ui-*.log；按 P1-G-REV 要求不提交、不删除 |
| 50 | `docs/experiments/p1-test-artifacts/unit-tests-no-broker.txt` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 51 | `docs/experiments/p1-test-artifacts/unit-tests-with-broker.txt` | P1 | 证据（日志/汇总） | 是 | P1 首轮运行证据（30 项集成、6 条拒绝、旧字段 humidity 与 NANO2_001 数据、58/59 项单测、重连时间线等），历史留档；随提交 4 提交 |
| 52 | `docs/experiments/p1r-test-artifacts/broker-session1.log` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 53 | `docs/experiments/p1r-test-artifacts/broker-test.conf` | P1-R | 证据（测试配置，重复副本） | 是 | 与 P1 副本字节相同（SHA-256 一致），无独立证据增量；按已确认方案保留，随提交 4 提交用于 P1-R 文档引用/自包含 |
| 54 | `docs/experiments/p1r-test-artifacts/broker-unit-tests.log` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 55 | `docs/experiments/p1r-test-artifacts/broker.log` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 56 | `docs/experiments/p1r-test-artifacts/compile-logs/app-make.log` | P1-R | 证据（构建日志，重复副本） | 是 | 与 P1 同名 compile log 字节相同（SHA-256 一致），无独立证据增量；按已确认方案保留，随提交 4 提交用于文档引用/证据目录自包含 |
| 57 | `docs/experiments/p1r-test-artifacts/compile-logs/app-qmake.log` | P1-R | 证据（构建日志，重复副本） | 是 | 与 P1 同名 compile log 字节相同（SHA-256 一致），无独立证据增量；按已确认方案保留，随提交 4 提交用于文档引用/证据目录自包含 |
| 58 | `docs/experiments/p1r-test-artifacts/compile-logs/publisher-make.log` | P1-R | 证据（构建日志，重复副本） | 是 | 与 P1 同名 compile log 字节相同（SHA-256 一致），无独立证据增量；按已确认方案保留，随提交 4 提交用于文档引用/证据目录自包含 |
| 59 | `docs/experiments/p1r-test-artifacts/compile-logs/publisher-qmake.log` | P1-R | 证据（构建日志，重复副本） | 是 | 与 P1 同名 compile log 字节相同（SHA-256 一致），无独立证据增量；按已确认方案保留，随提交 4 提交用于文档引用/证据目录自包含 |
| 60 | `docs/experiments/p1r-test-artifacts/compile-logs/unit-tests-make.log` | P1-R | 证据（构建日志，重复副本） | 是 | 与 P1 同名 compile log 字节相同（SHA-256 一致），无独立证据增量；按已确认方案保留，随提交 4 提交用于文档引用/证据目录自包含 |
| 61 | `docs/experiments/p1r-test-artifacts/compile-logs/unit-tests-qmake.log` | P1-R | 证据（构建日志，重复副本） | 是 | 与 P1 同名 compile log 字节相同（SHA-256 一致），无独立证据增量；按已确认方案保留，随提交 4 提交用于文档引用/证据目录自包含 |
| 62 | `docs/experiments/p1r-test-artifacts/integration-run.log` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 63 | `docs/experiments/p1r-test-artifacts/integration-summary.txt` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 64 | `docs/experiments/p1r-test-artifacts/p1-ui-mainwindow.png` | P1-R | 证据（UI 截图） | 是 | P1-R 实际运行截图（P1 与 P1-R 截图内容不同），展示连接状态/设备表/日志，随提交 4 提交 |
| 65 | `docs/experiments/p1r-test-artifacts/publisher-reconnect-transcript.log` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 66 | `docs/experiments/p1r-test-artifacts/publisher-transcript.log` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 67 | `docs/experiments/p1r-test-artifacts/ui-messaging.log` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 68 | `docs/experiments/p1r-test-artifacts/ui-messaging.stdout.log` | P1-R | 证据（stdout 捕获） | 否 | 0 字节空 stdout 捕获，无验收证据价值；完整日志见 --log-file 生成的 ui-*.log；按 P1-G-REV 要求不提交、不删除 |
| 69 | `docs/experiments/p1r-test-artifacts/ui-reconnect.log` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 70 | `docs/experiments/p1r-test-artifacts/ui-reconnect.stdout.log` | P1-R | 证据（stdout 捕获） | 否 | 0 字节空 stdout 捕获，无验收证据价值；完整日志见 --log-file 生成的 ui-*.log；按 P1-G-REV 要求不提交、不删除 |
| 71 | `docs/experiments/p1r-test-artifacts/unit-tests-no-broker.txt` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 72 | `docs/experiments/p1r-test-artifacts/unit-tests-with-broker.txt` | P1-R | 证据（日志/汇总） | 是 | P1-R 特有运行证据（37 项集成、10 条拒绝、传感器摘要、86/87 项单测、重连时间线等），独立验收价值明确；随提交 4 提交 |
| 73 | `docs/experiments/qt-mqtt-probe/README.md` | P0-B | 文档（探针说明） | 是 | P0-B 最小 Qt MQTT 探针说明，随文档组归入提交 5 |
| 74 | `docs/experiments/qt-mqtt-probe/main.cpp` | P0-B | 测试（探针源码） | 是 | P0-B 最小 Qt MQTT 验证探针源码/工程（不含业务代码），随部署报告归入提交 2 |
| 75 | `docs/experiments/qt-mqtt-probe/qt-mqtt-probe.pro` | P0-B | 测试（探针工程） | 是 | P0-B 最小 Qt MQTT 验证探针源码/工程（不含业务代码），随部署报告归入提交 2 |
| 76 | `docs/hardware-test.md` | P1 / P1-R（跨阶段） | 文档 | 是 | P1 创建、P1-R 更新硬件字段边界；跨阶段文件按最终版本一次归入提交 5，不重建历史快照、不重复计数 |
| 77 | `docs/mqtt-protocol.md` | P1 / P1-R（跨阶段） | 文档 | 是 | P1 创建、P1-R 修订为 air_humidity/soil_moisture 语义与校验；跨阶段文件按最终版本一次归入提交 5，不重建历史快照、不重复计数 |
| 78 | `docs/requirements.md` | P1 / P1-R（跨阶段） | 文档 | 是 | P1 创建、P1-R 更新数据真实性与 P1-R 需求；跨阶段文件按最终版本一次归入提交 5，不重建历史快照、不重复计数 |
| 79 | `docs/test-report.md` | P1 / P1-R（跨阶段） | 文档 | 是 | P1 创建、P1-R 重排为当前 P1-R 结果 + 原 P1 留档；跨阶段文件按最终版本一次归入提交 5，不重建历史快照、不重复计数 |
| 80 | `firmware/bearpi-hm-nano2/.gitkeep` | P1 | 占位 | 是 | 预留目录占位（services/database/resources/firmware/simulator），随工程骨架归入提交 3 |
| 81 | `simulator/.gitkeep` | P1 | 占位 | 是 | 预留目录占位（services/database/resources/firmware/simulator），随工程骨架归入提交 3 |

### 2.4 被 `.gitignore` 忽略的文件完整清单（72 个，均不提交）

> 均被父仓库 `.gitignore:32 build/` 规则忽略；按 P1-G-REV 要求**不提交、不复制、不删除**，不进入任何提交组。

| # | 文件路径 | 阶段归属 | 文件性质 | 建议提交 | 原因 |
|---:|---|---|---|---|---|
| 1 | `desktop/build/app/.qmake.stash` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 2 | `desktop/build/app/Makefile` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 3 | `desktop/build/app/Makefile.Debug` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 4 | `desktop/build/app/Makefile.Release` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 5 | `desktop/build/app/release/PlantCare.exe` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 6 | `desktop/build/app/release/devicestatusmanager.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 7 | `desktop/build/app/release/main.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 8 | `desktop/build/app/release/mainwindow.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 9 | `desktop/build/app/release/moc_devicestatusmanager.cpp` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 10 | `desktop/build/app/release/moc_devicestatusmanager.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 11 | `desktop/build/app/release/moc_mainwindow.cpp` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 12 | `desktop/build/app/release/moc_mainwindow.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 13 | `desktop/build/app/release/moc_mqttclient.cpp` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 14 | `desktop/build/app/release/moc_mqttclient.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 15 | `desktop/build/app/release/moc_predefs.h` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 16 | `desktop/build/app/release/mqttclient.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 17 | `desktop/build/app/release/mqttmessage.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 18 | `desktop/build/app/release/mqttprotocol.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 19 | `desktop/build/app_make.log` | P1 / P1-R（重建） | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 20 | `desktop/build/app_qmake.log` | P1 / P1-R（重建） | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的桌面端构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 21 | `desktop/tests/build/pub_make.log` | P1 / P1-R（重建） | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 22 | `desktop/tests/build/pub_qmake.log` | P1 / P1-R（重建） | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 23 | `desktop/tests/build/test_publisher/.qmake.stash` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 24 | `desktop/tests/build/test_publisher/Makefile` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 25 | `desktop/tests/build/test_publisher/Makefile.Debug` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 26 | `desktop/tests/build/test_publisher/Makefile.Release` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 27 | `desktop/tests/build/test_publisher/release/main.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 28 | `desktop/tests/build/test_publisher/release/plantcare-test-publisher.exe` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 29 | `desktop/tests/build/unit_make.log` | P1 / P1-R（重建） | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 30 | `desktop/tests/build/unit_qmake.log` | P1 / P1-R（重建） | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 31 | `desktop/tests/build/unit_tests/.qmake.stash` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 32 | `desktop/tests/build/unit_tests/Makefile` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 33 | `desktop/tests/build/unit_tests/Makefile.Debug` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 34 | `desktop/tests/build/unit_tests/Makefile.Release` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 35 | `desktop/tests/build/unit_tests/release/devicestatusmanager.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 36 | `desktop/tests/build/unit_tests/release/moc_devicestatusmanager.cpp` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 37 | `desktop/tests/build/unit_tests/release/moc_devicestatusmanager.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 38 | `desktop/tests/build/unit_tests/release/moc_mqttclient.cpp` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 39 | `desktop/tests/build/unit_tests/release/moc_mqttclient.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 40 | `desktop/tests/build/unit_tests/release/moc_predefs.h` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 41 | `desktop/tests/build/unit_tests/release/mqttclient.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 42 | `desktop/tests/build/unit_tests/release/mqttmessage.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 43 | `desktop/tests/build/unit_tests/release/mqttprotocol.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 44 | `desktop/tests/build/unit_tests/release/plantcare_unit_tests.exe` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 45 | `desktop/tests/build/unit_tests/release/tst_mqtt.moc` | P1 / P1-R（重建） | 构建产物（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 46 | `desktop/tests/build/unit_tests/release/tst_mqtt.o` | P1 / P1-R（重建） | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 47 | `desktop/tests/build/unit_tests/target_wrapper.sh` | P1 / P1-R（重建） | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的测试构建产物/中间文件/可执行文件/日志；不提交、不删除，可重新生成 |
| 48 | `docs/experiments/qt-mqtt-probe/build/build_qtmqtt.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 49 | `docs/experiments/qt-mqtt-probe/build/install_qtmqtt.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 50 | `docs/experiments/qt-mqtt-probe/build/logs/build_qtmqtt.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 51 | `docs/experiments/qt-mqtt-probe/build/logs/install_qtmqtt.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 52 | `docs/experiments/qt-mqtt-probe/build/logs/mosquitto_broker.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 53 | `docs/experiments/qt-mqtt-probe/build/logs/probe_make.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 54 | `docs/experiments/qt-mqtt-probe/build/logs/probe_make_final.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 55 | `docs/experiments/qt-mqtt-probe/build/logs/probe_qmake.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 56 | `docs/experiments/qt-mqtt-probe/build/logs/probe_qmake_final.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 57 | `docs/experiments/qt-mqtt-probe/build/logs/probe_run.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 58 | `docs/experiments/qt-mqtt-probe/build/logs/probe_run_final.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 59 | `docs/experiments/qt-mqtt-probe/build/logs/qmake_configure_insource.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 60 | `docs/experiments/qt-mqtt-probe/build/logs/syncqt_manual_copy.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 61 | `docs/experiments/qt-mqtt-probe/build/mosquitto.conf` | P0-B | 临时配置（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 62 | `docs/experiments/qt-mqtt-probe/build/probe/.qmake.stash` | P0-B | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 63 | `docs/experiments/qt-mqtt-probe/build/probe/Makefile` | P0-B | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 64 | `docs/experiments/qt-mqtt-probe/build/probe/Makefile.Debug` | P0-B | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 65 | `docs/experiments/qt-mqtt-probe/build/probe/Makefile.Release` | P0-B | 构建中间文件 | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 66 | `docs/experiments/qt-mqtt-probe/build/probe/release/main.o` | P0-B | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 67 | `docs/experiments/qt-mqtt-probe/build/probe/release/qt-mqtt-probe.exe` | P0-B | 构建产物（二进制/目标文件） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 68 | `docs/experiments/qt-mqtt-probe/build/probe_make.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 69 | `docs/experiments/qt-mqtt-probe/build/probe_qmake.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 70 | `docs/experiments/qt-mqtt-probe/build/probe_run.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 71 | `docs/experiments/qt-mqtt-probe/build/qmake_configure_insource.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |
| 72 | `docs/experiments/qt-mqtt-probe/build/syncqt_manual_copy.log` | P0-B | 构建日志（忽略） | 否 | 被 `.gitignore:32 build/` 忽略的 P0-B 探针构建产物/验证日志；不提交、不复制、不删除（P0-B 报告已记录结果） |

---

## 3. 调整后的 5 次提交方案

### 3.1 分组原则

1. **只读规划，不执行**：以下 5 次提交均为待授权计划；在用户明确授权前不执行 `git add` / `git commit` / `git push`。实际执行时按明确文件路径分批 `git add`（相对仓库根为 `PlantCare/...`），**不得 `git add PlantCare/` 整目录**（否则会带入 4 个空 stdout 日志）。
2. **每个文件仅属于一个提交组**：77 个建议提交文件全部覆盖、互斥；每个组为一次有实际意义的提交，不再按阶段细拆 23 次。
3. **跨阶段文件按最终版本归组**：不重建 P1 历史快照；15 个跨阶段文件按 2.2 归入提交 3 或提交 5。
4. **证据与代码分离**：提交 3 只包含构建所需源码/配置/测试代码与骨架占位；提交 4 集中全部测试、构建、集成运行与验收证据（P1 + P1-R）；提交 5 集中全部文档与阶段报告。
5. **重复副本保留**：7 个 P1-R 重复副本（6 个 compile logs + `broker-test.conf`）按已确认方案保留在提交 4；它们与 P1 对应文件字节相同，无独立证据增量，仅用于 P1-R 文档引用与证据目录自包含。
6. **排除项保持排除**：4 个 0 字节 stdout 日志不提交、不删除；72 个忽略构建产物/日志不提交、不复制。
7. **提交信息**：Conventional Commits 风格（`type(scope): 中文摘要`），与父仓库既有风格一致。

### 3.2 5 次提交完整明细

| 序号 | 阶段 | Conventional Commits 提交信息 | 完整文件清单（相对 PlantCare） | 实际内容与提交理由 | 依赖关系 |
|---:|---|---|---|---|---|
| 1 | P0 | `docs(experiments): 添加 P0 环境与 MQTT 代码复用审查报告` | `docs/experiments/P0-environment-and-mqtt-audit.md` | P0 阶段只读审查报告（工作区与旧 MQTT 实现定位、Qt/OpenHarmony 环境、Nano2/E53-IA1 条件、独立工程架构建议、风险与 P1 建议）。独立价值：历史审查结论的原始记录，必须保留、未修改未脱敏。 | 无 |
| 2 | P0-B | `feat(qt-mqtt): 添加 P0-B Qt MQTT 验证探针及部署报告` | `docs/experiments/P0-B-qt-mqtt-and-git-report.md`<br>`docs/experiments/qt-mqtt-probe/qt-mqtt-probe.pro`<br>`docs/experiments/qt-mqtt-probe/main.cpp` | P0-B Qt MQTT 5.15.2 部署与 Git 归属报告 + 最小验证探针工程源码（qmake 工程与 main.cpp：连接/订阅/发布/接收/断开）。独立价值：记录并支撑 Qt MQTT 模块安装/编译/运行验收；探针说明 README 归入提交 5（文档组）。 | 无（运行依赖外部已安装的 Qt MQTT 5.15.2）；README 在提交 5 |
| 3 | P1 / P1-R（最终内容） | `feat(plantcare): 实现桌面端 MQTT 通信、设备状态与传感器语义修正` | `broker/mosquitto.conf`<br>`broker/mosquitto.docker.conf`<br>`desktop/PlantCare.pro`<br>`desktop/main.cpp`<br>`desktop/ui/mainwindow.h`<br>`desktop/ui/mainwindow.cpp`<br>`desktop/mqtt/mqttmessage.h`<br>`desktop/mqtt/mqttmessage.cpp`<br>`desktop/mqtt/mqttprotocol.h`<br>`desktop/mqtt/mqttprotocol.cpp`<br>`desktop/mqtt/mqttclient.h`<br>`desktop/mqtt/mqttclient.cpp`<br>`desktop/models/devicestate.h`<br>`desktop/models/devicestatusmanager.h`<br>`desktop/models/devicestatusmanager.cpp`<br>`desktop/tests/unit_tests/unit_tests.pro`<br>`desktop/tests/unit_tests/tst_mqtt.cpp`<br>`desktop/tests/test_publisher/test_publisher.pro`<br>`desktop/tests/test_publisher/main.cpp`<br>`desktop/tests/integration/run_integration.py`<br>`desktop/services/.gitkeep`<br>`desktop/database/.gitkeep`<br>`desktop/resources/.gitkeep`<br>`firmware/bearpi-hm-nano2/.gitkeep`<br>`simulator/.gitkeep` | 完整可构建/可运行的 PlantCare 桌面子系统及测试代码：qmake 工程与入口、Qt Widgets 主窗口（连接控制/状态/日志/10 列设备与最新遥测表/暂无数据）、MQTT 封装（连接/重连/订阅/发布/错误）、协议解析与 P1-R 传感器校验、设备状态/心跳超时/旧序号/遥测字段、单元测试（86/87 项用例集）、外部测试发布器、集成测试脚本、本地 Broker 配置及预留目录占位。跨阶段文件按最终版本一次提交（protocol、devicestate.h、devicestatusmanager.cpp、mainwindow.cpp、tst_mqtt.cpp、run_integration.py 含 P1-R 最终内容）；不含任何证据文件与文档。独立价值：构成完整应用/测试/配置基线，是后续证据与文档的代码主体。 | 自包含；提交 3 完成后工程可构建并运行单测/集成测试（依赖外部 Qt 5.15.2 + Qt MQTT 5.15.2） |
| 4 | P1 / P1-R（证据） | `docs(experiments): 添加 P1/P1-R 测试、构建、集成运行与验收证据` | `docs/experiments/p1-test-artifacts/broker-session1.log`<br>`docs/experiments/p1-test-artifacts/broker-test.conf`<br>`docs/experiments/p1-test-artifacts/broker-unit-tests.log`<br>`docs/experiments/p1-test-artifacts/broker.log`<br>`docs/experiments/p1-test-artifacts/compile-logs/app-make.log`<br>`docs/experiments/p1-test-artifacts/compile-logs/app-qmake.log`<br>`docs/experiments/p1-test-artifacts/compile-logs/publisher-make.log`<br>`docs/experiments/p1-test-artifacts/compile-logs/publisher-qmake.log`<br>`docs/experiments/p1-test-artifacts/compile-logs/unit-tests-make.log`<br>`docs/experiments/p1-test-artifacts/compile-logs/unit-tests-qmake.log`<br>`docs/experiments/p1-test-artifacts/integration-run.log`<br>`docs/experiments/p1-test-artifacts/integration-summary.txt`<br>`docs/experiments/p1-test-artifacts/p1-ui-mainwindow.png`<br>`docs/experiments/p1-test-artifacts/publisher-reconnect-transcript.log`<br>`docs/experiments/p1-test-artifacts/publisher-transcript.log`<br>`docs/experiments/p1-test-artifacts/ui-messaging.log`<br>`docs/experiments/p1-test-artifacts/ui-reconnect.log`<br>`docs/experiments/p1-test-artifacts/unit-tests-no-broker.txt`<br>`docs/experiments/p1-test-artifacts/unit-tests-with-broker.txt`<br>`docs/experiments/p1r-test-artifacts/broker-session1.log`<br>`docs/experiments/p1r-test-artifacts/broker-test.conf`<br>`docs/experiments/p1r-test-artifacts/broker-unit-tests.log`<br>`docs/experiments/p1r-test-artifacts/broker.log`<br>`docs/experiments/p1r-test-artifacts/compile-logs/app-make.log`<br>`docs/experiments/p1r-test-artifacts/compile-logs/app-qmake.log`<br>`docs/experiments/p1r-test-artifacts/compile-logs/publisher-make.log`<br>`docs/experiments/p1r-test-artifacts/compile-logs/publisher-qmake.log`<br>`docs/experiments/p1r-test-artifacts/compile-logs/unit-tests-make.log`<br>`docs/experiments/p1r-test-artifacts/compile-logs/unit-tests-qmake.log`<br>`docs/experiments/p1r-test-artifacts/integration-run.log`<br>`docs/experiments/p1r-test-artifacts/integration-summary.txt`<br>`docs/experiments/p1r-test-artifacts/p1-ui-mainwindow.png`<br>`docs/experiments/p1r-test-artifacts/publisher-reconnect-transcript.log`<br>`docs/experiments/p1r-test-artifacts/publisher-transcript.log`<br>`docs/experiments/p1r-test-artifacts/ui-messaging.log`<br>`docs/experiments/p1r-test-artifacts/ui-reconnect.log`<br>`docs/experiments/p1r-test-artifacts/unit-tests-no-broker.txt`<br>`docs/experiments/p1r-test-artifacts/unit-tests-with-broker.txt` | P1 首轮证据 19 个 + P1-R 证据 19 个，共 38 个文件：两轮单元测试输出、6+6 个 compile logs、两轮集成汇总/运行日志、UI 日志与截图（P1 84,532 B；P1-R 113,808 B）、外部发布器记录、Broker 日志与临时测试配置 broker-test.conf。独立价值：P1 首轮（58/59 单测、30 项集成、6 条拒绝、旧 humidity 数据）与 P1-R（86/87 单测、37 项集成、10 条拒绝、air_humidity/soil_moisture 传感器语义）为不同且可复核的验收证据；其中 7 个 P1-R 副本（6 个 compile logs + broker-test.conf）与 P1 对应文件字节相同、无独立证据增量，按已确认方案保留于本提交用于文档引用与证据目录自包含（P1 副本为规范副本）；4 个空 stdout 日志不包含在本提交。 | 对应提交 3 的代码/测试/脚本；P1 证据为历史首轮运行结果（旧字段），与最终代码不同属历史留档 |
| 5 | P0-B / P1 / P1-R / P1-G（文档） | `docs(plantcare): 添加项目文档及 P0-B/P1/P1-R/P1-G 阶段报告` | `README.md`<br>`docs/requirements.md`<br>`docs/architecture.md`<br>`docs/mqtt-protocol.md`<br>`docs/hardware-test.md`<br>`docs/test-report.md`<br>`docs/ai-usage.md`<br>`docs/experiments/qt-mqtt-probe/README.md`<br>`docs/experiments/P1-mqtt-foundation-report.md`<br>`docs/experiments/P1-G-git-review-and-commit-plan.md` | 项目文档与跨阶段报告：根 README、需求/架构/MQTT 协议/硬件边界/测试报告/AI 使用说明（均为 P1 创建、P1-R 更新后的最终版本）、P0-B 探针 README、P1 阶段报告（原文 + 末尾 P1-R 第 13 节）、本 P1-G-REV 调整版 Git 审查与提交计划。独立价值：完整说明系统、协议、传感器语义、测试结论与提交方案；P0/P0-B 历史报告不在此组（已在提交 1/2 保留原样）。 | 汇总/说明提交 1–4；建议作为最后一次提交（本报告引用前四组文件） |

### 3.3 覆盖核对与分组统计

| 提交 | 阶段 | 文件数 | 内容类别 | 核对 |
|---:|---|---:|---|---|
| 1 | P0 | 1 | P0 审查报告 | 仅 `P0-environment-and-mqtt-audit.md`；历史报告保留 |
| 2 | P0-B | 3 | 探针源码/工程（2）+ 部署报告（1） | 报告 + 探针 `.pro`/`main.cpp`；探针 README 在提交 5 |
| 3 | P1 / P1-R | 25 | 应用/构建/测试代码 18 + Broker 配置 2 + 工程骨架 `.gitkeep` 5 | 25 个文件全部为可构建/测试代码、配置与目录占位，无证据与文档文件 |
| 4 | P1 / P1-R（证据） | 38 | P1 证据 19 + P1-R 证据 19 | 含 7 个已确认保留的重复副本；不含 4 个空 stdout 日志 |
| 5 | P0-B / P1 / P1-R / P1-G | 10 | 探针 README 1 + 根 README 1 + 项目文档 6 + P1 阶段报告 1 + 本报告 1 | 文档/阶段报告集中；P0、P0-B 历史报告不在本组（提交 1/2） |
| **合计** | — | **77** | — | 与 `git ls-files --others --exclude-standard -- PlantCare` 中 81 个非忽略文件核对：77 覆盖、4 空日志未覆盖，互斥无重复 |

> 提交 3 的 25 个文件构成：`broker/` 2 个配置 + `desktop/` 21 个（18 个代码/构建/测试文件：`PlantCare.pro` 1 + `main.cpp` 1 + `ui` 2 + `mqtt` 6 + `models` 3 + `tests` 5 = 18；加 `desktop/{services,database,resources}` 3 个 `.gitkeep`）+ `firmware/bearpi-hm-nano2/.gitkeep` 1 + `simulator/.gitkeep` 1 = 2 + 21 + 1 + 1 = **25**。其中跨阶段代码/测试/脚本 7 个（protocol 2、devicestate.h + devicestatusmanager.cpp 2、mainwindow.cpp 1、tst_mqtt.cpp 1、run_integration.py 1）按最终版本一次纳入；P1 唯一归属 18 个（含 5 个 `.gitkeep`）。
>
> 提交 4 的 38 个文件构成：`p1-test-artifacts/` 19 个（单测输出 2 + compile logs 6 + 集成/UI/发布器/截图/Broker 日志 10 + `broker-test.conf` 1）+ `p1r-test-artifacts/` 19 个（同结构）= **38**；4 个 0 字节 stdout 日志未包含。
>
> 提交 5 的 10 个文件构成：`docs/experiments/qt-mqtt-probe/README.md`、`README.md`、`docs/requirements.md`、`docs/architecture.md`、`docs/mqtt-protocol.md`、`docs/hardware-test.md`、`docs/test-report.md`、`docs/ai-usage.md`、`docs/experiments/P1-mqtt-foundation-report.md`、`docs/experiments/P1-G-git-review-and-commit-plan.md` = **10**。
>
> **互斥/完整校验**：上述 5 组文件并集大小 77、组内/组间无重复；`非忽略 81 = 77 + 4 空 stdout 日志`；被忽略 72 个未进入任何组；所有建议提交文件均存在于磁盘。

### 3.4 测试证据提交（提交 4）内容说明

- 提交 4 不是无意义堆叠，而是两轮独立验收证据的完整归档：
  - **P1 首轮证据 19 个**：单元测试输出（无 Broker 58 passed/1 skipped；带 Broker 59 passed/0 failed）、P1 compile logs 6 个、集成汇总/日志（30 项 PASS、6 条 `[拒绝]`）、旧字段 `humidity` 的 UI 日志、P1 首轮 UI 截图（84,532 B）、外部发布器记录、Broker 日志、`broker-test.conf`。
  - **P1-R 证据 19 个**：单元测试输出（86 passed/1 skipped；87 passed/0 failed）、P1-R compile logs 6 个、集成汇总/日志（37 项 PASS、10 条 `[拒绝]`、传感器摘要、旧序号忽略）、P1-R UI 日志与截图（113,808 B）、外部发布器记录、Broker 日志、`broker-test.conf`。
- 其中 **7 个重复副本**（P1-R 的 6 个 compile logs + `broker-test.conf`）与 P1 对应文件 SHA-256 逐字节相同、不含时间戳/阶段标记，**无独立证据增量**；按此前确认方案保留在提交 4 中，以保证 P1-R 文档引用可达与各阶段证据目录自包含（总冗余约 5.6 KB）。P1 对应文件为规范副本。即使不计这 7 个副本，提交 4 仍有 31 个文件、两轮单测/集成/截图/日志差异明确，独立验收价值充分。
- 证据日志中旧字段 `humidity`/`NANO2_001`（P1）与 `air_humidity`/`soil_moisture`/`PLANT_HW_001`（P1-R）均保留为真实历史记录，不以新测试冒充原 P1 测试，也不改写原始证据。

---

## 4. 不提交/排除文件及原因

### 4.1 非忽略但不提交：4 个 0 字节 stdout 日志（不提交、不删除）

| 文件（相对 PlantCare） | 阶段 | 大小 | 原因 | 处理 |
|---|---|---:|---|---|
| `docs/experiments/p1-test-artifacts/ui-messaging.stdout.log` | P1 | 0 B | GUI 子系统 stdout 捕获为空，无验收信息；实际日志在 `ui-messaging.log` | 不提交、不删除 |
| `docs/experiments/p1-test-artifacts/ui-reconnect.stdout.log` | P1 | 0 B | 同上；实际重连日志在 `ui-reconnect.log` | 不提交、不删除 |
| `docs/experiments/p1r-test-artifacts/ui-messaging.stdout.log` | P1-R | 0 B | 同上 | 不提交、不删除 |
| `docs/experiments/p1r-test-artifacts/ui-reconnect.stdout.log` | P1-R | 0 B | 同上 | 不提交、不删除 |

> 5 个 `.gitkeep`（0 字节）是目录占位，已归入提交 3；4 个空 stdout 日志不进入任何提交组。执行提交时必须按 3.2 的明确路径 `git add`，不能整目录加入。

### 4.2 被忽略的构建产物/日志：72 个（不提交、不复制、不删除）

| 目录 | 数量 | 内容摘要 | 原因/处理 |
|---|---:|---|---|
| `desktop/build/` | 20 | `app/` 下 18 个构建中间文件/Makefile/`.qmake.stash`/`moc_*`/`.o`/`PlantCare.exe`（171,008 B）+ `app_make.log`、`app_qmake.log` | 被 `.gitignore:32 build/` 忽略；不提交、不删除，可重新生成 |
| `desktop/tests/build/` | 27 | `unit_tests/release/` 12 个 + `test_publisher/release/` 2 个 + Makefile/`.qmake.stash`/`target_wrapper.sh` + 日志 4 个；含 `plantcare_unit_tests.exe`（252,416 B）、`plantcare-test-publisher.exe`（47,616 B）、`.o`/`.moc` | 同上 |
| `docs/experiments/qt-mqtt-probe/build/` | 25 | 探针 `probe/` 6 个（含 `qt-mqtt-probe.exe` 58,880 B）、`mosquitto.conf` 1 个、日志 18 个（含 `logs/` 下 11 个） | P0-B 探针构建产物/日志，被 `.gitignore:32 build/` 忽略；不提交、**不复制**、不删除 |

- 非忽略文件中二进制仅 2 个验收截图 PNG（P1 84,532 B、P1-R 113,808 B），均已归入提交 4；没有 `.exe`/`.dll`/`.o`/`.a`/`.so`/`.dylib` 混入非忽略范围。
- 非忽略文件扩展名：`log`(32)、`md`(11)、`cpp`(9)、`txt`(6)、`h`(6)、`gitkeep`(5)、`pro`(4)、`conf`(4)、`png`(2)、`py`(1)；无 `.pyc`/`__pycache__`/`.tmp`/`.bak`/`.swp` 等临时缓存。
- P0-B 探针源码（`qt-mqtt-probe.pro`、`main.cpp`）归入提交 2，说明 `README.md` 归入提交 5；被忽略的 `build/logs/` 不复制、不入库，P0-B 报告已记录验证结果。

### 4.3 排除与保留判定汇总

| 类别 | 数量 | 是否提交 | 说明 |
|---|---:|---|---|
| 建议提交文件（5 组） | 77 | 是 | 每个文件仅属于一个提交组，见 3.2/2.3 |
| 0 字节 stdout 日志 | 4 | 否 | 不提交、不删除 |
| 被忽略构建产物/日志 | 72 | 否 | 不提交、不复制、不删除 |
| 7 个重复证据副本 | 7（已含在 77 内） | 是（按已确认方案） | 无独立证据增量，仅为文档引用/自包含保留于提交 4 |
| P0、P0-B 历史报告 | 2（已含在 77 内） | 是 | 原样保留、未脱敏、未修改 |

---

## 5. `.gitignore` 审查结果（未修改）

- `.gitignore` 未修改（SHA-256 `9e51e38b3cda411da4a92ec172bb8ebbcfcce5d96ba7b24df79a370929ee1e92`，diff 退出码 0）；本阶段 5 次提交不包含 `.gitignore`。
- `.gitignore:32 build/` 忽略 PlantCare 下全部 3 个构建目录（72 个文件）；`Makefile*`、`*.o`、`*.a`、`*.dll`、`moc_*`、`target_wrapper.*`、`*.pro.user*` 等规则覆盖构建产物/IDE 用户文件；`*build-*` 曾影响证据目录命名，已通过 `compile-logs/` 规避。
- `git check-ignore -v` 确认 `PlantCare.exe`、`plantcare_unit_tests.exe`、`qt-mqtt-probe.exe` 均命中 `.gitignore:32:build/`；`README.md`、`PlantCare.pro`、证据 PNG、`compile-logs/app-make.log`、P1 报告等非忽略（无输出）；`core.excludesFile` 未设置、`.git/info/exclude` 无自定义规则。
- 当前规则足够，无需修改；**不要**添加全局 `*.log`（会误忽略证据日志）或 `PlantCare/` 整体忽略。若未来希望补充 `*.exe`、`*.stackdump`、`.qmake.stash`、`__pycache__/`、`*.pyc` 等，另行授权且仅作为后续独立提交处理。

---

## 6. 敏感信息检查结果（复核）

| 检查项 | 结果 | 说明 |
|---|---|---|
| 密码/口令、Token、API Key、私钥/证书、`.env`/`*.key`/`*.pem` | **未发现** | 无真实凭据；关键词命中仅为代码错误提示 `用户名或密码错误`、P0 报告对旧项目宏名/“未查看任何密钥”的描述、以及“不要复制 Token”的提示文字 |
| Wi-Fi/SSID/热点密码 | **未发现** | 无真实热点名/密码；仅本地 `127.0.0.1` 与 `allow_anonymous true` 本地开发配置 |
| 本机路径/用户名 | **发现（环境标识，非凭据）** | `C:\Users\郭\...` 出现在 P0-B 报告；`A:\桌面\purrwatch` 出现在 P0、P0-B、`docs/ai-usage.md`；历史报告按此前约定保留原样、不脱敏、不修改 |
| 私有 IP | **仅容器内部地址，非敏感** | 非忽略文件中仅 `127.0.0.1`、`0.0.0.0`（本地/容器监听）及 Docker 默认 bridge 网关 `172.17.0.1`（P0-B 报告引用与测试 Broker 日志）；未发现 `10.x.x.x`/`192.168.x.x` 真实局域网或公网地址、MAC、手机号、邮箱 |
| 匿名 Broker 配置 | **有意配置，非凭据** | `broker/mosquitto.conf` 绑定 `127.0.0.1:1883`；Docker 配置要求宿主只发布回环；`p1*/broker-test.conf` 仅 `127.0.0.1:18883` 测试用；README/协议已标注不得暴露公网 |
| 被忽略构建日志扫描 | 未发现敏感关键词 | 且不提交、不复制 |

**结论**：未发现阻止提交的凭据/密钥；历史报告不脱敏、不修改。

---

## 7. 全项目累计不少于 20 次有效提交的后续规划

- **当前调整后方案**：5 次有效提交（P0 1 + P0-B 1 + P1/P1-R 应用/测试代码 1 + P1/P1-R 证据 1 + 文档/报告 1），提交文件 77 个。
- **目标不变**：全项目累计不少于 **20 次有效提交**；按 P1-G-REV 要求，**不要求当前阶段完成该目标**，本阶段只执行 5 次（待授权）。
- **后续差距与原则**：累计还需 **≥15 次**有效提交，由 P2 及后续阶段按实际交付自然形成；不为凑数拆分无意义提交，不修改当前 5 组划分。建议规划如下（仅为后续阶段参考，不在本阶段执行）：

| 后续阶段（建议） | 预计有效提交数 | 主要内容方向（示例） |
|---|---:|---|
| P2 数据层与植物业务 | 4～5 | SQLite 架构/迁移与数据访问层；植物档案模型与 CRUD 服务；阈值/养护规则服务；对应单元测试；文档更新（按实际文件自然拆分） |
| P3 独立模拟器 | 3～4 | 模拟设备/土壤湿度与水泵状态；MQTT 命令订阅/ACK/去重；集成测试与运行证据 |
| P4 Nano2 固件与硬件联调 | 3～4 | SHT30/BH1750 采集与数据帧；Wi-Fi/MQTT 状态/心跳/LWT；固件构建与实板测试证据（需用户授权硬件操作） |
| P5 完整 UI 与告警/历史 | 3～4 | 完整业务界面（植物/阈值/灌溉/历史/告警）；图表或自绘曲线决策与实现；UI 测试与截图证据 |
| P6 全系统联调与验收 | 2～3 | 模拟器 + 固件 + 桌面端端到端联调；最终验收报告与文档归档 |
| **后续小计** | **15～20** | 5（当前）+ 后续 ≥15 = **累计 ≥20 次有效提交** |

> 上述后续规划仅为满足“全项目累计 ≥20 次”的目标说明；实际次数与拆分以各阶段任务书和真实变更内容为准，本阶段不执行、不进入 P2。

---

## 8. 已确定事项与尚待用户授权/决定的事项

### 8.1 已确定并纳入本次 5 次方案（无需再决定）

| 事项 | 最终处理 |
|---|---|
| 提交分组 | 按 P1-G-REV 指定的 5 组归并原 77 个建议提交文件（1/3/25/38/10） |
| 跨阶段文件 | 最终版本一次归组（7 个代码/测试/脚本→提交 3；8 个文档→提交 5），不重建历史快照 |
| 4 个空 stdout 日志 | 不提交、不删除 |
| 72 个忽略构建产物/日志 | 不提交、不复制、不删除 |
| 7 个重复证据副本 | 按此前确认方案保留，随提交 4 提交；标注无独立证据增量 |
| P0、P0-B 历史报告 | 原样保留、暂不脱敏、不修改 |
| `.gitignore` | 不修改 |
| P1-G 报告（本文件） | 纳入提交 5 |
| 累计 ≥20 次目标 | 当前阶段 5 次，剩余 ≥15 次由 P2+ 后续阶段形成（见第 7 节） |

### 8.2 尚待用户授权/决定

| 编号 | 事项 | 默认建议 | 说明 |
|---|---|---|---|
| **A1** | **是否授权按本 5 次提交方案执行 `git add` / `git commit`** | 等待用户明确授权；本阶段未执行任何 Git 写操作 | 执行前确认父仓库仍在 `main` / `9a6f3b272f0f04ea430d826f07877291d227a82b` 且无其他文件变化；按 3.2 明确路径分批 add，**禁止 `git add PlantCare/` 整目录**（会带入 4 个空 stdout 日志） |
| **A2** | 是否授权 `git push` | 建议先本地提交并验收 `git log` / `git show --stat` 后再另行授权推送 | 本轮未 fetch；推送前确认远端状态与本地 `origin/main` 引用 |
| **A3** | 若未来希望补充 `.gitignore` 通用规则（`*.exe`、`*.stackdump`、`.qmake.stash`、`__pycache__/`、`*.pyc` 等） | 本轮不修改，不纳入 5 次提交；如需要，后续另行授权独立提交 | 切勿添加全局 `*.log` 或 `PlantCare/` 整体忽略 |
| **A4** | 若未来希望把 P0-B 被忽略探针日志归档进 Git | 按本次要求不复制、不提交；P0-B 报告已记录结果 | 如后续需要，另行授权复制到未忽略证据路径并作为后续提交 |

> 提交 4 中 7 个重复证据副本的保留已按此前确认方案执行，不再列为待决定项；若用户在授权提交时改变决定，可再调整并重新核对（不在本阶段）。

---

## 9. 完成标准核对

| 完成标准 | 状态 | 依据 |
|---|---|---|
| 已阅读现有 P1-G 最终报告 | [x] | 已读取 P1-G/P1-G-FINAL 报告并沿用其 77 个建议提交文件与排除结论 |
| 以原报告 77 个建议提交文件为基础重新分组 | [x] | 第 3 节：1 + 3 + 25 + 38 + 10 = 77，文件集合与原报告一致，无增删 |
| 逐个核对文件，每文件只属于一个提交组 | [x] | 2.3 清单逐文件标注归属；脚本校验 77 个文件互斥且覆盖完整 |
| 不重建 P1 历史快照，跨阶段文件按最终版本归组 | [x] | 2.2：15 个跨阶段文件归入提交 3（7）或提交 5（8），各一次 |
| 4 个空 stdout 日志不提交、不删除 | [x] | 第 4.1 节；未删除任何文件 |
| 72 个被忽略构建产物不提交、不复制 | [x] | 第 2.4/4.2 节；未复制探针日志 |
| 7 个重复证据副本按此前确认方案保留 | [x] | 第 3.4/4.3 节：保留于提交 4，标注无独立证据增量 |
| 不修改源码、测试、配置和其他项目文档 | [x] | 本轮仅更新本报告；其余文件未改动（P0/P0-B 哈希一致、`.gitignore` 未改） |
| 更新报告包含 5 次提交顺序/信息、完整清单、内容与理由、覆盖核对、不提交原因、累计 ≥20 后续规划 | [x] | 第 2–7 节 |
| 未执行 git add/commit/push/reset/clean/checkout/restore，未创建分支/标签/PR，未删除/移动文件，未进入 P2 | [x] | 全程只读；仅更新本报告 |
| 输出 Git 状态等待授权 | [x] | 第 1 节；`main` / `9a6f3b2…` / 暂存区空 / 修改 0 / 未跟踪 81 / 忽略 72 / 总数 153；PurrWatch 干净 |

---

## 10. 本轮文件变更声明

- **唯一被更新的文件**：`A:\QtCourse\PlantCare\docs\experiments\P1-G-git-review-and-commit-plan.md`（更新为 P1-G-REV 5 次提交调整版；仍为父仓库未跟踪文件，文件总数仍 153）。
- 未修改、未删除、未移动、未覆盖任何源码、测试、配置、其他文档、P1/P1-R 证据、P0/P0-B 报告、Qt 安装或 `.gitignore`。
- 未执行任何 Git 写操作；未 fetch；未创建分支/标签/PR；未进入 P2。
- **等待用户审阅本报告，并授权 A1（以及 A2 推送）后再执行 5 次提交计划。**
