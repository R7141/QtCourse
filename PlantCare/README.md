# PlantCare

PlantCare 是基于 Qt 5.15 的智能植物养护与自动灌溉系统（半实物 + 半模拟）。桌面端使用 **Qt 5.15.2 + C++11 + Qt Widgets + Qt MQTT + Qt SQL（SQLite）**，通过 **Mosquitto** 接收设备遥测、维护设备状态、下发灌溉命令并接收 ACK，全部业务数据持久化到本地 SQLite。本阶段灌溉执行全部由独立的 **模拟灌溉设备（`source=simulation`）** 完成，不连接或控制真实水泵。

> 当前阶段：**缺水告警与异常处理（v0.5.0，2026-12-28）**。在既有 P1-R MQTT 协议、六页面桌面 UI、SQLite 持久化、MQTT 灌溉控制闭环与自动灌溉策略基础上，完成 P6：
>
> 1. **缺水告警**：新增 `WaterShortageAlarmMonitor`，仅依据 `soil_moisture` 与已保存的土壤湿度阈值做迟滞告警（`< soilMoistureMin` 触发、`>= soilMoistureMax` 恢复）；缺失/过期/离线/硬件设备不误报，已激活告警在数据异常时保持并提示无法确认恢复；
> 2. **告警持久化（SQLite schema v3）**：新增 `alarm_records` 表与 2 个索引，原位 v2→v3 / v1→v3 迁移，不删除不重建；持久化缺水告警触发/恢复记录与外部 MQTT `alarm` 消息；重启后恢复首页近期告警和告警活动状态；
> 3. **异常处理加固**：MQTT 未连接时自动策略与缺水告警进入等待状态（不误触发、不发命令）；设备离线/心跳超时、土壤湿度缺失/过期、ACK 超时/迟到、发布失败、数据库写入失败均有明确状态/日志/页面提示；
> 4. 智能灌溉页新增缺水告警状态标签；首页近期告警改为持久化并可重启恢复；版本号提升到 `0.5.0`。
>
> **P5 实物接入（Nano2 + E53-IA1）已按用户确认暂缓**：目前无实物/烧录环境，未进行真实硬件采集与实板验证，`firmware/bearpi-hm-nano2/` 仍为空；待有实物后补做。
>
> 本阶段仍不包含：真实水泵控制、真实土壤湿度传感器、开发板固件修改/烧录/实板测试、云端控制、移动端控制、多设备远程管理、复杂 AI 灌溉决策。
>
> **界面更新（2026-12-29）**：启用 Qt 高 DPI 自适应与统一动态缩放（默认 `--ui-scale 1.25`），未指定 `--window-size` 时默认最大化；清理界面中的重复品牌、长说明横幅、固定解释文字与卡片冗余脚注，保留页面/侧栏副标题、状态、数据来源与错误提示；详见 `docs/experiments/ui-scaling-report.md`。

## 当前阶段功能概览

- **主窗口框架**：左侧导航（基准 200 px，按 UI 缩放系数调整，默认 1.25 时为 250 px）、顶部状态栏（MQTT 连接状态、在线设备数、当前时间）与右侧内容区；六个页面及顺序保持不变：首页、环境监测、智能灌溉、设备管理、植物管理、系统设置。清新自然风（白/浅绿/自然绿）与简体中文。
- **界面自适应**：启用 Qt 高 DPI（`AA_EnableHighDpiScaling`、`AA_UseHighDpiPixmaps`、PassThrough 取整），`UiScale` 统一缩放 QSS 字号/内边距/圆角与窗口、侧栏、顶栏、按钮、表格行高、对话框等固定尺寸；默认未指定 `--window-size` 时窗口最大化，`--ui-scale` 可调（0.75~2.5，默认 1.25，1.0 为旧基准）。
- **智能灌溉（MQTT 闭环 + 缺水告警）**：
  - 「手动灌溉控制（MQTT 命令 + ACK）」：选择在线模拟设备、设置时长（1~3600 秒）、启动/停止按钮；命令经 `IrrigationControlService` 生成并发布（QoS 1，`plantcare/v1/device/{device_id}/command`）；页面不拼接/不发布 MQTT 协议。
  - 「当前灌溉状态」：待发送/等待应答/执行中/成功/失败/超时/已取消，显示设备/命令 ID/动作/模式/时长/ACK 与消息；发布成功不显示为执行成功，ACK 确认或模拟时长完成才标记成功。
  - 「自动灌溉策略（默认关闭）」：复选框显式启用/停用；迟滞控制、仅使用 `soil_moisture`、仅模拟设备；冷却时间、单次最大时长、失败/超时锁定；执行中达到上限自动下发 stop（同样经 MQTT + ACK）；MQTT 未连接时等待不触发。
  - **「缺水告警」标签（土壤湿度卡片内）**：实时显示正常/缺水告警/等待数据/数据过期/设备离线/告警保持/MQTT 未连接；触发条件 `soil_moisture < 下限`，恢复条件 `soil_moisture >= 上限`；缺失/过期/离线/硬件设备不判定缺水，已激活告警不会被缺失/过期/离线数据误清除；只使用 `soil_moisture`，不使用 `air_humidity`/温度/光照替代。
  - 灌溉执行记录表（8 列，SQLite 持久化）：时间、设备 ID、命令 ID、触发方式、时长、结果、ACK、来源；启动恢复最近 200 条并同步首页最近 50 条。
- **首页**：近期告警表显示持久化的告警记录（缺水告警触发/恢复 + 外部 MQTT 告警），启动时从 `alarm_records` 恢复最近 50 条；灌溉记录与其它概览保持。
- **独立模拟灌溉设备**：`simulator/irrigation_device/` 独立控制台程序 `plantcare-irrigation-simulator.exe`，不依赖桌面 UI；订阅 command Topic、执行模拟水泵、发布 ACK/status/heartbeat/可选模拟遥测；支持故障注入（fail/reject）、响应延迟、ACK 后断线恢复、周期心跳/遥测与退出定时。
- **本地 SQLite 数据库（schema v3）**：启动自动打开/迁移/校验并记录路径与结果；v1/v2 数据库原位升级到 v3（新增 `alarm_records` 表与索引），不删除、不重建、不清空历史数据。
- **环境监测 / 设备管理 / 植物管理 / 系统设置**：保留既有功能（SQLite 历史筛选/分页/数据库趋势、植物档案与养护阈值持久化等）；阈值保存后自动灌溉策略与缺水告警监控立即使用新阈值。

## 界面自适应与文案精简（2026-12-29）

- **高 DPI**：`main.cpp` 在创建 `QApplication` 前启用 Qt 5.15 高 DPI 缩放与高 DPI 图标，并使用 `PassThrough` 缩放取整策略。
- **统一缩放**：`desktop/ui/uiscale.h/.cpp` 提供 `UiScale::factor()`、`setFactor()`、`px()`、`scaleStyleSheet()`；`MainWindow` 的 QSS 与各页面/对话框的边距、间距、固定宽高、表格行高、图表坐标均按系数缩放。默认 `1.25`（基准 13 px 字体放大到 16 px、侧栏 250 px、顶栏 80 px）。
- **默认最大化**：未指定 `--window-size` 时使用 `showMaximized()`；指定后按指定尺寸显示（仍受缩放过的最小窗口尺寸与屏幕可用区域约束）。
- **文案清理**：删除顶栏重复 `PlantCare`、侧栏底部“本地 SQLite 持久化…”三行、首页绿色“系统概况”长横幅、智能灌溉页黄色“当前能力…”提示条、自动策略长段配置说明、环境趋势长说明、设备页两段说明、阈值/植物编辑弹窗说明等；保留页面副标题、侧栏副标题、状态/来源/错误/空态提示。
- **表格自适应**：设备表、近期告警表、灌溉记录表、环境记录表使用 `Stretch` + 关键列 `ResizeToContents`，放大后时间、设备 ID、命令 ID、内容等关键列不再截断；设备类型显示为“真实硬件/模拟设备”。
- **验证**：新增 `uiScaleAdjustsLayoutMetrics`（缩放工具、QSS 缩放、250 px 侧栏 / 80 px 顶栏 / 53 px 导航最小高度、已删除标签不存在、副标题保留）；全部测试与真实进程集成（最大化 + 1.25 缩放）通过，证据见 `docs/experiments/ui-scale-test-artifacts/`。

## MQTT 灌溉控制协议（摘要）

完整协议与校验规则见 `docs/mqtt-protocol.md`。

| 方向 | Topic | 消息 | 说明 |
|---|---|---|---|
| 桌面端 → 模拟设备 | `plantcare/v1/device/{device_id}/command` | `msg_type=command`，`source=simulation`，QoS 1，retain=false | payload：`command_id`、`action`（start/stop）、`duration`（start 1~3600 秒；stop 0）、`mode`（manual/automatic）、`expires_at`（Unix 秒有效期） |
| 模拟设备 → 桌面端 | `plantcare/v1/device/{device_id}/ack` | `msg_type=ack`，`source=simulation`，QoS 1 | payload：`command_id`、`result`（success/failed/rejected）、`message`（必填，≤240 字符） |
| 模拟设备 → 桌面端 | `.../status`、`.../heartbeat`、`.../telemetry`（可选） | 既有 P1-R 协议 | 仍为 `source=simulation`；status 可附 `pump_running`/`command_id`/`duration`/`simulated` 扩展字段 |
| 外部/系统 → 桌面端 | `plantcare/v1/system/alarm` | 既有 `alarm` 协议 | 桌面端接收后写入 `alarm_records`（`alarm_type=mqtt_alarm`），首页显示；**本地缺水告警不发布 MQTT** |

- 通用入站解析器保持 P1/P1-R 行为：拒绝入站 `command`、兼容旧式 `accepted` ACK（但不被灌溉控制服务接受）；命令与 ACK 分别由 `parseCommandMessage` / `validateIrrigationAckPayload` 严格校验。
- ACK 匹配 `device_id + command_id`；错误设备/错误命令/非法 ACK/重复 ACK/超时后迟到 ACK 均被忽略且不确认成功；ACK 超时进入超时状态（设备状态未知，不视为成功/已停止）；发布失败记录 `publish_failed`。
- 命令状态：待发送、等待应答、执行中、成功、失败、超时、已取消；`stop` 仅执行中允许，同样等待匹配 ACK。

## 独立模拟灌溉设备

位置：`simulator/irrigation_device/`（`irrigation_device.pro`、`main.cpp`、`irrigationsimulatordevice.{h,cpp}`）。核心逻辑不依赖网络/UI；`main.cpp` 仅负责 MQTT 连接、订阅、周期消息与 ACK 发布。

- 默认设备 `PLANT_SIM_IRR_001`、Client ID `plantcare-irrigation-sim-<pid>`，始终 `source=simulation`，日志明确仅模拟、不代表真实硬件/水泵。
- 连接后订阅本设备 command Topic（QoS 1），发布 `status online=true`（`simulated=true` 等）、`heartbeat`、可选 `telemetry`（`--soil-moisture`）；出站 status/heartbeat/telemetry/ack 共享单调递增 `seq`。
- 校验格式/设备/有效期/参数/重复命令；过期拒绝；`start` 启动模拟水泵按 `duration` 自动结束；`stop` 停止；故障注入 `--fault fail|reject`；`--response-delay-ms`；`--offline-after-ack-ms` 断线后自动重连；离线忽略命令且不发 ACK；重连后恢复状态/心跳/遥测。

## 自动灌溉策略与安全限制（`AutoIrrigationPolicy`）

- 默认关闭；仅用户启用后运行，可随时关闭；启用状态不持久化（每次启动默认关闭）。
- 仅使用 `soil_moisture`；仅允许 `source=simulation` 设备；缺失/过期/离线不触发。
- 迟滞：`soil < soilMoistureMin` 触发，`soil >= soilMoistureMax` 重新武装；成功后冷却（默认 10 秒）；自动时长受 `min(autoDurationSec, maxDurationSec)` 限制（默认 5/30 秒）；数据年龄默认 15 秒。
- 执行中有效 `soil >= soilMoistureMax` 自动下发 `stop`（mode=automatic）。
- 失败/拒绝/超时/取消后锁定，停止自动重复下发，需用户停用后重新启用清除。
- **异常处理（P6）**：MQTT 未连接时策略进入「等待：MQTT 未连接（禁止自动触发/下发）」，不发布命令；执行中断开连接时暂停自动停止命令（不产生发布失败误锁定），连接恢复后重新评估并继续；设备离线/心跳超时、数据缺失/过期均显示原因。

## 缺水告警与异常处理（P6 新增）

### 1. 缺水告警监控 `WaterShortageAlarmMonitor`

位置：`desktop/services/watershortagealarmmonitor.{h,cpp}`。

| 项目 | 规则 |
|---|---|
| 数据依据 | 仅 `soil_moisture`（禁止使用 `air_humidity`、温度、光照作为替代） |
| 设备范围 | 仅 `source=simulation` 模拟设备；硬件设备显示「仅模拟设备可判定缺水告警」 |
| 触发 | 设备在线、最新遥测含 `soil_moisture`、数据年龄 ≤ `soilMaxAgeSec`（默认 15 秒，本地接收时间）且 `soil_moisture < soilMoistureMin`（已保存阈值）→ 生成 `triggered` / `warning` 记录 |
| 恢复（迟滞） | 同一告警设备在线、数据新鲜有效且 `soil_moisture >= soilMoistureMax` → 生成 `recovered` / `info` 记录，告警解除 |
| 缺失/过期/离线/硬件 | 不触发缺水告警；若已有活动告警则保持并显示「缺水告警保持：…无法确认恢复」，不会误清除 |
| MQTT 未连接 | 不评估/不触发新告警；活动告警提示无法确认恢复；连接恢复后立即重新评估 |
| 阈值变化 | 设置页保存阈值后立即按新上下限重新评估（可能触发或恢复） |
| 持久化 | 生成记录通过 `AlarmRepository` 写入 `alarm_records`；启动时恢复最近 50 条到首页并恢复活动告警状态（使重启后仍可产生恢复记录） |
| 发布 | 仅本地生成与展示/持久化，不向 MQTT `system/alarm` 发布；不触发自动灌溉（自动灌溉仍由独立策略控制） |

- 状态文本示例：`正常：设备 X 土壤湿度 32.5% 不低于下限 25.0%（仅模拟土壤湿度，上限 70.0%）`；`缺水告警：设备 X 土壤湿度 20.0% 低于下限 25.0%（仅模拟土壤湿度），待恢复至上限 70.0%`；`缺水告警保持：设备 X 设备离线，无法确认恢复`；`等待：MQTT 未连接（禁止评估/触发缺水告警）`。
- 界面：智能灌溉页土壤湿度卡片内 `irrigationDroughtAlarmLabel` 显示状态（颜色区分正常/告警）；首页「近期告警」显示持久化记录（时间、设备、级别、内容）。
- 外部 MQTT `alarm` 消息：接收后转为 `alarm_type=mqtt_alarm, event=triggered` 记录（`level` 归一化 `info/warning/critical`，未知按 `warning`），持久化并显示在首页近期告警，重启恢复。

### 2. 异常处理清单（P6 加固）

| 场景 | 处理 |
|---|---|
| MQTT 未连接 | 自动策略等待不发命令；缺水告警等待不触发；页面标签显示 `MQTT：未连接`；手动请求明确返回「命令发布失败：未连接到 Broker」；恢复连接后重新评估 |
| 设备离线/心跳超时 | 自动策略与缺水告警显示离线原因、不触发；灌溉控制服务拒绝启动请求 |
| 土壤湿度缺失/过期 | 自动策略与缺水告警显示具体原因、不触发；已激活缺水告警保持并提示无法确认恢复 |
| 硬件设备 | 不允许自动灌溉与缺水告警判定（显示「仅模拟设备」） |
| ACK 超时/迟到、非法/重复 ACK | 超时记录 `timeout` 并明确设备状态未知；迟到/重复/非法 ACK 忽略，不确认成功 |
| 命令发布失败/执行失败/拒绝 | 记录 `publish_failed` / `failed` / `rejected`，页面与日志明确，不显示成功 |
| 数据库写入失败（灌溉/告警） | 记录 `[数据库] …写入数据库失败` 日志；灌溉页显示失败；告警仍显示在当前会话首页表格；不静默忽略 |
| 历史加载失败 | 各页面/日志显示明确中文错误 |

## 传感器数据语义（沿用 P1-R）

| 字段 | 含义 | 来源 | 说明 |
|---|---|---|---|
| `temperature` | 环境温度（℃） | SHT30 实测（`source=hardware`） | 不作为自动灌溉/缺水告警依据 |
| `air_humidity` | 空气相对湿度（%RH） | SHT30 实测（`source=hardware`） | 旧字段 `humidity` 已弃用并拒绝；不作为土壤湿度替代 |
| `light` | 环境光照强度（lx） | BH1750 实测（`source=hardware`） | 不作为自动灌溉/缺水告警依据 |
| `soil_moisture` | 土壤湿度（%） | 独立模拟数据（`source=simulation`） | 当前无真实土壤湿度传感器；自动灌溉与缺水告警唯一依据 |

- 数据来源统一值 `hardware` / `simulation`；硬件设备不含 `soil_moisture`，数据库存 `NULL`、界面显示「暂无数据」/「—」。
- 当前 P5 实物接入暂缓，无真实硬件采集；所有模拟设备与测试数据明确标记 `source=simulation` 或测试夹具，不冒充真实硬件。

## SQLite 数据库（schema v3）

### 1. 数据库路径

- 默认：`QStandardPaths::AppDataLocation/plantcare.db`（本机实测 `C:\Users\郭\AppData\Roaming\PlantCare\PlantCare\plantcare.db`）；不在源码/构建/工作目录；目录不存在自动创建。
- `--database <path>` 使用隔离数据库；自动化测试与集成脚本只使用临时数据库，不创建/打开正式用户数据库。
- 启动日志（界面日志区 + `--log-file` 回放）记录 `[数据库] 数据库已就绪：<路径>（schema v3，SQLite WAL）` 或失败原因，以及植物/阈值/灌溉/告警/遥测加载结果与写入/失败信息。

### 2. Schema v1 → v2 → v3 迁移

- v1：`plants`、`threshold_config`、`telemetry_records`、`irrigation_records` 基础列 + 5 索引。
- v2：`migrateToV2` 原位 `ALTER TABLE irrigation_records ADD COLUMN` 新增 `device_id`、`command_id`、`mode`、`ack_result`、`failure_reason` 与索引 `idx_irrigation_device_timestamp`、`idx_irrigation_command_id`。
- v3（P6）：`migrateToV3` 在事务内 `CREATE TABLE alarm_records` + 索引 `idx_alarm_timestamp(timestamp)`、`idx_alarm_device_timestamp(device_id, timestamp)`；不改动既有表与数据。
- 迁移顺序：v0 → 事务内 v1 DDL/校验 → v2 迁移/校验 → v3 迁移/校验 → `user_version=3`；v1 → 校验 v1 → v2 → v3；v2 → 校验 v2 → v3；v3 → 只校验不重建；版本 >3 拒绝打开且不修改文件；任意失败回滚。旧 v1/v2 数据保留。
- 完整索引（9 个）：`idx_plants_name`、`idx_telemetry_device_timestamp`、`idx_telemetry_timestamp`、`idx_telemetry_source_timestamp`、`idx_irrigation_timestamp`、`idx_irrigation_device_timestamp`、`idx_irrigation_command_id`、`idx_alarm_timestamp`、`idx_alarm_device_timestamp`。

### 3. `alarm_records` v3 结构

| 列 | 说明 |
|---|---|
| `id` | 自增主键 |
| `timestamp` | 本地时间 `yyyy-MM-dd HH:mm:ss` |
| `device_id` | 设备 ID（合法设备 ID） |
| `alarm_type` | `water_shortage`（本地缺水告警）或 `mqtt_alarm`（外部 MQTT alarm） |
| `event` | `triggered`（触发）或 `recovered`（恢复；`mqtt_alarm` 仅 `triggered`） |
| `level` | `info` / `warning` / `critical`（缺水触发 warning，恢复 info） |
| `source` | `simulation` / `hardware`（缺水告警必须 `simulation`） |
| `soil_moisture` | 触发/恢复时土壤湿度（`mqtt_alarm` 为 NULL） |
| `threshold` | 触发时为下限、恢复时为上限（`mqtt_alarm` 为 NULL） |
| `message` | 中文告警内容；缺水告警必须包含「模拟」并明确仅模拟土壤湿度 |
| `created_at` | 写入时间 ISO-8601（含毫秒） |

- 校验：`validateAlarmRecord`（类型、事件、级别、来源、设备 ID、时间格式、土壤湿度/阈值 0~100 且与存在标志一致、消息非空且 ≤500 字符；缺水告警必须含土壤湿度、阈值、`simulation` 来源与「模拟」字样）。
- `AlarmRepository`：`insert`（事务 + 校验）、`loadRecent(1~1000)`（`timestamp DESC, id DESC`）；无自动删除。

## 工程目录

```text
A:\QtCourse\PlantCare\
├── desktop\                       # Qt Widgets 桌面端（qmake 工程）
│   ├── PlantCare.pro
│   ├── main.cpp                   # 入口与命令行参数（版本 0.5.0，高 DPI 与默认最大化）
│   ├── database\                  # SQLite DAL（DatabaseManager + 5 仓储，schema v3）
│   │   └── alarmrepository.h/.cpp
│   ├── models\                    # 设备状态、植物/阈值/遥测/灌溉/告警记录模型
│   │   └── alarmrecord.h/.cpp
│   ├── mqtt\                      # MQTT 封装与协议解析
│   ├── services\                  # irrigationpublisher / irrigationcontrolservice /
│   │                              # autoirrigationpolicy / watershortagealarmmonitor
│   ├── ui\                        # 六页面、uiscale 缩放工具（智能灌溉页含缺水告警标签）
│   └── tests\
│       ├── unit_tests\            # MQTT/协议/设备状态单元测试
│       ├── irrigation_tests\      # 协议/模拟设备/控制服务/自动策略/缺水告警测试
│       ├── test_publisher\        # 外部测试发布器
│       ├── db_tests\              # SQLite 测试（含 v1/v2→v3 迁移与告警仓储）
│       ├── app_tests\             # 桌面 UI/模型/控制服务/告警集成测试
│       └── integration\           # 真实进程集成测试脚本
├── simulator\irrigation_device\   # 独立模拟灌溉设备（qmake 控制台工程）
├── firmware\bearpi-hm-nano2\      # 预留（P5 暂缓，未实现固件）
├── broker\                        # 本地/Docker Mosquitto 配置
├── docs\
│   ├── mqtt-protocol.md           # 协议（含灌溉命令/ACK 与本地缺水告警说明）
│   ├── test-report.md             # 当前阶段测试结果 + 历史留档
│   ├── ai-usage.md
│   └── experiments\
│       ├── alert-policy-report.md         # P6 开发与验证报告
│       ├── alert-test-artifacts\          # P6 测试证据（保留）
│       ├── ui-scaling-report.md           # 界面自适应与文案精简验证报告
│       ├── ui-scale-test-artifacts\       # 本轮界面调整测试证据
│       ├── irrigation-control-report.md / irrigation-test-artifacts\  # 上一阶段（保留）
│       ├── sqlite-persistence-report.md / sqlite-test-artifacts\       # 历史（保留）
│       ├── desktop-ui-report.md / ui-test-artifacts\                  # 历史（保留）
│       └── p1-test-artifacts\ / p1r-test-artifacts\                   # 历史留档（未修改）
└── README.md
```

Git 说明：本目录由父仓库 `A:\QtCourse` 统一管理；**不得**在 `PlantCare` 内执行 `git init`。当前分支 `plantcare`；P0–P4 与 P6 分阶段工作按确认提交并推送。

## Qt 环境要求

| 组件 | 要求 / 本机路径 |
|---|---|
| Qt | 5.15.2（本机 `A:\QT\5.15.2\mingw81_64`） |
| Qt 模块 | Qt Core、Gui、Widgets、Network、Qt MQTT 5.15.2、Qt SQL（QSQLITE）、Qt Test（仅测试） |
| 编译器 | MinGW-W64 8.1.0 64-bit（`A:\QT\Tools\mingw810_64`） |
| 构建工具 | `qmake` + `mingw32-make` |
| 测试脚本 | Python 3（仅标准库） |
| Broker | Docker 镜像 `eclipse-mosquitto:2` 或本机 Mosquitto 2.x |

## 编译与运行

### 1. 桌面端

```powershell
cd A:\QtCourse\PlantCare\desktop
mkdir build\app -Force
cd build\app
& "A:\QT\5.15.2\mingw81_64\bin\qmake.exe" ..\..\PlantCare.pro -spec win32-g++ CONFIG+=release
& "A:\QT\Tools\mingw810_64\bin\mingw32-make.exe" -f Makefile.Release -j4
# 产物：desktop\build\app\release\PlantCare.exe
```

### 2. 独立模拟灌溉设备

```powershell
cd A:\QtCourse\PlantCare\desktop\tests
mkdir build\irrigation_simulator -Force
cd build\irrigation_simulator
& "A:\QT\5.15.2\mingw81_64\bin\qmake.exe" ..\..\..\..\simulator\irrigation_device\irrigation_device.pro -spec win32-g++ CONFIG+=release
& "A:\QT\Tools\mingw810_64\bin\mingw32-make.exe" -f Makefile.Release -j4
# 产物：desktop\tests\build\irrigation_simulator\release\plantcare-irrigation-simulator.exe
```

运行示例（独立进程）：

```powershell
$env:PATH = "A:\QT\5.15.2\mingw81_64\bin;A:\QT\Tools\mingw810_64\bin;$env:PATH"
.\plantcare-irrigation-simulator.exe --host 127.0.0.1 --port 1883 --device-id PLANT_SIM_IRR_001 `
  --soil-moisture 20.0 --heartbeat-interval-ms 1000 --telemetry-interval-ms 1000
# 可选：--fault none|fail|reject --response-delay-ms 0 --offline-after-ack-ms 0 --log-file sim.log --quit-after-ms 0
```

### 3. 运行桌面端

```powershell
$env:PATH = "A:\QT\5.15.2\mingw81_64\bin;A:\QT\Tools\mingw810_64\bin;$env:PATH"
cd A:\QtCourse\PlantCare\desktop\build\app\release
.\PlantCare.exe
# 可选隔离数据库：
.\PlantCare.exe --database A:\temp\plantcare-test.db
```

- 首次启动自动创建 `plantcare.db` 并初始化/迁移到 schema v3、写入默认阈值；后续启动加载既有植物/阈值/遥测历史/灌溉历史/告警历史。
- 在「系统设置」配置 Broker 并连接后，启动独立模拟设备，在「智能灌溉」页即可看到模拟设备、手动启动/停止、启用自动灌溉，并查看缺水告警状态；首页近期告警与灌溉记录同步显示。`--log-file` 包含 `[灌溉]`、`[自动灌溉]`、`[告警]`、`[数据库]` 等日志。

命令行选项：

| 选项 | 说明 |
|---|---|
| `--host <host>` / `--port <port>` | Broker 地址/端口，默认 `127.0.0.1` / `1883` |
| `--client-id <id>` | Client ID，默认 `plantcare-desktop-<pid>` |
| `--autoconnect` | 启动后自动连接 |
| `--heartbeat-timeout <秒>` | 心跳超时阈值，默认 30 秒 |
| `--log-file <path>` | 将界面日志（含启动时数据库信息）写入 UTF-8 文件 |
| `--database <path>` | SQLite 数据库路径；省略时使用 `QStandardPaths::AppDataLocation/plantcare.db` |
| `--auto-irrigation <on\|off>` | 启动时是否启用自动灌溉（默认 `off`） |
| `--auto-duration <秒>` | 自动灌溉时长，默认 5，受 `--auto-max-duration` 限制 |
| `--auto-max-duration <秒>` | 单次自动灌溉最大时长，默认 30 |
| `--auto-cooldown <秒>` | 自动灌溉冷却时间，默认 10 |
| `--auto-soil-max-age <秒>` | 自动灌溉与缺水告警允许的 `soil_moisture` 最大数据年龄，默认 15 |
| `--irrigation-device <deviceId>` | 预选灌溉页模拟设备（设备上线后自动选中） |
| `--irrigation-duration <秒>` | 灌溉页手动时长（1~3600） |
| `--irrigation-start-after-ms <ms>` | 启动后 N 毫秒通过正常页面/控制服务路径请求手动启动（测试/集成用，0=关闭） |
| `--irrigation-stop-after-ms <ms>` | 启动后 N 毫秒通过正常页面/控制服务路径请求手动停止（测试/集成用，0=关闭） |
| `--screenshot <png>` / `--screenshot-delay-ms <ms>` | 延迟截取主窗口 |
| `--quit-after-ms <ms>` | 定时退出 |
| `--page <home\|environment\|irrigation\|devices\|plants\|settings>` | 启动页面，默认 `home` |
| `--window-size <WIDTHxHEIGHT>` | 指定初始窗口尺寸并普通显示；省略时默认最大化 |
| `--ui-scale <factor>` | UI 缩放系数，`0.75..2.5`，默认 `1.25`（`1.0` 为旧基准；非法值退出码 2） |

## 自动化测试（全部使用临时数据库）

### 1. 灌溉控制与缺水告警测试（`irrigation_tests`）

```powershell
cd A:\QtCourse\PlantCare\desktop\tests
mkdir build\irrigation_tests -Force
cd build\irrigation_tests
& "A:\QT\5.15.2\mingw81_64\bin\qmake.exe" ..\..\irrigation_tests\irrigation_tests.pro -spec win32-g++ CONFIG+=release
& "A:\QT\Tools\mingw810_64\bin\mingw32-make.exe" -f Makefile.Release -j4
$env:PATH = "A:\QT\5.15.2\mingw81_64\bin;A:\QT\Tools\mingw810_64\bin;$env:PATH"
cd release
.\plantcare_irrigation_tests.exe
```

- 覆盖 18 个功能测试槽（含生命周期共 **20 passed, 0 failed, 0 skipped**）：原有协议/模拟设备/控制服务/自动策略 15 槽 + 新增：
  - `autoPolicyBrokerDisconnectedWaits`：MQTT 断开时自动策略等待不发布、连接恢复后触发；执行中断开暂停自动停止命令且不产生发布失败记录，恢复后下发自动停止；
  - `waterShortageAlarmTriggerRecoverAndHysteresis`：缺水告警低于下限触发（warning/simulation/20%/25）、重复评估不重复告警、介于上下限保持、达到上限恢复（info/75%/70%）、再次低于下限重新触发；
  - `waterShortageAlarmSafetyGating`：缺失（即使空气湿度 5%）、过期（16s 禁止/15s 边界允许）、离线不触发且活动告警保持不清除；硬件设备拒绝；MQTT 未连接不触发；阈值更新重新评估（仅土壤阈值生效）；`restoreFromHistory` 恢复活动告警并在恢复后清除。
- 实测：`Totals: 20 passed, 0 failed, 0 skipped`；证据 `docs/experiments/alert-test-artifacts/irrigation-tests.txt`。

### 2. 数据库测试（`db_tests`，含 v1/v2→v3 迁移）

- 覆盖 13 个功能测试槽（含生命周期 **15 passed, 0 failed, 0 skipped**）：schema v3、9 个索引、`alarm_records` 表；`migrationV1ToV2PreservesData`（v1→v3 链式迁移与旧行保留）；新增 `migrationV2ToV3PreservesData`（真实 v2 布局 + 控制灌溉行 → 原位加 `alarm_records` 与索引、旧行保留、告警读写/重启）；新增 `alarmRepositoryPersistenceAndRestart`（缺水触发/恢复 + 外部 MQTT 告警、排序/并列 id、NULL 语义、非法数据拒绝、关闭连接错误、重启持久化）；原有异常/植物/阈值/遥测/灌溉/WAL 测试保持通过。
- 证据 `alert-test-artifacts/db-tests.txt`。

### 3. 桌面端测试（`app_tests`）

- 覆盖 14 个功能测试槽（含生命周期 **16 passed, 0 failed, 0 skipped**）：原有植物/阈值/环境历史/导航/恢复/数据库失败/手动与自动灌溉 UI 测试 + `waterShortageAlarmUiPersistenceAndRecovery`、`irrigationAutoPolicyUiDefaults`、`mainWindowDeviceUpdatesAndSimulation`（告警持久化与重启恢复）+ 新增 `uiScaleAdjustsLayoutMetrics`（缩放系数/QSS 缩放/侧栏 250 px/顶栏 80 px/导航最小高 53 px/已删除标签不存在/副标题保留，每个测试后 `cleanup()` 恢复 1.0）。
- 证据 `ui-scale-test-artifacts/app-tests.txt`。

### 4. MQTT 回归单元测试（`unit_tests`，P1/P1-R 回归）

- 无 Broker：**86 passed, 0 failed, 1 skipped**；临时 Broker（`127.0.0.1:18884`）：**87 passed, 0 failed, 0 skipped**。
- 证据 `alert-test-artifacts/mqtt-unit-tests-no-broker.txt`、`mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log`。

### 5. 一键集成测试（真实进程：`PlantCare.exe` + 独立模拟设备 + 外部发布器 + 临时 Broker + 临时 SQLite）

```powershell
cd A:\QtCourse\PlantCare
python desktop\tests\integration\run_integration.py
```

- 临时数据库 `%TEMP%\plantcare-sqlite-integration-*\plantcare-integration.db` 自动创建并清理；默认输出到 `docs/experiments/alert-test-artifacts/`，临时容器 `plantcare-alert-mosquitto-test`（`127.0.0.1:18883`），不覆盖任何历史证据；可用 `PLANTCARE_INTEGRATION_ART` / `_SHOT` / `_CONTAINER` / `_PORT` 覆盖。
- 流程：会话 1/2 保留 P1/P1-R/SQLite/灌溉回归（schema 断言更新为 v3、9 索引、5 表、`alarm_records` 列检查，外部 MQTT alarm 落库）；会话 3a/3b 手动启动/停止闭环；会话 3c 自动灌溉 + 低土壤湿度（20% < 25%）触发缺水告警 → 日志、`alarm_records` 记录字段（water_shortage/triggered/warning/simulation/20.0/25.0）校验；会话 3d 全新进程重启恢复灌溉记录 3 条 + 告警记录 2 条（1 条外部 MQTT 告警 + 1 条缺水触发）且行数不变、数据库不被清空、截图保存。
- 本机实测：**TOTAL=86 PASS=86 FAIL=0**；证据 `alert-test-artifacts/integration-summary.txt`、`integration-console.txt`、`ui-irrigation-*.log`、`sim-irrigation-*.log`、`ui-messaging.log`、`ui-reconnect.log`、`alert-ui-mainwindow.png`、`sqlite-irrigation-*.png`、`broker*.log`。

## Broker 启动（本地开发）

> **注意**：默认端口 1883 仅本地开发；若被其他项目（如 `purrwatch-mosquitto`）占用，**不要停止/删除其他项目容器**，请改用端口 1884 并在界面修改。自动化测试使用 18883/18884，不碰 1883。

```powershell
docker run -d --name plantcare-mosquitto --network bridge `
  -p 127.0.0.1:1883:1883 `
  -v "A:/QtCourse/PlantCare/broker/mosquitto.docker.conf:/mosquitto/config/mosquitto.conf:ro" `
  eclipse-mosquitto:2
```

`broker/mosquitto.conf` 仅监听 `127.0.0.1`、匿名、不持久化，仅适合本地开发。

## 当前测试结果与文档

- 当前阶段测试结果、验收点与证据索引：`docs/test-report.md`（顶部当前部分）。
- 界面自适应与文案精简报告：`docs/experiments/ui-scaling-report.md`；本轮证据目录 `docs/experiments/ui-scale-test-artifacts/`（构建日志、`db-tests.txt`、`irrigation-tests.txt`、`app-tests.txt` 16 passed、MQTT 单元测试 86/87、集成 86 项 summary/console、UI/模拟设备/发布器/Broker 日志、5 张最大化 + 1.25 缩放截图）。
- P6 详细开发与验证报告：`docs/experiments/alert-policy-report.md`；P6 证据目录 `docs/experiments/alert-test-artifacts/`（保留未覆盖）。
- 历史阶段报告与证据：`irrigation-control-report.md` / `irrigation-test-artifacts/`、`sqlite-persistence-report.md` / `sqlite-test-artifacts/`、`desktop-ui-report.md` / `ui-test-artifacts/`、`P1-mqtt-foundation-report.md` / `p1r-test-artifacts/`、`p1-test-artifacts/`（均保留未覆盖）。

## 本阶段未完成事项

- **P5 实物接入暂缓**：无 BearPi-HM Nano2 / E53-IA1 实物与烧录环境，未编写/烧录固件、未做真实硬件采集与实板联调；`firmware/bearpi-hm-nano2/` 仍为预留，待有实物后按 `docs/hardware-test.md` 计划补测，不将测试数据冒充真实硬件数据。
- 仍不控制真实水泵、不接入真实土壤湿度传感器、不做云端/移动端/多设备远程管理/复杂 AI 决策。
- 自动灌溉与缺水告警当前仅作用于单个目标模拟设备；阈值使用系统设置已保存的土壤湿度上下限，告警数据年龄复用 `--auto-soil-max-age`（默认 15 秒）；缺水告警不发布 MQTT `system/alarm`。
- 告警记录的数据库写入失败目前仅日志记录并继续会话内首页显示（测试覆盖正常写入/重启恢复；未做失败后的自动重试/待写队列）。
- 所有数据库与 MQTT 服务调用仍在 UI 线程，通过事件驱动、短超时、事务与有界查询控制开销；未引入后台线程或连接池。
- P7/P8/P9 尚未开始（功能/断线测试总结、Release 打包、甘特图/最终报告、演示视频/最终验收）。
