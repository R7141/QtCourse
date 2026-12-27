# PlantCare 需求说明（P1 / P1-R 范围）

## 1. 项目目标

PlantCare 是基于 Qt 5.15 的智能植物养护与自动灌溉系统，采用“半实物 + 半模拟”方案：真实 BearPi-HM Nano2 + E53-IA1 负责环境数据采集与 MQTT 上报，独立模拟程序负责土壤湿度、水泵状态与灌溉执行反馈，桌面端统一接收、校验、展示并维护基础设备状态。

## 2. 系统组成与职责

| 模块 | 技术方案 | 职责 |
|---|---|---|
| 桌面端 Desktop | Qt 5.15.2 + C++ + Qt Widgets + Qt MQTT | MQTT 通信、协议解析、设备基础状态与最新遥测、消息日志；后续扩展植物管理、阈值、灌溉控制、历史查询 |
| 固件 Firmware | BearPi-HM Nano2 + E53-IA1 + OpenHarmony | SHT30 采集环境温度与空气相对湿度、BH1750 采集环境光照、Wi-Fi 连接、MQTT 遥测/状态/心跳上报；当前阶段未实现 |
| 模拟器 Simulator | 独立模拟程序 | 土壤湿度模拟、水泵状态模拟、灌溉执行模拟、命令接收与 ACK；当前阶段未实现 |
| Broker | Mosquitto | MQTT 消息路由；本地开发配置 |
| 文档 Docs | Markdown | 需求、架构、协议、硬件测试、测试报告与实验记录 |

## 3. 数据真实性与传感器语义（P1-R 确定）

### 3.1 硬件事实

实际硬件为 BearPi-HM Nano2 + E53-IA1：

| 传感器 | 测量内容 | 数据性质 | 协议字段 |
|---|---|---|---|
| SHT30 | 环境温度 | 实测（`source=hardware`） | `temperature`（℃） |
| SHT30 | 空气相对湿度 | 实测（`source=hardware`） | `air_humidity`（%RH） |
| BH1750 | 环境光照强度 | 实测（`source=hardware`） | `light`（lx） |
| 无土壤湿度传感器 | 土壤湿度 | **暂时模拟**（`source=simulation`） | `soil_moisture`（%） |

- 水泵状态、灌溉执行与反馈目前也属于**模拟功能**，不得标记为真实硬件执行结果。
- 当前**没有真实土壤湿度传感器**；土壤湿度使用独立模拟数据，必须显式标记 `source=simulation`。
- **自动灌溉未来只能依据土壤湿度 `soil_moisture` 判断**，不得依据空气湿度 `air_humidity` 或其他环境字段；本阶段不开发自动灌溉逻辑。

### 3.2 字段与数据来源约束

| 数据 | 来源 | 约束 |
|---|---|---|
| 环境温度 `temperature` | SHT30 实测（`hardware`） | 不得由模拟器伪造为硬件数据 |
| 空气相对湿度 `air_humidity` | SHT30 实测（`hardware`） | 原字段 `humidity` 已弃用并拒绝；不得与土壤湿度混用 |
| 环境光照 `light` | BH1750 实测（`hardware`） | 同上 |
| 土壤湿度 `soil_moisture` | 独立模拟数据（`simulation`） | 与 `air_humidity` 完全独立；不得用空气湿度替代或复制；硬件消息不得包含该字段 |
| 水泵状态、灌溉执行与反馈 | 模拟器（`simulation`） | 必须显式标记为模拟；不得标记为真实硬件执行 |
| 设备在线状态 | Nano2 实际 MQTT 连接状态（status/heartbeat/LWT） | 不得用模拟数据替代真实设备连接状态 |

- E53-IA1 不包含板载土壤湿度传感器与专用水泵，固件与桌面端都不得把模拟数据标记为真实硬件数据。
- 硬件消息（如 `PLANT_HW_001`）包含 `temperature`、`air_humidity`、`light`，**不包含** `soil_moisture`；缺少土壤湿度不是错误，UI 显示 **「暂无数据」**，不得显示 `0%` 或用空气湿度代替。
- 模拟消息（如 `PLANT_SIM_001`）可提供完整四字段：`temperature`、`air_humidity`、`light`、`soil_moisture`。
- 数据来源必须继续保留 `hardware`（实测环境数据）与 `simulation`（模拟数据）标识，实测与模拟必须明确区分。

## 4. P1 阶段范围（已实现，历史基线）

1. 建立 PlantCare 工程目录结构、README、Broker 配置与基础文档。
2. 创建 Qt Widgets qmake 工程（`QT += core gui widgets mqtt`），主窗口显示 PlantCare 名称、Broker 连接配置、连接状态、连接/断开按钮、消息日志、设备状态表。
3. 在 `desktop/mqtt/` 实现独立 MQTT 通信模块：`QMqttClient` 连接/断开/状态、订阅/取消订阅、断线退避重连与重订阅、发布接口、错误上报、统一信封解析与严格校验。
4. 在 `desktop/models/` 实现设备基础状态管理：在线状态、最近消息/心跳时间、来源、序号；`QTimer` 心跳超时；旧序号/重复序号过滤。
5. 统一 Topic 与 JSON 协议（telemetry/status/heartbeat/ack/alarm）；桌面端订阅 5 个指定过滤器。
6. 使用独立外部发布程序与真实 Broker 完成连接、订阅、收发、解析、拒绝、断线与重连测试。

## 5. P1-R 修正范围（已实现）

1. 协议字段：`humidity` 改为 `air_humidity`；`soil_moisture` 专指土壤湿度；`temperature`、`light` 保持不变。
2. 解析校验：
   - telemetry 传感器字段均按可选字段处理，出现时校验为有限数值并在允许范围内（`temperature` -40…125；`air_humidity` 0…100；`light` 0…65535；`soil_moisture` 0…100）；
   - `air_humidity` 与 `soil_moisture` 独立，不互相替代/填充；
   - 硬件消息缺少 `soil_moisture` 正常接受；硬件消息包含 `soil_moisture` 时拒绝（当前硬件无土壤湿度传感器）；
   - 旧字段 `humidity` 在 telemetry 中出现即拒绝，不再被误认为空气湿度或土壤湿度；
   - 继续保留 `hardware`/`simulation` 来源校验。
3. 设备状态模型保存最新遥测的传感器字段及各自的存在标志；缺失字段标记为不可用；不补 0、不复制其他字段；旧序号/非遥测消息不破坏传感器语义（规则见 `docs/mqtt-protocol.md`）。
4. UI 设备表展示温度、空气湿度、光照、土壤湿度、来源等；缺失字段显示「暂无数据」；硬件设备土壤湿度显示「暂无数据」，不显示 `0%`；UI/日志明确区分实测环境数据与模拟土壤湿度。
5. 更新单元测试、集成测试、测试发布数据与文档；保留原 P1 测试结果与证据（`docs/experiments/p1-test-artifacts/`），P1-R 新证据单独保存在 `docs/experiments/p1r-test-artifacts/`。
6. **不改变 P1 已验收的 MQTT 通信架构**；不开发自动灌溉逻辑。

## 6. 明确不做（P1 / P1-R）

- 不开发植物档案 CRUD、养护阈值设置、灌溉控制业务、历史数据库与完整业务 UI。
- 不开发正式模拟器、不实现 Nano2 固件、不连接/烧录真实开发板。
- 不实现自动灌溉决策、命令下发 UI、LWT 配置界面。
- 不执行 Git 写操作（无 add/commit/push），不修改 P0/P0-B 历史报告与 PurrWatch，不修改 Qt 安装。

## 7. 验收标准

### 7.1 P1（历史，已验收）

- [x] 工程目录建立完成。
- [x] Qt Widgets 程序可编译运行；Qt MQTT 模块正常链接。
- [x] MQTT 可连接本地 Broker；订阅和接收消息成功。
- [x] JSON 解析及字段校验成功；非法消息不导致崩溃。
- [x] 设备基础状态管理可用；Broker 断线可识别，恢复后自动重连。
- [x] UI 显示连接状态与消息日志；文档与测试报告完成。
- [x] 未执行 Git 写操作；原 P1 证据保留。

### 7.2 P1-R（当前）

- [x] `humidity` 已按实际语义明确为 `air_humidity`。
- [x] `soil_moisture` 独立存在，不与空气湿度混用。
- [x] 硬件消息允许缺少土壤湿度；硬件消息携带 `soil_moisture` 被拒绝。
- [x] 模拟设备可以正常提供土壤湿度。
- [x] 桌面端模型和展示正确区分两种湿度（缺失显示「暂无数据」）。
- [x] 单元测试通过；MQTT 集成回归测试通过。
- [x] 相关文档全部统一；原 P1 测试结果保留。
- [x] 原有 P1 MQTT 功能未被破坏。
- [x] 未执行任何 Git 写操作；PurrWatch 未被本阶段修改。

## 8. 后续阶段展望（不在 P1 / P1-R 实现）

- P2+：植物档案与 SQLite 持久化、阈值设置、历史曲线、告警中心。
- 模拟器：土壤湿度/水泵/灌溉命令与 ACK、重复命令去重。
- 固件：SHT30（温度、空气湿度）/BH1750（光照）真实采集、status/heartbeat/LWT、命令适配。
- 自动灌溉：未来只能依据 `soil_moisture`（土壤湿度）与阈值决策，并区分 `simulation`/`hardware` 来源。
- 系统集成：Nano2 + 模拟器 + 桌面端联调、端到端验收。
