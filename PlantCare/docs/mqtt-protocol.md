# PlantCare MQTT 协议（v1 + P1-R 传感器语义修正）

本文件记录当前生效的 Topic、JSON 信封、消息类型、传感器字段语义、校验规则与 QoS 建议。实现源码：`desktop/mqtt/mqttmessage.*`、`desktop/mqtt/mqttprotocol.*`、`desktop/models/devicestatusmanager.*`。

> **P1-R 修正**：原字段 `humidity` 含义不明确，已统一改为 **`air_humidity`**（空气相对湿度）；`soil_moisture` 保留并**只表示土壤湿度**。旧字段 `humidity` 在 telemetry 中不再接受。当前硬件（BearPi-HM Nano2 + E53-IA1）没有真实土壤湿度传感器，硬件遥测不得包含 `soil_moisture`；土壤湿度仅由独立模拟数据提供（`source=simulation`）。

## 1. Topic

统一前缀：`plantcare/v1/`。

| 用途 | Topic | 方向（目标） | 生产者 | 桌面端是否订阅 |
|---|---|---|---|---|
| 遥测 | `plantcare/v1/device/{device_id}/telemetry` | 设备/模拟器 → 桌面端 | 硬件 `PLANT_HW_*`（temperature/air_humidity/light）；模拟器（可含 soil_moisture） | 是（`plantcare/v1/device/+/telemetry`） |
| 设备状态 | `plantcare/v1/device/{device_id}/status` | 设备 → 桌面端 | 硬件/模拟器（online/offline；硬件 LWT 后续） | 是（`plantcare/v1/device/+/status`） |
| 心跳 | `plantcare/v1/device/{device_id}/heartbeat` | 设备 → 桌面端 | 硬件/模拟器 | 是（`plantcare/v1/device/+/heartbeat`） |
| 命令 | `plantcare/v1/device/{device_id}/command` | 桌面端 → 模拟器（后续） | 桌面端（后续） | 否（P1/P1-R 保留 Topic，不订阅、不接受入站 command） |
| ACK | `plantcare/v1/device/{device_id}/ack` | 模拟器/设备 → 桌面端 | 模拟器（后续） | 是（`plantcare/v1/device/+/ack`） |
| 系统告警 | `plantcare/v1/system/alarm` | 后续定义 | 后续定义 | 是（精确订阅） |

桌面端启动时登记并订阅的 5 个过滤器（QoS 1）：

```text
plantcare/v1/device/+/telemetry
plantcare/v1/device/+/status
plantcare/v1/device/+/heartbeat
plantcare/v1/device/+/ack
plantcare/v1/system/alarm
```

Topic 约束：

- `{device_id}` 满足 `^[A-Za-z0-9][A-Za-z0-9_.-]{0,63}$`，不能包含 `/`、`+`、`#`、空格。
- 设备类 Topic 必须恰好为 `plantcare/v1/device/{device_id}/{suffix}`，`suffix ∈ {telemetry, status, heartbeat, command, ack}`；`alarm` 只允许通过 `plantcare/v1/system/alarm`。
- 系统告警 Topic 无设备段，不做 Topic 设备段与消息体 `device_id` 比对，但消息体 `device_id` 仍须合法。

## 2. 统一 JSON 信封

```json
{
  "device_id": "PLANT_SIM_001",
  "msg_type": "telemetry",
  "timestamp": 1798272000,
  "seq": 102,
  "source": "simulation",
  "payload": {
    "temperature": 25.0,
    "air_humidity": 60.0,
    "light": 500,
    "soil_moisture": 32.5
  }
}
```

### 2.1 顶层字段

| 字段 | 必填 | 类型 | 校验规则 |
|---|---|---|---|
| `device_id` | 是 | string | 正则 `^[A-Za-z0-9][A-Za-z0-9_.-]{0,63}$`；不合法拒绝 |
| `msg_type` | 是 | string | 仅 `telemetry`、`status`、`heartbeat`、`ack`、`alarm`；其他值（含 `command`）拒绝并记录「不支持的消息类型」 |
| `timestamp` | 是 | number（整数） | Unix epoch **秒**；整数；范围 `0 … 253402300799`；字符串/浮点/布尔/负数/毫秒值拒绝 |
| `seq` | 是 | number（整数） | 非负整数，范围 `0 … 9007199254740991`（2^53-1）；同一 `device_id` 内应单调递增；旧序号/重复序号不更新设备状态 |
| `source` | 是 | string | 仅 `hardware` 或 `simulation`；其他值拒绝。`hardware`=实测环境数据，`simulation`=模拟数据 |
| `payload` | 是 | object | 必须是 JSON 对象；数组/字符串/数字/null 拒绝 |

- 缺失任一必需字段 → 拒绝，错误 `缺少必需字段: <字段名>`。
- 顶层必须是 JSON 对象；Qt 5.15 JSON 解析器对空内容/截断/尾随字符/标量顶层（`null`、字符串、数字）报 `JSON 格式非法`，对 `[]` 报 `JSON 顶层必须为对象`。
- 未定义的额外顶层字段当前忽略；额外 payload 字段除下文明确的弃用/禁止规则外当前忽略。

### 2.2 Topic 与消息体一致性

1. `plantcare/v1/system/alarm`：`msg_type` 必须为 `alarm`；不做 Topic 设备段交叉校验。
2. 设备类 Topic：
   - 格式必须为 `/device/{topic_device_id}/{suffix}` 两段；`topic_device_id` 必须合法；
   - `suffix == command` → 拒绝（`command 为下行 Topic，P1 客户端不接受入站命令`）；
   - `suffix` 必须属于 `telemetry/status/heartbeat/ack`；
   - `suffix` 必须等于 `msg_type`，否则拒绝（`Topic 消息类型与 msg_type 不一致`）；
   - `topic_device_id` 必须等于消息体 `device_id`，否则拒绝（`Topic 设备 ID 与消息体 device_id 不一致`）。
3. 其他 Topic → 拒绝。

### 2.3 类型相关校验

| 消息类型 | 强制的 Payload 校验 |
|---|---|
| `telemetry` | P1-R：拒绝旧字段 `humidity`；`source=hardware` 禁止出现 `soil_moisture`；可选传感器字段 `temperature`/`air_humidity`/`light`/`soil_moisture` 若出现必须为有限数值且在允许范围内（见第 3 节） |
| `status` | `payload.online` 必须存在且为 JSON 布尔值 |
| `heartbeat` | 无额外必填字段 |
| `ack` | 无额外必填字段（约定 `payload.command_id` / `payload.result`，后续实现关联与超时） |
| `alarm` | 无额外必填字段；仅允许系统告警 Topic（约定 `payload.level` / `payload.message`） |

## 3. 传感器字段语义与校验（P1-R）

### 3.1 字段定义

| 字段 | 含义 | 单位 | 数据性质 / 来源 | 是否允许出现在硬件遥测 | 允许范围（出现时） |
|---|---|---|---|---|---|
| `temperature` | 环境温度 | ℃ | SHT30 实测（`hardware`） | 是 | `-40 … 125`（数值） |
| `air_humidity` | 空气相对湿度 | %RH | SHT30 实测（`hardware`） | 是 | `0 … 100`（数值） |
| `light` | 环境光照强度 | lx | BH1750 实测（`hardware`） | 是 | `0 … 65535`（数值） |
| `soil_moisture` | **土壤湿度** | % | 当前仅独立模拟数据（`simulation`）；**无真实土壤湿度传感器** | **否（出现即拒绝）** | `0 … 100`（数值） |

规则：

- `air_humidity` 与 `soil_moisture` 是两个**完全独立**的字段：不能互相替代、不能相互换算，也不能用 `air_humidity` 的数值填充 `soil_moisture`。
- telemetry 的传感器字段均为**可选**（不对所有字段一刀切设为必填）；缺失字段表示“无数据”，不得由解析器/模型自行补 0 或补其他字段值。
- **硬件消息**（`source=hardware`）：允许 `temperature` / `air_humidity` / `light`（可只包含其中一部分），**缺少 `soil_moisture` 完全合法**；若包含 `soil_moisture`（无论值是否合法）一律拒绝，错误为 `source=hardware 的遥测不允许包含 soil_moisture（当前硬件无土壤湿度传感器）`。
- **模拟消息**（`source=simulation`）：可以提供全部四个字段（环境数据 + 土壤湿度）；`soil_moisture` 可选，但一旦出现必须是 `0 … 100` 的有限数值。模拟环境数据仍标记 `source=simulation`，不得冒充 `hardware`。
- 字段一旦出现在 payload 中（键存在），必须为 JSON 数值（不接受字符串、布尔、`null`、数组、对象），且为有限数值并在允许范围内：
  - 类型错误：`payload.<field> 必须为数值`；
  - 超范围：`payload.<field> 超出允许范围 [min, max]`。
- **旧字段 `humidity`**：已弃用。telemetry payload 中只要出现 `humidity`（无论是否同时提供 `air_humidity`）即拒绝，错误以 `字段 humidity 已弃用，请使用 air_humidity（空气湿度）；soil_moisture 仅表示土壤湿度` 开头。旧字段不会被当作 `air_humidity` 或 `soil_moisture` 解析。
- P1-R 不校验环境传感器物理精度/标定，仅校验协议类型与上述范围。

### 3.2 硬件设备消息示例（`PLANT_HW_001`）

```json
{
  "device_id": "PLANT_HW_001",
  "msg_type": "telemetry",
  "timestamp": 1798272000,
  "seq": 101,
  "source": "hardware",
  "payload": {
    "temperature": 26.5,
    "air_humidity": 65.2,
    "light": 720
  }
}
```

- 硬件消息不得包含 `soil_moisture` 字段（上例中不存在该字段）。
- 桌面端收到后显示：来源 `hardware`；温度 `26.5 ℃`；空气湿度 `65.2 %RH`；光照 `720 lx`；土壤湿度 **`暂无数据`**（不是 `0 %`，也不是 `65.2 %`）。

### 3.3 模拟设备消息示例（`PLANT_SIM_001`）

```json
{
  "device_id": "PLANT_SIM_001",
  "msg_type": "telemetry",
  "timestamp": 1798272000,
  "seq": 102,
  "source": "simulation",
  "payload": {
    "temperature": 25.0,
    "air_humidity": 60.0,
    "light": 500,
    "soil_moisture": 32.5
  }
}
```

- 桌面端收到后显示：来源 `simulation`；温度 `25.0 ℃`；空气湿度 `60.0 %RH`；光照 `500 lx`；土壤湿度 `32.5 %`（与空气湿度 `60.0 %RH` 独立保存/显示）。
- 后续自动灌溉**只能依据 `soil_moisture`（土壤湿度）判断**，不得依据 `air_humidity`；P1-R 不开发自动灌溉逻辑。

## 4. 其它消息类型约定

### 4.1 status

```json
{
  "device_id": "PLANT_SIM_001",
  "msg_type": "status",
  "timestamp": 1798272065,
  "seq": 103,
  "source": "simulation",
  "payload": { "online": true }
}
```

- `online=true` 置在线；`online=false` 置离线并清除心跳超时标记。
- 后续硬件 LWT 建议使用同一 status Topic（QoS 1 + retain），遗嘱内容为 `online:false` 的同格式消息。

### 4.2 heartbeat

```json
{
  "device_id": "PLANT_SIM_001",
  "msg_type": "heartbeat",
  "timestamp": 1798272070,
  "seq": 104,
  "source": "simulation",
  "payload": { "uptime_s": 120 }
}
```

- 心跳到达记录消息时间与本机接收时间、置在线、清除超时；建议周期 10s，桌面端超时阈值默认 30s（`--heartbeat-timeout` 可调，`QTimer` 每 1s 检查）。

### 4.3 ack

```json
{
  "device_id": "PLANT_SIM_001",
  "msg_type": "ack",
  "timestamp": 1798272089,
  "seq": 105,
  "source": "simulation",
  "payload": { "command_id": "cmd-0001", "result": "accepted" }
}
```

- P1-R 仅接收并展示；`command_id` 关联、去重、超时判定在后续阶段实现。

### 4.4 alarm

仅 `plantcare/v1/system/alarm`：

```json
{
  "device_id": "PLANT_SIM_001",
  "msg_type": "alarm",
  "timestamp": 1798272090,
  "seq": 106,
  "source": "simulation",
  "payload": { "level": "warning", "message": "soil moisture low" }
}
```

## 5. QoS 与 Retain 建议

| Topic | 发布 QoS | Retain | 订阅 QoS（桌面端） | 说明 |
|---|---|---|---|---|
| `.../telemetry` | 1 | 否 | 1 | 遥测可靠传输 |
| `.../status` | 1 | 是 | 1 | 保留最新在线状态；LWT 同 QoS 1 + retain |
| `.../heartbeat` | 1 | 建议否 | 1 | 周期心跳 |
| `.../command` | 1 | 否 | 后续订阅 | 后续下发；唯一 command_id、超时 |
| `.../ack` | 1 | 否 | 1 | 与命令 ID 关联 |
| `plantcare/v1/system/alarm` | 1 | 视后续需求 | 1 | P1-R 仅接收 |

桌面端不发布业务消息；`MqttClient::publish()` 已实现并通过测试，但 UI 无发布入口。

## 6. 桌面端处理规则

1. **解析与丢弃**：解析失败（非法 JSON、缺字段、类型错、未知类型、设备 ID 非法、Topic/消息体不一致、旧 `humidity`、非法传感器字段、硬件含 `soil_moisture` 等）只记录 `[拒绝]` 日志并丢弃，程序继续运行。
2. **设备状态**（`DeviceStatusManager`）：
   - 每个设备状态额外保存最新遥测的传感器字段及独立的存在标志：`hasTemperature/temperature`、`hasAirHumidity/airHumidity`、`hasLight/light`、`hasSoilMoisture/soilMoisture`。
   - 被接受的 telemetry：用本条消息刷新四个字段（消息里缺失的字段标记为不可用），**不推断、不补 0、不交叉填充**；`air_humidity` 与 `soil_moisture` 分开存储。
   - status/heartbeat/ack/alarm：不改变传感器字段；心跳/状态仍按 P1 规则更新在线状态。
   - 旧序号/重复序号（`seq <= lastSeq`）：整条消息忽略（包括传感器字段、来源、在线状态均不更新）。
   - 心跳超时：在线且已有心跳的设备超过阈值未收到新心跳 → 标记「超时」并离线；新心跳恢复；`QTimer` 每 1s 检查，不阻塞 UI。
3. **UI 展示**：
   - 表格列：设备 ID、来源、在线状态、温度、空气湿度、光照、土壤湿度、序号、最近消息、最近类型；
   - 缺失传感器字段统一显示 **「暂无数据」**；硬件设备（无 `soil_moisture`）的土壤湿度显示「暂无数据」，不显示 `0 %`，不使用空气湿度代替；
   - 日志 `[接收]` 打印原始 payload 字段；`[设备]` 在 telemetry 更新时追加 `传感器[温度=... 空气湿度=... 光照=... 土壤湿度=...]` 摘要；
   - 表格下方固定说明：SHT30 实测环境温湿度、BH1750 实测光照、当前无真实土壤湿度传感器、土壤湿度仅来自独立模拟数据、缺失字段显示「暂无数据」。

## 7. 安全与限制（P1-R）

- 本地课程开发：`broker/` 为回环地址、匿名、明文，无 TLS/认证/ACL；不得直接暴露公网。
- 协议不验证数据发布者身份（任何能连接 Broker 的客户端均可发布）；后续接真实设备需增加认证/ACL 与设备授权。
- 传感器范围校验仅用于协议健壮性，不代表传感器已标定或计量级精度。
- LWT、命令/ACK 业务、自动灌溉逻辑尚未在桌面端实现。
- 历史 P1 测试日志（`docs/experiments/p1-test-artifacts/`）使用旧字段 `humidity`，仅作原始证据留档；当前有效测试证据见 `docs/experiments/p1r-test-artifacts/`。
