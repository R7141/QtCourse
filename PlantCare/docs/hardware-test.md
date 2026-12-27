# PlantCare 硬件测试记录

> 当前阶段：P1 / P1-R（工程初始化、MQTT 通信基础与传感器语义修正）。**P1 与 P1-R 均未连接、未烧录、未操作任何开发板或 E53 扩展板**；本文件记录硬件侧条件、数据边界与后续测试计划，硬件实测结果需在后续阶段授权后补充。

## 1. 当前硬件状态

| 项目 | 状态 |
|---|---|
| BearPi-HM Nano2 连接/烧录/串口采样 | 未执行 |
| E53-IA1 接线/上电/采样 | 未执行 |
| Nano2 固件实现（`firmware/bearpi-hm-nano2/`） | 未实现（仅保留目录） |
| 真实设备数据进入 PlantCare 桌面端 | 未验证；自动化测试中的 `PLANT_HW_001` 等消息由独立测试发布程序 `plantcare-test-publisher.exe` 构造，用于验证协议与桌面端，**不是真实硬件采样** |
| 真实在线状态（硬件 MQTT 连接/LWT） | 桌面端已实现 status/heartbeat 的在线处理；硬件侧未接入 |

测试发布器构造的消息只用于验证桌面端通信与解析，**不得当作真实传感器采集结果**。

## 2. 硬件数据边界（P1-R 确定）

| 功能 | 实现方式 | 协议字段 | 说明 |
|---|---|---|---|
| 温度采集 | SHT30 实物传感器（E53-IA1，I2C1 0x44） | `temperature`（℃） | 实测环境温度，`source=hardware` |
| 空气湿度采集 | SHT30 实物传感器 | `air_humidity`（%RH） | 实测空气相对湿度，`source=hardware`；不再使用旧字段 `humidity` |
| 光照采集 | BH1750 实物传感器（E53-IA1，I2C1 0x23） | `light`（lx） | 实测环境光照，`source=hardware` |
| 土壤湿度 | 软件模拟 | `soil_moisture`（%） | `source=simulation`；**当前没有真实土壤湿度传感器**，E53-IA1 无板载土壤湿度传感器 |
| 水泵状态 | 软件模拟 | 后续约定 | `source=simulation`；E53-IA1 无专用水泵 |
| 灌溉执行与反馈 | 软件模拟 | 后续约定 | `source=simulation`；必须通过模拟器 ACK |
| 设备在线状态 | Nano2 实际 MQTT 连接状态（status/heartbeat/LWT） | status/heartbeat | 不得由模拟器替代 |

- 硬件遥测只应包含 `temperature`、`air_humidity`、`light`，**不得包含 `soil_moisture`**；桌面端解析器对 `source=hardware` 且带 `soil_moisture` 的消息直接拒绝。
- 硬件遥测缺少 `soil_moisture` 是正常情况；桌面端把硬件设备的土壤湿度显示为「暂无数据」，不显示 0%，不用空气湿度替代。
- 后续自动灌溉**只能依据土壤湿度 `soil_moisture` 判断**，不得依据空气湿度 `air_humidity`。

## 3. 已有硬件基础（P0 只读审查结论，非本阶段实测）

- 旧项目 PurrWatch（只读参考）在 BearPi-HM Nano2 + E53-IA1 上有 SHT30/BH1750 实板采集记录与 Wi-Fi/MQTT 联网记录；P0 报告见 `docs/experiments/P0-environment-and-mqtt-audit.md`。
- Qt 环境与 MQTT 模块验证通过（P0-B）；Qt Charts 仍缺失，不影响硬件通信。
- 旧固件的 QoS1 发布确认、LWT 异常断开、命令/ACK 等限制在 P0 报告中记录，本阶段未改动硬件侧。

## 4. 后续硬件测试计划（待授权，不在 P1-R）

1. 在 `firmware/bearpi-hm-nano2/` 建立 PlantCare 独立固件工程（不修改旧项目），采集 SHT30（`temperature`、`air_humidity`）与 BH1750（`light`），按 `docs/mqtt-protocol.md` 发布 `source=hardware` 遥测；不发送 `soil_moisture`。
2. 实现设备 `status`（连接后 online、LWT offline）、`heartbeat` 与断线重连；使用独立 `device_id`（如 `plantcare-hw-01` 或 `PLANT_HW_001`）。
3. 在桌面端连接本地 Broker，核对真实设备遥测的时间戳/序号/来源与在线状态，确认硬件设备土壤湿度显示为「暂无数据」。
4. 进行异常断电/断网 LWT 验证、心跳超时验证、重连后状态恢复验证；记录串口日志、Broker 日志、桌面端日志与截图。
5. 土壤湿度/水泵/灌溉仅由独立模拟器实现并标记 `source=simulation`，不接入真实水泵。
