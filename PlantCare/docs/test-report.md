# PlantCare 测试报告（P1-R 当前结果 + 原 P1 结果留档）

- 当前测试日期：2026-12-27（P1-R 修正轮）
- 阶段：**P1-R（传感器数据语义与 MQTT 协议修正）**，基于已验收的 P1 MQTT 通信基础
- 环境：Windows 10 x64；Qt 5.15.2（`A:\QT\5.15.2\mingw81_64`）；MinGW-W64 8.1.0 64-bit；Qt MQTT 5.15.2；Broker `eclipse-mosquitto:2`（临时容器 `plantcare-p1-mosquitto-test`，`127.0.0.1:18883`，测试后已移除）
- P1-R 新证据：`docs/experiments/p1r-test-artifacts/`；**原 P1 证据 `docs/experiments/p1-test-artifacts/` 保持原样，仅作历史留档**。详细过程见 `docs/experiments/P1-mqtt-foundation-report.md` 末尾的“P1-R 修正记录”。

## 1. P1-R 测试结果总览

| 测试集 | 结果 | 证据 |
|---|---|---|
| 桌面端构建（`desktop/PlantCare.pro`） | qmake 退出码 0；make 退出码 0；**0 error / 0 warning**；生成 `PlantCare.exe`（171,008 bytes） | `p1r-test-artifacts/compile-logs/app-qmake.log`、`app-make.log` |
| 单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped**（`clientBrokerIntegration` 未设置 Broker 环境变量时跳过） | `p1r-test-artifacts/unit-tests-no-broker.txt` |
| 单元测试（含 Broker 集成槽） | **87 passed, 0 failed, 0 skipped**（391 ms） | `p1r-test-artifacts/unit-tests-with-broker.txt` |
| 真实进程集成测试（UI + 外部发布器 + 临时 Broker） | **37 项检查全部 PASS，0 FAIL**（`TOTAL=37 PASS=37 FAIL=0`） | `p1r-test-artifacts/integration-summary.txt`、`integration-run.log` |
| UI 截图 | `p1-ui-mainwindow.png`（113,808 bytes，1240×840），见第 4 节说明 | `p1r-test-artifacts/p1-ui-mainwindow.png` |

## 2. P1-R 测试要求逐条对照

| # | 任务书测试要求 | 结果 | 关键证据 |
|---|---|---|---|
| 1 | 硬件消息包含 `temperature`、`air_humidity`、`light`，正常解析 | PASS | 单元测试 `parsesTelemetryHardware`（`PLANT_HW_001`：26.5 / 65.2 / 720）；集成日志 `[接收] telemetry device=PLANT_HW_001 source=hardware seq=101 timestamp=1798272000 payload={"air_humidity":65.2,"light":720,"temperature":26.5}`（不含 `soil_moisture` 键） |
| 2 | 硬件消息缺少 `soil_moisture`，正常接受 | PASS | 单元测试 `acceptsHardwareTelemetryWithoutSoilMoisture`（含仅 `temperature` 部分字段场景）；集成测试 `PLANT_HW_001` 遥测不含 `soil_moisture` 被接受，`exactly_ten_messages_rejected` 证明未被误拒；另测硬件携带 `soil_moisture` 被拒绝 |
| 3 | 模拟消息包含四个字段，正常解析 | PASS | 单元测试 `parsesTelemetrySimulation`、`acceptsSimulationTelemetryWithAllFourFields`（25.0 / 60.0 / 500 / 32.5）；集成 `PLANT_SIM_001` 四字段接收成功 |
| 4 | `air_humidity` 和 `soil_moisture` 分别保存，不发生字段混淆 | PASS | 单元测试 `parsesTelemetrySimulation`（60.0 vs 32.5）、`deviceTracksSensorsIndependently`（修改 `air_humidity` 不影响 `soil_moisture`；`hasSoilMoisture` 独立标志；旧序号不覆盖）；集成设备日志 `[设备] PLANT_SIM_001 ... 传感器[温度=25.0 ℃ 空气湿度=60.0 %RH 光照=500 lx 土壤湿度=32.5 %]`、`PLANT_HW_001` 为 `空气湿度=65.2 %RH ... 土壤湿度=暂无数据` |
| 5 | 非法类型的 `air_humidity` 被拒绝 | PASS | 单元测试 `rejectsInvalidSensorField`：`air_humidity` 为字符串/布尔/null/对象（`payload.air_humidity 必须为数值`）以及负数/大于 100（`payload.air_humidity 超出允许范围`）；集成测试 `[拒绝] ... 原因=payload.air_humidity 必须为数值`（air_humidity="60.0"） |
| 6 | 非法类型的 `soil_moisture` 被拒绝 | PASS | 单元测试 `rejectsInvalidSensorField`：`soil_moisture` 为字符串/布尔/null/数组（`payload.soil_moisture 必须为数值`）以及负数/大于 100（`payload.soil_moisture 超出允许范围`）；集成测试 `[拒绝] ... 原因=payload.soil_moisture 必须为数值`（soil_moisture="32.5"） |
| 7 | 旧字段 `humidity` 不得再被误认为土壤湿度 | PASS | 单元测试 `rejectsDeprecatedHumidityField`（旧字段单独出现、与 `air_humidity` 并存、硬件消息中使用均被拒绝，错误 `字段 humidity 已弃用...`，结果不含 `soil_moisture`/`humidity`）；集成测试 `[拒绝] ... 原因=字段 humidity 已弃用...`，并断言所有 `[接收]` 行均不含旧键 `"humidity":`；MqttClient 集成槽也验证旧字段被拒绝（rejectedSpy 第 3 项） |
| 8 | UI 能区分实测环境数据和模拟土壤湿度 | PASS | 截图 `p1r-test-artifacts/p1-ui-mainwindow.png`：`PLANT_HW_001` / `hardware` / `26.5 ℃` / `65.2 %RH` / `720 lx` / **`暂无数据`**（土壤湿度）；`PLANT_SIM_001` / `simulation` / `25.0 ℃` / `60.0 %RH` / `500 lx` / **`32.5 %`**；表下说明 SHT30/BH1750 实测、当前无真实土壤湿度传感器、土壤湿度仅来自模拟、缺失不以 0% 或空气湿度替代；日志 `[设备]` 传感器摘要一致 |
| 9 | 原 P1 MQTT 通信回归测试通过 | PASS | 保留原有全部 P1 测试（仅将测试数据字段按 P1-R 改名并补充新用例）：单元 86/87 通过；集成 37 项全 PASS（含连接、5 订阅、QoS1 发布/接收、6 类原有非法消息拒绝、旧序号忽略、Broker 停止→异常→重试→恢复→重新订阅→恢复收消息）；原 P1 的 30 项检查全部继续覆盖 |

补充验证：
- 硬件遥测携带 `soil_moisture`（即使为数值 32.5）→ 拒绝：`source=hardware 的遥测不允许包含 soil_moisture（当前硬件无土壤湿度传感器）`（单元 `rejectsHardwareSoilMoisture` + 集成 `[拒绝]` 第 10 条）。
- 边界值接受：`temperature` -40/125、`air_humidity` 0/100、`light` 0/65535、`soil_moisture` 0/100（单元 `acceptsSensorBoundaryValues`）；`temperature` 125.1/-40.1、`light` 65536/负数、`air_humidity`/`soil_moisture` 100.1/-0.1 拒绝。
- 模拟遥测缺少 `soil_moisture` 也被接受（字段可选，解析器不补值）；设备状态在下一条缺少 `soil_moisture` 的遥测到来时把 `hasSoilMoisture` 置 false（不沿用旧土壤值，不显示为 0%）。
- 设备表中硬件与模拟设备均正确显示来源、在线状态、序号；`PLANT_HW_001` 最终在线 seq 102（heartbeat），`PLANT_SIM_001` 最终在线 seq 106（alarm）；旧序号 seq 102（99.9 的 telemetry）被 `[忽略]`，未改变状态或传感器值。

## 3. 测试限制与未覆盖项

- 未连接真实 BearPi/Nano2 或 E53-IA1；所有遥测消息来自独立测试发布器 `plantcare-test-publisher.exe`，仅用于验证桌面端通信/解析与协议语义，**不代表真实硬件数据**。真实设备联调留待后续阶段。
- 未实现/未测试：植物档案、阈值、历史数据库、灌溉控制、正式模拟器、命令下发 UI、ACK 关联与超时、LWT（仅协议约定）、自动灌溉。
- 传感器范围校验仅用于协议健壮性（`temperature` -40…125 ℃、`air_humidity`/`soil_moisture` 0…100 %、`light` 0…65535 lx），不代表传感器已标定或计量级精度。
- 临时测试 Broker 仅监听 `127.0.0.1:18883`、匿名、无 TLS；测试后容器与数据目录已清理；未触碰宿主机 1883 上的其他项目容器。
- UI 截图由程序自身 `--screenshot` 在测试时间点通过 `MainWindow::grab()` 保存（默认 Windows 平台插件；为适配 10 列表格使用了 13px 表格字体与等宽列）；未进行人工鼠标交互测试。

## 4. P1-R 证据文件（`docs/experiments/p1r-test-artifacts/`）

| 文件 | 内容 |
|---|---|
| `unit-tests-no-broker.txt` | 无 Broker 单元测试输出（86 passed, 0 failed, 1 skipped） |
| `unit-tests-with-broker.txt` | 带临时 Broker 的单元测试输出（87 passed, 0 failed, 0 skipped） |
| `integration-run.log` / `integration-summary.txt` | P1-R 集成测试控制台输出与 37 项 PASS 汇总 |
| `ui-messaging.log` | 会话 1：UI 日志（连接、5 订阅、硬件/模拟 telemetry、10 条拒绝、旧序号忽略、设备状态与传感器摘要） |
| `ui-reconnect.log` | 会话 2：Broker 停止→异常→重试→恢复→重新订阅→恢复收消息 |
| `publisher-transcript.log` / `publisher-reconnect-transcript.log` | 外部测试发布器每次发布的连接/发布确认输出（含 P1-R 新测试数据） |
| `broker.log` / `broker-session1.log` / `broker-unit-tests.log` | 临时 Mosquitto 容器日志（测试后容器已删除） |
| `broker-test.conf` | 临时 Broker 配置（容器内 0.0.0.0:1883；宿主仅 127.0.0.1:18883） |
| `p1-ui-mainwindow.png` | P1-R UI 实际运行截图（1240×840，113,808 bytes） |
| `compile-logs/` | 桌面端、单元测试、发布器的 qmake/make 日志（0 error / 0 warning） |
| `ui-messaging.stdout.log` / `ui-reconnect.stdout.log` | GUI 子系统标准输出捕获（0 字节；日志以 `--log-file` 为准） |

---

## 5. 原 P1 测试结果（历史留档，2026-12-27 首轮）

> 以下为 **P1 验收时的原始测试结果**，记录的是当时使用旧字段 `humidity` 的协议与程序（`PlantCare.exe` 157,696 bytes）。原始证据保存在 `docs/experiments/p1-test-artifacts/`，**未被 P1-R 修改或覆盖**；P1-R 的 37 项/86–87 项结果不得冒充原 P1 测试结果。原 P1 报告正文保留在 `docs/experiments/P1-mqtt-foundation-report.md` 前半部分，P1-R 记录仅追加在其末尾。

| 原 P1 测试集 | 原始结果 | 原始证据 |
|---|---|---|
| 桌面端构建 | qmake/make 退出码 0；0 error / 0 warning；`PlantCare.exe` 157,696 bytes | `p1-test-artifacts/compile-logs/app-qmake.log`、`app-make.log` |
| 单元测试（无 Broker） | 58 passed, 0 failed, 1 skipped | `p1-test-artifacts/unit-tests-no-broker.txt` |
| 单元测试（含 Broker 集成槽） | 59 passed, 0 failed, 0 skipped（347 ms） | `p1-test-artifacts/unit-tests-with-broker.txt` |
| 集成测试（P1 首轮） | 30 项检查全部 PASS（TOTAL=30 PASS=30 FAIL=0） | `p1-test-artifacts/integration-summary.txt`、`integration-run.log` |
| UI 截图（P1 首轮） | `p1-ui-mainwindow.png`（84,532 bytes，1180×800）；显示 NANO2_001 hardware / PLANT_SIM_001 simulation 与日志 | `p1-test-artifacts/p1-ui-mainwindow.png` |
| 原 P1 协议字段 | 旧字段 `humidity` 表示空气湿度；`soil_moisture` 仅用于模拟数据 | 已被 P1-R 的 `air_humidity` 取代；旧证据仅作历史 |

原 P1 的 12 项通信测试（连接、订阅、外部发布 telemetry、JSON 解析、hardware/simulation 来源、非法 JSON、缺字段、未知类型、Topic/设备不一致、Broker 断线识别、恢复重连、UI 显示）均在当时通过；P1-R 保留并回归了这些能力（测试数据字段按新协议更新）。
