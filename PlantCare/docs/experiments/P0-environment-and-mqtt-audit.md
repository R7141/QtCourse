# PlantCare P0 环境与 MQTT 代码复用审查报告

| 项目 | 内容 |
|---|---|
| 项目名称 | PlantCare |
| 阶段 | P0：开发环境与 MQTT 代码复用审查 |
| 审查日期 | 2026-12-26 |
| 正式工作区 | `A:\QtCourse\PlantCare` |
| 审查对象（只读） | 旧 MQTT 工程 `A:\桌面\purrwatch`（PurrWatch）及其本机/虚拟机开发环境 |
| 审查方式 | 只读检查源码、配置、Git 状态、构建日志与测试证据；在系统临时目录做最小 Qt 编译探针；未修改旧项目，未安装/升级/卸载任何组件，未烧录或操作硬件，未执行任何 Git 写操作 |
| **P0 最终状态** | **`P0_BLOCKED`** |

---

## 0. 结论摘要

1. **工作区**：`A:\QtCourse\PlantCare` 已存在，目录为空，无其他项目遗留文件。但它是现有 Git 仓库 `A:\QtCourse`（分支 `main`，HEAD `9a6f3b2`，工作区干净）的一个子目录，目前**不是独立 Git 仓库**。`A:\QtCourse\PlantCare` 下的内容会被父仓库视为未跟踪内容。
2. **旧 MQTT 实现位置**：本机检索到的唯一完整 MQTT 实现位于另一个独立项目 `A:\桌面\purrwatch`（PurrWatch，Git 分支 `feat/guobiru-n4-sensor-integration`，HEAD `5a299a0`，工作区干净）。其形态为：
   - BearPi-HM Nano2 固件：自建 C 语言 MQTT 3.1.1 客户端（`pw_mqtt.c`）+ 联网任务（`n5_net.c`）+ 旧节点命令处理（`purrwatch_main.c`）；
   - Python 后端：`paho-mqtt` 订阅端（`backend/app/mqtt_client.py`）+ 入库/在线状态/设备指令与超时逻辑；
   - Python 模拟器：传感器模拟器（`simulator/sensor_sim.py`）与虚拟智能设备模拟器（`simulator/virtual_devices.py`）。
   - **没有发现任何 Qt/C++ 桌面端 MQTT 实现**；全盘检索未发现 `QMqttClient` / `QtMqtt` / `Qt5Mqtt` 代码。旧项目的“桌面端”是 Python FastAPI + Vue 3，不是 Qt。
3. **MQTT 复用分类**：按完整功能计，11 项检查项中 **ADAPT 10 项、MISSING 1 项（ACK，固件与桌面端缺失；仅 Python 虚拟设备模拟器有可借鉴的 ACK 模式）**，整体没有可直接原样 `REUSE` 的完整功能（旧实现全部耦合 PurrWatch 的 Topic、配置、JSON 字段与业务模型）。组件层面 `n5_policy.c`、`n5_ring.c`、`pw_mqtt.c` 协议核心、`pw_net.c` 属于可选择性移植的候选，但均需重新命名、配置化或补强。
4. **Qt 5.15 环境**：本机安装 Qt **5.15.2**（`A:\QT\5.15.2\mingw81_64`）、Qt Creator **20.0.1**、MinGW **8.1.0 64-bit**，默认 Kit `qt.qt5.5152.win64_mingw81_kit`。
   - Qt Widgets：**可用**（最小探针编译并运行成功）。
   - Qt SQL：**可用**，运行时驱动 `QSQLITE` 打开内存库并执行查询成功。
   - **Qt MQTT：不可用**（无头文件、无库、无 qmake 模块；`QT += mqtt` 报 `Project ERROR: Unknown module(s) in QT: mqtt`，退出码 3）。
   - **Qt Charts：不可用**（`QT += charts` 报 `Unknown module(s) in QT: charts`，退出码 3）。
5. **Nano2 与 E53-IA1 条件**：旧项目在 BearPi-HM Nano2 + E53-IA1 上已具备并实测过 SHT30、BH1750 采集以及 Wi-Fi/MQTT 遥测、状态心跳、断线重连；但 LWT 在 N5-D 固件上**未独立实测**，N5 固件**不订阅命令也不发送 ACK**，且固件中没有土壤湿度/水泵/灌溉执行驱动，只有环境采集。SDK 构建环境位于 VMware 虚拟机 `A:\VMware\BearPi-HM_Nano2.vmx` 内，本次未启动虚拟机，当前 SDK 的交互式可构建状态为 `UNKNOWN`；当前 Windows 未枚举到任何 COM/CH340 串口。
6. **阻塞问题**：
   - **阻塞项 B1**：Qt MQTT 模块缺失，无法用当前 Kit 编译最小 `QMqttClient` 测试程序；而且旧项目没有可移植的 Qt MQTT 代码，桌面端 MQTT 通信需要先确定 Qt MQTT 获取/替代方案，再开发。
   - **需先决策项 B2**：PlantCare 位于 `A:\QtCourse` Git 工作树内部，独立仓库初始化方式需要用户确认（不建议在未确认时直接 `git init` 造成嵌套仓库与父仓库未跟踪混杂）。
7. **是否建议进入 P1**：**暂不建议直接进入 P1**。应先由用户决定 Qt MQTT 解决方案（以及 Git 归属方式），再启动 P1；P1 方案见第 8 节，本轮未执行任何 P1 工作。

---

## 1. 审查范围、方法与证据口径

### 1.1 实际检查范围

- 指定工作区：`A:\QtCourse\PlantCare` 及父级 `A:\QtCourse`（只读）。
- 当前会话目录：`A:\桌面\2026秋季学期Qt应用程序开发课程设计材料`（仅列为环境背景，未修改）。
- 旧项目：`A:\桌面\purrwatch`（只读；含固件、后端、模拟器、部署、文档与 Git 状态）。
- 嵌入式课程实验：`A:\桌面\嵌入式\实验1`、`实验2`（只读确认仅 LED 与 SHT3x 编解码/服务内容，无 MQTT）。
- Qt 安装：`A:\QT`、Qt Creator 用户配置 `C:\Users\郭\AppData\Roaming\QtProject`。
- Nano2 相关环境：`A:\VMware`、`A:\桌面\Ubuntu\BearPi-HM_Nano2_Ubuntu镜像`、`A:\BurnTool_H3863`、`A:\DevEco Studio`、Docker 容器列表。
- 检索范围：对 `A:\桌面`、`A:\QtCourse`、`A:\QT`、`A:\新建文件夹`、`C:\Users\郭`（排除 `.venv`、`node_modules`、`site-packages`、缓存与工具自带目录）做文件名与内容检索（`*mqtt*`、`*bearpi*`、`*e53*`、`*sht30*`、`*bh1750*`、`*nano2*`、`*openharmony*`、`QMqtt`、`QtMqtt`、`Qt5Mqtt` 等）。

### 1.2 验证等级定义（用于区分“已有实现 / 已测试 / 仅存在未验证”）

| 等级 | 含义 |
|---|---|
| 已实测（旧项目证据） | 旧项目文档、构建日志、串口/数据库摘要或测试日志明确记录了通过结果；本轮只读复核了文档与部分原始摘要是否存在，**未重新运行旧项目测试或实板测试** |
| 部分验证 | 有实现且有部分测试证据，但覆盖范围不足或关键路径未验证 |
| 有源码未验证 | 源码存在，但没有找到针对该路径的独立验证证据 |
| 需为 PlantCare 重新适配 | 即使旧实现已实测，Topic、JSON、身份、命令模型或数据语义也必须改变，迁移后需重新测试 |
| `UNKNOWN` | 现有代码/证据无法确认，不做猜测 |

### 1.3 合规声明

- 只读审查旧项目，未修改、删除、覆盖、迁移其任何文件；审查前后 `git -C "A:\桌面\purrwatch" status` 均为干净。
- 未执行 `git add / commit / push / merge / reset / checkout` 等写操作，未切换分支、未修改远程。
- 未安装、升级、卸载 Qt、编译器、OpenHarmony SDK 或任何工具。
- 未连接开发板、未烧录、未串口采样、未操作扩展板。
- Qt 编译探针建在系统临时目录 `C:\Users\郭\AppData\Local\Temp\opencode\plantcare_p0_audit`（非正式工程文件），用后已清理。
- 本阶段在正式工作区内**只写入了本报告文件**。

---

## 2. P0-1：PlantCare 工作区检查

### 2.1 检查结果

| 检查项 | 结果 | 检查依据 |
|---|---|---|
| 工作区是否存在 | 存在 | `ls -la "A:\QtCourse\PlantCare"` 仅返回 `.`、`..`；目录修改时间 2026-12-26 17:32 |
| 已有文件/目录 | 空目录，0 个条目 | `find "A:\QtCourse\PlantCare" -mindepth 1 \| wc -l` 输出 `0` |
| 是否已初始化独立 Git 仓库 | 否 | 在 `PlantCare` 内执行 `git rev-parse --show-toplevel` 返回 `A:/QtCourse`；`--show-prefix` 返回 `PlantCare/`，说明它属于父仓库 |
| 父仓库 Git 状态（写入报告前） | 干净 | `git status --short --branch` 仅显示 `## main...origin/main`；`git status --porcelain --untracked-files=all` 行数 `0` |
| 父仓库分支 / HEAD | `main`，`9a6f3b2`（2026-12-07 22:00:12 +0800，`fix(lab4): 修复连接首包丢失并放大服务器日志字号`） | `git branch --show-current`、`git log -1` |
| 父仓库远程 | `origin https://github.com/R7141/QtCourse.git` | `git remote -v` |
| `PlantCare` 是否被父仓库跟踪 | 否，`git ls-files PlantCare` 行数 `0` | 同上 |
| `PlantCare` 是否被 `.gitignore` 忽略 | 否，`git check-ignore -v PlantCare` 无输出 | 父仓库 `.gitignore` 只忽略构建产物、Qt Creator 用户文件等，不忽略 `PlantCare` |
| 是否存在未提交修改 | 无（写入本报告前） | 同上 |
| 是否存在其他项目遗留内容 | `PlantCare` 内无；父仓库有其他课程实验目录 `lab2`、`lab3`、`lab4`、`samp2_4App`、`samp4_13TableWidget`、`test1` | `ls -la A:\QtCourse`；这些目录与 PlantCare 无引用关系，未做任何操作 |
| 是否满足独立工程初始化条件 | **目录内容层面满足**（空目录、无遗留）；**Git 层面需先决策**：PlantCare 会嵌套在 `QtCourse` 仓库中 | 见风险 R3 |

### 2.2 写入本报告后的预期变化

本报告写入后，父仓库 `A:\QtCourse` 会把 `PlantCare/` 显示为未跟踪目录（`?? PlantCare/`），这是唯一由本轮产生的仓库状态变化；未执行 `git add`，因此不会进入暂存区或提交。旧项目 `A:\桌面\purrwatch` 的 Git 状态不受影响。

### 2.3 建议目录结构（仅建议，本阶段未创建）

本阶段按任务要求“只需提出结构建议，不要求一次性创建全部目录或源码文件”。实际只创建了 `docs/experiments/` 用于存放本报告；建议的完整结构见第 6 节。

---

## 3. P0-2：已有 MQTT 通信实现审查

### 3.1 代码定位过程与结论

- 文件名检索 `*mqtt*`、`*bearpi*`、`*nano2*` 等，在 `A:\桌面`、`A:\QtCourse`、`A:\QT` 范围内只命中：
  - `A:\桌面\purrwatch` 下的固件、后端、模拟器、部署与文档；
  - 工具链/第三方包自带文件（如 `A:\新建文件夹\Lib\site-packages\scapy\contrib\mqtt.py`、MATLAB 自带 Mosquitto 头文件），与“此前实现的 MQTT 通信代码”无关。
- 内容检索 `QMqtt|QtMqtt|Qt5Mqtt|QMqttClient`：在 `A:\桌面`、`A:\QtCourse`、`C:\Users\郭\Documents`、`C:\Users\郭\source` 等范围**无命中**；`C:\Qt` 不存在，仅有一套 Qt 5.15.2 安装且不含 QtMqtt。
- `A:\QtCourse` 内的 `lab4` 是多线程 TCP 聊天室（JSON 行协议），不是 MQTT；`A:\桌面\嵌入式\实验1/2` 为 LED 与 SHT3x 编解码/服务，不含 MQTT。
- 因此，P0-2 的审查对象确定为 **PurrWatch 项目（只读）**。需要特别指出：PurrWatch 是独立的“宠物监测”项目（`pet/*` Topic、`env-01`/`pir-01`/`smoke-01` 节点、猫相关业务），不是 PlantCare 的旧版本；老代码只能作为协议/驱动/联网模式参考，不能整工程复制。

### 3.2 旧项目只读基线信息

| 项目 | 值 |
|---|---|
| 路径 | `A:\桌面\purrwatch` |
| 分支 | `feat/guobiru-n4-sensor-integration`（跟踪 `origin/feat/guobiru-n4-sensor-integration`） |
| HEAD | `5a299a0`（2026-12-26 16:59:54 +0800，`docs(experiments): 记录 N6-G 轻量端到端测试结果`） |
| 工作区状态 | 干净（`git status --short --branch` 无文件变更条目） |
| 远程 | `https://github.com/xingxiangshicheng11/purrwatch.git` |
| 本轮是否修改 | 否（只读） |

### 3.3 关键源码文件与功能清单

#### 3.3.1 固件（BearPi-HM Nano2，C）

| 文件（相对 `firmware/bearpi-hm-nano2/`） | 行数 | 关键内容 / 函数 | 与 MQTT 的关系 |
|---|---:|---|---|
| `app/purrwatch_node/pw_mqtt.c` / `.h` | 503 / 57 | `PwMqttConnect`（L325）、`PwMqttSubscribe`（L410）、`PwMqttPublish`（L455）、`PwMqttPoll`（L262）、`PwMqttDisconnect`（L488）、`ReadPacket`（L134）、`CheckKeepalive`（L239） | 自建非阻塞 MQTT 3.1.1 客户端（基于 lwIP socket），支持 CONNECT/CONNACK、SUBSCRIBE/SUBACK、PUBLISH（QoS0/1，入站 QoS1 回 PUBACK）、PINGREQ/PINGRESP、LWT |
| `app/purrwatch_node/pw_net.c` / `.h` | 597 / 45 | `PwNetEnsureWifi`、`PwTimeStart`、`PwTimePoll`、`PwUptimeMs`、`PwEpochMs`、`PwTimeIsSynced` | Wi-Fi STA/DHCP 重连与非阻塞 SNTP（UDP/123），为 MQTT 提供网络与时间基准 |
| `src/n5_net.c` / `include/n5_net.h` | 462 / 38 | `BuildStatusJson`（L148）、`PublishStatus`（L168）、`ConnectBroker`（L187）、`PublishTelemetry`（L219）、`N5NetTask`（L252）、`n5_net_start`（L379）、`n5_net_submit_frame`（L424） | N5 网络任务：Wi-Fi → MQTT 连接 → ONLINE；发布 retained 状态/10s 心跳、遥测；LWT 为同主题 `online:false`；断线退避重连；消费 Ring 帧 |
| `src/n5_payload.c` / `include/n5_payload.h` | 322 | `n5_payload_from_frame`（L133）、`n5_payload_to_json`（L204）、`n5_payload_build_json`（L286） | 板型字段过滤与 JSON 序列化，输出 `pet/sensor/<node>/telemetry` 的旧格式 payload |
| `src/n5_identity.c` / `include/n5_identity.h` | 121 | `n5_identity_build_telemetry_topic`、`n5_identity_build_status_topic`、`n5_identity_build_client_id`、`n5_identity_build_fallback_client_id` | 由 `node_id` 构造 `pet/sensor/<node>/...` 与 `purrwatch-<node>-<mac>` Client ID |
| `src/n5_ring.c`、`src/n5_policy.c` | — | 固定 16 帧 Ring（drop-newest）；`n5_policy_next_backoff_ms`（2s→30s）、`n5_policy_time_reached`（32 位回绕安全） | 采样/联网解耦与重连退避 |
| `app/purrwatch_node/purrwatch_main.c` | 415 | `OnSamplingCommand`（L145）、`BuildTelemetryJson`（L112）、`ConnectBroker`（L235）、`PurrwatchTask`（L271） | **旧 MQTT 节点任务**：订阅 `pet/sensor/<node>/cmd/sampling`，用 cJSON 解析 `mode`/`duration_s`，切换 focus/normal；README 明确“不参与 N5-C/D 单板构建” |
| `app/purrwatch_node/BUILD.gn` | 93 | GN 参数 `n4_board`、`n5_net`、`buzzer_test`；`n5_net=true` 时加入 `pw_net.c`、`pw_mqtt.c`、`n5_*.c` 源与 include_dirs | 联网构建开关；显式不链接 Paho / `mqtt_al` |
| `app/purrwatch_node/purrwatch_config.example.h` | — | `PURRWATCH_WIFI_SSID/PASSWORD`、`PURRWATCH_MQTT_HOST/PORT`、`PURRWATCH_NODE_ID`、`PURRWATCH_TOPIC_PREFIX "pet"`、keepalive/心跳/SNTP 参数 | 编译期配置模板；真实 `purrwatch_config.h` 被 `.gitignore` 忽略，本次未查看任何密钥 |

#### 3.3.2 Python 后端（服务端参考，不是桌面端）

| 文件（相对 `A:\桌面\purrwatch\`） | 行数 | 关键内容 / 函数 | 与 MQTT 的关系 |
|---|---:|---|---|
| `backend/app/mqtt_client.py` | 96 | `publish_message`（L8）、`_sensor_topic_node`（L18）、`_dispatch`（L26）、`start_mqtt_client`（L54）、`stop_mqtt_client`（L88） | 使用 `paho-mqtt` 2.x（`CallbackAPIVersion.VERSION2`），`client_id="purrwatch-backend"`，连接后订阅 `pet/#`；`on_message` 里 `json.loads`，解析失败直接忽略；`publish_message` 未指定 QoS（即 QoS 0） |
| `backend/app/services/ingest.py` | 1024 | `ingest_telemetry`（L181）、`ingest_sensor_status`（L808）、`ingest_device_ack`（L979） | 遥测字段白名单/字段隔离/重复 `(node_id, ts_ms)` 幂等；`status` 在线/离线与离线告警；设备 ACK 更新控制命令状态 |
| `backend/app/services/device_manager.py` | — | `execute_command`（L125） | 生成 `command_id`（`cmd-<uuid10>`）、记录 `pending`、`publish_message` 下发设备命令 |
| `backend/app/services/monitor.py` | — | `check_offline_sensor_nodes`（L59）、`check_offline_devices`（L97）、`check_command_ack_timeouts`（L193） | 超时离线判定（默认 30s）与命令 ACK 超时失败逻辑 |
| `backend/tests/` | — | `test_command_timeout.py`、`test_n5_backend_protocol.py`、`test_n6_sensor_pipeline.py` 等 | 后端协议、LWT/离线恢复（通过受控 status 消息）、命令超时测试 |

说明：当前 `mqtt_client.py` 的 `_sensor_topic_node` 已严格判断 `len(parts) == 4`、前缀 `pet/sensor/`、后缀 `telemetry|status`，并把 Topic 中的节点段作为 `expected_node_id` 传给入库函数；`ingest_telemetry` / `ingest_sensor_status` 会拒绝 payload `node_id` 与 Topic 不一致或缺失的消息。早期 `docs/experiments/n5-backend-protocol-audit.md` 中“未交叉校验、缺省 `bowls-01`”的描述已与当前源码不一致，应以当前源码与 `test_n6_sensor_pipeline.py::test_topic_payload_mismatch_and_missing_node_id_are_rejected` 为准。

#### 3.3.3 Python 模拟器

| 文件（相对 `A:\桌面\purrwatch\`） | 行数 | 关键内容 / 函数 | 与 MQTT 的关系 |
|---|---:|---|---|
| `simulator/sensor_sim.py` | 513 | `parse_sampling_command`（L74）、`SamplingController`（L114）、`run_mqtt`（L208） | paho 传感器节点替身：遥测 QoS0、状态 `online:true/false` QoS1 retained、10s 心跳、`will_set` LWT、`reconnect_delay_set(1, 30)`、订阅采样命令 QoS1、崩溃退出模拟 LWT |
| `simulator/virtual_devices.py` | 360 | `parse_command`（L147）、`apply_command`（L121）、`build_ack_payload`（L112）、`_run_device`（L202）、`on_message`（L226） | paho 虚拟智能设备（空调/风扇/加湿器/出粮器）：订阅 `pet/device/{id}/command` QoS1，执行后发布 `state` 与 `ack` QoS1，`will_set` 离线 LWT；**未做 command_id 去重** |
| `simulator/verify_mqtt.py`、`simulator/tests/` | 409 等 | `verify_lwt`（L326）、`test_reconnect.py`、`test_subscribe.py`、`test_virtual_devices.py` 等 | Python 模拟器端到端/MQTT 订阅/LWT/重连测试；测的是 Python 模拟器，不是 C 固件客户端 |

### 3.4 功能逐项审查与分类

分类口径：以一个完整的 PlantCare MQTT 功能为单位；旧实现全部绑定 PurrWatch 的 `pet/*` Topic、`PURRWATCH_*` 配置、旧 JSON 字段和业务语义，所以整体上不存在无需改动即可 `REUSE` 的完整功能。组件级可直接复用的部分另见 3.5。

| # | 功能 | 旧实现位置与关键函数 | 分类 | 验证状态 | 依据与 PlantCare 适配要点 |
|---|---|---|---|---|---|
| 1 | MQTT 初始化 | 固件：`pw_mqtt.c`（`PwMqttConnect` L325）、`n5_net.c`（`n5_net_start` L379、`N5NetTask` L252）、`BUILD.gn`；后端：`mqtt_client.py::start_mqtt_client`；模拟器：`sensor_sim.py::run_mqtt`、`virtual_devices.py::_run_device` | **ADAPT** | 固件已实测（N5 三节点 30 分钟联网）；Python 端有测试报告 | 固件为自建 MQTT 3.1.1 over lwIP 客户端，非 Paho；初始化与 PurrWatch 配置/任务强耦合。PlantCare 需替换 `PURRWATCH_*` 配置、设备身份、Topic 前缀与 payload，保留 `pw_mqtt.c` 协议核心。**Qt 桌面端无初始化实现（MISSING）**。 |
| 2 | Broker 连接（地址/端口/Client ID） | 固件：`PwMqttConnect`（`OpenSocket` 中 `ip4addr_aton`）、`n5_net.c::ConnectBroker` L187、`n5_identity.c::n5_identity_build_client_id`；后端：`mqtt_client.py::start_mqtt_client`（`purrwatch-backend`、默认 127.0.0.1:1883）；模拟器：`sensor_sim.py`/`virtual_devices.py` 命令行参数 | **ADAPT** | 已实测（固件连接热点网段笔记本 IP 的 Mosquitto） | `PURRWATCH_MQTT_HOST` 只接受点分 IPv4 字面量（`ip4addr_aton`，无 DNS、无 TLS、无用户名密码）；端口与地址为编译期宏；Client ID 格式 `purrwatch-<node>-<mac>`，实测 D1 期间重置后 MAC 后缀曾变化、D2 单轮稳定。PlantCare 需定义自己的 `device_id`/Client ID 规则、固件配网与配置方式、Broker 地址/端口（建议可配置或至少统一宏），并确认是否需要认证/TLS（旧配置为匿名明文）。 |
| 3 | 消息发布（Publish） | 固件：`pw_mqtt.c::PwMqttPublish` L455；`n5_net.c::PublishTelemetry` L219（遥测 QoS0）、`PublishStatus` L168（QoS1+retain）；后端：`mqtt_client.py::publish_message` L8（未指定 QoS→QoS0） | **ADAPT** | 固件部分验证：实板确认 1Hz 遥测被后端入库、status retained 生效；**QoS1 端到端可靠性未验证** | 线上协议支持 QoS0/QoS1 与 retain，但发送端 `PwMqttPublish` 对 QoS1 只写 packet id，不等待 PUBACK、不重传（`ReadPacket` L225 注释“outbound QoS1 status is fire-and-forget”）。发送缓冲 body 512 字节、`SendPacket` 包体上限约 763 字节、RX 缓冲 512 字节、入站 topic 截断到 95 字节。PlantCare 要求 QoS1 可靠传输，需补 PUBACK 跟踪/重传/超时处理或明确可靠性边界；旧遥测为 QoS0，不满足“按 QoS1 可靠传输”的验收目标。 |
| 4 | 消息订阅（Subscribe） | 固件：`pw_mqtt.c::PwMqttSubscribe` L410；旧节点 `purrwatch_main.c::ConnectBroker` L235 订阅 `pet/sensor/<node>/cmd/sampling`；`n5_net.c` **未调用** `PwMqttSubscribe`；后端 `client.subscribe("pet/#")`；模拟器 `sensor_sim.py`/`virtual_devices.py` `client.subscribe(..., qos=1)` | **ADAPT** | 旧节点已实测收到 focus/normal 命令；N5-D 固件未启用订阅；Python 模拟器有单测/验证脚本报告 | `PwMqttSubscribe` 支持单主题 QoS1、等待 SUBACK，但客户端只有一个 `handler` 且每次订阅覆盖，不支持多主题路由；N5 三节点固件完全不处理下行命令。PlantCare 需新增命令订阅与路由（桌面端也缺失）。 |
| 5 | JSON 解析与字段校验 | 固件：旧节点 `purrwatch_main.c::OnSamplingCommand` L145（cJSON 解析 `mode`、`duration_s`）；N5 固件只做手写 JSON 序列化（`n5_payload.c`），不做入站 JSON 校验；后端：`mqtt_client.py` `json.loads` + `ingest.py` 字段校验；模拟器：`sensor_sim.py::parse_sampling_command`、`virtual_devices.py::parse_command` | **ADAPT** | 旧节点命令解析实板测试过 focus/normal；后端协议有 pytest 报告；无 PlantCare 统一信封校验 | 旧格式无 `msg_type`、`timestamp`、`seq`、`source`、`payload` 信封，也没有 `command_id`；固件入站校验只覆盖 `mode`/`duration_s`。PlantCare 需要统一信封解析（`device_id`/`msg_type`/`timestamp`/`seq`/`source`/`payload`）、类型/范围/必填字段校验、非法 JSON 静默丢弃并计数、未知 `msg_type`/`source` 处理；C 端可借用 cJSON 用法，Python 端校验思路可参考，**Qt/C++ 端缺失**。 |
| 6 | 断线重连 | 固件：`n5_net.c::N5NetTask` L252（`WIFI_CONNECTING → MQTT_CONNECTING → ONLINE`）、`src/n5_policy.c::n5_policy_next_backoff_ms`（2s→4s→8s→16s→30s 上限）、`pw_mqtt.c::PwMqttPoll` L262；后端：paho `loop_start()` 默认重连；模拟器：`sensor_sim.py` `reconnect_delay_set(1, 30)` | **ADAPT** | 固件已实测：三板并发时热点断线恢复约 46.00–46.37s、Mosquitto 重启后约 4.27–4.33s 回到 ONLINE，期间 Ring 缓存 16 帧；`n5_policy.c` 主机测试 22 项通过 | 状态机和退避策略可直接复用（`n5_policy.c` 为组件级 REUSE），但 `n5_net.c` 耦合 PurrWatch 的 Topic/状态 JSON/配置与日志，需适配。后端 `mqtt_client.py` 未显式设置重连参数、未见后端进程级重连专项证据 → 后端重连策略为 `UNKNOWN`；Qt 桌面端重连 MISSING。 |
| 7 | 心跳机制 | 固件：`pw_mqtt.c::CheckKeepalive` L239（keepalive=30s，空闲约 `keepalive*500ms` 发 PINGREQ，5s 未收 PINGRESP 判定断开）；`n5_net.c` 每 10s 发 `status` online=true 保留消息；后端：`monitor.py::check_offline_sensor_nodes` 默认 30s 超时离线；模拟器：`sensor_sim.py --status-interval 10` | **ADAPT** | 已实测：30 分钟三节点每节点 180 次 status；断线后节点被后端判离线；MQTT PING 行为仅在长稳运行中间接覆盖，未见专门抓包证据 | MQTT 协议级 keepalive 与业务心跳都有。PlantCare 需要单独的 `.../heartbeat` Topic 和统一信封，心跳周期、超时阈值、保留策略需在协议文档中确定；旧 10s status 心跳不等于 PlantCare 心跳。 |
| 8 | LWT（遗嘱） | 固件：`pw_mqtt.c::PwMqttConnect` L353–354（will flag + QoS1 + retain）、`n5_net.c::ConnectBroker` L187 以 `BuildStatusJson(..., online=0)` 作 will；`PwMqttDisconnect` L488 发送 DISCONNECT（抑制 LWT）；模拟器：`sensor_sim.py`/`virtual_devices.py` `will_set` | **ADAPT** | **N5-D 固件 LWT 未独立实测**（`n5-ef-final-report.md` 明确 `NOT_INDEPENDENTLY_TESTED`：热点断开路径会调用 `PwMqttDisconnect()`，Broker 记录为客户端断开，不能作为 LWT 证据）；旧节点 PR#5 复位时观察过 `online:false`；Python 模拟器 `verify_mqtt.py::verify_lwt` 有测试 | 遗嘱机制已在代码中实现且格式为同主题 QoS1+retain，但旧 LWT payload 为 PurrWatch status JSON（`node_id`/`ts_ms`/`online`），且 `ts_ms` 是连接建立时刻不是断开时刻。PlantCare 需把 LWT 改为 `status` 目标格式、明确离线状态语义（仅 Nano2 在线状态用真实连接状态），并在 P1 做一次真实异常断连（如断电/拔网线/强制断 TCP）的 Broker 侧验证。 |
| 9 | 命令控制 | 固件：旧节点 `purrwatch_main.c::OnSamplingCommand` L145（仅 `mode=focus/normal`、`duration_s`，上限 300s）；N5 固件无；后端：`device_manager.py::execute_command` L125（智能设备命令，生成 `command_id`，写 `pending`）；模拟器：`virtual_devices.py::on_message` L226 / `apply_command` L121（开关/调温/喂食等） | **ADAPT** | 旧节点已实测（2026-12-23：focus 3s、normal 取消，200ms 切换）；N5-D 固件无命令功能；虚拟设备为本地 Mosquitto 实测记录 | 旧命令模型没有 `command_id` 去重、没有 `msg_type`/`seq`/`source`、没有灌溉/水泵语义、没有幂等执行记录；旧节点采样模式命令也不属于 N5 正式固件。PlantCare 需要在固件（可选）和模拟器中实现统一的命令解析、`command_id` 唯一性、重复命令去重、执行结果与 ACK；Qt 桌面端命令下发/状态机完全缺失。 |
| 10 | ACK 应答 | 固件：**无**；Qt 桌面端：**无**；后端：`ingest.py::ingest_device_ack` L979（按 `command_id` 更新 success/failed，已终态不覆盖）、`monitor.py::check_command_ack_timeouts` L193；模拟器：`virtual_devices.py::build_ack_payload` L112、`_run_device` 内 `client.publish(topics["ack"], ..., qos=1)`（L243） | **MISSING**（固件/桌面端）；Python 虚拟设备为 **ADAPT** | 后端命令超时/ACK 单测存在（`test_command_timeout.py` 3 项）；模拟器 ACK 形状单测存在；无 ACK 去重或水泵 ACK 测试 | 固件与模拟器传感器端不产生 ACK；只有 Python 虚拟智能设备有“收命令→执行→发布 state→发布 ack（command_id/ts_ms/status/message，QoS1）”的模式，且未做重复命令幂等。PlantCare 的灌溉命令 ACK 需新实现（模拟器 + 桌面端关联/超时/失败处理）。 |
| 11 | 设备状态（在线/离线） | 固件：`n5_net.c::PublishStatus`（连接后 online=true retained、10s 心跳）、LWT offline；后端：`ingest_sensor_status` L808（`online` 更新、离线告警一次不重复）、`monitor.py` 超时离线/恢复；模拟器：`sensor_sim.py::build_status_payload`、`virtual_devices.py::build_state_payload` | **ADAPT** | 已实测：D2 三节点在线、热点/Mosquitto 恢复；后端离线/恢复逻辑有单测；实板强制断电 LWT 未测 | 旧模型只有 `online` 与 `node_id`，没有 `source=hardware|simulation`；旧后端 `sensor_nodes`、告警与用户归属模型也不是 Qt/SQLite PlantCare 模型。PlantCare 需按 `device_id` 维护在线状态，Nano2 的在线状态只来自其真实 MQTT 连接/LWT，模拟器状态单独标记，不得用模拟器心跳代替 Nano2 在线状态。 |

#### 3.4.1 分类汇总

| 分类 | 数量 | 功能项 |
|---|---:|---|
| `REUSE`（完整功能可原样复用） | 0 | 无（旧实现均绑定 PurrWatch 的 Topic/配置/数据模型） |
| `ADAPT` | 10 | MQTT 初始化、Broker 连接、消息发布、消息订阅、JSON 解析与字段校验、断线重连、心跳、LWT、命令控制、设备状态 |
| `MISSING` | 1 | ACK 应答（固件与 Qt 桌面端无；仅 Python 虚拟智能设备有可借鉴模式） |
| `UNKNOWN` | 0 | —（无法确认的子项在表中单独注明 `UNKNOWN`，如后端显式重连策略、N5-D 固件异常断开 LWT 实测） |

### 3.5 组件级复用建议

| 组件 | 分类 | 说明 |
|---|---|---|
| `src/n5_policy.c`（`n5_policy_next_backoff_ms`、`n5_policy_time_reached`） | **REUSE** | 纯 C、无平台依赖，退避上限与 32 位回绕安全比较可直接移植并保留主机测试思路 |
| `src/n5_ring.c` / `include/n5_ring.h` | **REUSE** | 固定容量 16 帧、drop-newest、无动态内存；若 PlantCare 保留采样/联网解耦可复用 |
| `app/purrwatch_node/pw_mqtt.c` 协议核心（编解码、CONNECT/SUBSCRIBE/PUBLISH/PING 状态机） | **REUSE（需补强）→ 实际上按 ADAPT 管理** | 无 Paho 依赖、发布耗时实测 0ms 级；但需按 PlantCare 配置改名/封装，并补 QoS1 PUBACK 跟踪、长度边界、命令路由等；建议移植到 PlantCare 后作为独立模块并补主机单测 |
| `app/purrwatch_node/pw_net.c` | **ADAPT** | Wi-Fi/DHCP/非阻塞 SNTP 逻辑与具体 SDK/配置耦合，需按 PlantCare 宏与网络信息适配；SNTP 受热点是否可联网影响 |
| `src/n5_payload.c`、`src/n5_identity.c`、`app/purrwatch_node/purrwatch_main.c`、`src/n5_net.c` | **ADAPT（重写为主）** | 字段、Topic、节点 ID、命令语义均不同，仅保留结构与经验，不建议原样搬移 |
| 传感器驱动（`sensor_transport.c`、`sensor_service.c`、`sht3x_codec.c`、`bh1750.c`） | **ADAPT** | 平台无关部分与 SHT30/BH1750 驱动可移植；需按 PlantCare 命名与工程组织整理，改动后重跑主机测试与实板确认 |
| `simulator/sensor_sim.py`、`simulator/virtual_devices.py` | **ADAPT** | paho 使用方式、LWT、命令/ACK/状态模式可借鉴；需改成 PlantCare Topic/信封、土壤湿度/水泵/灌溉模拟、ACK 幂等与去重 |
| 后端 `mqtt_client.py` / `ingest.py` / `device_manager.py` / `monitor.py` | **ADAPT（仅逻辑参考）** | Python 服务端逻辑不能直接用于 Qt/C++ 桌面端；字段白名单/信封校验/在线状态/命令超时/ACL 思路可作为 PlantCare 桌面端 `services/` 与 `database/` 设计参考 |

### 3.6 旧代码依赖关系

```text
[BearPi-HM Nano2 固件（PurrWatch）]
  n1_env_main.c ──采集──> sensor_service.c/sht3x_codec.c/sensor_transport.c（SHT30）
                   └────> bh1750.c（BH1750）
                   └────> sensor_frame.c / weight_sim.c（数据帧、模拟称重）
                   └─ N5_NET_ENABLE ─> n5_net.c
  n5_net.c ──> n5_ring.c / n5_payload.c / n5_identity.c / n5_policy.c
           ──> pw_net.c（wifi_device + lwIP + SNTP）
           ──> pw_mqtt.c（lwIP sockets + cmsis_os2）
           ──> purrwatch_config.h（编译期配置，不入库）
  旧节点 purrwatch_main.c ──> pw_mqtt.c / pw_net.c / cJSON / sensor_service.c
  （N5 构建不编译 purrwatch_main.c；不链接 SDK 的 mqtt_al / third_party/paho_mqtt）

[Python 后端]
  backend/app/main.py ──> mqtt_client.py ──paho-mqtt 2.x──> Mosquitto
                              └─_dispatch──> ingest.py ──> SQLAlchemy/SQLite
                              └─publish_message──< device_manager.py / 其他路由
  monitor.py ──> ingest.py / data models（离线、ACK 超时）

[Python 模拟器]
  sensor_sim.py / virtual_devices.py ──paho-mqtt 2.x──> Mosquitto
  verify_mqtt.py ──subprocess──> sensor_sim.py，并订阅 pet/# 校验
```

关键依赖事实：

- 固件 MQTT 客户端依赖 `cmsis_os2.h`、`lwip/ip_addr.h`、`lwip/sockets.h`、`lwip/socket` 相关头文件、`wifi_device.h`、`purrwatch_config.h`；`BUILD.gn` 显式添加 Wi-Fi/LwIP/LiteOS include 目录，并声明不使用板级 Paho 库。
- 固件编译路径为 VMware 虚拟机内的 `/home/bearpi/project/bearpi-hm_nano_2`，需把 `app/purrwatch_node/` 复制到 SDK 的 `device/board/bearpi/bearpi_hm_nano_2/app/purrwatch_node/` 并在 `app/BUILD.gn` 启用组件（见固件 README）。
- 旧客户端的 `PwMqttConnect` 使用 `clean session`（`flags = 0x02`），不支持持久会话；`PwMqttPublish` 没有离线持久队列（断线时由上层 16 帧 Ring 缓存，且缓存补发时间戳会被发布时刻覆盖，详见 `n5-network-delivery.md` §11）。
- Python 后端与模拟器依赖 `paho-mqtt` 2.x（使用 `CallbackAPIVersion.VERSION2`）、FastAPI/SQLAlchemy/SQLite 等；与 Qt 5.15 工程无代码级依赖。
- 旧工程没有 Qt 依赖、没有 `.pro`/CMake Qt 工程、没有 SQLite 与 Qt SQL 代码可复用。

### 3.7 已有测试证据与验证边界

> 以下为旧项目文档/日志记录的测试证据，本轮只读复核了文档、测试源码及部分本机临时摘要文件；**未在 PurrWatch 内重新运行测试（避免写入旧项目缓存/测试库）**。原始 N5 实板日志位于系统临时目录 `C:\Users\郭\AppData\Local\Temp\opencode\`（如 `n5c_ia1_5min_summary.txt`、`n5d2_concurrent_summary.txt`、`n5ef_host/*.log`），未被 Git 跟踪，属于易失证据。

| 证据项 | 旧项目证据位置 | 结果（文档/日志记录） | 与 PlantCare 的关系 |
|---|---|---|---|
| N4 实板驱动验证 | `docs/hardware/n4-board-validation-report.md`；`firmware/bearpi-hm-nano2/README.md` N4 节 | IA1：330s、330/330 有效样本，温度 24.8–25.5℃、湿度 53.1–59.8%RH、光照 5.0–5699.2 lux；SHT30/BH1750 字段 `valid=1, source=HARDWARE`；非计量级校准 | 证明 SHT30/BH1750 驱动与采集链路在旧固件实板可用；PlantCare 仍需适配后复测 |
| N5-D2 三板并发 30 分钟 | `docs/experiments/n5-network-delivery.md` §10.1；`docs/experiments/n5-evidence-index.md`；临时摘要 `n5d2_concurrent_summary.txt`（复核存在） | 每节点 1800 条 N4/tx，平均间隔 1.0000s；status 180 次；QMAX=0、稳态 drops 0；后端每节点新增 1800 行；串口无错误/重启 | 证明旧固件 Wi-Fi/MQTT/发布/心跳/在线状态长时间稳定；Topic/字段/身份不适用于 PlantCare |
| 热点断线恢复 / Mosquitto 重启恢复 | 同上 §10.2、§10.3；临时日志 | 三节点约 46.00–46.37s 恢复 ONLINE；Mosquitto 重启后约 4.27–4.33s 恢复；断线期间 Ring 满后丢新帧 | 证明重连与退避机制有效；属于旧配置/旧拓扑，PlantCare 需重测 |
| 旧 MQTT 节点（PR #5） | `firmware/bearpi-hm-nano2/README.md`“原 MQTT 节点固件板级验证记录（2026-12-23）” | 温湿度有效；focus 3s→200ms、normal 取消；重启/复位时观察到 `online:false`；Mosquitto 重启后约 10s 断线恢复；同时记录“手机热点关闭移动数据导致 Wi-Fi 断连后旧节点未能自愈，需 Reset” | 仅历史节点（`purrwatch_main.c`）证据，不能当作 N5-D 固件的 LWT/命令/重连验收 |
| 固件主机 C 测试 | `firmware/bearpi-hm-nano2/tests/`；临时日志 `n5ef_host/*.log`（复核末尾） | N4 模块 226 checks 0 failures；N5 payload/ring 7890 checks 0 failures；policy 22 checks 0 failures；板型隔离 IA1 85 / IS1 88 / SF1 88 checks 0 failures | 覆盖 payload、Ring、策略、身份/板型隔离；**没有 `pw_mqtt.c` 报文解析/编码或 QoS1 重传的专门单测** |
| 后端回归 | `docs/experiments/n5-ef-final-report.md`、`n6-b-backend-validation-report.md`；`backend/tests/` | N5-EF 记录：后端全量 89 passed（含新增 N5 协议 7 项），1 个第三方弃用 warning；N6-B 为 `N6_B_READY_WITH_LIMITATIONS`，含 Topic/负载一致性、字段隔离、离线恢复、时间戳边界测试 | 仅文档/测试源码证据，本轮未跑 pytest；验证的是 Python 后端，不是 Qt 桌面端 |
| 模拟器测试 | `simulator/README.md`、`simulator/verify_mqtt.py`、`simulator/tests/` | 文档称 `verify_mqtt.py` 覆盖在线状态、1Hz/focus、自动超时、LWT 崩溃离线等；`verify_lwt`、`test_reconnect.py` 等文件存在 | 验证的是 Python paho 模拟器行为，不是 C 固件；PlantCare 模拟器仍需重写协议与业务 |
| N6-D 联调 | `docs/experiments/n6-d-integration-recovery-report.md`（README 汇总） | 三块 BearPi 同时在线 >10 分钟；后节点隔离/恢复、Mosquitto/后端重启恢复；LWT 采用 ARP 隔离 + TCP 清除，不是物理断电 | 说明旧系统端到端可用；不能替代 PlantCare 的独立联调 |

**明确未验证 / 不可外推的事项：**

1. N5-D 固件 LWT 在真实异常断开（断电/拔网/强制 RST）下的 Broker 发布与后端离线链路：`NOT_INDEPENDENTLY_TESTED`。
2. 固件 `PwMqttPublish(..., qos=1, ...)` 的 PUBACK 等待、失败重传、重复消息语义：源码显示未实现等待/重传；不能宣称 QoS1 可靠交付已验证。
3. 固件客户端在 >512 字节 payload、长 topic、分片 TCP、Broker 限流/慢响应等异常下的行为：无测试证据。
4. 后端 `mqtt_client.py` 使用 paho 默认重连行为的具体恢复时延/日志：未见专门证据，标为 `UNKNOWN`。
5. 旧项目所有实板测试结论均对应当时烧录固件 SHA 与硬件/热点环境，不代表当前若重新构建必然字节一致或环境可复现（`n5-evidence-index.md` 已注明重建固件 SHA 与已烧录归档不同）。

---

## 4. P0-3：Qt 5.15 开发环境检查

### 4.1 安装与工具链

| 检查项 | 实际结果 | 依据 |
|---|---|---|
| Qt 安装根 | `A:\QT`（同时存在 `5.15.2`、`Docs`、`Examples`、`Tools`、`MaintenanceTool.exe` 等） | `ls A:\QT` |
| Qt 实际版本 | **Qt 5.15.2**（OpenSource，`QT_ARCH = x86_64`，`QT_BUILD_DATE`/发布日期 2020-11-12，Qt 5.15.2 MinGW 64-bit 组件） | `qmake -v`：`Using Qt version 5.15.2 in A:/QT/5.15.2/mingw81_64/lib`；`mkspecs/qconfig.pri` |
| qmake | QMake version 3.1，`A:\QT\5.15.2\mingw81_64\bin\qmake.exe` | `which qmake`、`qmake -v` |
| Qt Creator | **20.0.1**（`A:\QT\Tools\QtCreator\bin\qtcreator.exe`，ProductVersion/FileVersion 20.0.1） | PowerShell `VersionInfo`；`InstallationLog.txt` 记录组件 Qt Creator 20.0.1 |
| 编译器 | MinGW-W64 **g++ 8.1.0**（`x86_64-posix-seh-rev0`），`A:\QT\Tools\mingw810_64\bin\g++.exe`；`gcc` 同路径 | `g++ --version`；`profiles.xml`/`toolchains.xml` |
| make | GNU Make 4.2.1（`mingw32-make`） | `mingw32-make --version` |
| 默认 Kit | `qt.qt5.5152.win64_mingw81_kit`（名称模板 `Desktop Qt %{Qt:Version} MinGW 64-bit`），Qt 信息 `SDK.qt.qt5.5152.win64_mingw81`，Qt 版本 `A:/QT/5.15.2/mingw81_64/bin/qmake.exe`，C/C++ 工具链 ID `ProjectExplorer.ToolChain.Mingw:qt.tools.win64_mingw810.gcc/g++`，调试器 `Debugger.qt.tools.win64_mingw810` | `C:\Users\郭\AppData\Roaming\QtProject\qtcreator\qtversion.xml`、`profiles.xml`、`toolchains.xml`（Qt Creator 20.0.1 写入） |
| 其他 Qt 版本 | 仅发现上述一套 Qt 5.15.2；`C:\Qt` 不存在，`find` 未发现其他 `qmake.exe` | 文件系统检查 |
| Kit 配置注意事项 | 用户目录仅显式注册了一个 Qt 版本（5.15.2）和一个默认桌面 Kit；`QtCreator.ini` 中 `LastMaxQtVersion=6.12.1` 只是历史设置项，不等于本机有 Qt 6.12.1 安装 | 配置文件读取 |

### 4.2 模块可用性

| 模块 | 状态 | 检查依据 |
|---|---|---|
| Qt Widgets | **可用** | `include/QtWidgets` 存在；`mkspecs/modules/qt_lib_widgets.pri` 存在；`Qt5Widgets.dll` 与 `libQt5Widgets.a` 存在；最小探针 `QWidget` 编译、链接并以 `QT_QPA_PLATFORM=offscreen` 运行成功（`widget: true`） |
| Qt SQL | **可用** | `include/QtSql`、`qt_lib_sql.pri`、`Qt5Sql.dll` 存在；`plugins/sqldrivers/` 含 `qsqlite.dll`、`qsqlodbc.dll`、`qsqlpsql.dll`；探针运行时 `QSqlDatabase::drivers()` 输出 `("QSQLITE", "QODBC", "QODBC3", "QPSQL", "QPSQL7")`，`QSQLITE open: true query: true` |
| Qt Network | 可用（探针编译 implicitly 验证了 Core/Gui；`QtNetwork` 头文件与 `Qt5Network.dll` 存在） | `include/QtNetwork`、`bin/Qt5Network.dll` |
| **Qt MQTT** | **不可用** | `include/QtMqtt` 不存在；`mkspecs/modules` 中无 `qt_lib_mqtt*.pri`；`bin/`、`lib/` 无 `Qt5Mqtt*`；`QT += mqtt` 的 qmake 探针报 `Project ERROR: Unknown module(s) in QT: mqtt`（退出码 3）；安装日志未发现 `qtmqtt` 组件 |
| **Qt Charts** | **不可用** | `include/QtCharts` 不存在；无 `qt_lib_charts*.pri`、无 `Qt5Charts*`；`QT += charts` 的 qmake 探针报 `Project ERROR: Unknown module(s) in QT: charts`（退出码 3） |
| Qt SerialPort 等 | 不适用（PlantCare 桌面端未要求；Qt 安装列表未见 QtSerialPort，若后续需要串口调试另行确认） | `include/` 列表 |
| SQLite 驱动 | 可用（`QSQLITE`） | 同上探针输出 |

### 4.3 最小探针实测结果

探针位于临时目录 `C:\Users\郭\AppData\Local\Temp\opencode\plantcare_p0_audit`（使用后已删除，不属于 PlantCare 工程）：

| 探针 | 内容 | 结果 |
|---|---|---|
| `basic` | `.pro`：`QT += widgets sql`；C++：`QApplication`、`QWidget`、`QSqlDatabase("QSQLITE", ":memory:")`、`select 1` | qmake + `mingw32-make -j2` 成功；`QT_QPA_PLATFORM=offscreen` 运行输出：`Qt runtime: 5.15.2`、`SQL drivers: ("QSQLITE", "QODBC", "QODBC3", "QPSQL", "QPSQL7")`、`QSQLITE open: true query: true widget: true`，退出码 0 |
| `mqtt` | `.pro`：`QT += mqtt`；`#include <QMqttClient>` | qmake 失败：`Project ERROR: Unknown module(s) in QT: mqtt`，退出码 3 → **无法用当前 Kit 编译最小 Qt MQTT 测试程序** |
| `charts` | `.pro`：`QT += charts`；`#include <QtCharts/QChart>` | qmake 失败：`Project ERROR: Unknown module(s) in QT: charts`，退出码 3 |

### 4.4 Qt MQTT 缺失时的候选解决方案（仅报告，未执行）

> 遵循任务约束：本轮不自行安装/升级/卸载/替换任何 Qt 组件，不擅自改用其他通信协议，也不在 Qt MQTT 不可用的前提下开始桌面端 MQTT 业务开发。以下方案均需用户明确批准后在 P1 或专门环境准备步骤中实施。

| 方案 | 内容 | 优点 | 风险/前置条件 |
|---|---|---|---|
| **A. 获取/构建与 Qt 5.15.2 MinGW 64-bit 匹配的 Qt MQTT 模块**（首选，需用户批准） | (1) 通过 Qt Maintenance Tool 查看当前源是否提供 5.15.2 MinGW 81 64-bit 的 Qt MQTT 附加库并安装；或 (2) 获取 Qt MQTT（qtmqtt）5.15.2 对应源码，用同一 `A:\QT\5.15.2\mingw81_64` + MinGW 8.1.0 64-bit Kit 编译并安装到该 Qt 前缀（或工程内独立构建目录），再用最小 `QMqttClient` 探针验证 include/link/run | 使用官方 Qt MQTT API 与当前 Kit 完全一致，后续 `desktop/mqtt/` 可保持 Qt 原生实现；协议不变 | 需要网络/源码包与安装权限；Qt MQTT 的许可证（GPL/商业）与课程使用方式需确认；修改 `A:\QT` 安装目录前需用户授权并备份/记录版本 |
| B. 使用第三方 MQTT C/C++ 客户端库（如 Eclipse Paho MQTT C、Mosquitto 客户端库）并封装到 Qt 工程 | 将库作为 `desktop/mqtt/` 内部实现，经 Qt 事件循环/工作线程桥接；MQTT 协议不变，仍为 MQTT Broker 通信 | 不依赖 Qt MQTT 附加模块；C 库成熟 | 需用户批准新增第三方依赖、确认 MinGW 8.1 预编译库/源码构建、许可证与部署 DLL；与旧 Paho Python 代码不可直接复用（仍需新写 C++ 适配层）；不是“Qt MQTT 模块”方案 |
| C. 基于 Qt Network 的 `QTcpSocket` 自实现最小 MQTT 3.1.1 客户端 | 参考已审查的 `pw_mqtt.c` 协议子集与边界，用 Qt 信号槽重写 | 无新增第三方库，完全可控 | 工作量与缺陷风险最高（需自行实现并测试 QoS1 重传、LWT、keepalive、分片、重连）；仅作为备选，不建议作为 P1 首选 |
| D. 切换通信协议 | 不允许 | — | 违反任务约束，不采纳 |

**Qt Charts 缺失的说明**：Qt Charts 不在本阶段硬性验收项中；历史曲线可使用 Qt Widgets 自绘（`QPainter`）或后续按需安装与 Qt 5.15.2 匹配的 Qt Charts 模块。该缺失**不阻塞** P1 的 MQTT 连接验证，但若 P1/P2 要直接使用 `QtCharts` 类，需要提前规划（同样不得未经授权安装）。

---

## 5. P0-4：Nano2 与 E53-IA1 开发条件检查

### 5.1 开发环境与运行条件

| 检查项 | 实际检查结果 | 依据 / 备注 |
|---|---|---|
| VMware 虚拟机 | `A:\VMware\BearPi-HM_Nano2.vmx` 存在；配置 2 vCPU、4096 MB 内存，磁盘 `BearPi-HM_Nano2-disk1.vmdk`（约 19.7 GB）；当前目录无 `.lck` 锁文件，进程列表无 `vmware-vmx`（仅有 `vmware-authd`/`vmware-tray`/`vmware-usbarbitrator64` 等后台服务）→ **本次检查时虚拟机未运行** | `grep` vmx；`ls A:\VMware`；PowerShell `Get-Process` |
| 原始镜像 | `A:\桌面\Ubuntu\BearPi-HM_Nano2_Ubuntu镜像\` 下含 `BearPi-HM_Nano2-disk1.vmdk`（9.88 GB）、`.ovf`、`.mf` 与 `ubuntu-24.04.2-desktop-amd64.iso` | `ls` |
| 固件构建环境 | 旧固件构建在 VM 内 `/home/bearpi/project/bearpi-hm_nano_2`；仓库内 `build/n5ef/*_build_meta.txt` 记录 IA1/IS1/SF1 三次构建 `START/END`、`EXIT_CODE=0`、`BOARD=...`；`n5ef_ia1_build.log` 末尾 `build success`、`Cost Time: 0:01:11`；`build/n5ef/` 有 `purrwatch_n5ef_{ia1,is1,sf1}.fwpkg` 及 `.sha256` | `build/n5ef`；`build/n5c`、`build/n5d` 也有 `EXIT_CODE=0` 记录 |
| 当前 VM/SDK 交互状态 | `UNKNOWN`：本轮未启动虚拟机，未验证 `/home/bearpi/project/bearpi-hm_nano_2` 当前源码/补丁是否仍为最终状态、`hb`/工具链是否可直接再次构建 | 需用户授权后进 VM 验证；不得据历史构建日志假定当前一定可复现 |
| DevEco Studio（Windows） | 已安装 DevEco Studio 6.1.0.860，OpenHarmony SDK（`A:\DevEco Studio\sdk\default\openharmony`）为 API 23 / 6.1.0.105（ets/js/native/toolchains 等） | `product-info.json`、`oh-uni-package.json`。这是应用/HAP 开发工具链，**不是** BearPi-HM Nano2（WS63E）轻量 OpenHarmony 固件 SDK；不能据此认为固件构建环境已在 Windows 就绪 |
| 烧录工具 | `A:\BurnTool_H3863\BurnTool.exe` 存在，同目录有 `libburn.dll`、`Qt5SerialPort.dll`、`optLog/` 历史日志目录；旧 README 记录烧录参数 921600、Auto burn/Auto disconnect；`n5-evidence-index.md` 引用过 `A:\BurnTool_H3863\optLog\optLog_20261225100909.txt` 的 IS1/SF1 烧写成功记录 | `ls A:\BurnTool_H3863`；未执行烧录、未打开工具 |
| 串口 / CH340 | PowerShell `Win32_PnPEntity` 按 `COM\d+` 与 `CH340|USB-SERIAL` 查询结果为空 → **当前 Windows 未枚举到串口/CH340 设备**；旧文档中 COM3/COM4/COM5 仅为 N4/N5 当时测试环境映射 | 说明当前未连接开发板或驱动/线缆未枚举；历史烧录成功记录不能证明当前串口可用（当前实时连接状态 `UNKNOWN`/未连接） |
| Broker / Docker | 本机 PATH 无 `docker`，但 `C:\Program Files\Docker\Docker\resources\bin\docker.exe` 存在（Docker version 29.4.3）；`docker ps -a` 可见 `purrwatch-mosquitto`（镜像 `eclipse-mosquitto:2`，状态 `Exited (0) About an hour ago`）；`com.docker.service` 为 Stopped。本机 `C:\Program Files\Mosquitto` 不存在，`which mosquitto` 无结果；旧项目 Broker 配置位于 `A:\桌面\purrwatch\deploy\mosquitto\mosquitto.conf`（`listener 1883 0.0.0.0`、`allow_anonymous true`、`persistence false`） | `docker.exe --version`、`docker.exe ps -a`；PurrWatch 配置只读。PlantCare 尚未创建自己的 Broker 配置/容器，当前 Mosquitto 未运行 |
| 网络/热点 | 旧项目使用 2.4GHz 手机热点（README 记录），热点名/密码在本地忽略文件中，本次未查看；当前网络状态不是 PlantCare 验收项 | — |

### 5.2 固件工程结构（PurrWatch，只读）

```text
A:\桌面\purrwatch\firmware\bearpi-hm-nano2\
├── README.md                         # 硬件、接线、构建、烧录、各阶段验证与限制
├── app\purrwatch_node\
│   ├── BUILD.gn                      # GN 构建：n4_board / n5_net / buzzer_test
│   ├── n1_env_main.c                 # 采集任务入口（SHT30/BH1750/PIR/SF1 + 统一帧 + N5 提交）
│   ├── n4_board_config.h             # IA1=env-01 / IS1=pir-01 / SF1=smoke-01 / ALL=all-01 板型映射
│   ├── bh1750.c / .h                 # BH1750 驱动（I2C1 0x23，连续高分辨率，raw/1.2）
│   ├── sensor_transport.c / .h       # I2C1（GPIO15/16，400kHz）与 SHT30 传输层
│   ├── sensor_service.c / .h         # SHT30 单次测量事务（0x24 0x00、20ms、CRC、最近有效值）
│   ├── sht3x_codec.c / .h            # SHT3x CRC-8 与 6 字节解码（平台无关）
│   ├── sensor_frame.c / .h           # 统一采集帧（字段 valid/source/status）
│   ├── weight_sim.c / .h             # 软件模拟“猫粮/水重量”（SIMULATED；与 PlantCare 无关）
│   ├── is1_pir.c / .h, e53_sf1.c / .h # 其他扩展板（PlantCare 不需要）
│   ├── pw_mqtt.c / .h                # 自建 MQTT 3.1.1 客户端
│   ├── pw_net.c / .h                 # Wi-Fi/DHCP 重连 + 非阻塞 SNTP
│   ├── purrwatch_main.c              # 旧 MQTT 节点任务（历史参考，不参与 N5 构建）
│   ├── purrwatch_config.example.h    # 配置模板（真实配置被忽略）
│   └── n5h_buzzer_test.c / .h        # SF1 蜂鸣器测试模式（PlantCare 不需要）
├── include\                          # n5_identity / n5_net / n5_payload / n5_policy / n5_ring / n5h_buzzer_logic
├── src\                              # 对应 .c 实现
├── tests\                            # 主机 C 测试（N4/N5/BUZZER）
├── patches\                          # SF1 ADC 相关 SDK 补丁（与 PlantCare IA1 无关）
└── build\                            # 本地构建日志/固件（被 .gitignore 忽略，不入库）
```

### 5.3 Nano2 功能验证等级（已验证 / 有源码未验证 / 需为 PlantCare 重新适配）

| 能力 | 旧项目实现位置 | 旧项目验证结论 | 对 PlantCare 的分类与说明 |
|---|---|---|---|
| SHT30 驱动与温湿度读取 | `sensor_transport.c`、`sensor_service.c`、`sht3x_codec.c`；I2C1，0x44，0x24 0x00，20ms，6 字节 + 双 CRC | **已实板验证**：N4-G-3 IA1 330s 330/330 有效；N5-D2 30 分钟 1800 条有效，温度 23.5–26.04℃、湿度 41.42–48.39%RH（N4 读数为 24.8–25.5℃、53.1–59.8%RH）；未与标准仪表比对 | **已验证，可为 PlantCare 重新适配后复用**（需改名/整理进 `firmware/bearpi-hm-nano2/`，适配 `payload` 字段命名，重新实板验证；不得宣称计量级精度） |
| BH1750 驱动与光照读取 | `bh1750.c/.h`；I2C1，0x23，上电 0x01 + 连续高分辨率 0x10，`lux = raw / 1.2`，`0xFFFF` 饱和报错 | **已实板验证**：N4 330/330 有效，遮挡/手电筒响应 5.0–5699.2 lux；N5-D2 640.8–696.7 lux；失败不复用旧值 | **已验证，可为 PlantCare 重新适配后复用**（`illuminance` 字段名、错误状态上报、P1 复测） |
| Wi-Fi 连接与重连 | `pw_net.c`（`PwNetEnsureWifi`，扫描/关联/DHCP，失败 `WifiResetStation`）；`n5_net.c` 每 5s 检查 | **已实板验证**（N5-D2 热点关闭/恢复：约 46s 自动恢复，无需 Reset）；**历史限制**：旧节点（PR #5）曾记录手机热点关移动数据导致 Wi-Fi 断连后需 Reset | **已验证但需适配**：网络配置、SSID/密码管理、重连策略日志需按 PlantCare 调整；迁移后复测（旧节点历史限制不代表 N5 最终固件，但仍需关注） |
| MQTT 客户端（连接/发布/订阅能力） | `pw_mqtt.c/.h`；`n5_net.c`；`BUILD.gn` `n5_net=true` | **已实板验证**：三节点 30 分钟遥测/状态；Mosquitto 重启约 4.3s 恢复；发布耗时 0ms 级；**限制**：发送 QoS1 不等待 PUBACK；无 DNS/TLS/认证；单 handler；缓冲上限 512B/95B topic | **已验证但需适配/补强**：PlantCare Topic、设备身份、QoS1 可靠性（PUBACK/重传）、命令订阅、payload 长度与时间戳策略需修改后重测 |
| LWT（异常断线遗嘱） | `pw_mqtt.c` L353–354 设置 Will（QoS1+retain）；`n5_net.c::ConnectBroker` 传入 `online:false` 状态 JSON；`PwMqttDisconnect` 优雅断开抑制 LWT | **有源码；N5-D 固件异常断开路径未独立验证**（`n5-ef-final-report.md`：`NOT_INDEPENDENTLY_TESTED`；热点断开路径调用 graceful disconnect，不构成 LWT 证据）；旧节点复位 LWT 与 Python 模拟器 `verify_lwt` 是其他对象 | **有实现、关键路径未验证，需为 PlantCare 适配并实测**：改 LWT 为 PlantCare status 格式，在 P1 做真实异常断电/断网测试并核对 Broker 与桌面端离线状态 |
| 编译（`hb build`） | VM 内 `hb build -f --gn-args 'n4_board="IA1" n5_net=true'`（IA1/IS1/SF1） | **历史记录已验证**：`build/n5ef/*_build_meta.txt` `EXIT_CODE=0`，日志 `build success`；当前 VM 未启动 → 当前可复现性 `UNKNOWN` | **环境具备历史证据，需为 PlantCare 新建 SDK app 后重新验证**；不得直接修改旧固件或旧 SDK 工程 |
| 烧录（BurnTool）与串口调试 | BurnTool 工具、旧烧录/串口日志、CH340；115200 串口日志，烧录 921600 | **历史记录已验证**（旧项目文档/工具日志引用）；**当前检查**：未枚举到 COM/CH340 设备，未执行任何烧录/串口访问 | 工具条件存在；当前连接状态 `UNKNOWN`/未连接；P1 联调前需由用户确认硬件连接并授权，不得在本阶段操作 |
| 土壤湿度、水泵状态、灌溉执行与反馈 | 固件中**无**对应驱动/模块；`weight_sim.c` 是 PurrWatch 猫粮/水重量的软件模拟，与土壤湿度/水泵无关；E53-IA1 固件仅初始化 SHT30/BH1750（`n4_board_config.h`、`n1_env_main.c`） | **MISSING（硬件端）**；旧固件只有模拟称重概念，不是灌溉模拟 | **必须由 PlantCare 模拟器实现**（`source=simulation`），不得在固件或桌面端标记为真实硬件采集/执行；E53-IA1 不包含土壤湿度传感器与专用水泵，原任务书要求一致 |
| 设备在线状态 | `n5_net.c` 状态发布 + LWT；后端 `ingest_sensor_status` + `monitor.py` 超时离线 | 已实测在线/断线恢复；实板异常断电 LWT 未独立测 | **需适配**：PlantCare 的 Nano2 在线状态必须来自 Nano2 真实 MQTT 连接（status/heartbeat/LWT/超时），不得由模拟器代发 |
| 时间同步（SNTP） | `pw_net.c` 非阻塞 SNTP（主 203.107.6.88、备 119.29.28.28；UDP/123；失败 60s 重试） | 已实测部分：SNTP 成功时 `ts_ms` 为真实 Unix 毫秒；SNTP 失败重试测试记录通过；无运行期再同步；断线缓存帧时间戳被覆盖为发布时间 | **需为 PlantCare 适配**：`timestamp` 字段语义、无外网热点时时间回退策略、缓存帧时间戳问题需在协议中明确 |

**P0-4 小结**：Nano2 + E53-IA1 对 PlantCare 的**实物侧条件（温度、空气湿度、光照采集；Wi-Fi/MQTT 上报；真实在线状态通道）**具备可复用的旧实现与实板验证基础；但 LWT 异常断开、QoS1 可靠性、命令/ACK、时间戳和新的 Topic/JSON 均需在 PlantCare 中适配并重新验证；土壤湿度/水泵/灌溉硬件不存在，必须走独立模拟器。当前未验证 VM 内 SDK 的即时可构建性，也未连接任何板卡。

---

## 6. P0-5：PlantCare 独立工程架构建议

> 以下为实施建议，本阶段未创建任何源码、目录（除本报告所在 `docs/experiments/`）或配置文件。

### 6.1 建议目录结构

```text
A:\QtCourse\PlantCare\
├── desktop\                         # Qt 5.15 + C++ + Qt Widgets 桌面端
│   ├── ui\                          # 主窗口、植物管理、实时监测、阈值、灌溉控制、历史查询等界面
│   ├── models\                      # 数据结构/表模型（植物、读数、阈值、设备、灌溉事件、命令）
│   ├── mqtt\                        # MQTT 适配层（连接配置、收发、心跳/重连、订阅路由、JSON 编解码与校验）
│   ├── services\                    # 业务服务（植物管理、阈值判定、灌溉决策/命令状态机、设备在线监控、历史查询）
│   ├── database\                    # SQLite 连接、建表/迁移、Repository（QSqlDatabase/QSqlQuery）
│   └── resources\                   # 图标、样式、QRC 资源、默认配置模板
├── firmware\
│   └── bearpi-hm-nano2\             # OpenHarmony 固件源码（SHT30/BH1750、Wi-Fi、MQTT、状态心跳）
├── simulator\
│   ├── devices\                     # 模拟水泵/灌溉设备状态机（开/关、执行反馈、ACK）
│   ├── mqtt\                        # 模拟器 MQTT 连接/命令订阅/ACK/重连
│   └── sensors\                     # 土壤湿度等模拟传感器
├── broker\                          # Mosquitto 配置、启动说明、ACL/认证说明（本地演示/局域网）
├── docs\
│   ├── requirements.md              # 需求说明（后续）
│   ├── architecture.md              # 系统架构（后续）
│   ├── protocol.md                  # PlantCare v1 通信协议（后续固化）
│   ├── hardware-test.md             # 硬件测试记录（后续）
│   └── experiments\                 # 阶段实验/审查报告（本报告位于此）
├── gantt\                           # 甘特图/开发计划（后续）
├── README.md                        # 项目说明、运行方法、阶段状态（后续）
└── .gitignore                       # Qt 构建产物、临时文件、真实配置/密钥（后续）
```

### 6.2 模块职责

| 模块 | 职责边界 | 关键设计约束 |
|---|---|---|
| **Desktop（Qt 5.15 + C++ + Qt Widgets）** | 植物信息管理；传感器数据显示；养护阈值设置；灌溉控制；设备状态监控；历史记录查询；SQLite 持久化；MQTT 客户端接入 Broker | 使用 `desktop/mqtt/` 隔离 MQTT 库细节（建议接口化，便于在 Qt MQTT 与备选库间切换，但首选 Qt MQTT）；UI 不直接调用网络；所有写操作经 `services/`；显示的“硬件/模拟”来源必须来自消息 `source`，不得把模拟值画成硬件数据 |
| **Firmware（BearPi-HM Nano2，OpenHarmony）** | SHT30 采集（温度、空气湿度）；BH1750 采集（光照）；Wi-Fi 连接；MQTT 消息发布；设备状态上报（在线、心跳、LWT）；可选：接收设备命令（若后续要求 Nano2 响应泵控则需明确，否则 Nano2 只做环境节点） | 只发布真实硬件采集字段，`source=hardware`；不虚构土壤湿度/水泵状态；`device_id` 固定且唯一；保持采样与网络解耦、断线重连、QoS1 可靠性；配置不入库 |
| **Simulator（独立 MQTT 模拟程序）** | 土壤湿度模拟；水泵状态模拟；灌溉执行模拟；MQTT 命令接收；ACK 应答；可选：模拟设备在线状态/状态上报 | 所有消息 `source=simulation`；ACK 必须携带命令唯一 ID 与执行结果；重复命令去重/幂等；与 Nano2 硬件身份分离（见 6.3 设备身份决策）；可独立运行、可配置 Broker 地址 |
| **Broker（Mosquitto）** | PlantCare 专用的 Mosquitto 配置与运行说明 | 独立于 PurrWatch 的 `deploy/`，放在 `PlantCare/broker/`；明确监听地址（本机/局域网）、认证、持久化、日志；课程演示若使用匿名需在文档标注安全边界，不能默认照搬匿名配置到非受信网络 |
| **Docs** | 需求、通信协议、系统架构、硬件测试、实验记录（含本报告） | 协议先固化再编码；所有验证结论附证据路径/命令/结果；区分已验证、未验证、限制 |
| **Gantt / README / .gitignore** | 计划与交付入口 | `.gitignore` 忽略构建目录、`*.pro.user*`、真实密钥/配置、数据库运行文件、日志；不忽略正式源码与文档 |

### 6.3 通信协议目标（后续适配目标，本阶段不实现）

#### 6.3.1 Topic 映射（目标）

| 用途 | 旧 PurrWatch Topic（参考） | PlantCare 目标 Topic | 方向 | 建议 QoS / Retain |
|---|---|---|---|---|
| 遥测 | `pet/sensor/{node}/telemetry` | `plantcare/v1/device/{device_id}/telemetry` | 设备/模拟器 → 桌面端 | QoS 1（按任务要求可靠传输），非保留 |
| 状态（在线/离线） | `pet/sensor/{node}/status` | `plantcare/v1/device/{device_id}/status` | 设备 → 桌面端 | QoS 1 + retain（含 LWT 离线） |
| 心跳 | 与 status 共用（10s） | `plantcare/v1/device/{device_id}/heartbeat` | 设备 → 桌面端 | QoS 1（retain 是否需要由 P1 协议确定，建议不保留或短周期刷新） |
| 命令 | `pet/sensor/{node}/cmd/sampling`（仅旧节点） / `pet/device/{id}/command` | `plantcare/v1/device/{device_id}/command` | 桌面端 → 模拟器（必要时 Nano2） | QoS 1，非保留 |
| ACK | `pet/device/{id}/ack`（仅虚拟设备） | `plantcare/v1/device/{device_id}/ack` | 模拟器/设备 → 桌面端 | QoS 1，非保留 |
| 系统告警 | 无对应（旧后端本地生成告警） | `plantcare/v1/system/alarm` | 桌面端/系统 → 订阅方（具体发布方 P1 明确） | QoS 1，按协议决定 retain |

#### 6.3.2 统一消息信封（建议，P1 固化）

所有消息统一 UTF-8 JSON，至少包含以下顶层字段（具体数值类型/必填约束在 `docs/protocol.md` 中固化）：

```json
{
  "device_id": "nano2-01",
  "msg_type": "telemetry",
  "timestamp": 1790000000000,
  "seq": 1,
  "source": "hardware",
  "payload": {}
}
```

- `source` 取值严格限定为 `hardware` 或 `simulation`；桌面端 UI、数据库与告警逻辑必须按 `source` 区分展示，禁止将 `simulation` 数据标记为真实硬件数据。
- `msg_type` 建议取值：`telemetry`、`status`、`heartbeat`、`command`、`ack`、`alarm`（与 Topic 对应、接收端交叉校验）。
- `timestamp` 建议为 Unix epoch 毫秒；Nano2 未完成时间同步时的处理（缺省/由 Broker/桌面端接收时间回退/显式质量标志）需在协议中明确，不能把启动后毫秒伪装成 Unix 时间。
- `seq` 为设备侧单调递增序号（按设备/会话），用于丢包/乱序/重复检测；ACK 需关联 `command_id`（放在 `payload.command_id` 或扩展字段，P1 固化）。
- 遥测 `payload` 建议：Nano2 `{"temperature":…,"humidity":…,"illuminance":…}`（仅真实有效值）；模拟器 `{"soil_moisture":…,"pump_state":"on|off","irrigation":…}` 等。
- 命令最小结构建议：`{"device_id":"sim-01","msg_type":"command","timestamp":…,"seq":…,"source":"command","payload":{"command_id":"<唯一ID>","action":"irrigation_start|irrigation_stop","duration_s":…}}`；ACK 最小结构：`payload:{"command_id":"…","status":"success|failed","message":"…","state":{…}}`。`command`/`ack` 的 `source` 取值需与“仅 hardware/simulation 区分数据来源”的约定协调，建议在 P1 协议中明确命令方向字段（例如 `source` 枚举扩展或另设 `origin`），避免语义冲突；**本阶段不实现**。
- 可靠性要求（P1 验收）：QoS 1 发布/订阅、命令唯一 ID、ACK 与命令关联、重复命令去重（幂等执行并回放相同 ACK）、非法 JSON/缺字段/类型错误丢弃并计数、命令 ACK 超时（如 30s 可配置）与失败告警、心跳超时离线、LWT 离线、断线重连后的状态同步。

#### 6.3.3 设备身份与数据来源建议（需 P1 确认）

- 建议 **Nano2 硬件设备** 使用独立 `device_id`（例如 `nano2-01`，`source=hardware`）发布温度、空气湿度、光照与真实在线状态（status/heartbeat/LWT）。
- 建议 **模拟器** 使用独立 `device_id`（例如 `sim-01`，`source=simulation`）发布土壤湿度、水泵状态、灌溉执行/反馈，并维护自身在线状态。
- 桌面端可将二者关联到同一株植物的界面视图中，但保留来源标签；**Nano2 在线状态只能由 Nano2 的真实 MQTT 连接/LWT/心跳决定**。
- 备选方案是同一 `device_id` 同时接收 `hardware` 与 `simulation` 两类消息，由 `source` 区分；但该方案容易让设备状态与数据来源混淆，需在 P1 协议评审时由用户确认后再定。P0 不替用户做最终决定。

### 6.4 SQLite 持久化建议（桌面端，后续实现）

- `plants`（植物档案、品种、位置、备注等）；
- `devices`（`device_id`、类型 hardware/simulation、名称、在线状态/最后在线时间、最后心跳、LWT/离线时间）；
- `sensor_readings`（`device_id`、`source`、`metric` 或结构化列、值、单位、`timestamp`、`seq`、`msg_type`、接收时间；唯一约束至少覆盖 `device_id+seq+timestamp` 或幂等键，防重复入库）；
- `thresholds`（按植物/指标配置的养护阈值上下限）；
- `irrigation_events` / `commands`（`command_id` 唯一、发起时间、动作、参数、状态 pending/success/failed/timeout、ACK 时间、失败原因、操作者/自动标记）；
- `alarms`（系统告警/离线/阈值越限/命令超时，已读状态等）。
- 所有写入经 Repository/事务；数据库文件路径与运行日志不纳入 Git。

---

## 7. 已知问题与风险

| 编号 | 严重度 | 问题/风险 | 依据 | 影响 | 建议/需用户决策 |
|---|---|---|---|---|---|
| **B1** | **阻塞（P1 前必须解决）** | **Qt MQTT 模块缺失** | `QT += mqtt` qmake 报 `Unknown module(s) in QT: mqtt`；无 `QtMqtt` 头文件/库/pri；未见任何 `QMqttClient` 代码 | 无法用当前 Qt 5.15.2 MinGW Kit 编译最小 Qt MQTT 程序；桌面端 MQTT 连接/收发无法按 Qt 原生方案开展 | 用户选择 4.4 中方案 A（推荐）/B/C 并授权；未授权前不开始桌面端 MQTT 业务开发；不改用其他协议 |
| **B2** | **高（P1 初始化前需决策）** | PlantCare 位于 `A:\QtCourse` Git 仓库内，尚非独立仓库 | `git rev-parse --show-toplevel` → `A:/QtCourse`；父仓库 `main` 干净、`PlantCare` 未被忽略/跟踪 | 若直接 `git init` 会形成嵌套仓库，父仓库会把 PlantCare 视作未跟踪目录，易误提交/污染课程仓库；若不初始化则 PlantCare 无独立版本历史 | 用户确认：建议保留 `A:\QtCourse\PlantCare` 路径并初始化独立仓库，同时把 `/PlantCare/` 或 `PlantCare/` 加入父仓库 `.gitignore`（需授权修改父仓库）；或接受由父仓库跟踪（不推荐）；本轮未改 |
| R3 | 高 | 无现成 Qt/C++ 桌面 MQTT 可移植代码；旧实现是 C 固件 + Python paho | 全面检索无 `QMqttClient`/`QtMqtt` 命中；旧桌面端为 Vue/FastAPI | 桌面端 MQTT 业务与协议层需要新建（不能再宣称“直接移植桌面端旧代码”）；工作量与风险高于预想 | P1 先做桌面 MQTT 最小连接探针；定义 `desktop/mqtt/` 接口，协议和测试先行 |
| R4 | 高 | 旧固件 QoS1 发送仅“写出即认为成功” | `pw_mqtt.c` L455–486、L225 注释；`n5_net.c` 遥测 QoS0 | 不满足 PlantCare “QoS 1 消息可靠传输”要求；断网/丢包时可能无声丢失 | P1 移植时补 PUBACK 等待/超时/重发/重复处理，并新增主机测试与故障注入验证；或至少明确 QoS1 的实际保证边界并经用户认可 |
| R5 | 中 | 旧固件 LWT 未在 N5-D 异常断开路径验证 | `n5-ef-final-report.md` §4；`n5-network-delivery.md` §11；热点断连走 `PwMqttDisconnect()` | “设备离线状态由真实连接决定”的验收缺一环；不能把旧节点复位/模拟器 LWT 当 PlantCare 证据 | P1 移植后做真实异常断连（断电/拔网/强断 TCP）测试，核对 Broker、桌面端离线状态与恢复；保活/遗嘱格式按 PlantCare status 适配 |
| R6 | 高 | 命令控制与 ACK 缺口 | N5 固件无 `PwMqttSubscribe` 调用；`purrwatch_main.c` 仅旧节点 focus/normal；虚拟设备 ACK 无去重；Qt 端无 | 灌溉控制是 PlantCare 核心功能，当前旧代码不能直接支撑“唯一 ID + ACK + 去重 + 超时”；模拟器/桌面端均需新开发 | P1 把命令/ACK/幂等列为独立交付项；模拟器先行为准，再考虑 Nano2 是否需要下行命令（如仅环境节点需在协议中明确） |
| R7 | 中 | 旧实现强耦合 PurrWatch 领域与命名 | `pet/*`、`env-01/pir-01/smoke-01`、`PURRWATCH_*`、focus/normal、猫粮/水重量、SF1 蜂鸣器等 | 原样复制会带入无关功能、错误语义与真实配置风险；也违反“旧项目与 PlantCare 独立、不得整工程复制” | 仅按文件/函数选择性移植到 PlantCare 新结构；统一改用 PlantCare 命名；不复制真实 `purrwatch_config.h`、运行数据库、构建产物、Token、日志 |
| R8 | 中 | Nano2 构建环境在 VM 内，当前即时状态未验证；当前无串口 | vmx 存在但未运行；`n5ef` 构建日志为历史记录；当前无 COM/CH340；DevEco Studio 的 OpenHarmony API 23 SDK 不是 WS63 固件 SDK | 可能误以为 Windows 已可构建/烧录；P1 固件验证依赖 VM 启动与板卡连接 | 由用户确认并授权后启动 VM 验证 `hb build`；P1 联调前确认板卡/CH340/串口；本阶段不操作 |
| R9 | 中 | Qt Charts 缺失 | `QT += charts` 失败；无 `QtCharts` 头文件/库 | 若历史曲线/图表直接使用 `QtCharts` 类将无法编译；非 MQTT 连接核心阻塞 | P1 可用 Qt Widgets 自绘或按需授权安装匹配的 Qt Charts；不未授权安装 |
| R10 | 低 | 旧实现/证据时效与环境依赖 | 旧项目在活跃功能分支 `feat/guobiru-n4-sensor-integration`；部分原始实板日志仅存临时目录，构建固件在 `.gitignore` 的 `build/` | 旧代码可能继续变化；临时日志可能被清理；历史报告与当前源码有局部口径差异（如 N5 audit 的 Topic 校验描述已过时） | P1 移植时固定引用基准 commit（建议注明 `5a299a0`）；以当前源码与测试为准；证据结论写进 PlantCare 自己的测试记录，重要日志归档到 `docs/experiments/`（脱敏） |
| R11 | 低 | 旧 Broker 为匿名明文演示配置 | `purrwatch.conf`：`allow_anonymous true`、无 TLS；容器当前 Exited | 课程局域网演示可用，但若暴露到非受信网络不安全 | PlantCare `broker/` 独立配置并在 README 标明安全边界；不在本阶段修改/复用 PurrWatch 运行态 |
| R12 | 低 | 数据真实性/语义合规 | E53-IA1 无土壤湿度/水泵驱动；旧 `weight_sim` 为猫粮/水重量模拟；任务书明确模拟项；旧协议无 `source` 字段 | 若误把模拟数据当硬件数据或混用旧 weight/focus/SF1 语义，将违反验收要求 | 协议强制 `source`；UI/数据库/测试明确标识 `hardware`/`simulation`；土壤湿度、水泵状态、灌溉执行与反馈仅由模拟器产生；不宣称 E53-IA1 具有土壤湿度/水泵 |

---

## 8. P0-6：P1 阶段实施建议（仅方案，本阶段未执行）

### 8.1 进入 P1 前的决策门槛

1. **Qt MQTT 路线**（B1）：由用户决定采用 4.4 中方案 A（推荐：安装/构建 Qt MQTT 5.15.2 MinGW 64-bit 模块）、方案 B（第三方库）或方案 C（自研）；明确是否允许修改 `A:\QT` 安装目录/新增第三方依赖及其许可证。
2. **Git 归属**（B2）：确认是否在 `A:\QtCourse\PlantCare` 初始化独立仓库，以及如何处理父仓库 `A:\QtCourse/.gitignore`（建议加入 `PlantCare/`）与父仓库现有改动；在获得授权前不执行任何 `git init`/`git add`/`commit`。
3. **协议/身份确认**：确认 6.3.3 设备身份方案（推荐 Nano2 硬件 `nano2-01` 与模拟器 `sim-01` 分离）以及命令/ACK 的 `source` 语义、命令最小集合（如灌溉开始/停止）、心跳与离线超时默认值。
4. **硬件/环境窗口**：确认 P1 是否需要进行 VM 构建与实板联调（需要启动 VMware、连接 BearPi + E53-IA1、确认串口），以及由用户现场授权操作；若暂不联调，P1 先完成桌面端 + 模拟器闭环。

### 8.2 P1 任务分解（建议）

| 步骤 | 任务 | 主要交付物 | 验收/退出标准 |
|---|---|---|---|
| P1-0 | 决策与独立工程初始化 | 决策记录；`PlantCare/.gitignore`、`README.md`、建议目录骨架；如获授权初始化独立 Git 仓库并完成首次提交 | 目录结构清晰；无旧项目文件被复制/修改；Git 归属明确；不包含真实密码/构建产物 |
| P1-1 | 协议 v1 固化 | `docs/protocol.md`：Topic、统一信封、字段表、类型/范围/必填、QoS/retain、心跳/离线/LWT、命令/ACK/去重/超时、错误处理、设备身份 | 协议评审通过；每条要求可映射为测试用例 |
| P1-2 | 桌面端 MQTT 基础层（依赖 P1-0 的 Qt MQTT 决策） | `desktop/mqtt/`：连接配置、`connect/disconnect`、心跳/socket 保活、重连状态机、订阅路由、QoS1 发布/订阅、LWT/离线处理、JSON 编解码与严格校验 | 用当前 Qt 5.15.2 MinGW Kit 编译通过；最小程序能连接 PlantCare 自己的 Mosquitto；断线/重连、非法 JSON、QoS1 发布可测试（先不开发完整 UI 业务） |
| P1-3 | PlantCare Broker 配置 | `broker/mosquitto.conf`、`broker/README.md`（启动/停止/验证命令、端口、安全边界、日志与持久化） | 本机可启动独立 PlantCare Broker；桌面端连接成功；不影响/不复用 PurrWatch 运行态容器 |
| P1-4 | 模拟器（先行为准） | `simulator/`：土壤湿度、水泵状态、灌溉执行模拟；订阅命令、校验 `command_id`、去重/幂等、发送 ACK、状态/心跳/LWT；统一信封；`source=simulation` | 无硬件情况下桌面端可看到模拟遥测、下发灌溉命令、收到 ACK、重复命令不重复执行、超时/失败可显示、离线可感知 |
| P1-5 | 固件移植（Nano2 + E53-IA1） | `firmware/bearpi-hm-nano2/`：基于只读参考选择性移入 SHT30/BH1750 + `pw_mqtt.c`/`pw_net.c`/`n5_policy.c` 等，改 PlantCare 命名/配置/Topic/信封；补 QoS1 PUBACK 跟踪/重试；LWT/status/heartbeat；SNTP/时间戳策略；在 VM SDK 新建独立 app 构建（不改 PurrWatch 固件工程） | VM 内 `hb build` 成功（获授权后）；IA1 仅发布真实温度/湿度/光照（`source=hardware`）；不出现土壤湿度/水泵伪硬件字段；异常断开 LWT、重连、心跳/离线经实测；时间戳策略验证 |
| P1-6 | 桌面端最小业务验收（不提前做完整功能） | 植物/设备注册最小模型、实时遥测显示、来源标签、在线状态、历史读数入库（可先最小表） | Qt 桌面端与 Broker 连接稳定；真实 Nano2 环境数据与模拟器数据按 `source` 正确区分；在线状态由 Nano2 真实连接决定；SQLite 持久化基本读写正确 |
| P1-7 | 联调与阶段报告 | `docs/experiments/P1-*.md`：测试矩阵、命令/结果/证据、限制、Git 状态 | 覆盖 8.3 测试矩阵；所有未通过/未执行项显式列出；未修改旧项目；未越权进行未授权的 Git/硬件操作 |

### 8.3 P1 建议测试矩阵（最小）

1. Qt 桌面端连接本地 Mosquitto（断开/重连、错误地址/端口、超时）。
2. 桌面端发布 QoS1 + 订阅 QoS1 回环；确认 PUBACK 等待/重发逻辑（桌面端与固件各自验证）。
3. 模拟器 → 桌面端：遥测（`source=simulation`）、状态、心跳、LWT（强杀模拟器进程）、重连；非法 JSON/缺字段/类型错误处理。
4. 桌面端 → 模拟器：灌溉命令（唯一 `command_id`）、ACK success/failed、重复命令幂等、ACK 超时/迟到 ACK、未授权/离线设备命令。
5. Nano2 → 桌面端：SHT30/BH1750 真实数据（`source=hardware`）、状态/心跳、异常断电 LWT、断网重连、时间戳（SNTP 同步/未同步）、QoS1 发布可靠性。
6. 桌面端 SQLite：读数去重入库、在线/离线状态、命令与 ACK 记录、重启后数据保留。
7. 合规：任何界面/日志/数据库不得将土壤湿度、水泵状态、灌溉执行反馈标为硬件真实数据；Nano2 在线状态不受模拟器影响。

---

## 9. 验收标准核对

| 验收项 | 状态 | 说明 |
|---|---|---|
| 已检查指定工作区 | [x] | 存在、空目录、父仓库状态已检查 |
| 已确认工作区与其他项目相互独立 | [x]（有 Git 说明） | 目录/文件层面独立，无遗留；但位于 `A:\QtCourse` Git 仓库中，Git 层面未独立，见 B2/R3 |
| 已审查已有 MQTT 实现 | [x] | PurrWatch 固件/后端/模拟器只读审查；未发现 Qt MQTT 代码 |
| 已明确 MQTT 代码复用范围 | [x] | 第 3.4、3.5 节 |
| 已记录旧代码依赖和测试情况 | [x] | 第 3.6、3.7 节 |
| 已确认 Qt 5.15 开发 Kit | [x] | Qt 5.15.2 MinGW 64-bit / Qt Creator 20.0.1 / MinGW 8.1.0 |
| 已确认 Qt MQTT 模块状态 | [x] | 不可用；已记录缺失与候选方案（未安装） |
| 已检查 Nano2 与 E53-IA1 开发条件 | [x] | 第 5 节；未连接、未烧录、未改旧固件 |
| 已确定 PlantCare 独立工程架构 | [x] | 第 6 节（建议方案） |
| 已生成完整审查报告 | [x] | 本文件 |
| 未修改旧项目 | [x] | `git -C A:\桌面\purrwatch status` 审查前后干净 |
| 未执行未经授权的 Git 写操作 | [x] | 未执行任何 Git 写操作 |
| 未进行未经授权的硬件操作 | [x] | 未连接/未烧录/未操作设备 |

**最终状态：`P0_BLOCKED`** —— 阻塞项为 Qt MQTT 模块缺失（B1）；另有工作区 Git 归属需确认（B2）。待用户决策并授权后再进入 P1。

---

## 10. 本轮实际修改的文件与 Git 状态

### 10.1 实际修改/新增

| 路径 | 操作 | 说明 |
|---|---|---|
| `A:\QtCourse\PlantCare\docs\experiments\P0-environment-and-mqtt-audit.md` | 新增 | 本审查报告（唯一正式交付文件） |
| `A:\QtCourse\PlantCare\docs\experiments\`、`docs\` | 新增目录 | 为存放本报告而创建 |
| `C:\Users\郭\AppData\Local\Temp\opencode\plantcare_p0_audit\` | 临时目录 | 仅用于 Qt 最小编译探针，不在正式工作区，审查结束已清理 |

- 未修改、删除旧项目 `A:\桌面\purrwatch` 的任何文件；未修改 `A:\QT` 或任何工具链；未修改 `A:\QtCourse` 父仓库已有文件/配置。
- 尝试用 `qtcreator.exe -version` 获取版本时该进程启动了 GUI 且未返回；随后用 `taskkill /F /IM qtcreator.exe` 结束了该进程，并从 `qtcreator.exe` 文件版本信息确认版本为 20.0.1。未在 Qt Creator 中打开或保存任何工程。

### 10.2 Git 状态（本轮结束核对）

| 仓库 | 状态 |
|---|---|
| `A:\QtCourse` | 分支 `main`（跟踪 `origin/main`），HEAD `9a6f3b2`；写入本报告后应出现未跟踪的 `PlantCare/`（`?? PlantCare/`），未暂存、未提交；未执行任何 Git 写操作 |
| `A:\桌面\purrwatch`（旧项目） | 分支 `feat/guobiru-n4-sensor-integration`，HEAD `5a299a0`；工作区干净（未修改）；未执行任何 Git 写操作 |
| `A:\QtCourse\PlantCare` | 非独立 Git 仓库；除本报告与目录外无其他内容；无 `git init`/`git add`/`commit` |

### 10.3 建议用户下一步决定

1. 选择 Qt MQTT 方案：**A（推荐，安装/构建与 Qt 5.15.2 MinGW 64-bit 匹配的 Qt MQTT 模块）**、B（第三方 MQTT C/C++ 库 + Qt 封装）、或 C（基于 Qt Network 自研）。
2. 确认 PlantCare 的 Git 归属方案（独立仓库 + 父仓库忽略 `PlantCare/` 是否可接受）。
3. 确认是否授权进入 P1，以及 P1 是否包含 VM 构建/实板联调；确认协议与设备身份建议（6.3.3）。

> 本报告提交后停止，等待用户审阅与明确授权；未经授权不进入 P1。
