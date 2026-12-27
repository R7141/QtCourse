# PlantCare P1 阶段报告：工程初始化与 MQTT 通信基础模块

| 项目 | 内容 |
|---|---|
| 阶段 | P1：PlantCare 工程初始化与 MQTT 通信基础模块开发 |
| 报告日期 | 2026-12-27 |
| 正式工作区 | `A:\QtCourse\PlantCare` |
| 父级 Git 仓库 | `A:\QtCourse`（分支 `main`，HEAD `9a6f3b2`） |
| 环境 | Qt 5.15.2 (`A:\QT\5.15.2\mingw81_64`) + MinGW-W64 8.1.0 64-bit + Qt MQTT 5.15.2（P0-B 安装） |
| **P1 最终状态** | **`P1_READY`** |

---

## 0. 结论摘要

1. 在现有工作区建立完整工程结构：`desktop/`（可编译运行的 Qt Widgets qmake 工程 + 独立 `mqtt/` 通信与协议模块 + `models/` 设备基础状态）、`broker/`（本地开发 Mosquitto 配置）、`docs/`（需求/架构/协议/硬件/测试/AI 使用说明）与 `README.md`；`firmware/`、`simulator/`、`desktop/services/`、`desktop/database/`、`desktop/resources/` 仅建立预留目录。
2. 桌面端基于 Qt MQTT（`QMqttClient`）实现异步连接/断开、5 个 Topic 过滤器订阅、QoS 1 发布/接收、连接/发布/订阅错误上报、断线退避重连与重连后自动重新订阅；**UI 线程无任何阻塞等待**。
3. 实现 PlantCare v1 JSON 信封与 Topic 严格校验、5 种消息类型（telemetry/status/heartbeat/ack/alarm）、hardware/simulation 来源识别、非法消息安全拒绝；`DeviceStatusManager` 按 `device_id` 维护在线状态、最近消息/心跳时间、来源、序号，支持 `QTimer` 心跳超时与旧序号过滤。
4. 构建与测试全部通过：
   - 桌面端 qmake/make 退出码 0，**0 error / 0 warning**，生成 `PlantCare.exe`（157,696 bytes）。
   - 单元测试（无 Broker）：**58 passed, 0 failed, 1 skipped**；带临时 Broker：**59 passed, 0 failed, 0 skipped**。
   - 真实进程集成测试（真实 `PlantCare.exe` + 独立外部发布器进程 + 独立临时 Mosquitto `plantcare-p1-mosquitto-test`，`127.0.0.1:18883`）：**30 项检查全部 PASS（TOTAL=30 PASS=30 FAIL=0）**，覆盖任务书全部 12 项通信测试要求，含 Broker 停止/恢复重连。
   - UI 截图 `docs/experiments/p1-test-artifacts/p1-ui-mainwindow.png`（84,532 bytes）显示真实运行状态：已连接、已确认订阅 5/5、设备表（NANO2_001 hardware 在线 seq 2；PLANT_SIM_001 simulation 在线 seq 5）与消息日志。
5. Git：**未执行任何 Git 写操作**；父仓库 `main`/`9a6f3b2` 不变，暂存区为空；所有新增文件为父仓库未跟踪内容（`?? PlantCare/`）；未执行 `git init`，无嵌套仓库；`.gitignore` 未修改。
6. 保护对象：未修改 Qt 安装目录；未连接/烧录/操作任意开发板；未修改旧项目 PurrWatch 的任何文件（但结束时观察到 PurrWatch 工作区出现 3 个非本阶段操作产生的已跟踪文件修改，详见第 9.3 节）。

---

## 1. 执行前只读检查

### 1.1 工作区与 Git

| 检查项 | 执行前结果 |
|---|---|
| `PlantCare` 目录内容 | 仅 `docs/experiments/` 下的 P0 报告、P0-B 报告、`qt-mqtt-probe/`（`README.md`、`main.cpp`、`qt-mqtt-probe.pro`）以及各探针被忽略的 `build/`；无 `desktop/`、`broker/`、`README.md` 等 P1 计划文件 |
| 是否重名/冲突 | 计划新增的 `desktop/`、`firmware/`、`simulator/`、`broker/`、`README.md`、`docs/requirements.md` 等**均不存在**，无覆盖风险；保留原有 P0/P0-B 成果与探针 |
| 父仓库分支 / HEAD | `main` / `9a6f3b272f0f04ea430d826f07877291d227a82b`（`origin/main`） |
| 父仓库工作区状态 | 全部为 `?? PlantCare/` 未跟踪文件；无已跟踪文件修改；暂存区为空（`git diff --cached --stat` 无输出） |
| 嵌套 Git | 无 `.git`/`.gitmodules`；未执行过 `git init` |

### 1.2 工具链与 Broker

| 检查项 | 执行前结果 |
|---|---|
| Qt | `qmake -v`：QMake 3.1 / Qt 5.15.2（`A:/QT/5.15.2/mingw81_64/lib`） |
| 编译器 | `g++` 8.1.0（MinGW-W64 64-bit，`A:\QT\Tools\mingw810_64`） |
| Qt MQTT | `include/QtMqtt`、`bin/Qt5Mqtt.dll`、`lib/libQt5Mqtt.a`、`mkspecs/modules/qt_lib_mqtt.pri` 存在；`QT += mqtt` 可用 |
| Qt Test | `include/QtTest` 与 `Qt5Test.dll` 存在（用于单元测试） |
| Python | `python` 3.13.7 可用（仅用标准库编写集成测试脚本；未安装 paho） |
| Docker | `C:\Program Files\Docker\Docker\resources\bin\docker.exe` 29.4.3；镜像 `eclipse-mosquitto:2` 已存在 |
| 1883 端口 | 已被**其他项目**的 `purrwatch-mosquitto` 容器占用（`0.0.0.0:1883->1883`，当时为 Up 状态）；**不触碰**该容器/端口 |
| 18883 端口 | 执行前空闲；本阶段测试 Broker 统一使用独立容器名 `plantcare-p1-mosquitto-test` + 宿主 `127.0.0.1:18883` + 独立数据目录 |
| 已有 P0/P0-B 报告与探针 | `docs/experiments/P0-environment-and-mqtt-audit.md`、`docs/experiments/P0-B-qt-mqtt-and-git-report.md`、`docs/experiments/qt-mqtt-probe/{README.md,main.cpp,qt-mqtt-probe.pro}` 均存在；本阶段未修改 |

---

## 2. 工程初始化与实现内容

### 2.1 目录结构（已建立）

```text
A:\QtCourse\PlantCare\
├── desktop\
│   ├── PlantCare.pro
│   ├── main.cpp
│   ├── ui\mainwindow.h / mainwindow.cpp
│   ├── mqtt\mqttmessage.h / .cpp、mqttprotocol.h / .cpp、mqttclient.h / .cpp
│   ├── models\devicestate.h、devicestatusmanager.h / .cpp
│   ├── services\.gitkeep          # 预留
│   ├── database\.gitkeep          # 预留
│   ├── resources\.gitkeep         # 预留
│   └── tests\
│       ├── unit_tests\unit_tests.pro、tst_mqtt.cpp
│       ├── test_publisher\test_publisher.pro、main.cpp
│       └── integration\run_integration.py
├── firmware\bearpi-hm-nano2\.gitkeep   # 预留，未实现固件
├── simulator\.gitkeep                  # 预留，未实现正式模拟器
├── broker\
│   ├── mosquitto.conf                  # 本机 127.0.0.1:1883
│   └── mosquitto.docker.conf           # Docker 容器内配置；宿主仅发布 127.0.0.1
├── docs\
│   ├── requirements.md、architecture.md、mqtt-protocol.md
│   ├── hardware-test.md、test-report.md、ai-usage.md
│   └── experiments\（保留 P0/P0-B/qt-mqtt-probe；新增 P1 报告与 p1-test-artifacts\）
└── README.md
```

- 空预留目录用 `.gitkeep` 占位，便于后续由父仓库跟踪目录结构。
- 原有 `docs/experiments/` 文件全部保留未动；新目录/文件均经“不存在”检查后创建，无覆盖。

### 2.2 Qt 桌面工程

- `desktop/PlantCare.pro`：`QT += core gui widgets mqtt`、`CONFIG += c++11`、`TEMPLATE = app`、`TARGET = PlantCare`；包含 `ui/`、`mqtt/`、`models/` 源与头文件。
- `desktop/main.cpp`：`QApplication` 启动、`QCommandLineParser` 参数解析、显示 `MainWindow`；默认 `--host 127.0.0.1 --port 1883`；可选 `--autoconnect`、`--client-id`、`--heartbeat-timeout`、`--log-file`、`--screenshot`、`--screenshot-delay-ms`、`--quit-after-ms`（后几项仅用于测试证据/排障）。
- `desktop/ui/mainwindow.*`：简单主窗口（PlantCare 标题、Broker 连接组、设备基础状态表、消息日志）；仅通过信号槽与 `MqttClient`/`DeviceStatusManager` 交互，UI 不直接调用 `QMqttClient`、不解析 JSON；不包含任何植物业务/灌溉/数据库功能。

### 2.3 MQTT 通信模块（`desktop/mqtt/`）

| 文件 | 实现要点 |
|---|---|
| `mqttmessage.h/.cpp` | `MqttMessageType`（Telemetry/Status/Heartbeat/Ack/Alarm）、`MqttSource`（Hardware/Simulation）、`MqttMessage` 结构；类型/来源字符串互转；设备 ID 校验 `^[A-Za-z0-9][A-Za-z0-9_.-]{0,63}$` |
| `mqttprotocol.h/.cpp` | Topic 构造（telemetry/status/heartbeat/command/ack/system alarm）；默认 5 个订阅过滤器；`parseMessage(topic, payload)` 纯函数：JSON 语法与顶层对象 → 必需字段 → 字段类型/范围 → 支持的消息类型 → device_id 合法性 → Topic 格式 → Topic 与 device_id/msg_type 一致性 → status `payload.online` 布尔校验；失败返回中文错误原因，不抛异常 |
| `mqttclient.h/.cpp` | 封装 `QMqttClient`（MQTT 3.1.1、clean session、keepalive 30s、auto keepalive）；`connectToBroker` / `disconnectFromBroker`；状态 `Disconnected/Connecting/Connected/Reconnecting/Error`；6s 连接超时；断线后 `QTimer` 单次退避重连（1s → 2s → 4s → 5s 上限），成功后重发全部已登记订阅；`subscribeTopic` / `unsubscribeTopic`（保存期望订阅，重连后自动重新订阅）；`publish(topic,payload,qos,retain)`；错误映射（ClientError → 中文说明）；发布状态信号；入站消息交 `MqttProtocol::parseMessage` 后发出 `messageParsed` 或 `messageRejected`；所有操作异步、无阻塞等待 |

主要信号槽契约：
- `connectionStateChanged(ConnectionState, detail)` → UI 状态灯/文字/按钮/日志；
- `subscribed(filter, grantedQos)` / `unsubscribed(filter)` → UI 订阅计数/日志；
- `messageParsed(MqttMessage)` / `messageRejected(topic, payload, error)` → UI 日志与设备状态管理；
- `errorOccurred(QString)` / `publishStatusChanged(id, status)` → UI 日志。

### 2.4 设备状态管理（`desktop/models/`）

- `devicestate.h`：`DeviceState`（deviceId、source、online、hasStatus、hasHeartbeat、heartbeatTimedOut、lastSeq、lastMsgType、lastMessageTimestamp/ReceivedAt、lastHeartbeatTimestamp/ReceivedAt、lastStatusDetail）；`deviceOnlineLabel()` 返回 在线 / 超时 / 离线 / 未知。
- `devicestatusmanager.h/.cpp`：
  - `applyMessage(message, receivedAtSec = now)`：按 `device_id` 维护状态；先做**序号检查** `seq <= lastSeq` 则发 `staleMessageIgnored` 并返回 false（不修改任何字段）；`status` 按 `payload.online` 更新在线；`heartbeat` 更新心跳时间并置在线；`telemetry/ack/alarm` 更新最近消息元数据但不改在线/心跳状态；被接受消息更新来源为最新消息来源。
  - 内部 `QTimer` 每 1000ms 调用 `checkHeartbeatTimeouts()`（公开方法便于测试注入时间）；对在线且已有心跳的设备，`now - lastHeartbeatReceivedAt >= heartbeatTimeoutSec`（默认 30s）时置 `heartbeatTimedOut=true, online=false` 并发 `heartbeatTimedOut`/`deviceStateChanged`；不重复触发；新心跳可恢复。
  - `devices()` 按 deviceId 排序返回，供 UI 表格刷新。

### 2.5 Broker 配置（`broker/`）

- `broker/mosquitto.conf`（本机 Mosquitto）：`listener 1883 127.0.0.1`、`allow_anonymous true`、`persistence false`、日志输出到 stdout；仅本机回环，不配置公网访问。
- `broker/mosquitto.docker.conf`（Docker 镜像 `eclipse-mosquitto:2`）：容器内 `listener 1883 0.0.0.0` 以便 Docker 端口映射；README 明确启动时必须 `-p 127.0.0.1:1883:1883` 仅发布到宿主回环。未修改任何既有 Mosquitto 配置/容器。

### 2.6 文档

`README.md`、`docs/requirements.md`、`docs/architecture.md`、`docs/mqtt-protocol.md`、`docs/hardware-test.md`、`docs/test-report.md`、`docs/ai-usage.md` 已完成，内容与实现/测试结果一致；本报告即阶段实验报告。

---

## 3. 本轮文件修改清单

> 本轮创建的都是新文件（父仓库未跟踪），**没有修改/覆盖任何已有文件**。所有构建产物位于被 `.gitignore` 的 `build/` 目录，不纳入版本管理。

### 3.1 新增源码与工程文件（`desktop/`）

| 路径 | 说明 |
|---|---|
| `desktop/PlantCare.pro` | Qt Widgets + Qt MQTT 主工程 |
| `desktop/main.cpp` | 程序入口与命令行参数 |
| `desktop/ui/mainwindow.h/.cpp` | 最小主窗口 |
| `desktop/mqtt/mqttmessage.h/.cpp` | 消息结构/枚举/设备 ID 校验 |
| `desktop/mqtt/mqttprotocol.h/.cpp` | Topic、默认订阅、JSON 解析与校验 |
| `desktop/mqtt/mqttclient.h/.cpp` | QMqttClient 封装、重连、订阅管理、发布、错误处理 |
| `desktop/models/devicestate.h`、`devicestatusmanager.h/.cpp` | 设备基础状态与心跳超时/旧序号过滤 |
| `desktop/services/.gitkeep`、`desktop/database/.gitkeep`、`desktop/resources/.gitkeep` | 预留目录占位 |
| `desktop/tests/unit_tests/unit_tests.pro`、`tst_mqtt.cpp` | Qt Test 单元/集成测试（协议、状态、可选 Broker 集成槽） |
| `desktop/tests/test_publisher/test_publisher.pro`、`main.cpp` | 独立外部测试发布器（独立进程/Client ID） |
| `desktop/tests/integration/run_integration.py` | 临时 Broker + 真实程序 + 外部发布器集成测试脚本 |

### 3.2 新增配置、文档与证据

| 路径 | 说明 |
|---|---|
| `README.md` | 项目简介、目录、环境、编译运行、Broker 启动、测试方法 |
| `broker/mosquitto.conf`、`broker/mosquitto.docker.conf` | 本地开发 Broker 配置 |
| `docs/requirements.md`、`architecture.md`、`mqtt-protocol.md`、`hardware-test.md`、`test-report.md`、`ai-usage.md` | 阶段文档 |
| `docs/experiments/P1-mqtt-foundation-report.md` | 本报告 |
| `docs/experiments/p1-test-artifacts/` | 测试证据：`unit-tests-no-broker.txt`、`unit-tests-with-broker.txt`、`integration-run.log`、`integration-summary.txt`、`ui-messaging.log`、`ui-reconnect.log`、`publisher-transcript.log`、`publisher-reconnect-transcript.log`、`broker*.log`、`broker-test.conf`、`p1-ui-mainwindow.png`、`ui-messaging.stdout.log`、`ui-reconnect.stdout.log`、`compile-logs/`（6 个 qmake/make 日志） |
| `firmware/bearpi-hm-nano2/.gitkeep`、`simulator/.gitkeep` | 预留目录占位 |

### 3.3 未修改/已清理

- 未修改：`docs/experiments/P0-environment-and-mqtt-audit.md`、`docs/experiments/P0-B-qt-mqtt-and-git-report.md`、`docs/experiments/qt-mqtt-probe/` 源码、`A:\QtCourse\.gitignore`、`A:\QtCourse` 任何已有文件、`A:\桌面\purrwatch`、Qt 安装目录、`purrwatch-mosquitto` 容器。
- 测试 Broker 容器 `plantcare-p1-mosquitto-test` 与数据目录 `p1-test-artifacts/broker-test-data` 已清理；仅保留本阶段创建的日志/配置/截图证据。
- 系统临时调试文件已清理。

---

## 4. 构建结果

### 4.1 桌面端

```text
cd A:\QtCourse\PlantCare\desktop\build\app
qmake ../../PlantCare.pro      → exit 0
mingw32-make -j4               → exit 0
```

| 项目 | 结果 |
|---|---|
| 编译器 | MinGW-W64 g++ 8.1.0，`-std=gnu++11 -O2 -Wall -Wextra` 等（Qt 5.15.2 默认） |
| 链接库 | `libQt5Widgets.a`、`libQt5Gui.a`、`libQt5Mqtt.a`、`libQt5Network.a`、`libQt5Core.a` |
| 错误/警告 | **0 error / 0 warning**（`compile-logs/app-make.log`） |
| 产物 | `desktop/build/app/release/PlantCare.exe`，**157,696 bytes** |
| PE 导入 | `Qt5Mqtt.dll`、`Qt5Widgets.dll`、`Qt5Gui.dll`、`Qt5Core.dll`、`libgcc_s_seh-1.dll`、`libstdc++-6.dll`、`KERNEL32.dll`、`SHELL32.dll`、`msvcrt.dll` |
| 构建日志 | `p1-test-artifacts/compile-logs/app-qmake.log`、`app-make.log` |

### 4.2 测试程序

| 目标 | 产物 | 大小 | 构建结果 |
|---|---|---:|---|
| 单元测试 | `desktop/tests/build/unit_tests/release/plantcare_unit_tests.exe` | 196,608 bytes | qmake/make exit 0，0 warning |
| 外部测试发布器 | `desktop/tests/build/test_publisher/release/plantcare-test-publisher.exe` | 47,616 bytes | qmake/make exit 0，0 warning |

日志：`p1-test-artifacts/compile-logs/unit-tests-qmake.log`、`unit-tests-make.log`、`publisher-qmake.log`、`publisher-make.log`。

---

## 5. MQTT 通信与协议测试结果

### 5.1 单元测试

| 运行方式 | 结果 | 证据 |
|---|---|---|
| 无 Broker（未设置 `PLANTCARE_TEST_HOST/PORT`） | **58 passed, 0 failed, 1 skipped**（`clientBrokerIntegration` 跳过） | `unit-tests-no-broker.txt` |
| 带临时 Broker（`127.0.0.1:18883`） | **59 passed, 0 failed, 0 skipped**（347 ms） | `unit-tests-with-broker.txt` |

覆盖内容（`tst_mqtt.cpp`，数据驱动）：
- 合法 telemetry（simulation / hardware）字段与枚举断言；status/heartbeat/ack/alarm 五种类型解析；边界（seq=0、timestamp=0、timestamp 上限、64 字符设备 ID）。
- 非法 JSON 8 种（空、乱码、截断、尾随、数组、null、字符串、数字）全部拒绝。
- 逐字段缺失 6 种（device_id、msg_type、timestamp、seq、source、payload）全部拒绝并给出缺失字段名。
- 33 个非法字段/语义用例：timestamp/seq 字符串、浮点、布尔、负数、超上限；payload 数组/字符串；source 非法/非字符串；device_id 空/含斜杠/空格/前导 `-`/超长/非字符串；msg_type 未知、`command`、非字符串；Topic 设备 ID 不一致；Topic 与 msg_type 不一致；status.online 缺失/非布尔；device Topic 上的 alarm；系统告警 Topic 上的 telemetry；alarm 发到 telemetry Topic；未知 Topic 前缀；入站 command Topic；Topic 多段；Topic 设备 ID 非法。
- 默认 5 个订阅过滤器精确匹配。
- 设备状态：status/heartbeat/telemetry 对在线、来源、最近消息/心跳时间的影响；5s 阈值心跳超时、不重复告警、新心跳恢复、status offline 后不再超时告警；旧序号/重复序号（含来源不同）不覆盖任何字段并触发 `staleMessageIgnored`；多设备独立与 seq=0 接受。
- Qt 集成槽（带 Broker 时运行）：`MqttClient` 连接、5 个 QoS1 订阅确认、QoS1 发布并接收自身消息、非法 JSON 与 Topic/设备不一致拒绝、取消订阅、断开状态。

### 5.2 真实进程集成测试（任务书 12 项）

执行：`python desktop/tests/integration/run_integration.py` → **`TOTAL=30 PASS=30 FAIL=0`**（`integration-summary.txt` / `integration-run.log`）。测试使用真实 `PlantCare.exe`（默认 Windows 平台插件，`--autoconnect --log-file ...`）与独立进程 `plantcare-test-publisher.exe` 对临时 Mosquitto（`plantcare-p1-mosquitto-test`，宿主 `127.0.0.1:18883`）进行；测试 Broker 在结束后已删除。

| # | 任务书测试要求 | 结果 | 实测证据 |
|---|---|---|---|
| 1 | Qt 客户端成功连接本地 Broker | PASS | `ui-messaging.log`：`[状态] 已连接 — 已连接 · 127.0.0.1:18883`；`broker*.log` 记录 `plantcare-p1-ui-messaging` 连接与 5 次订阅 |
| 2 | Qt 客户端订阅 5 个指定 Topic 成功 | PASS | 5 条 `[订阅] 成功 filter=... grantedQos=1`（telemetry/status/heartbeat/ack/system alarm）；截图显示 `已确认订阅 5/5` |
| 3 | 外部客户端发布合法 telemetry，Qt 客户端成功接收 | PASS | 独立发布器进程发布 `PLANT_SIM_001`（simulation）、`NANO2_001`（hardware）；UI 日志出现 `[接收] telemetry ...`；`publisher-transcript.log` 记录每次 `[PUB] PUBLISHED` 与 Broker 确认状态 |
| 4 | Qt 客户端正确解析 JSON 字段 | PASS | 日志 payload 保留 `humidity/light/soil_moisture/temperature` 等字段（`soil_moisture:32.5`、`light:380`）；单元测试逐字段断言 |
| 5 | 识别 hardware 与 simulation 来源 | PASS | 日志 `source=hardware`/`source=simulation` 与 `[设备] ... 来源=...`；设备表来源列颜色区分；截图可见 `NANO2_001 hardware`、`PLANT_SIM_001 simulation` |
| 6 | 非法 JSON 被拒绝且不崩溃 | PASS | 发布截断 JSON → `[拒绝] ... 原因=JSON 格式非法: unterminated object`；程序继续处理后续消息并正常退出（exit code 0） |
| 7 | 缺少必需字段的消息被拒绝 | PASS | 删除 `seq` 的消息 → `[拒绝] ... 原因=缺少必需字段: seq`；单元测试覆盖全部 6 个必需字段 |
| 8 | 未知消息类型被安全忽略 | PASS | `msg_type="bogus"` → `[拒绝] ... 原因=不支持的消息类型: "bogus"`；不更新设备状态、不崩溃 |
| 9 | Topic 设备 ID 与消息体 device_id 不一致时拒绝 | PASS | Topic 为 `.../PLANT_SIM_001/telemetry`、消息体为 `OTHER_DEV_001` → `[拒绝] ... Topic 设备 ID 与消息体 device_id 不一致（Topic: PLANT_SIM_001，消息体: OTHER_DEV_001）` |
| 10 | Broker 断开后 Qt 客户端识别连接异常 | PASS | `ui-reconnect.log`：`[状态] 连接异常，等待重连 — 连接已断开；1000 ms 后重连`、`[错误] MQTT 错误: 传输层错误...`，随后 `正在重新连接 ...（第 1 次）` |
| 11 | Broker 恢复后能够重新连接 | PASS | `ui-reconnect.log`：`[状态] 已连接 — 重新连接成功 · 127.0.0.1:18883`，随后 5 条 `[订阅] 成功`；外部发布 `PLANT_AFTER_RECONNECT_001` telemetry 被再次接收 |
| 12 | UI 能正确显示连接状态和接收日志 | PASS | 截图 `p1-ui-mainwindow.png` 显示状态「已连接」、`已确认订阅 5/5`、设备表两行及日志区的 `[设备]`/`[发布]` 日志；`ui-messaging.log` 完整记录连接/订阅/接收/拒绝/忽略/设备日志 |

额外验证项（集成与单元测试）：
- **拒绝计数**：会话 1 共 6 条 `[拒绝]`，分别对应非法 JSON、缺少 `seq`、未知 `msg_type`、设备 ID 不一致、Topic 类型与 `msg_type` 不一致、非法 `source=cloud`；合法消息（2 telemetry、1 status、2 heartbeat、1 ack、1 alarm）全部接受。
- **旧序号不覆盖**：`PLANT_SIM_001` 在已接受 seq 3（heartbeat）后，外部发布 seq 2 的 telemetry（来源 hardware）被识别为旧序号：`[忽略] 旧序号消息 device=PLANT_SIM_001 seq=2 ≤ lastSeq=3，未更新设备状态`；最终设备行仍为 `来源=simulation 状态=在线 序号=5 原因=alarm`，未出现 hardware 或 seq 2 的状态覆盖。
- **心跳超时**：由单元测试确定性验证（5s 阈值：到点前在线，到点后超时/离线，不重复告警，新心跳恢复，再超时）。

### 5.3 证据路径

全部位于 `docs/experiments/p1-test-artifacts/`：`integration-summary.txt`、`integration-run.log`、`ui-messaging.log`、`ui-reconnect.log`、`publisher-transcript.log`、`publisher-reconnect-transcript.log`、`broker.log`、`broker-session1.log`、`broker-unit-tests.log`、`unit-tests-no-broker.txt`、`unit-tests-with-broker.txt`、`p1-ui-mainwindow.png`、`compile-logs/`、`broker-test.conf`。

---

## 6. 断线与恢复测试详情（会话 2）

时间线摘自 `p1-test-artifacts/ui-reconnect.log`（实际墙钟时间 2026-12-27）：

| 时间 | 事件 |
|---|---|
| 15:16:03.168 | `[状态] 连接中 — 正在连接 127.0.0.1:18883 ...` |
| 15:16:03.319 | `[状态] 已连接 — 已连接 · 127.0.0.1:18883` |
| 15:16:03.323–.367 | 5 个过滤器订阅成功（`grantedQos=1`） |
| 15:16:03.509 | 收到断线前心跳 `[接收] heartbeat device=PLANT_RECONNECT_001 source=simulation seq=1` |
| 约 15:16:03.7 | 测试脚本执行 `docker stop plantcare-p1-mosquitto-test`（临时 Broker 停止） |
| 15:16:03.740 | `[状态] 连接异常，等待重连 — 连接已断开；1000 ms 后重连` |
| 15:16:03.741 | `[错误] MQTT 错误: 传输层错误（Broker 不可达或连接中断）` |
| 15:16:04.743 | `[状态] 连接中 — 正在重新连接 127.0.0.1:18883（第 1 次）` |
| 约 15:16:05.2 | `docker start plantcare-p1-mosquitto-test` 恢复 Broker |
| 15:16:05.262 | `[状态] 已连接 — 重新连接成功 · 127.0.0.1:18883` |
| 15:16:05.267–.307 | 重连后 5 个过滤器再次 `[订阅] 成功` |
| 15:16:05.411 | 收到重连后外部 telemetry：`[接收] telemetry device=PLANT_AFTER_RECONNECT_001 source=simulation seq=1` |

测试结论：Broker 停止后客户端很快识别连接断开（日志时间 15:16:03.740）并进入 `Reconnecting`；按 1s 初始退避尝试重连；Broker 恢复后首次重试即重新连接成功，自动重新订阅全部 5 个 Topic 并恢复消息接收。日志中同时出现一次 `传输层错误` 说明（Qt 在断开时上报），不导致崩溃或重复连接。

---

## 7. UI 实际运行情况

- 运行方式：`PlantCare.exe --host 127.0.0.1 --port 18883 --client-id plantcare-p1-ui-messaging --autoconnect --log-file ... --screenshot ... --screenshot-delay-ms 11000 --quit-after-ms 12500`（默认 Windows QPA 平台），测试脚本自动操作外部发布器，UI 不包含任何随机数据生成。
- 主窗口启动正常（exit code 0），连接/断开按钮使能随状态切换；连接成功状态灯变绿、文字「状态：已连接」、详情 `已连接 · 127.0.0.1:18883`、订阅计数 `已确认订阅 5/5`。
- 设备基础状态表：收到合法遥测/状态/心跳后按 `device_id` 新增行并刷新，截图显示：
  - `NANO2_001`｜`hardware`（蓝）｜`在线`（绿）｜最近消息 12-26 08:01｜最近心跳 12-26 08:01｜序号 2｜`heartbeat`
  - `PLANT_SIM_001`｜`simulation`（紫）｜`在线`（绿）｜最近消息 12-26 08:01｜最近心跳 12-26 08:01｜序号 5｜`alarm`
- 消息日志区域（深色只读 `QPlainTextEdit`）按时间顺序显示连接/订阅/接收/拒绝/忽略/设备/发布日志；截图可见最新的 `[设备]` 与 `[发布]` 行，完整日志见 `ui-messaging.log`（5,254 bytes）。
- 截图：`docs/experiments/p1-test-artifacts/p1-ui-mainwindow.png`，84,532 bytes；内容已人工（本会话）打开核对，中文、控件、表格与日志均清晰可读。
- 说明：测试使用 `MainWindow::grab()` 在运行 11 秒时自动保存窗口截图；未进行人工鼠标点击（连接由 `--autoconnect` 触发，消息由独立外部发布器触发）。`--log-file` 记录完整 UI 日志（UTF-8）。
- `ui-messaging.stdout.log` / `ui-reconnect.stdout.log` 为 0 字节：程序为 Windows GUI 子系统且日志已写入 `--log-file`，属预期。

---

## 8. 执行过程中遇到的问题与处理

| 问题 | 现象 | 处理 | 结果 |
|---|---|---|---|
| 测试程序在 Git Bash 直接启动无输出且退出码 3 | 直接运行 `plantcare_unit_tests.exe -o -,txt` 无法在 MSYS 管道下获得 QtTest 文本输出 | 使用 `cmd.exe /c` 设置 PATH 与参数运行 `-o <file>,txt`，再以 `iconv -f GBK -t UTF-8` 转码为 UTF-8 日志 | 得到完整可读的 QtTest 输出；测试结果有效 |
| Qt 5.15 JSON 解析器对标量顶层的行为 | 测试原期望 `null`/字符串/数字报“顶层必须为对象”，实际 `QJsonDocument::fromJson` 先报 `illegal value`（`JSON 格式非法`） | 修正测试期望为 `JSON 格式非法`（仍为拒绝），不降低验收标准；数组 `[]` 仍走“顶层必须为对象” | 单元测试全部通过 |
| 离屏（offscreen）平台截图文字缺失 | 第一次截图 7,029 bytes，只有控件轮廓、无任何文字（offscreen 插件无字体数据库渲染） | 集成测试改用默认 Windows 平台插件（真实窗口渲染）；查看确认中文/表格/日志完整 | 截图 84,532 bytes，清晰可读 |
| Docker `--rm` 容器停止后被自动删除，无法 `docker start` | 第一次集成测试在恢复阶段报 `No such container: plantcare-p1-mosquitto-test` | 去掉 `--rm`，停止后保留容器供重启；结束时脚本 `docker rm -f` 显式清理 | 断线/恢复测试通过 |
| 集成测试旧序号断言的误判 | 初版断言将合法的 status seq=2 设备日志行误判为旧序号覆盖 | 改为检查不存在 `来源=hardware` 的 `PLANT_SIM_001` 设备行，且最后一行仍为 `来源=simulation`、`序号=5`、`原因=alarm` | 断言准确并通过；状态层另有独立单元测试严格验证 |
| 表格列宽/时间显示被省略号截断 | 截图初版中设备 ID 与时间列显示不全 | 调整列宽并缩短表格时间为 `MM-dd HH:mm`（完整 UTC 时间保留在日志中） | 最终截图各列完整显示 |
| `.gitignore` 意外忽略证据日志目录 | 最初将构建日志放在 `p1-test-artifacts/build-logs/`，被父仓库既有规则 `*build-*` 忽略 | 目录改为 `compile-logs/`、日志文件改名为 `app-make.log` 等，`git check-ignore` 确认不再忽略 | 编译日志作为证据可见（未修改 `.gitignore`） |

---

## 9. Git 状态与保护要求

### 9.1 父仓库 Git 状态（只读查询）

| 项目 | 结果 |
|---|---|
| 最近一次只读查询时间 | 2026-12-27 15:20 左右（测试与证据整理后） |
| 分支 | `main`（跟踪 `origin/main`） |
| HEAD | `9a6f3b272f0f04ea430d826f07877291d227a82b`（未变化） |
| 工作区 | 仅 `?? PlantCare/`；`git status --untracked-files=all` 列出本阶段新增的源码、配置、文档、测试证据（含 `compile-logs/`），以及原有 P0/P0-B 文件；无已跟踪文件修改（`git diff --stat` 无输出） |
| 暂存区 | 空（`git diff --cached --stat` 无输出） |
| 嵌套 Git / 子模块 | `PlantCare` 内无 `.git`、无 `.gitmodules`、无 gitlink；未执行 `git init` |
| `.gitignore` | 未修改（`git diff --quiet -- .gitignore` 退出码 0）；`desktop/build/`、`desktop/tests/build/`、`qt-mqtt-probe/build/` 被既有 `build/` 规则忽略；证据目录 `compile-logs/` 已避开忽略规则 |
| Git 写操作 | **0 次**（无 add/commit/push/merge/reset/checkout/clean，未改远程、未切分支） |

### 9.2 既有成果与 Qt 环境

- `P0-environment-and-mqtt-audit.md`（SHA-256 `250f354a...`）与 `P0-B-qt-mqtt-and-git-report.md`、`qt-mqtt-probe/` 源码保持存在且未被本阶段修改。
- Qt 安装目录只读使用（qmake/moc 等执行正常），未修改 Qt 核心组件；`Qt5Mqtt.dll` 等 P0-B 安装文件保持原样。

### 9.3 PurrWatch 状态（重要说明）

- 本阶段所有命令均未对 `A:\桌面\purrwatch` 执行写操作（仅执行过只读 `git status`/`git rev-parse`）。
- **但结束时只读检查显示 PurrWatch 工作区不再是干净状态**：分支 `feat/guobiru-n4-sensor-integration`（HEAD 仍 `5a299a0`），出现 3 个已跟踪文件被修改：

  ```text
   M frontend/src/prototype/console.js      (mtime 2026-12-27 15:12)
   M simulator/README.md                    (mtime 2026-12-27 15:13)
   M simulator/sensor_sim.py                (mtime 2026-12-27 15:10)
  ```

- 这些修改发生在 P1 执行期间（15:10–15:13），但**不是本阶段任何命令所写**：本阶段对 PurrWatch 仅做过只读查询，未使用其文件/环境/依赖，也未运行其代码。判断为其他并行工作（用户或其他会话）对该项目的正常改动。
- 按任务书“不得修改 PurrWatch”的要求，本阶段未对这些文件做任何回退、暂存、清理或干预；此处如实记录以避免误判。若需要证明 PurrWatch 原样，请以本报告记录与本会话命令（仅 `git status` 只读）为准，或由该并行工作说明其改动。

### 9.4 其他受保护资源

- `purrwatch-mosquitto` 容器：本阶段未启动/停止/删除/修改，仅通过 `docker ps -a` 只读观察到其状态变化（开始时 Up；结束时 Exited，非本阶段操作）；本阶段所有测试只使用独立名称 `plantcare-p1-mosquitto-test` 与端口 18883，并已删除。
- 未连接/烧录/操作 E53-IA1 或 Nano2 实物；未进行任何硬件操作。

---

## 10. 未完成事项与已知限制（均属 P1 范围之外或已声明）

1. **未实现业务功能**：植物档案 CRUD、养护阈值、灌溉控制业务、历史数据库、完整 UI 按 P1 边界未开发；`services/`、`database/`、`resources/` 仅预留目录。
2. **未实现真实固件与正式模拟器**：`firmware/bearpi-hm-nano2/`、`simulator/` 仅预留目录；P1 所有 MQTT 消息来自桌面端测试/外部测试发布器，**不代表真实硬件数据**，未接入真实传感器。
3. **命令/ACK/LWT 业务未实现**：P1 协议保留 `command` Topic 并拒绝入站命令；ACK 仅接收展示，未实现命令关联、去重、ACK 超时与自动灌溉；LWT 仅协议建议，桌面端未主动设置遗嘱（桌面端为消费端）且无硬件 LWT 实测。
4. **Broker 仅本地演示**：`broker/` 配置为匿名/明文/回环，不支持账号认证、TLS、ACL；默认端口 1883 在本次运行环境中被其他项目占用，README 已说明不得停止其他项目容器及端口冲突处理方式。
5. **Qt Charts 仍缺失**：P1 未使用图表，未安装 Qt Charts；后续历史曲线如使用 `QtCharts` 需先决策（自绘或授权安装）。
6. **测试范围限制**：集成测试的 Broker 停/启使用同一临时容器（非网络分区/长时间稳定性/重连风暴测试）；UI 截图与日志由自动测试参数触发，未进行人工鼠标交互测试；P1 心跳超时仅由单元测试用注入时间验证（默认 30s），未在 UI 集成中等待 30s。
7. **并发环境说明**：PurrWatch 工作区出现外部并发修改（见 9.3）；`purrwatch-mosquitto` 容器状态也被外部进程改变，均非本阶段操作。
8. **未提交 Git**：按任务书禁止 `git add/commit/push`，所有交付文件仍为父仓库未跟踪状态，需用户验收后授权提交。

---

## 11. 下一步建议（P2 规划，仅供参考；本阶段未开始）

1. 用户验收 P1 并授权后，先对当前 PlantCare 文件执行 `git add`/`commit`（由用户授权；不要添加 `PlantCare/` 整体忽略规则）。
2. P2 可在现有 `mqtt/`、`models/` 基础上扩展：
   - `database/`：SQLite（`QSqlDatabase("QSQLITE")` 已确认可用）存放设备、读数、植物档案、阈值、命令、告警与历史；
   - `services/`：植物档案管理、阈值设置、灌溉命令状态机（唯一 ID、ACK 关联、超时、去重）；
   - `simulator/`：按 `docs/mqtt-protocol.md` 实现独立模拟器（土壤湿度、水泵、灌溉执行/反馈、命令/ACK，`source=simulation`），与桌面端做端到端命令/ACK 测试；
   - `firmware/bearpi-hm-nano2/`：实现 SHT30/BH1750 真实采集、status/heartbeat/LWT，`source=hardware`；与桌面端联调（需用户授权硬件操作）；
   - UI：历史图表（如需 `QtCharts` 先决策）、告警/设备视图与更完整交互。
3. 协议变更需同步更新 `docs/mqtt-protocol.md` 与单元测试；保持硬件/模拟数据来源严格区分。

---

## 12. 验收标准核对

| 验收标准 | 状态 | 依据 |
|---|---|---|
| 工程目录建立完成 | [x] | 第 2 节目录结构；预留目录占位 |
| Qt Widgets 程序可正常编译运行 | [x] | 构建 0 error/0 warning；`PlantCare.exe` 启动退出码 0；UI 截图 |
| Qt MQTT 模块正常链接 | [x] | 链接 `libQt5Mqtt.a`；exe 导入 `Qt5Mqtt.dll`；连接/收发成功 |
| MQTT 可连接本地 Broker | [x] | 集成测试项 1；`broker.log` 连接记录 |
| 订阅和接收消息成功 | [x] | 集成测试项 2、3；5 个订阅与外部 telemetry 接收日志 |
| JSON 消息解析及字段校验成功 | [x] | 单元测试 58/59 项；集成测试项 4、5 与 6 类拒绝；`ui-messaging.log` |
| 非法消息不会导致程序崩溃 | [x] | 6 类非法消息被 `[拒绝]` 后程序继续运行并正常退出（exit 0）；单元测试覆盖 |
| 设备基础状态管理可用 | [x] | 单元测试（在线/离线/心跳超时/旧序号/多设备）；集成设备表与 `[设备]` 日志 |
| Broker 断线能够识别，恢复后能够重新连接 | [x] | 会话 2 日志：异常→重试→重新连接成功→重新订阅→恢复收消息 |
| UI 能显示连接状态和消息日志 | [x] | `p1-ui-mainwindow.png`、`ui-messaging.log`、`ui-reconnect.log` |
| 文档和测试报告完成 | [x] | `README.md`、`docs/*.md`、本报告、`docs/test-report.md` |
| PurrWatch 未被本阶段操作修改 | [x]（附注） | 本阶段仅只读查询，未写 PurrWatch；结束时工作区 3 个文件被外部并发修改，非本阶段操作（9.3 节） |
| 未发生未经授权的 Git 写操作 | [x] | 分支/HEAD 未变，暂存区空，无任何 Git 写命令 |

**最终状态：`P1_READY`**。本报告提交后停止，等待用户验收；未经明确授权，不进入 P2。

---

## 13. P1-R 修正记录（2026-12-27 追加；以上原 P1 内容与结果保留）

> **记录性质**：本节是在 P1 验收后追加的 P1-R（传感器数据语义与 MQTT 协议修正）记录。**以上第 0–12 节为原 P1 报告内容，未改写**；其中提及的 `humidity` 字段、30 项集成测试、NANO2_001 设备 ID、84,532 字节截图及 `p1-test-artifacts/` 证据均为**原 P1（首轮）历史结果**，原样保留在 `docs/experiments/p1-test-artifacts/`。**本轮 P1-R 测试结果与证据独立记录在 `docs/experiments/p1r-test-artifacts/`，不冒充原 P1 测试。**

### 13.1 修正目标与字段对应关系

| 原字段 | 新字段 | 含义 | 数据性质 / 来源 | 说明 |
|---|---|---|---|---|
| `humidity` | **`air_humidity`** | 空气相对湿度（%RH） | SHT30 实测（`source=hardware`） | 旧字段 `humidity` 在 telemetry 中出现即拒绝，不再被解析为空气湿度或土壤湿度 |
| `soil_moisture` | `soil_moisture`（保留） | **土壤湿度（%）** | 当前仅独立模拟数据（`source=simulation`） | 当前无真实土壤湿度传感器；与 `air_humidity` 完全独立 |
| `temperature` | `temperature`（不变） | 环境温度（℃） | SHT30 实测（`source=hardware`） | — |
| `light` | `light`（不变） | 环境光照强度（lx） | BH1750 实测（`source=hardware`） | — |

硬件事实：实际硬件 BearPi-HM Nano2 + E53-IA1 只有 SHT30（温度、空气相对湿度）与 BH1750（光照）实测传感器，**没有土壤湿度传感器**；水泵和灌溉执行状态目前也属于模拟功能。后续自动灌溉只能依据土壤湿度 `soil_moisture` 判断。

### 13.2 本轮代码与文档修正

| 文件 | 修正内容 |
|---|---|
| `desktop/mqtt/mqttprotocol.cpp` / `.h` | telemetry 传感器字段校验（P1-R）：① telemetry 中出现旧字段 `humidity` → 拒绝（`字段 humidity 已弃用，请使用 air_humidity（空气湿度）；soil_moisture 仅表示土壤湿度`）；② `source=hardware` 且出现 `soil_moisture` → 拒绝（`source=hardware 的遥测不允许包含 soil_moisture（当前硬件无土壤湿度传感器）`）；③ 可选字段 `temperature`（-40…125）、`air_humidity`（0…100）、`light`（0…65535）、`soil_moisture`（0…100）出现时必须为有限 JSON 数值且在范围内；缺失字段合法、不补值 |
| `desktop/models/devicestate.h`、`devicestatusmanager.cpp` | `DeviceState` 新增 `hasTemperature/temperature`、`hasAirHumidity/airHumidity`、`hasLight/light`、`hasSoilMoisture/soilMoisture`；每个被接受的 telemetry 刷新四字段（缺失字段标记不可用，不补 0、不复制其他字段）；非 telemetry 消息不改变传感器值；旧序号仍整条忽略（含传感器字段） |
| `desktop/ui/mainwindow.cpp` | 设备表扩展为 10 列：设备 ID、来源、在线状态、温度、空气湿度、光照、土壤湿度、序号、最近消息、最近类型；缺失字段统一显示 **「暂无数据」**；硬件设备土壤湿度显示「暂无数据」，不显示 0%、不用空气湿度替代；表格下方增加固定说明（SHT30/BH1750 实测、当前无真实土壤湿度传感器、土壤湿度仅来自模拟数据）；`[设备]` 日志在 telemetry 更新时追加 `传感器[温度=... 空气湿度=... 光照=... 土壤湿度=...]`；窗口副标题更新为「MQTT 通信基础（P1-R）」 |
| `desktop/tests/unit_tests/tst_mqtt.cpp` | 保留原有全部 P1 测试并更新测试数据字段；新增：硬件消息含三字段且无土壤湿度解析、硬件缺少土壤湿度仍接受（含部分字段）、模拟四字段、边界值、旧 `humidity` 三种场景拒绝、`air_humidity`/`soil_moisture`/`temperature`/`light` 非法类型/超范围 20 类数据驱动用例拒绝、硬件携带 `soil_moisture` 拒绝、`deviceTracksSensorsIndependently`（两字段独立存储、缺失置不可用、旧序号不覆盖、硬件无土壤数据）、客户端集成槽验证硬件无土壤与旧字段拒绝 |
| `desktop/tests/integration/run_integration.py` | 设备改为 P1-R 示例：硬件 `PLANT_HW_001`（seq 101，temperature 26.5 / air_humidity 65.2 / light 720，无 soil_moisture），模拟 `PLANT_SIM_001`（seq 102，四字段，air_humidity 60.0 / soil_moisture 32.5）；新增 4 类拒绝（air_humidity 类型、soil_moisture 类型、旧 humidity、硬件携带 soil_moisture）使拒绝总数 10；断言硬件传感器摘要 `土壤湿度=暂无数据`、模拟 `空气湿度=60.0 %RH` 与 `土壤湿度=32.5 %` 独立、无 `[接收]` 行包含旧键 `"humidity":`、旧序号 99.9 不覆盖状态；证据目录改为 `docs/experiments/p1r-test-artifacts/` |
| `desktop/tests/test_publisher/` | 发布器为通用命令行 MQTT 发布工具（无硬编码 JSON 字段）；P1-R 测试数据由 `run_integration.py` 通过命令行传入，源码无需改动 |
| `README.md`、`docs/mqtt-protocol.md`、`docs/architecture.md`、`docs/requirements.md`、`docs/test-report.md`、`docs/hardware-test.md`、`docs/ai-usage.md` | 统一字段语义与文档：`air_humidity` 与 `soil_moisture` 独立；SHT30 测环境温度与空气相对湿度、BH1750 测环境光照；当前无真实土壤湿度传感器，土壤湿度为独立模拟数据；自动灌溉未来只能依据 `soil_moisture`；实测/模拟来源必须区分；缺失显示「暂无数据」；测试报告区分 P1-R 当前结果与原 P1 历史结果 |

### 13.3 P1-R 测试结果（2026-12-27，本轮）

| 测试集 | P1-R 结果 | 证据（`docs/experiments/p1r-test-artifacts/`） |
|---|---|---|
| 桌面端构建 | qmake 退出码 0；make 退出码 0；**0 error / 0 warning**；`PlantCare.exe` 171,008 bytes | `compile-logs/app-qmake.log`、`app-make.log` |
| 单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped**（客户端集成槽跳过） | `unit-tests-no-broker.txt` |
| 单元测试（带临时 Broker） | **87 passed, 0 failed, 0 skipped**（391 ms） | `unit-tests-with-broker.txt` |
| 集成回归测试（真实 `PlantCare.exe` + 独立外部发布器 + 临时 Mosquitto 127.0.0.1:18883） | **37 项检查全部 PASS（TOTAL=37 PASS=37 FAIL=0）** | `integration-summary.txt`、`integration-run.log` |
| UI 截图 | `p1-ui-mainwindow.png`（113,808 bytes，1240×840）：`PLANT_HW_001`｜hardware｜在线｜26.5 ℃｜65.2 %RH｜720 lx｜土壤湿度 **暂无数据**｜102｜heartbeat；`PLANT_SIM_001`｜simulation｜在线｜25.0 ℃｜60.0 %RH｜500 lx｜土壤湿度 **32.5 %**｜106｜alarm；表下说明与日志可见 | `p1r-test-artifacts/p1-ui-mainwindow.png` |

P1-R 测试要求对应结果：

1. 硬件消息含 `temperature`/`air_humidity`/`light` 正常解析：PASS（`parsesTelemetryHardware`；集成 `[接收] telemetry device=PLANT_HW_001 source=hardware seq=101 timestamp=1798272000 payload={"air_humidity":65.2,"light":720,"temperature":26.5}`）。
2. 硬件消息缺少 `soil_moisture` 正常接受：PASS（`acceptsHardwareTelemetryWithoutSoilMoisture`；集成 `PLANT_HW_001` 被接受且不被拒绝）。
3. 模拟消息含四字段正常解析：PASS（`acceptsSimulationTelemetryWithAllFourFields`；集成 `PLANT_SIM_001` 四字段接收成功）。
4. `air_humidity` 与 `soil_moisture` 分别保存、不混淆：PASS（`parsesTelemetrySimulation` 60.0 vs 32.5；`deviceTracksSensorsIndependently`；集成摘要 `空气湿度=60.0 %RH ... 土壤湿度=32.5 %`；硬件 `空气湿度=65.2 %RH ... 土壤湿度=暂无数据`）。
5. 非法类型的 `air_humidity` 被拒绝：PASS（单元字符串/布尔/null/对象/超范围；集成 `payload.air_humidity 必须为数值`）。
6. 非法类型的 `soil_moisture` 被拒绝：PASS（单元字符串/布尔/null/数组/超范围；集成 `payload.soil_moisture 必须为数值`）。
7. 旧字段 `humidity` 不再被误认为土壤湿度：PASS（单元 `rejectsDeprecatedHumidityField` 三种场景均拒绝且不返回 soil_moisture；集成 `[拒绝] ... 字段 humidity 已弃用...`；所有 `[接收]` 行均不含 `"humidity":`）。
8. UI 区分实测环境数据与模拟土壤湿度：PASS（截图与 `[设备]` 日志；硬件土壤湿度「暂无数据」，未显示 0% 或 65.2%）。
9. 原 P1 MQTT 通信回归通过：PASS（连接、5 订阅、QoS1 发布/接收、原有 6 类非法消息拒绝、旧序号忽略、Broker 停止→异常→重试→恢复→重新订阅→恢复收消息均在 37 项集成检查中通过；单元测试覆盖相应协议/状态逻辑）。

新增/调整的协议校验边界（单元测试数据驱动）：`temperature` -40/125 及 125.1/-40.1、`air_humidity` 0/100 及 -0.1/100.1、`light` 0/65535 及 -1/65536、`soil_moisture` 0/100 及 -1/100.1；字符串/布尔/null/数组/对象类型均按“必须为数值”拒绝；硬件携带 `soil_moisture` 一律拒绝；模拟缺少 `soil_moisture` 合法且不补值。

### 13.4 P1-R 与原 P1 的边界

- 原 P1 证据（`p1-test-artifacts/`，含旧 `humidity` 字段的日志与 30 项检查汇总）**未修改、未覆盖**；原 P1 报告第 0–12 节保持原文，仅在本节追加记录。
- P1-R 的 86/87 项单元测试与 37 项集成检查全部记录在 `p1r-test-artifacts/` 与 `docs/test-report.md` 的 P1-R 部分；未将本轮结果冒充原 P1 测试结果。
- 原有 P0、P0-B 历史报告未修改（SHA-256 前缀分别为 `250f354a47cca00a`、`4ce5cb79b9274c2e`，与 P1 开始时一致）。

### 13.5 P1-R Git 与保护状态

- 分支 `main`，HEAD `9a6f3b272f0f04ea430d826f07877291d227a82b` 未变；暂存区为空；无已跟踪文件修改；仅 `?? PlantCare/` 未跟踪文件（P1-R 后共 80 项，含本阶段新增 `p1r-test-artifacts/`）；未执行任何 Git 写操作。
- 未修改 `A:\桌面\purrwatch`；P1-R 结束只读检查其工作区为干净（`git status --porcelain` 行数 0，分支 `feat/guobiru-n4-sensor-integration`）。P1 报告中提到的期间外部并发修改已被外部处理，本阶段未介入。
- 未修改 Qt 安装目录、Broker 配置、P0/P0-B 报告、原 P1 证据；测试临时容器 `plantcare-p1-mosquitto-test` 与数据目录已清理，未触碰其他项目容器。

### 13.6 P1-R 遗留事项

- 真实土壤湿度传感器仍不存在：硬件设备土壤湿度只显示「暂无数据」；模拟设备可提供 `soil_moisture`。真实硬件/固件/正式模拟器/自动灌溉逻辑仍属后续阶段。
- 旧 P1 证据中的 `humidity` 仅作为历史留档，不代表当前协议；当前协议与文档统一使用 `air_humidity` 与 `soil_moisture`。
- 传感器范围校验仅用于协议健壮性，不代表传感器已标定或计量级精度。

**P1-R 最终状态：`P1_R_READY`**（等待用户验收；不进入 P2，不执行 Git 提交）。
