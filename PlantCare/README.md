# PlantCare

PlantCare 是基于 Qt 5.15 的智能植物养护与自动灌溉系统（半实物 + 半模拟）。桌面端使用 **Qt 5.15.2 + C++11 + Qt Widgets + Qt MQTT + Qt SQL（SQLite）**，通过 **Mosquitto** 接收设备遥测、维护设备状态、下发灌溉命令并接收 ACK，全部业务数据持久化到本地 SQLite。本阶段的灌溉执行全部由独立的 **模拟灌溉设备（`source=simulation`）** 完成，不连接或控制真实水泵。

> 当前阶段：**MQTT 灌溉控制与自动灌溉（v0.4.0，2026-12-28）**。在既有 P1-R MQTT 协议、六页面桌面 UI、SQLite 本地持久化基础上，实现：
>
> 1. 灌溉控制命令协议（`command`）与严格 ACK 协议（`ack`）；
> 2. MQTT 灌溉命令下发（`plantcare/v1/device/{device_id}/command`，QoS 1，不 retain）；
> 3. 独立进程模拟灌溉设备 `plantcare-irrigation-simulator`（模拟水泵启动/停止/自动结束/延迟/失败/拒绝/断线恢复）；
> 4. 独立灌溉控制服务 `IrrigationControlService`（命令 ID/序号、待处理命令跟踪、ACK 匹配/去重、ACK 超时、发布失败、设备离线、并发冲突、清晰状态机）；
> 5. 基于 `soil_moisture` 的迟滞自动灌溉策略 `AutoIrrigationPolicy`（默认关闭、数据存在/来源/过期/在线/冷却/单次最大时长/失败超时锁定等安全限制）；
> 6. 智能灌溉页面改造（模拟设备选择、时长设置、手动启动/停止、状态与 ACK 详情、自动灌溉开关/策略状态、8 列 SQLite 记录表）；
> 7. SQLite `irrigation_records` 结构升级（schema v2，原位 `ALTER TABLE` 迁移，不删除不重建已有数据）；
> 8. 完整自动化测试（协议/模拟设备/控制服务/自动策略/数据库/UI）与真实进程集成测试（桌面应用 + 独立模拟设备 + 临时 Broker + 临时 SQLite 数据库）。
>
> 本阶段**仍不包含**：真实水泵控制、真实土壤湿度传感器、开发板固件修改/烧录/实板测试、云端控制、移动端控制、多设备远程管理、复杂 AI 灌溉决策。

## 当前阶段功能概览

- **主窗口框架**：固定 200 px 左侧导航、顶部状态栏（`PlantCare`、MQTT 连接状态、在线设备数、当前时间）与右侧内容区；六个页面及顺序保持不变：首页、环境监测、智能灌溉、设备管理、植物管理、系统设置。保持清新自然风（白/浅绿/自然绿）与简体中文。
- **智能灌溉（本阶段重点）**：
  - 「手动灌溉控制（MQTT 命令 + ACK）」：选择在线模拟设备、设置灌溉时长（1~3600 秒）、点击「启动模拟灌溉（MQTT）」/「停止模拟灌溉（MQTT）」；所有命令经 `IrrigationControlService` 生成并发布，页面不拼接/不发布 MQTT 协议。
  - 「当前灌溉状态」：显示当前状态（待发送 / 等待应答 / 执行中 / 成功 / 失败 / 超时 / 已取消）、设备/命令 ID/动作/模式/时长/ACK 与详细消息；**命令发布成功不显示为执行成功**，只有 ACK 确认或模拟时长完成才标记成功。
  - 「自动灌溉策略（默认关闭）」：复选框显式启用/停用；显示策略状态与配置（触发/恢复迟滞、单次自动时长与上限、冷却时间、数据过期阈值）；始终展示当前自动灌溉状态，可随时关闭。
  - 模拟设备标识：设备下拉项、状态卡、页面提示与记录来源均明确标注 `simulation（模拟设备）`，不冒充真实硬件。
  - 灌溉记录表（8 列，SQLite 持久化）：时间、设备 ID、命令 ID、触发方式、时长、结果、ACK、来源；启动时恢复最近 200 条并在首页显示最近 50 条。
- **独立模拟灌溉设备**：`simulator/irrigation_device/` 独立控制台程序 `plantcare-irrigation-simulator.exe`，不依赖桌面 UI 进程；使用现有 MQTT 协议订阅本设备 `command` Topic、发布 `status`/`heartbeat`/可选模拟 `telemetry`、执行模拟水泵并在 `ack` Topic 返回结果；支持故障注入（`fail`/`reject`）、响应延迟、ACK 后断线并自动重连、定期心跳/遥测与退出定时。
- **首页 / 环境监测 / 设备管理 / 植物管理 / 系统设置**：保留既有功能；首页灌溉记录改为显示持久化灌溉记录（设备、触发方式、结果），环境监测历史读取 SQLite（筛选/分页/数据库趋势），植物档案与养护阈值持久化，阈值保存后自动灌溉策略立即使用新的土壤湿度上下限。
- **本地 SQLite 数据库（schema v2）**：启动自动打开/迁移/校验数据库并记录路径与结果；现有 v1 数据库原位升级到 v2（新增 `irrigation_records` 列与索引），不删除、不重建、不清空历史数据。

## MQTT 灌溉控制协议（摘要）

完整协议与校验规则见 `docs/mqtt-protocol.md`。

| 方向 | Topic | 消息 | 说明 |
|---|---|---|---|
| 桌面端 → 模拟设备 | `plantcare/v1/device/{device_id}/command` | `msg_type=command`，`source=simulation`，QoS 1，retain=false | payload：`command_id`（唯一，关联 ACK）、`action`（`start`/`stop`）、`duration`（start 1~3600 秒；stop 为 0）、`mode`（`manual`/`automatic`）、`expires_at`（Unix 秒有效期） |
| 模拟设备 → 桌面端 | `plantcare/v1/device/{device_id}/ack` | `msg_type=ack`，`source=simulation`，QoS 1 | payload：`command_id`、`result`（`success`/`failed`/`rejected`）、`message`（必填字符串，≤240 字符） |
| 模拟设备 → 桌面端 | `.../status`、`.../heartbeat`、`.../telemetry`（可选） | 既有 P1-R 协议 | 仍为 `source=simulation`；status 可附带 `pump_running`/`command_id`/`duration`/`simulated` 扩展字段（通用解析器忽略未知字段） |

关键规则：

- 通用**入站**解析器 `MqttProtocol::parseMessage` 保持 P1/P1-R 行为不变：仍拒绝 `msg_type=command` 与入站 `command` Topic，旧式 P1 ACK（`result="accepted"`）仍可被通用解析器接收用于 P1/P1-R 回归；但它不会被灌溉控制服务接受为合法灌溉 ACK。
- 下行命令由 `MqttProtocol::parseCommandMessage` 校验（模拟设备使用）；ACK 由 `MqttProtocol::validateIrrigationAckPayload` 严格校验（控制服务/模拟设备测试）。
- 命令有效期：`IrrigationControlService` 默认写入 `expires_at = now + 10s`；模拟设备执行前检查，`now > expires_at` 时拒绝执行并返回 `rejected`（`命令已过期…未执行`）。
- ACK 匹配与去重：仅匹配当前 `device_id + command_id` 的待处理命令；错误设备、错误命令 ID、非法 `result`（含旧式 `accepted`）、缺少 `message` 的 ACK 一律忽略，不确认成功；重复 ACK 只处理一次；超时后的迟到 ACK 被忽略，不改变超时结果。
- 超时：默认 ACK 超时 5000 ms（可配置）；超时后状态为「超时」，记录 `ack_result=timeout`，明确「未确认设备已启动/已停止，设备状态未知，不视为成功/已停止」。
- 发布失败：未连接 Broker 或发布被拒绝时，命令状态为「失败」，记录 `ack_result=publish_failed`，不会误报成功。
- 并发约束：同一设备同一时刻只允许一个活动会话（等待 ACK / 执行中）；等待启动 ACK 时禁止重复启动与停止；执行中只能通过 `stop` 命令 + ACK 停止；`stop` 的失败/拒绝会记录失败并继续执行到时长结束；`stop` 超时进入超时终态。
- 命令状态：待发送（`pending_send`）、等待应答（`waiting_ack`）、执行中（`executing`）、成功（`succeeded`）、失败（`failed`）、超时（`timed_out`）、已取消（`cancelled`，仅未收到 ACK 前的待处理命令可取消）。

## 独立模拟灌溉设备

位置：`simulator/irrigation_device/`（`irrigation_device.pro`、`main.cpp`、`irrigationsimulatordevice.{h,cpp}`）。核心逻辑 `IrrigationSimulatorDevice` 不依赖网络/UI，便于单元测试；`main.cpp` 仅负责 MQTT 连接、订阅、周期消息与 ACK 发布。

- 客户端 ID 默认 `plantcare-irrigation-sim-<pid>`，设备 ID 默认 `PLANT_SIM_IRR_001`，`source` 始终为 `simulation`，日志明确「仅模拟，不代表真实硬件/水泵」。
- 启动流程：连接 Broker → 订阅 `plantcare/v1/device/{device_id}/command`（QoS 1）→ 发布 `status online=true`（含 `simulated=true`）、`heartbeat`、可选 `telemetry`（依赖 `--soil-moisture`）→ 周期心跳/遥测。
- 命令处理：协议解析失败记录「拒绝非法命令」；过期命令返回 `rejected`；重复 `command_id` 忽略；故障注入 `reject` 返回 `rejected`、`fail` 返回 `failed`；`start` 时若水泵已运行返回 `rejected`（并发冲突），否则启动模拟水泵并返回 `success`；`stop` 时停止模拟水泵并返回 `success`（未运行返回 `rejected`）；`tick` 按 `duration` 自动结束并发布状态更新。
- 响应延迟：`--response-delay-ms`；ACK 后断线恢复：`--offline-after-ack-ms`（断线 N ms 后自动重连并重发状态/心跳/遥测）；断线期间忽略命令且不发送 ACK；重连后恢复。
- 所有出站消息（status/heartbeat/telemetry/ack）共享单调递增 `seq`，符合 `DeviceStatusManager` 每设备序号递增规则。

## 自动灌溉策略与安全限制（`AutoIrrigationPolicy`）

- **默认关闭**：只有用户在智能灌溉页勾选启用（或测试/集成通过 CLI `--auto-irrigation on`）后才运行；可随时关闭。
- **仅使用 `soil_moisture`**：绝不使用 `air_humidity`、温度、光照作为替代；策略文本明确说明。
- **仅允许模拟设备**：`source != simulation` 的设备一律拒绝（显示「仅允许模拟设备自动灌溉」）。
- **触发条件（全部满足）**：已启用且未锁定；目标设备在线；来源为 `simulation`；存在 `soil_moisture` 且为最近一次遥测携带；土壤湿度数据接收时间不超过 `soilMaxAgeSec`（默认 15 秒，本地接收时间，防止设备时钟偏差）；`soil_moisture < soilMoistureMin`；处于迟滞「已武装」状态；不在冷却时间；设备没有活动灌溉会话。
- **迟滞控制**：触发后立即解除武装；只有新的有效 `soil_moisture ≥ soilMoistureMax` 才重新武装，避免上下限附近反复启动。
- **执行中达到上限**：自动灌溉执行中若有效 `soil_moisture ≥ soilMoistureMax`，自动下发 `stop` 命令（`mode=automatic`），同样经过 MQTT 命令 + ACK 流程。
- **冷却时间**：自动命令成功完成后进入 `cooldownSec`（默认 10 秒，CLI/配置可调）冷却期，期间即使重新武装且低于下限也不触发。
- **单次最大时长**：`maxDurationSec`（默认 30 秒）限制自动灌溉时长，自动时长总是被限制在 `min(autoDurationSec, maxDurationSec)`；控制服务自身也有 `maxDurationSec` 校验。
- **失败/超时/取消锁定**：自动命令收到 `failed`/`rejected`、ACK 超时或取消后进入锁定态，**停止自动重复下发**；必须由用户关闭后重新启用自动灌溉才能清除锁定。
- 自动策略只操作一个目标设备（当前选中的模拟设备；未选择时取首个模拟设备）；多设备远程管理不在本阶段范围。

## 传感器数据语义（沿用 P1-R）

| 字段 | 含义 | 来源 | 说明 |
|---|---|---|---|
| `temperature` | 环境温度（℃） | SHT30 实测（`source=hardware`） | 不得由模拟值冒充实测数据 |
| `air_humidity` | 空气相对湿度（%RH） | SHT30 实测（`source=hardware`） | 原 `humidity` 字段已弃用并在解析时拒绝；不作为自动灌溉依据 |
| `light` | 环境光照强度（lx） | BH1750 实测（`source=hardware`） | 不作为自动灌溉依据 |
| `soil_moisture` | 土壤湿度（%） | 独立模拟数据（`source=simulation`） | **当前无真实土壤湿度传感器**；与 `air_humidity` 完全独立；自动灌溉唯一依据 |

- 数据来源统一值：`hardware` / `simulation`（代码、数据库、协议一致；历史文档中的 `simulator` 非现行值，未在代码中使用，不修改既有数据语义）。
- 硬件设备（`PLANT_HW_*`）只发送 `temperature`/`air_humidity`/`light`，不含 `soil_moisture`；缺失土壤湿度数据库存 `NULL`、界面显示「暂无数据」/「—」。
- 当前仅允许对模拟设备执行手动/自动灌溉；硬件设备在控制服务层被拒绝。

## SQLite 数据库（schema v2）

### 1. 数据库路径

- 默认：`QStandardPaths::AppDataLocation/plantcare.db`。本机实测：`C:\Users\郭\AppData\Roaming\PlantCare\PlantCare\plantcare.db`；不在源码/构建/当前工作目录；目录不存在自动创建。
- `--database <path>` 使用隔离数据库；自动化测试与集成脚本只使用临时数据库，不创建/打开正式用户数据库。
- 启动日志（界面日志区 + `--log-file` 回放）记录 `[数据库] 数据库已就绪：<路径>（schema v2，SQLite WAL）` 或失败原因、各数据加载结果、灌溉记录写入/失败信息。

### 2. Schema v1 → v2 迁移

- v1（上一阶段）：`plants`、`threshold_config`、`telemetry_records`、`irrigation_records`（基础列）与 5 个索引。
- v2 升级（`DatabaseManager::migrateToV2`，事务内原位执行，不删除/不重建表）：
  - `ALTER TABLE irrigation_records ADD COLUMN device_id TEXT NOT NULL DEFAULT ''`
  - `ALTER TABLE irrigation_records ADD COLUMN command_id TEXT NOT NULL DEFAULT ''`
  - `ALTER TABLE irrigation_records ADD COLUMN mode TEXT NOT NULL DEFAULT 'manual' CHECK(mode IN ('manual','automatic'))`
  - `ALTER TABLE irrigation_records ADD COLUMN ack_result TEXT NOT NULL DEFAULT ''`
  - `ALTER TABLE irrigation_records ADD COLUMN failure_reason TEXT NOT NULL DEFAULT ''`
  - 新增索引 `idx_irrigation_device_timestamp(irrigation_records.device_id, timestamp)`、`idx_irrigation_command_id(irrigation_records.command_id)`
- 迁移顺序：v0 → 事务内执行 v1 DDL + 校验 v1 + v2 迁移 + 校验 v2 + `PRAGMA user_version=2`；v1 → 先校验 v1 结构（损坏的 v1 明确报缺列/缺索引）→ 事务内 v2 迁移 + 校验 v2 + `user_version=2`；v2 → 只校验不重建；版本高于 2 拒绝打开且不修改文件；任意失败回滚。旧 v1 灌溉行保留并默认 `mode='manual'`、其余新列为空字符串，仍可正常加载。
- 完整 v2 索引（7 个）：`idx_plants_name`、`idx_telemetry_device_timestamp`、`idx_telemetry_timestamp`、`idx_telemetry_source_timestamp`、`idx_irrigation_timestamp`、`idx_irrigation_device_timestamp`、`idx_irrigation_command_id`。

### 3. `irrigation_records` v2 字段与语义

| 列 | 说明 |
|---|---|
| `timestamp` | 记录写入本地时间 `yyyy-MM-dd HH:mm:ss` |
| `device_id` | 模拟设备 ID（旧 v1 行为空） |
| `command_id` | 触发的最终命令 ID（start 或 stop；与 ACK 对应） |
| `trigger_type` | 如 `手动灌溉（模拟设备）`、`自动灌溉（模拟设备）`、`手动停止（模拟设备）`、`自动停止（模拟设备）`；模拟记录必含「模拟」 |
| `duration` | 灌溉时长（秒），停止命令记录保留会话启动时长 |
| `result` | 命令结果中文描述（必需含「模拟」）：`执行成功（仅模拟…）`、`执行失败（仅模拟）：…`、`拒绝执行（仅模拟）：…`、`已停止（停止命令 ACK 成功，仅模拟）`、`ACK 超时（仅模拟…）`、`命令发布失败（仅模拟…）`、`已取消（仅模拟…）` 等 |
| `mode` | `manual` / `automatic` |
| `ack_result` | `success` / `failed` / `rejected` / `timeout` / `publish_failed` / `cancelled`（旧 v1 行为空） |
| `failure_reason` | 失败/拒绝/超时/发布失败/取消原因（成功为空） |
| `source` | `simulation`（模拟执行）；模型仍兼容历史 `hardware` |
| `remark` | 补充：命令 ID、动作、模式、start 命令 ID、仅模拟/未控制真实水泵说明 |

记录写入时机：命令发布失败、ACK `failed`/`rejected`、ACK 超时、待处理命令取消时立即写入失败/超时/取消记录；`start` 的 ACK `success` 不立即写成功记录，而是在模拟时长完成或 `stop` ACK 成功后写入成功/已停止记录；`stop` 失败/拒绝会立即写入停止失败记录并让会话继续执行，时长结束后再写入启动成功记录。数据库写入失败时服务发出 `databaseError` 并记录日志，页面显示「灌溉记录写入数据库失败…」，不会静默忽略。

## 工程目录

```text
A:\QtCourse\PlantCare\
├── desktop\                       # Qt Widgets 桌面端（qmake 工程）
│   ├── PlantCare.pro
│   ├── main.cpp                   # 入口与命令行参数（含 --database / --auto-* / --irrigation-*）
│   ├── database\                  # SQLite DAL（DatabaseManager + 4 仓储，schema v2）
│   ├── models\                    # 设备状态、植物/阈值/遥测/灌溉记录模型
│   ├── mqtt\                      # MQTT 封装与协议解析（P1-R 行为保留 + parseCommandMessage/ACK 校验）
│   ├── services\
│   │   ├── irrigationpublisher.h/.cpp       # 命令发布抽象 + MqttIrrigationPublisher
│   │   ├── irrigationcontrolservice.h/.cpp  # 灌溉控制服务（命令/ACK/超时/状态/记录）
│   │   └── autoirrigationpolicy.h/.cpp      # 土壤湿度迟滞自动灌溉策略与安全限制
│   ├── ui\                        # 六页面（智能灌溉页已改造）
│   ├── services\ / resources\     # 预留
│   └── tests\
│       ├── unit_tests\            # MQTT/协议/设备状态单元测试（P1/P1-R 回归）
│       ├── irrigation_tests\      # 本阶段新增：协议命令/ACK、模拟设备、控制服务、自动策略测试
│       ├── test_publisher\        # 外部测试发布器
│       ├── db_tests\              # SQLite 数据库测试（含 v1→v2 迁移）
│       ├── app_tests\             # 桌面 UI/模型/控制服务集成测试
│       └── integration\           # 真实进程 MQTT + 模拟设备 + SQLite 集成测试脚本
├── simulator\irrigation_device\   # 独立模拟灌溉设备（qmake 控制台工程）
│   ├── irrigation_device.pro
│   ├── main.cpp
│   └── irrigationsimulatordevice.h/.cpp
├── firmware\bearpi-hm-nano2\      # 预留（未实现固件）
├── broker\                        # 本地/Docker Mosquitto 配置
├── docs\
│   ├── mqtt-protocol.md           # 协议（含灌溉命令/ACK 扩展）
│   ├── test-report.md             # 当前阶段测试结果 + 历史留档
│   ├── ai-usage.md
│   └── experiments\
│       ├── irrigation-control-report.md   # 本阶段开发与验证报告
│       ├── irrigation-test-artifacts\     # 本阶段测试证据
│       ├── sqlite-persistence-report.md / sqlite-test-artifacts\  # 上一阶段（保留）
│       ├── desktop-ui-report.md / ui-test-artifacts\              # 历史（保留）
│       └── p1-test-artifacts\ / p1r-test-artifacts\               # 历史留档（未修改）
└── README.md
```

Git 说明：本目录由父仓库 `A:\QtCourse` 统一管理；**不得**在 `PlantCare` 内执行 `git init`。当前分支 `plantcare`，全部改动保留在工作区未提交，未执行任何 Git 写操作。

## Qt 环境要求

| 组件 | 要求 / 本机路径 |
|---|---|
| Qt | 5.15.2（本机 `A:\QT\5.15.2\mingw81_64`） |
| Qt 模块 | Qt Core、Gui、Widgets、Network、Qt MQTT 5.15.2、Qt SQL（QSQLITE）、Qt Test（仅测试） |
| 编译器 | MinGW-W64 8.1.0 64-bit（`A:\QT\Tools\mingw810_64`） |
| 构建工具 | `qmake` + `mingw32-make` |
| 测试脚本 | Python 3（仅标准库） |
| Broker | Docker 镜像 `eclipse-mosquitto:2`（本机）或本机 Mosquitto 2.x |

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

运行示例（独立进程，不依赖桌面 UI）：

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

- 首次启动自动创建 `plantcare.db` 并初始化/迁移到 schema v2、写入默认阈值；后续启动加载既有植物/阈值/遥测历史/灌溉历史。
- 在「系统设置」配置 Broker 并连接后，启动独立模拟设备，即可在「智能灌溉」页看到该模拟设备并执行手动启动/停止、或启用自动灌溉；日志区与 `--log-file` 包含 `[灌溉]`、`[自动灌溉]`、`[数据库]` 等可定位日志。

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
| `--auto-soil-max-age <秒>` | 自动灌溉允许的 `soil_moisture` 最大数据年龄，默认 15 |
| `--irrigation-device <deviceId>` | 预选灌溉页模拟设备（设备上线后自动选中） |
| `--irrigation-duration <秒>` | 灌溉页手动时长（1~3600） |
| `--irrigation-start-after-ms <ms>` | 启动后 N 毫秒通过正常页面/控制服务路径请求手动启动（测试/集成用，0=关闭） |
| `--irrigation-stop-after-ms <ms>` | 启动后 N 毫秒通过正常页面/控制服务路径请求手动停止（测试/集成用，0=关闭） |
| `--screenshot <png>` / `--screenshot-delay-ms <ms>` | 延迟截取主窗口 |
| `--quit-after-ms <ms>` | 定时退出 |
| `--page <home\|environment\|irrigation\|devices\|plants\|settings>` | 启动页面，默认 `home` |
| `--window-size <WIDTHxHEIGHT>` | 初始窗口尺寸 |

## 自动化测试（全部使用临时数据库）

### 1. 灌溉控制测试（`irrigation_tests`，新增）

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

覆盖 15 个功能测试槽（含生命周期共 **17 passed, 0 failed, 0 skipped**）：

- 协议：合法 start/stop 命令解析、缺字段/错误类型/错误 `msg_type`/hardware 来源/错误 Topic/设备不一致/非法 action/duration/mode/expires_at 拒绝、旧式 P1 ACK 兼容但严格 ACK 校验拒绝 `accepted` 等；
- 模拟设备：正常启动/停止/时长自动结束、重复命令忽略、过期拒绝、故障注入（fail/reject）、响应延迟、离线忽略与恢复；
- 控制服务：完整命令→ACK→执行中→时长完成→SQLite 记录闭环、`seq` 递增、stop 命令+ACK 闭环；发布失败（未连接/MQTT 拒绝）；ACK 超时与迟到 ACK；错误设备/错误命令 ID/非法 ACK/重复 ACK；start 拒绝/失败、stop 失败/拒绝/publish failure 恢复执行并记录、待处理命令取消；设备离线/硬件设备/非法时长/未知设备拒绝；数据库写入失败（`database_error` 日志与事件）；
- 自动策略：默认关闭；启用后低于下限触发（`mode=automatic`、受最大时长限制）；缺失/过期/硬件来源/离线/高于下限/达到上限不误触发；迟滞（完成后未达到上限不重复触发，达到上限后恢复）；执行中达到上限自动 stop；冷却时间限制；执行失败/超时锁定并停止自动重复下发，需用户停用后重新启用。

本机实测：`Totals: 17 passed, 0 failed, 0 skipped`；证据 `docs/experiments/irrigation-test-artifacts/irrigation-tests.txt`。

### 2. 数据库测试（`db_tests`，含 v1→v2 迁移）

- 更新 schema 版本断言为 v2、7 个索引；新增 `migrationV1ToV2PreservesData`：构造真实 schema v1 数据库（含一条旧模拟灌溉记录）→ 打开时原位升级 v2（新增 5 列 + 2 索引）→ 旧行保留且默认值合法 → 新控制记录字段（device_id/command_id/mode/ack_result/failure_reason）写入/读取/重启保持 → 非法 mode/ack_result/deviceId/commandId 拒绝。
- 本机实测：**13 passed, 0 failed, 0 skipped**；证据 `irrigation-test-artifacts/db-tests.txt`。

### 3. 桌面端测试（`app_tests`）

```powershell
cd A:\QtCourse\PlantCare\desktop\tests
mkdir build\app_tests -Force
cd build\app_tests
& "A:\QT\5.15.2\mingw81_64\bin\qmake.exe" ..\..\app_tests\app_tests.pro -spec win32-g++ CONFIG+=release
& "A:\QT\Tools\mingw81_64\bin\mingw32-make.exe" -f Makefile.Release -j4
```

- 共 12 个功能测试槽（含生命周期 **14 passed, 0 failed, 0 skipped**）：保留植物/阈值/环境历史/导航/数据库故障测试，更新灌溉相关用例：
  - `mainWindowDeviceUpdatesAndSimulation`：通过注入的假发布器走真实页面 `irrigationStartButton` → 校验发布到 `command` Topic 的 QoS1/command_id/action/mode/duration → 状态「等待应答」且无记录（发布成功≠成功）→ 注入 ACK 成功 → 「执行中」→ 1 秒完成 → 「成功」+ SQLite 记录/首页记录 → 再次启动并点击停止按钮 → 停止命令 QoS1/ACK 等待 → 停止 ACK 成功 → 已停止记录；全程真实 `MqttClient` 未连接。
  - `mainWindowRestartRecovery`：首次运行真实页面命令+ACK+时长完成写入 1 条手动灌溉记录；第二次启动恢复植物/阈值/遥测/灌溉页 1 行 8 列记录与首页记录（`PLANT_SIM_IRR_001`/手动灌溉/执行成功/模拟）。
  - `irrigationAutoPolicyUiDefaults`（新增）：自动灌溉复选框默认不勾选、策略停用、配置文案含仅使用 `soil_moisture`/单次最大/冷却；模拟设备上线并上报低土壤湿度后，用户勾选开关 → 自动发布 `mode=automatic` 启动命令（duration 2）；取消勾选立即停用且不再下发。
  - `mainWindowDatabaseFailureVisible`：启动数据库失败时灌溉页无可用设备、手动启动显式失败；运行中模拟灌溉完成但数据库已关闭 → 页面显示「灌溉记录写入数据库失败…数据库尚未打开」，日志记录，首页不新增记录。
- 证据：`irrigation-test-artifacts/app-tests.txt`。

### 4. MQTT 回归单元测试（`unit_tests`，P1/P1-R 回归）

- 无 Broker：**86 passed, 0 failed, 1 skipped**（`clientBrokerIntegration` 跳过）。
- 带临时 Broker（`127.0.0.1:18884`）：**87 passed, 0 failed, 0 skipped**。
- 证据：`irrigation-test-artifacts/mqtt-unit-tests-no-broker.txt`、`mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log`。

### 5. 一键集成测试（真实进程：`PlantCare.exe` + 独立模拟设备 + 外部发布器 + 临时 Broker + 临时 SQLite）

```powershell
cd A:\QtCourse\PlantCare
python desktop\tests\integration\run_integration.py
```

- 每次运行创建独立临时数据库（`%TEMP%\plantcare-sqlite-integration-*\plantcare-integration.db`，脚本结束自动删除）并清理；默认输出到 `docs/experiments/irrigation-test-artifacts/`、临时容器 `plantcare-irrigation-mosquitto-test`（`127.0.0.1:18883`），不覆盖任何历史证据；可用 `PLANTCARE_INTEGRATION_ART` / `_SHOT` / `_CONTAINER` / `_PORT` 覆盖。
- 本阶段流程：
  1. 会话 1/2：保留 P1/P1-R/SQLite 回归（连接、5 订阅、遥测/拒绝/旧序号、SQLite 落库、Broker 断线重连、重启加载）；schema 断言更新为 v2、7 索引、v2 列存在；
  2. 会话 3a：独立模拟设备进程（`PLANT_SIM_IRR_001`，`source=simulation`，周期模拟遥测）+ 桌面端手动启动（`--irrigation-duration 2 --irrigation-start-after-ms 6000`）→ 真实 MQTT 命令发布 → 模拟设备接收并执行 → ACK `success` → 模拟时长 2 秒完成 → SQLite 写入手动成功记录（device_id/command_id/mode/duration/ack_result/source 校验）；
  3. 会话 3b：手动启动 8 秒 + 8 秒时停止 → 真实停止命令 → 模拟水泵停止并 ACK → SQLite 记录「已停止（停止命令 ACK 成功，仅模拟）」；
  4. 会话 3c：模拟设备遥测 `soil_moisture=20.0`（低于默认下限 25）+ 桌面端 `--auto-irrigation on --auto-duration 2` → 自动策略触发 → 命令 `mode=automatic` → ACK 成功 → 2 秒完成 → SQLite 自动成功记录（且运行期间仅下发 1 次启动命令）；
  5. 会话 3d：全新 `PlantCare.exe` 进程启动（无 Broker 连接）→ 日志「已加载灌溉记录 3 条」→ 数据行数不变 → 灌溉历史恢复截图。
- 本机实测：**TOTAL=81 PASS=81 FAIL=0**（原 52 项回归保留并更新 schema 断言 + 新增 29 项检查）。
- 证据：`irrigation-test-artifacts/integration-summary.txt`、`integration-console.txt`、`ui-irrigation-*.log`、`sim-irrigation-*.log`、`ui-messaging.log`、`ui-reconnect.log`、`sqlite-irrigation-*.png`、`broker*.log`。

## Broker 启动（本地开发）

> **注意**：默认端口 1883 仅用于本地开发。若 1883 已被其他项目（例如 `purrwatch-mosquitto` 容器）占用，**不要停止或删除其他项目的容器**；请改用本机端口 1884 并在界面中修改端口。自动化测试使用独立端口 18883/18884，不碰 1883。

```powershell
docker run -d --name plantcare-mosquitto --network bridge `
  -p 127.0.0.1:1883:1883 `
  -v "A:/QtCourse/PlantCare/broker/mosquitto.docker.conf:/mosquitto/config/mosquitto.conf:ro" `
  eclipse-mosquitto:2
docker logs -f plantcare-mosquitto
# 删除：docker rm -f plantcare-mosquitto（仅操作本阶段创建的容器）
```

`broker/mosquitto.conf` 使用 `listener 1883 127.0.0.1`，仅本机回环、匿名、不持久化，仅适合本地开发。

## 当前测试结果与文档

- 当前阶段测试结果、验收点对照与证据索引：`docs/test-report.md`（顶部当前阶段部分）。
- 本阶段详细开发与验证报告：`docs/experiments/irrigation-control-report.md`。
- 本阶段证据目录：`docs/experiments/irrigation-test-artifacts/`（构建日志、`db-tests.txt`、`irrigation-tests.txt`、`app-tests.txt`、MQTT 单元测试 86/87、集成 81 项 summary/console、模拟设备与 UI 日志、5 张截图、Broker 日志）。
- 历史阶段报告与证据：`docs/experiments/sqlite-persistence-report.md` / `sqlite-test-artifacts/`、`desktop-ui-report.md` / `ui-test-artifacts/`、`P1-mqtt-foundation-report.md` / `p1r-test-artifacts/`、`p1-test-artifacts/`（均保留未覆盖）。

## 本阶段未完成事项

- 不控制真实水泵、不接入真实土壤湿度传感器、不修改/烧录 BearPi-HM Nano2 固件、不做实板测试；灌溉执行仅由 `source=simulation` 的独立模拟设备完成。
- 不做云端控制、移动端控制、多设备远程管理、复杂 AI 灌溉决策；自动灌溉策略当前仅作用于一个目标模拟设备，不支持多设备并行策略。
- 自动灌溉配置（时长/冷却/最大时长/数据年龄）通过 CLI/代码设置，未在系统设置页提供持久化配置 UI；未持久化自动策略的启用状态（每次启动默认关闭，符合安全默认）。
- 告警记录与 MQTT 配置仍为会话内数据；未实现 LWT 接入与历史自动清理（不自动删除历史）。
- 所有数据库与 MQTT 服务调用仍在 UI 线程通过小事务/短超时/事件驱动实现，未引入后台线程或连接池。
- 本阶段所有改动保留在工作区，**未执行任何 Git 写操作**（未 add / commit / push / 切换或改写分支）。
