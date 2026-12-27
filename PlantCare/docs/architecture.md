# PlantCare 系统架构（P1 / P1-R）

## 1. 总体关系

```text
                    +------------------------------------------------------+
                    |                 PlantCare Desktop                    |
                    |     Qt 5.15.2 / C++ / Qt Widgets / Qt MQTT           |
                    |                                                      |
                    |  ui/MainWindow                                       |
                    |     │ 信号槽（状态/日志/设备状态与最新遥测）            |
                    |     ├── mqtt/MqttClient（QMqttClient 封装）           |
                    |     │      └── mqtt/MqttProtocol（信封+传感器字段校验）|
                    |     └── models/DeviceStatusManager                   |
                    |            └── DeviceState + 最新遥测传感器字段        |
                    +----------------──────┬───────────────────────────────+
                                           │ MQTT over TCP（异步，非阻塞）
                                           ▼
                           +----------------------------------+
                           |        Mosquitto Broker          |
                           |   plantcare/v1/# Topic 路由       |
                           +───────┬──────────────────┬───────+
                                   │                  │
                   plantcare/v1/device/{id}/...       │
                    ┌──────────────┴────────┐         │
                    ▼                       ▼         ▼
      +-----------------------------+   +-----------------------------+
      | BearPi-HM Nano2 + E53-IA1   |   | PlantCare Simulator         |
      | （真实设备；当前阶段未实现）  |   | （独立模拟程序；未实现）      |
      | source = hardware           |   | source = simulation         |
      | SHT30：temperature、         |   | temperature / air_humidity /|
      |        air_humidity          |   | light / soil_moisture       |
      | BH1750：light                |   | 水泵状态、灌溉执行与反馈      |
      | 无土壤湿度传感器 → 不发布     |   | 命令接收/ACK（后续）         |
      | soil_moisture               |   |                             |
      | status / heartbeat / LWT    |   |                             |
      +-----------------------------+   +-----------------------------+
```

- **桌面端**：唯一与用户交互的客户端，也是 MQTT 消费端；不直接采集传感器，不直接控制硬件。
- **MQTT 通信层**：`desktop/mqtt/`，封装 `QMqttClient` 与协议校验；负责连接、重连、订阅、发布、收发与错误通知，不涉及界面控件。
- **Broker**：Mosquitto，所有消息经 Broker 路由；桌面端与设备/模拟器之间没有点对点连接。
- **真实设备（Nano2 + E53-IA1）**：接入后只发布真实硬件数据（`source=hardware`）：`temperature`（SHT30 环境温度）、`air_humidity`（SHT30 空气相对湿度）、`light`（BH1750 环境光照）；**没有真实土壤湿度传感器，不发布也不得伪造 `soil_moisture`**。设备在线状态由 Nano2 的真实 MQTT 连接状态决定（status/heartbeat/LWT）。当前阶段未实现固件。
- **模拟设备**：独立程序，负责土壤湿度（`soil_moisture`）模拟、水泵状态模拟、灌溉执行与反馈模拟（`source=simulation`），可同时提供环境数据与土壤湿度四字段；后续实现命令接收与 ACK。当前阶段未实现正式模拟器。
- **数据来源边界**：通过 Topic 中的 `device_id` 与消息体 `source`（`hardware` / `simulation`）区分；`air_humidity`（空气相对湿度）与 `soil_moisture`（土壤湿度）是**独立字段**，不得互相替代或用空气湿度填充土壤湿度。桌面端分别展示来源与各传感器数据，不得把模拟数据标为硬件数据，也不得用模拟器心跳替代 Nano2 在线状态。自动灌溉未来只能依据土壤湿度 `soil_moisture` 判断。

## 2. 桌面端内部分层

| 层 / 模块 | 文件 | 职责 | 依赖规则 |
|---|---|---|---|
| 启动入口 | `desktop/main.cpp` | 创建 `QApplication`、解析命令行（Broker 参数/测试辅助选项）、显示主窗口 | 仅依赖 `ui/MainWindow` 与 Qt |
| 界面层 UI | `desktop/ui/mainwindow.h/.cpp` | 连接参数输入、连接/断开按钮、状态灯与文字、订阅计数、设备状态与最新遥测表、说明文字、消息日志、可选日志文件 | **不直接调用 `QMqttClient` 或解析 JSON**；只通过 `MqttClient`/`DeviceStatusManager` 的信号与公开方法协作 |
| MQTT 通信层 | `desktop/mqtt/mqttclient.h/.cpp` | 保存 Broker 配置；异步连接/断开；重连退避（`QTimer`，1s→2s→4s→5s 上限）；订阅列表保持与重连后重新订阅；发布接口；错误映射；将入站消息交给协议层 | 只依赖 Qt MQTT/Core 与 `MqttProtocol`，不引用任何 UI 控件 |
| 协议层 | `desktop/mqtt/mqttmessage.h/.cpp`、`mqttprotocol.h/.cpp` | 消息类型/来源枚举；Topic 与默认订阅过滤器；JSON 信封解析、字段类型/范围/枚举校验、Topic 一致性校验；**P1-R：telemetry 传感器字段校验**（`temperature`、`air_humidity`、`light`、`soil_moisture`，旧字段 `humidity` 拒绝，硬件禁止 `soil_moisture`） | 纯函数式、无网络/UI 依赖，可独立单元测试 |
| 设备状态模型 | `desktop/models/devicestate.h`、`devicestatusmanager.h/.cpp` | 按 `device_id` 维护来源、在线状态、最近消息/心跳时间、序号、最近类型；**P1-R：最新遥测传感器字段及各自的存在标志**；心跳超时 `QTimer`（1s 周期、默认 30s）；旧/重复序号过滤 | 只依赖解析后的 `MqttMessage`；不访问网络或 UI |
| 预留层 | `desktop/services/`、`desktop/database/`、`desktop/resources/` | 后续植物业务、SQLite、资源；P1/P1-R 仅保留目录 | 后续阶段实现 |

### 2.1 信号槽数据流

```text
QMqttClient::connected / disconnected / errorChanged / stateChanged
        │
        ▼
MqttClient  ── connectionStateChanged(state, detail) ──►  MainWindow（状态灯、状态文字、按钮使能、日志）
MqttClient  ── subscribed(filter, qos) ────────────────►  MainWindow（订阅计数、日志）
QMqttClient::messageReceived(payload, topic)
        │
        ▼
MqttProtocol::parseMessage(topic, payload)
        ├─ ok    ── messageParsed(MqttMessage) ──► MainWindow：日志「接收」+ DeviceStatusManager::applyMessage
        │                                                ├─ 接受：更新在线/心跳/序号/来源/传感器字段 ─► 表格 + 日志「设备」
        │                                                └─ 旧序号：staleMessageIgnored ─► 日志「忽略」
        └─ error ── messageRejected(topic, payload, error) ─► MainWindow：日志「拒绝」
```

- 所有网络行为与重连等待均由 Qt 事件循环/QTimer 驱动，**UI 线程没有任何阻塞等待**。
- UI 收到的都是已解析/已判定的事件；非法 JSON、非法传感器字段或旧字段 `humidity` 不会进入设备状态层。

## 3. MQTT 连接生命周期

1. 用户点击「连接」（或 `--autoconnect`）→ `MainWindow` 读取 host/port/clientId → `MqttClient::connectToBroker()`。
2. `MqttClient` 配置 `QMqttClient`（MQTT 3.1.1、clean session、keepalive 30s）并调用 `connectToHost()`；6s 连接超时定时器触发 `连接超时`。
3. 连接成功：状态 `Connected`，按已登记过滤器的顺序发起 5 个 QoS 1 订阅；每个 `QMqttSubscription::stateChanged == Subscribed` 发出 `subscribed`。
4. 连接失败/断开：若用户仍期望连接，进入 `Reconnecting`，以 1s、2s、4s、5s（上限）退避定时重连；成功后标记「重新连接成功」并重新订阅全部所需 Topic。
5. 用户点击「断开」：取消自动重连并断开；状态回到 `Disconnected`。
6. 入站消息均由 `MqttClient::handleIncoming()` 调用 `MqttProtocol::parseMessage()`；解析失败仅发出 `messageRejected` 并记录，不抛出、不崩溃。

## 4. 设备状态与最新遥测规则（含 P1-R）

- 设备键：`device_id`（来自消息体；与设备类 Topic 中设备段一致）。
- 状态字段：来源 `source`、在线标志、最近消息时间/接收时间、最近心跳时间/接收时间、最近序号、最近消息类型、心跳超时标志。
- 序号规则：同一设备仅接受 `seq > lastSeq` 的消息用于状态更新；`seq <= lastSeq`（旧序号或重复）记为 `[忽略]`，不修改任何字段（包括传感器字段）。设备首个消息可为 `seq=0`。
- 在线规则：
  - `status`：按 `payload.online`（必须为布尔）设置在线/离线；
  - `heartbeat`：记录心跳接收时间，标记在线并清除超时；
  - `telemetry` / `ack` / `alarm`：不改变在线/心跳状态；
  - 心跳超时：对「在线且已有心跳」的设备，若本地接收时间距最近心跳 ≥ 阈值（默认 30s，`QTimer` 每 1s 检查），标记 `heartbeatTimedOut` 并置离线；新心跳可恢复。超时判定使用本机接收时间。
- **传感器字段（P1-R）**：`DeviceState` 维护 `hasTemperature/temperature`、`hasAirHumidity/airHumidity`、`hasLight/light`、`hasSoilMoisture/soilMoisture`。
  - 被接受的 `telemetry` 用本条消息刷新四个字段；消息中缺失的字段标记为不可用（UI「暂无数据」），不补 0、不沿用旧值、不复制其他字段。
  - `status` / `heartbeat` / `ack` / `alarm` 不修改传感器字段。
  - `air_humidity`（空气相对湿度）与 `soil_moisture`（土壤湿度）独立存储与显示；硬件遥测不含 `soil_moisture` → 硬件设备土壤湿度恒为「暂无数据」。
- 来源规则：设备状态中的 `source` 取最近一次被接受消息的来源；`hardware` 与 `simulation` 在日志与表格中明确区分。
- UI 展示：设备表列为 设备 ID、来源、在线状态、温度、空气湿度、光照、土壤湿度、序号、最近消息、最近类型；表下固定说明 SHT30/BH1750 实测环境数据、当前无真实土壤湿度传感器、土壤湿度仅来自模拟数据、缺失字段显示「暂无数据」。
- 详细协议规则见 `docs/mqtt-protocol.md`。

## 5. Broker 与部署关系（本地开发）

- `broker/mosquitto.conf`：本机 Mosquitto 使用，`listener 1883 127.0.0.1`、匿名、无持久化——仅本机回环。
- `broker/mosquitto.docker.conf`：Docker 容器内使用，容器内监听 `0.0.0.0:1883`，启动时必须 `-p 127.0.0.1:1883:1883` 只发布到宿主回环；不配置公网访问。
- 自动化测试使用独立临时容器 `plantcare-p1-mosquitto-test`（端口 18883、独立数据目录），测试后清理；不触碰其他项目容器（当前宿主机 1883 端口可能被其他项目占用）。

## 6. 后续扩展点（P2+，不在 P1/P1-R）

- `services/`：植物档案、阈值计算、灌溉命令状态机（命令唯一 ID、ACK 关联、超时、去重）；自动灌溉只依据 `soil_moisture`。
- `database/`：SQLite 保存读数、设备、命令、告警与历史；存储时需保留 `source` 与传感器字段独立语义。
- `simulator/`：按相同协议发布 `source=simulation` 的 `soil_moisture`、水泵状态、灌溉反馈，并处理命令/ACK。
- `firmware/bearpi-hm-nano2/`：SHT30（`temperature`、`air_humidity`）/BH1750（`light`）采集、Wi-Fi/MQTT、status/heartbeat/LWT，`source=hardware`；不发布 `soil_moisture`。
- 桌面端后续会订阅/发布 `command`（当前保留 Topic，协议解析暂不接受入站 command）。
