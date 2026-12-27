# PlantCare

PlantCare 是基于 Qt 5.15 的智能植物养护与自动灌溉系统（半实物 + 半模拟）。桌面端使用 **Qt 5.15.2 + C++ + Qt Widgets + Qt MQTT**，通过 **Mosquitto** 接收设备遥测并维护设备基础状态。

> 当前阶段：**P1-R（在已验收的 P1 工程初始化与 MQTT 通信基础上，修正传感器数据语义与协议字段）**。已实现桌面端工程骨架、MQTT 通信封装、v1 JSON 协议解析、基础设备状态/最新遥测管理和最小主窗口；**尚未实现**植物档案、阈值设置、灌溉控制、历史数据库及完整 UI，也未接入真实开发板。

## 传感器数据语义（P1-R）

| 字段 | 含义 | 来源 | 说明 |
|---|---|---|---|
| `temperature` | 环境温度（℃） | SHT30 实测（`source=hardware`） | 不得由模拟值冒充实测数据 |
| `air_humidity` | 空气相对湿度（%RH） | SHT30 实测（`source=hardware`） | 原 `humidity` 字段已弃用并在解析时拒绝 |
| `light` | 环境光照强度（lx） | BH1750 实测（`source=hardware`） | 仅硬件/环境数据使用 |
| `soil_moisture` | 土壤湿度（%） | 独立模拟数据（`source=simulation`） | **当前无真实土壤湿度传感器**；与 `air_humidity` 完全独立，不得互相替代 |

- 硬件设备（如 `PLANT_HW_001`）只发送 `temperature` / `air_humidity` / `light`，**不包含也不得包含 `soil_moisture`**；缺失土壤湿度不是错误，UI 显示 **「暂无数据」**，不显示 0%，不使用空气湿度代替。
- 模拟设备（如 `PLANT_SIM_001`）可提供四个字段：`temperature`、`air_humidity`、`light`、`soil_moisture`。
- 消息体中 `source` 继续严格区分 `hardware`（实测环境数据）与 `simulation`（模拟数据）；后续自动灌溉逻辑**只能依据土壤湿度 `soil_moisture` 判断**，不得依据空气湿度 `air_humidity` 或任何未标定来源的数据。本阶段不开发自动灌溉逻辑。
- 详细校验规则（数值类型、范围、旧字段拒绝、硬件禁止 `soil_moisture` 等）见 `docs/mqtt-protocol.md`。

## 工程目录

```text
A:\QtCourse\PlantCare\
├── desktop\                       # Qt Widgets 桌面端（qmake 工程）
│   ├── PlantCare.pro
│   ├── main.cpp
│   ├── ui\mainwindow.h/.cpp       # 最小主窗口：连接控制、状态、日志、设备状态与最新遥测表
│   ├── mqtt\                      # 独立 MQTT 通信模块（与 UI 解耦）
│   │   ├── mqttmessage.h/.cpp     # 消息结构、枚举、设备 ID 校验
│   │   ├── mqttprotocol.h/.cpp    # Topic 构造、订阅过滤器、JSON 解析与传感器字段校验
│   │   └── mqttclient.h/.cpp      # QMqttClient 封装：连接/重连/订阅/发布/错误
│   ├── models\
│   │   ├── devicestate.h          # 设备基础状态 + 最新遥测传感器字段（温度/空气湿度/光照/土壤湿度）
│   │   └── devicestatusmanager.h/.cpp  # 按 device_id 维护状态、传感器字段、心跳超时、旧序号过滤
│   ├── services\                  # 预留（P2+）
│   ├── database\                  # 预留（P2+）
│   ├── resources\                 # 预留
│   └── tests\                     # 单元测试、外部测试发布器、集成测试脚本
├── firmware\bearpi-hm-nano2\      # 预留（P1 未实现固件）
├── simulator\                     # 预留（P1 未实现正式模拟器）
├── broker\
│   ├── mosquitto.conf             # 本地开发配置（仅 127.0.0.1:1883）
│   └── mosquitto.docker.conf      # Docker 容器内配置（宿主只映射到 127.0.0.1）
├── docs\
│   ├── requirements.md            # 项目需求与 P1 范围
│   ├── architecture.md            # 系统架构与模块关系
│   ├── mqtt-protocol.md           # MQTT Topic、JSON 信封、校验规则与 QoS 建议
│   ├── hardware-test.md           # 硬件开发条件与测试状态（P1 未操作硬件）
│   ├── test-report.md             # P1-R 当前测试结果 + 原 P1 测试结果留档
│   ├── ai-usage.md                # AI 辅助使用说明
│   └── experiments\
│       ├── P0-environment-and-mqtt-audit.md   # P0 历史报告（未修改）
│       ├── P0-B-qt-mqtt-and-git-report.md     # P0-B 历史报告（未修改）
│       ├── P1-mqtt-foundation-report.md      # P1 报告 + 末尾追加 P1-R 修正记录
│       ├── qt-mqtt-probe\         # P0-B 最小 Qt MQTT 验证工程
│       ├── p1-test-artifacts\     # 原 P1 测试证据（字段 humidity，历史留档，未修改）
│       └── p1r-test-artifacts\    # P1-R 测试证据（air_humidity / soil_moisture 语义）
└── README.md
```

Git 说明：本目录由父仓库 `A:\QtCourse` 统一管理；**不得**在 `PlantCare` 内执行 `git init`。

## Qt 环境要求

| 组件 | 要求 / 本机路径 |
|---|---|
| Qt | 5.15.2（本机 `A:\QT\5.15.2\mingw81_64`） |
| Qt 模块 | Qt Core、Gui、Widgets、Network、**Qt MQTT 5.15.2**（P0-B 已安装）；Qt Test（仅测试） |
| 编译器 | MinGW-W64 8.1.0 64-bit（`A:\QT\Tools\mingw810_64`） |
| Qt Creator | 20.0.1（可选），默认 Kit `qt.qt5.5152.win64_mingw81_kit` |
| 构建工具 | `qmake` + `mingw32-make` |
| 测试脚本 | Python 3（仅标准库；本机 `python`） |
| Broker | Docker 镜像 `eclipse-mosquitto:2`（本机）或本机 Mosquitto 2.x |

Qt MQTT 不可用时的现象：`qmake` 报 `Project ERROR: Unknown module(s) in QT: mqtt`。本机安装记录见 `docs/experiments/P0-B-qt-mqtt-and-git-report.md`。

## 编译与运行

以下命令在 `cmd` / PowerShell / Git Bash 中均可按路径调整后执行。

### 1. 编译桌面端（影子构建，产物在 `desktop\build\`，被 `.gitignore` 忽略）

```powershell
cd A:\QtCourse\PlantCare\desktop
mkdir build\app -Force
cd build\app
& "A:\QT\5.15.2\mingw81_64\bin\qmake.exe" ..\..\PlantCare.pro
& "A:\QT\Tools\mingw810_64\bin\mingw32-make.exe" -j4
```

生成 `desktop\build\app\release\PlantCare.exe`。

### 2. 运行

```powershell
$env:PATH = "A:\QT\5.15.2\mingw81_64\bin;A:\QT\Tools\mingw810_64\bin;$env:PATH"
cd A:\QtCourse\PlantCare\desktop\build\app\release
.\PlantCare.exe
```

主窗口说明：
- 输入 Broker 地址、端口、Client ID，点击 **连接** / **断开**；
- 状态灯与文字显示：未连接 / 连接中 / 已连接 / 连接异常，等待重连；
- 连接成功后自动订阅 5 个 Topic 过滤器（见 `docs/mqtt-protocol.md`），订阅结果、收发消息、拒绝原因、错误均写入 **消息日志**；
- **设备基础状态与最新遥测** 表按 `device_id` 展示来源（hardware/simulation）、在线/超时/离线状态、温度、空气湿度（`air_humidity`）、光照、土壤湿度（`soil_moisture`）、序号、最近消息时间（UTC）、最近类型；缺失字段显示 **暂无数据**。表中同时有说明：SHT30/BH1750 为实测环境数据，当前无真实土壤湿度传感器，土壤湿度仅来自独立模拟数据。最近心跳时间仍完整记录在消息日志中。

命令行选项（主要用于自动化测试与排障）：

| 选项 | 说明 |
|---|---|
| `--host <host>` / `--port <port>` | Broker 地址/端口，默认 `127.0.0.1` / `1883` |
| `--client-id <id>` | Client ID，默认 `plantcare-desktop-<pid>` |
| `--autoconnect` | 启动后自动连接 |
| `--heartbeat-timeout <秒>` | 心跳超时阈值，默认 30 秒 |
| `--log-file <path>` | 将界面日志同步写入 UTF-8 文件（测试/排障用） |
| `--screenshot <png>` / `--screenshot-delay-ms <ms>` | 延迟截取主窗口（测试证据用） |
| `--quit-after-ms <ms>` | 定时退出（测试用） |

## Broker 启动（本地开发）

> **注意**：默认端口 1883 仅用于本地开发。若 1883 已被其他项目（例如旧课程项目的 `purrwatch-mosquitto` 容器）占用，**不要停止或删除其他项目的容器**；请等待释放，或改用本机端口 1884（如 `-p 127.0.0.1:1884:1883`）并在界面中把端口改为 1884。P1 自动化测试使用独立端口 18883，不碰 1883。

### 方式 A：Docker（本机推荐，使用 `eclipse-mosquitto:2`）

```powershell
docker run -d --name plantcare-mosquitto --network bridge `
  -p 127.0.0.1:1883:1883 `
  -v "A:/QtCourse/PlantCare/broker/mosquitto.docker.conf:/mosquitto/config/mosquitto.conf:ro" `
  eclipse-mosquitto:2
docker logs -f plantcare-mosquitto
```

- 宿主端口只发布到 `127.0.0.1:1883`，不对局域网/公网暴露。
- 停止并删除本容器：`docker rm -f plantcare-mosquitto`（仅操作本阶段创建的容器）。

### 方式 B：本机 Mosquitto（若已安装）

```powershell
mosquitto -c A:\QtCourse\PlantCare\broker\mosquitto.conf -v
```

`broker/mosquitto.conf` 使用 `listener 1883 127.0.0.1`，仅监听本机回环地址、允许匿名、不做持久化，仅适合本地开发；不要用于公网或非受信网络。

## MQTT 通信测试

### 1. 构建测试程序

```powershell
# 单元测试（协议解析、设备状态）
cd A:\QtCourse\PlantCare\desktop\tests
mkdir build\unit_tests -Force
cd build\unit_tests
& "A:\QT\5.15.2\mingw81_64\bin\qmake.exe" ..\..\unit_tests\unit_tests.pro
& "A:\QT\Tools\mingw810_64\bin\mingw32-make.exe" -j4

# 外部测试发布器（独立进程、独立 Client ID 的 QMqttClient）
cd A:\QtCourse\PlantCare\desktop\tests
mkdir build\test_publisher -Force
cd build\test_publisher
& "A:\QT\5.15.2\mingw81_64\bin\qmake.exe" ..\..\test_publisher\test_publisher.pro
& "A:\QT\Tools\mingw810_64\bin\mingw32-make.exe" -j4
```

### 2. 无 Broker 单元测试

```powershell
$env:PATH = "A:\QT\5.15.2\mingw81_64\bin;A:\QT\Tools\mingw810_64\bin;$env:PATH"
cd A:\QtCourse\PlantCare\desktop\tests\build\unit_tests\release
.\plantcare_unit_tests.exe
```

不带 `PLANTCARE_TEST_HOST/PORT` 时，`clientBrokerIntegration` 会 `SKIP`，其余 86 项通过（P1-R：含传感器字段语义校验、旧字段 `humidity` 拒绝、硬件无土壤湿度/硬件禁止土壤湿度、`air_humidity` 与 `soil_moisture` 独立存储等测试）；设置 Broker 后 87 项全部通过。

### 3. 一键集成测试（推荐，自动启动/清理临时 Broker）

```powershell
cd A:\QtCourse\PlantCare
python desktop\tests\integration\run_integration.py
```

脚本行为：
- 使用独立容器名 `plantcare-p1-mosquitto-test`、独立宿主端口 `127.0.0.1:18883`、独立数据目录 `docs/experiments/p1r-test-artifacts/broker-test-data`（测试后清理），镜像 `eclipse-mosquitto:2`；**不触碰**其他项目的容器/端口；
- 启动真实 `PlantCare.exe`（Windows 平台插件，带 `--autoconnect --log-file ... --screenshot ...`），用独立 `plantcare-test-publisher.exe` 进程向 Broker 发布消息；
- 验证连接、5 个订阅、硬件 telemetry（`PLANT_HW_001`，含 `temperature`/`air_humidity`/`light`，无 `soil_moisture`）、模拟 telemetry（`PLANT_SIM_001`，四字段独立）、status/heartbeat/ack/alarm、10 类非法消息拒绝（含非法 `air_humidity`/`soil_moisture` 类型、旧字段 `humidity`、硬件携带 `soil_moisture`）、旧序号忽略、Broker 停止检测与重启后自动重连/重新订阅/继续收消息；
- 证据输出到 `docs/experiments/p1r-test-artifacts/`：`ui-messaging.log`、`ui-reconnect.log`、`publisher-transcript.log`、`broker.log`、`p1-ui-mainwindow.png`、`integration-summary.txt`、`integration-run.log`；**原 P1 证据 `docs/experiments/p1-test-artifacts/` 保持不变**，仅作历史留档。

若已手动启动 Broker，也可直接运行带环境变量的单元测试（会执行 `clientBrokerIntegration`）：

```powershell
$env:PLANTCARE_TEST_HOST = "127.0.0.1"
$env:PLANTCARE_TEST_PORT = "18883"
cd A:\QtCourse\PlantCare\desktop\tests\build\unit_tests\release
.\plantcare_unit_tests.exe
```

P1-R 当前测试结果、证据与限制见 `docs/test-report.md` 与 `docs/experiments/P1-mqtt-foundation-report.md` 末尾的“P1-R 修正记录”；原 P1 测试结果在 `docs/test-report.md` 与 `docs/experiments/p1-test-artifacts/` 中留档，未被本轮结果替代或改写。
