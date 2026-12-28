# PlantCare MQTT 灌溉控制与自动灌溉阶段开发与验证报告

- 日期：2026-12-28
- 阶段：MQTT 灌溉控制与自动灌溉（应用版本 `0.4.0`）
- 分支 / HEAD：`plantcare` / `64634d362c45378b435c5c66f53a5b602039aea0`（全部改动保留在工作区未提交；未执行任何 Git 写操作）
- 技术栈：Qt 5.15.2、C++11、Qt Widgets、Qt MQTT 5.15.2、Qt SQL（QSQLITE）、qmake、MinGW-W64 8.1.0 64-bit、SQLite、独立模拟设备控制台进程
- 证据目录：`docs/experiments/irrigation-test-artifacts/`

## 1. 目标与范围

基于既有 PlantCare 桌面应用（P1-R MQTT 协议、六页面 UI、SQLite 持久化），实现完整 MQTT 灌溉控制闭环（仅模拟设备执行）：

1. 灌溉命令/ACK 协议扩展（复用既有 Topic 与 JSON 信封）；
2. MQTT 灌溉命令下发（桌面端控制服务，QoS 1，不 retain）；
3. 独立进程模拟灌溉设备（模拟水泵启动/停止/自动结束/故障/延迟/断线恢复）；
4. 独立灌溉控制服务（命令 ID/序号、ACK 匹配/去重、超时、发布失败、离线/冲突校验、状态机）；
5. 基于 `soil_moisture` 的迟滞自动灌溉策略与安全限制（默认关闭）；
6. 智能灌溉页面改造与 SQLite 灌溉记录结构升级（schema v2，原位迁移）；
7. 完整自动化测试与真实进程集成回归（P1/P2/SQLite 回归保留）。

不在范围：真实水泵、真实土壤湿度传感器、固件修改/烧录/实板、云端、移动端、多设备远程管理、复杂 AI 决策。

## 2. 开发前检查结论

- Git/分支：`plantcare` 分支，HEAD `64634d3`；工作区保留上一阶段未提交改动，无异常冲突。
- 数据来源统一值检查：代码中 `MqttSource` 仅 `Hardware`→`"hardware"` 与 `Simulation`→`"simulation"`；样例设备 `PLANT_HW_*` 为 hardware，`PLANT_SIM_*` 为 simulation；代码/数据库/协议均未使用 `simulator`（历史文档中出现过，已由 P1-R/协议文档统一为 `simulation`）。本阶段未修改该语义，模拟设备与自动灌溉均严格使用 `simulation`。
- 既有模块：`MqttProtocol::parseMessage` 对入站 `msg_type=command` 与 `command` Topic 的拒绝行为、旧式 `accepted` ACK 可解析行为保持，以保护 P1/P1-R 回归；重复序号过滤、心跳超时、遥测独立字段与 SQLite 写入路径保持不变。
- 既有 `IrrigationPage` 原「仅本地模拟记录」按钮与 `IrrigationRepository` v1 结构已按本阶段要求扩展。

## 3. 协议扩展（命令/ACK）

### 3.1 命令（桌面端 → 独立模拟设备）

- Topic：`plantcare/v1/device/{device_id}/command`（既有 Topic）
- 信封：沿用既有 `device_id/msg_type/timestamp/seq/source/payload`；`msg_type="command"`，`source="simulation"`（`parseCommandMessage` 拒绝 hardware 来源）。
- payload：

| 字段 | 类型 | 校验 |
|---|---|---|
| `command_id` | string | `^[A-Za-z0-9][A-Za-z0-9_.:-]{0,63}$`；控制服务生成 `irr-<毫秒时间戳>-<递增序号>`，唯一关联 ACK |
| `action` | string | `start` / `stop` |
| `duration` | 整数 | start：1~3600 秒；stop：0~3600（控制服务发送 0） |
| `mode` | string | `manual` / `automatic` |
| `expires_at` | 整数 | 有效期截止 Unix 秒（必填），控制服务默认 `now + 10s`（`setCommandTtlSec`） |

- `seq`：控制服务按设备单调递增（`nextSeq(deviceId)`），与设备出站消息序号互不干扰。
- QoS/retain：命令通过 `MqttIrrigationPublisher` → `MqttClient::publish(topic, payload, 1, false)` 发布（QoS 1，不 retain）。
- 有效期：模拟设备在执行前比较当前时间，`now > expires_at` 时拒绝执行并 ACK `rejected`（`命令已过期（expires_at=…，当前=…），未执行`）。
- 发布失败：控制服务检查发布通道未配置/未连接/`publishCommand()` 返回 -1，命令进入 `failed`，记录 `ack_result=publish_failed`，不会显示为成功。
- UI 隔离：`IrrigationPage` 只调用 `IrrigationControlService::requestStart/requestStop/cancelActive`；命令 JSON 仅在服务中构造。

### 3.2 ACK（独立模拟设备 → 桌面端）

- Topic：`plantcare/v1/device/{device_id}/ack`（既有 Topic，桌面端默认订阅 `plantcare/v1/device/+/ack`）。
- payload：`command_id`、`result`（`success`/`failed`/`rejected`）、`message`（必填字符串，≤240 字符）；模拟设备额外附带 `action`（额外字段被忽略）。
- 校验函数：`MqttProtocol::validateIrrigationAckPayload`；通用入站解析器 `parseMessage` 保持对旧式 P1 ACK（`result="accepted"`、无 `message`）兼容，但该旧式 ACK 不会通过严格校验，也不会确认灌溉命令。
- 控制服务匹配规则：`device_id` + `command_id` 必须匹配当前等待 ACK 的待处理命令；错误设备、错误 command_id、非法 result、缺 message、无关 ACK 一律忽略并记录 `[灌溉] 忽略 ACK ...`；`m_processedCommandIds` 去重，重复 ACK 忽略；超时后的迟到 ACK 忽略且不能改写超时结果。
- 结果区分：`success`（start→执行中；stop→已停止）、`failed`（执行失败/停止失败）、`rejected`（拒绝执行/拒绝停止）；`failed`/`rejected` 均记为失败终态并保存原因（stop 失败/拒绝恢复执行中并另存停止失败记录）。
- 超时：默认 5000 ms（`setAckTimeoutMs` 可调），超时状态 `TimedOut`，`ack_result="timeout"`；start 超时提示「未确认设备已启动，不视为执行成功，也不认定设备已停止」；stop 超时提示「未确认设备已停止，设备状态未知，不视为已停止」；完成定时器被停止，不被覆盖为成功。

## 4. 独立模拟灌溉设备

位置：`simulator/irrigation_device/`：`irrigationsimulatordevice.{h,cpp}`（核心，无网络依赖）、`main.cpp`（MQTT 适配）、`irrigation_device.pro`。产物 `plantcare-irrigation-simulator.exe`（构建于 `desktop/tests/build/irrigation_simulator/release/`）。

- 独立控制台进程，默认设备 `PLANT_SIM_IRR_001`、Client ID `plantcare-irrigation-sim-<pid>`；始终 `source=simulation`，启动/命令/ACK 日志明确「仅模拟，不代表真实硬件/水泵」。
- MQTT 连接（QMqttClient，MQTT 3.1.1，clean session，keepalive 15）；连接后订阅本设备 command Topic（QoS 1），发布 `status online=true`（附带 `simulated=true`、`pump_running` 等扩展字段）、`heartbeat`、可选 `telemetry`；定时器周期心跳/遥测/`tick`。
- 出站 envelope 的 `seq` 由核心 `nextSeq()` 统一分配，保证 status/heartbeat/telemetry/ack 全局单调递增。
- 命令处理：`MqttProtocol::parseCommandMessage` 解析失败 → 日志「拒绝非法命令」；核心校验离线性、设备 ID、来源、command_id/action/duration/expires_at、重复 command_id；过期 → `rejected`；故障注入 `reject`/`fail`；`start` 在运行中 → `rejected`（并发冲突）；`start` 正常 → 模拟水泵运行，按 `duration` 自动结束（`tick`），并发布状态；`stop` 运行中 → 停止并 `success`，未运行 → `rejected`。
- 可选参数：`--fault none|fail|reject`、`--response-delay-ms <ms>`（延迟 ACK）、`--offline-after-ack-ms <ms>`（首次 ACK 后断线 N ms 再重连，验证断线恢复）、`--reconnect-delay-ms`、`--soil-moisture <0..100>`、`--telemetry-interval-ms`、`--heartbeat-interval-ms`、`--log-file`、`--quit-after-ms`。
- 断线：`disconnected` 时置离线、停止周期消息并定时重连；离线期间命令被忽略且不发送 ACK；重连后重新订阅并重发状态/心跳/遥测。
- 单元测试覆盖核心：正常启动/停止/自动结束、重复命令、过期、故障注入、延迟、离线与恢复；集成测试以独立进程验证真实 MQTT 连接/订阅/命令/ACK。

## 5. 灌溉控制服务（`desktop/services/irrigationcontrolservice.{h,cpp}`）

- 发布抽象：`IrrigationCommandPublisher`（`isConnected()`、`publishCommand(topic,payload,qos)`）；生产实现 `MqttIrrigationPublisher` 转发 `MqttClient::publish`（QoS 1，不 retain）；单元测试/`app_tests` 注入 `FakePublisher` 以验证发布成功/失败与 UI 闭环（不连接 Broker）。
- 状态机：`PendingSend`（待发送）→ `WaitingAck`（等待应答）→ `Executing`（执行中，start ACK 成功且模拟时长未结束）→ `Succeeded`（成功，模拟时长结束或 stop ACK 成功）；失败/拒绝/发布失败 → `Failed`；ACK 超时 → `TimedOut`；未收到 ACK 前取消 → `Cancelled`。
- `IrrigationSession`：deviceId、startCommandId、activeCommandId、lastCommandId、activeAction、mode、state、durationSeconds、remainingSeconds、expiresAt、startedAtSec、ackAtSec、finishedAtSec、seq、ackResult、message。
- 请求校验：
  - `requestStart`：设备 ID 合法；时长 1~`maxDurationSec`（默认 3600，可设）；设备已上报且在線（`DeviceStatusManager`）；`source=simulation`；同一设备无活动会话（等待 ACK/执行中均拒绝并返回原 command_id）；发布失败仍创建 `Failed` 会话与 `publish_failed` 记录。
  - `requestStop`：仅允许在 `Executing` 状态；启动命令等待 ACK 时拒绝（提示等待结果）；停止命令等待 ACK 时拒绝重复；发布失败记录停止失败并恢复执行中、重启剩余完成定时器。
  - `cancelActive`：仅 `PendingSend`/`WaitingAck` 可取消；`Executing` 必须经 MQTT stop + ACK。
- 信号：`sessionChanged`、`commandPublished`、`ackAccepted`、`ackIgnored`、`requestRejected`、`recordCreated`、`recordPersisted`、`databaseError`、`logMessage`；`MainWindow` 将日志/错误/ACK 忽略写入 `[灌溉]`/`[数据库]` 日志，页面订阅会话/记录/忽略事件刷新 UI。
- 记录：`finalizeRecord` 构造 `IrrigationRecord`（deviceId、commandId、mode、triggerType、duration、result、source=simulation、ackResult、failureReason、remark）并调用 `IrrigationRepository::insert`；失败时发出 `databaseError` 并记录日志。
- 测试覆盖（`irrigation_tests`）：闭环、发布失败、超时/迟到 ACK、错误/重复/非法 ACK、离线/硬件/未知设备/时长校验、stop 失败/拒绝/发布失败恢复、取消、并发冲突、数据库失败。

## 6. 手动灌溉（智能灌溉页）

- 设备下拉仅列出 `source=simulation` 的设备并显示在线状态；无设备时显示「暂无可用模拟设备」并禁用启动。
- 时长 `QSpinBox`：1~3600 秒，默认 5。
- 「启动模拟灌溉（MQTT）」→ `requestStart(device, duration, manual)`；「停止模拟灌溉（MQTT）」仅在 `Executing` 状态且选中会话设备时启用 → `requestStop(device, manual)`。
- 当前状态卡显示中文状态（待发送/等待应答/执行中/成功/失败/超时/已取消）、命令 ID、动作、模式、时长、ACK、详细消息；按钮与结果文案明确「命令已发布不等于执行成功」「未确认停止前不视为已停止」。
- `IrrigationPage::startManualIrrigation/stopManualIrrigation` 与按钮共用同一路径，供 CLI 测试钩子调用；页面不直接访问 MQTT。
- UI 自动化测试（`app_tests` `mainWindowDeviceUpdatesAndSimulation`）实际点击按钮验证：等待应答→注入 ACK→执行中→1 秒完成成功→SQLite/首页记录；再次启动并点击停止→等待停止 ACK→已停止记录；发布后未 ACK 前记录表为空。

## 7. 自动灌溉策略（`desktop/services/autoirrigationpolicy.{h,cpp}`）

- 默认 `enabled=false`，状态「已停用（自动灌溉默认关闭）」；用户在页面勾选或 CLI `--auto-irrigation on` 才启用；禁用随时可用，禁用后不再触发。
- 只读取 `CareThresholds::soilMoistureMin` / `soilMoistureMax` 与设备最新 `soil_moisture`；不使用 `air_humidity`、温度、光照。
- 目标设备：页面选中设备（`selectedDeviceChanged`→`setTargetDeviceId`）；未指定时取首个模拟设备。
- 触发前置条件（按顺序评估）：启用 → 未锁定 → 目标设备存在 → 无活动会话（手动/自动会话均阻止触发）→ 设备已上报 → 来源为 `simulation` → 在线 → 有 `soil_moisture` 且 `lastSoilMoistureReceivedAt>0` → 数据年龄 `now - receivedAt <= soilMaxAgeSec`（默认 15 秒，本地接收时间）→ `soil >= soilMoistureMax` 时重新武装并显示恢复等待 → `soil >= soilMoistureMin` 不触发 → 未武装时显示迟滞等待 → 冷却中不触发 → `soil < soilMoistureMin` 且已武装且冷却结束 → 调用 `requestStart(device, min(autoDurationSec, maxDurationSec), Automatic)`。
- 执行中（自动会话）若有效新鲜 `soil >= soilMoistureMax` → 调用 `requestStop(device, Automatic)`（自动停止命令，仍经 MQTT command + ACK）。
- 会话终态处理（仅 `mode=automatic` 且终态命令未处理过）：`Succeeded` → 解除武装 + `cooldownUntil = now + cooldownSec`；`Failed`/`TimedOut`/`Cancelled` → `lockedOut=true`、解除武装、停止自动重复下发（日志明确提示），需用户停用后重新启用才能清除锁定。
- 配置：`autoDurationSec`（默认 5）、`maxDurationSec`（默认 30）、`cooldownSec`（默认 10）、`soilMaxAgeSec`（默认 15）；`setAutoDurationSec` 被 `maxDurationSec` 封顶；控制服务也有 `maxDurationSec` 校验。
- 可测试性：`setClock` 注入时钟、`setEvaluationTimerEnabled(false)` 关闭内部 500 ms 定时器供确定性单元测试；生产默认 500 ms 定时 + 设备状态变化即时评估。
- 测试覆盖：默认关闭、低于下限触发、达到上限不触发及重新武装、缺失（含空气湿度极低）、过期/边界新鲜、硬件设备拒绝、离线拒绝、迟滞（完成后不重复）、执行中达上限自动停止、冷却限制、最大时长限制、失败锁定、超时锁定、用户重新启用清除锁定。

## 8. SQLite 灌溉记录（schema v2）与迁移

- `DatabaseManager::kSchemaVersion = 2`；`migrateOrInitialize` 支持 v0→v1→v2、v1→v2（先校验 v1）、v2 校验、未来版本拒绝；全部在事务内执行，失败回滚并保留原库。
- `migrateToV2` 原位 `ALTER TABLE irrigation_records ADD COLUMN` 新增：`device_id TEXT NOT NULL DEFAULT ''`、`command_id TEXT NOT NULL DEFAULT ''`、`mode TEXT NOT NULL DEFAULT 'manual' CHECK(mode IN ('manual','automatic'))`、`ack_result TEXT NOT NULL DEFAULT ''`、`failure_reason TEXT NOT NULL DEFAULT ''`；新增索引 `idx_irrigation_device_timestamp(device_id, timestamp)`、`idx_irrigation_command_id(command_id)`；v2 共 7 个索引。
- 旧 v1 行保持可读：`device_id`/`command_id`/`ack_result`/`failure_reason` 为空字符串，`mode='manual'`，`source='simulation'`，仍满足模拟标记校验。
- `IrrigationRecord` v2 字段：`deviceId`、`commandId`、`mode`、`ackResult`、`failureReason`；校验：设备 ID 合法（非空时）、command_id 格式、mode 为 manual/automatic、ackResult 为允许集合或空、failureReason ≤300 字符；模拟记录触发方式与结果必须包含「模拟」。
- 记录语义：每条记录代表一个终态（成功/失败/拒绝/超时/发布失败/取消/已停止），`command_id` 为该终态对应的命令 ID（stop 记录 remark 含启动 command_id）；`timestamp` 为写入本地时间；`duration` 为灌溉时长（停止记录保留启动时长）；结果文本不含糊（明确仅模拟、不代表真实硬件执行，超时明确设备状态未知/不视为已停止）。
- 页面/首页恢复：启动时 `IrrigationPage::loadHistory(200)` 与 `HomePage::setIrrigationHistory(50)` 读取数据库；记录持久化成功时页面插入 8 列表格并同步首页；数据库写入失败时页面显示错误并记录日志，首页不新增未持久化行。
- 证据：`db_tests` 13 passed（含 `migrationV1ToV2PreservesData`）；`app_tests` 的 `mainWindowRestartRecovery` / `mainWindowDatabaseFailureVisible`；集成 3a/3b/3c/3d 直接查询临时库字段并验证重启加载 3 条、行数不变。

## 9. 界面改动

- 仅改造智能灌溉页（其它页面整体布局与风格保持不变）：
  - 顶部提示更新为 MQTT 命令 + ACK 闭环模拟设备说明；
  - 第一行：土壤湿度卡片（保留）+「手动灌溉控制」卡片（模拟设备下拉、时长、启动/停止按钮、MQTT 连接标签、结果标签）；
  - 第二行：「当前灌溉状态」卡片（状态、会话详情、设备状态）+「自动灌溉策略」卡片（默认关闭复选框、策略状态、配置说明）；
  - 第三行：灌溉执行记录卡片（8 列表格、计数、历史状态、空状态）。
- 首页灌溉记录显示设备 ID / 触发方式（手动/自动）/ 结果；植物/阈值/环境历史/设备/设置页面布局未改动。
- 截图证据：`irrigation-ui-mainwindow.png`、`sqlite-irrigation-manual.png`、`sqlite-irrigation-stop.png`、`sqlite-irrigation-auto.png`、`sqlite-irrigation-restart.png`。

## 10. 测试与结果

| 测试集 | 结果 | 证据 |
|---|---|---|
| `irrigation_tests`（新增，15 功能槽 + 生命周期） | **17 passed, 0 failed, 0 skipped**（8218 ms） | `irrigation-tests.txt` |
| `db_tests`（11 功能槽 + 生命周期） | **13 passed, 0 failed, 0 skipped**（260 ms） | `db-tests.txt` |
| `app_tests`（12 功能槽 + 生命周期） | **14 passed, 0 failed, 0 skipped**（8673 ms） | `app-tests.txt` |
| MQTT `unit_tests`（无 Broker） | **86 passed, 0 failed, 1 skipped** | `mqtt-unit-tests-no-broker.txt` |
| MQTT `unit_tests`（临时 Broker 18884） | **87 passed, 0 failed, 0 skipped**（399 ms） | `mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log` |
| 真实进程集成（临时 Broker 18883 + 临时 SQLite） | **TOTAL=81 PASS=81 FAIL=0**（原 52 项回归 + 新增 29 项） | `integration-summary.txt`、`integration-console.txt` |
| release 构建 app / simulator / 测试程序 | 强制全量重建全部退出码 0、**0 error / 0 warning**；`PlantCare.exe` 765,440 bytes；模拟设备 155,648 bytes | `release-build-*.log` |

集成新增检查摘要：独立模拟设备进程就绪/模拟标记、命令/command_id 一致、ACK success 关联、状态迁移（等待→执行中→完成）、ACK Topic、手动成功记录字段、退出码/UI 截图；手动 stop 命令发布、模拟设备停止并 ACK、停止后记录「已停止…仅模拟」；自动触发（`soil_moisture=20.0%` 低于下限 25）、自动命令 `mode=automatic duration=2`、自动记录字段、运行期仅 1 次自动命令、退出码/截图；重启新进程加载 3 条灌溉记录且行数不变、截图。

## 11. 新增与修改文件

新增（相对 HEAD `64634d3`，均未提交）：

- `desktop/services/irrigationpublisher.h/.cpp`
- `desktop/services/irrigationcontrolservice.h/.cpp`
- `desktop/services/autoirrigationpolicy.h/.cpp`
- `simulator/irrigation_device/irrigation_device.pro`、`main.cpp`、`irrigationsimulatordevice.h/.cpp`
- `desktop/tests/irrigation_tests/irrigation_tests.pro`、`tst_irrigation.cpp`
- `docs/experiments/irrigation-control-report.md`、`docs/experiments/irrigation-test-artifacts/`

修改（未提交）：

- `desktop/mqtt/mqttprotocol.h/.cpp`（新增 `IrrigationCommand`/`CommandParseResult`、`parseCommandMessage`、`validateIrrigationAckPayload`、`isValidCommandId`、`isValidIrrigationAction/Mode`；`parseMessage` 既有行为未改）
- `desktop/models/devicestate.h`、`desktop/models/devicestatusmanager.cpp`（新增本地遥测/土壤湿度接收时间字段，用于过期判断）
- `desktop/models/irrigationrecord.h/.cpp`（v2 字段与校验）
- `desktop/database/databasemanager.h/.cpp`（schema v2、`migrateToV2`、`validateSchemaV1/V2`）
- `desktop/database/irrigationrepository.cpp`（v2 列读写，空字符串规范化）
- `desktop/models/thresholdconfig.h`（注释更新）
- `desktop/ui/irrigationpage.h/.cpp`（页面改造）
- `desktop/ui/mainwindow.h/.cpp`（控制服务/自动策略/发布器装配、ACK 路由、日志、CLI/测试方法）
- `desktop/ui/homepage.cpp`（灌溉历史显示设备/触发方式）
- `desktop/main.cpp`（版本 `0.4.0`、自动灌溉/手动测试 CLI 选项）
- `desktop/PlantCare.pro`、`desktop/tests/app_tests/app_tests.pro`（services 源文件；app_tests 新交互测试）
- `desktop/tests/db_tests/tst_db.cpp`、`desktop/tests/irrigation_tests/irrigation_tests.pro`
- `desktop/tests/app_tests/tst_app.cpp`、`desktop/tests/integration/run_integration.py`
- `README.md`、`docs/mqtt-protocol.md`、`docs/test-report.md`、`docs/ai-usage.md`

未修改：`desktop/mqtt/mqttmessage.*`、`mqttclient.*`、`desktop/tests/unit_tests/*`、`desktop/tests/test_publisher/*`、`desktop/models/devicestatusmanager.h`；历史证据目录 `p1-test-artifacts/`、`p1r-test-artifacts/`、`ui-test-artifacts/`、`sqlite-test-artifacts/` 未覆盖。

## 12. 未完成事项与限制

- 真实水泵、真实土壤湿度传感器、固件烧录/开发板联调、云端/移动端/多设备远程管理、复杂 AI 决策均未实现（明确超出范围）。
- 自动灌溉仅作用于单个目标模拟设备；自动配置通过 CLI/代码设置，未做设置页持久化 UI；自动启用状态每次启动恢复默认关闭。
- 告警与 MQTT 配置仍未持久化；LWT 未接入；历史不自动清理。
- 数据库/服务调用仍在 UI 线程，使用事件驱动、短超时、事务与有界查询，不引入后台线程/连接池。
- 旧 P1 `accepted` ACK 仍可被通用解析器接收用于历史回归，但不会被灌溉控制服务视为合法 ACK。

## 13. 分支 / 工作区

- 分支 `plantcare`（跟踪 `origin/plantcare`），HEAD `64634d362c45378b435c5c66f53a5b602039aea0`（未变化）。
- 工作区包含本阶段与前一阶段未提交改动，全部保留待审查；未执行任何 Git 写操作（未 add/commit/push/合并/切换分支/改历史）。任务书提及的 Commit message 规范仅在获得提交授权后适用，本阶段未创建提交。
