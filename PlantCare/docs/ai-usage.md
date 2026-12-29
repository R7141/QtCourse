# AI 辅助使用说明

本文件如实记录 PlantCare 项目中 AI 辅助工具的使用范围、人工决策点与验证方式。

## 1. 使用范围

| 阶段 | AI 辅助内容 | 人工/用户决策 |
|---|---|---|
| P0 审查 | 只读检查工作区、Qt/OpenHarmony 环境与旧项目 PurrWatch 的 MQTT 实现；生成 `docs/experiments/P0-environment-and-mqtt-audit.md` | 用户审阅报告，决定采用方案 A 安装/构建 Qt MQTT 5.15.2，并确认由父仓库 `A:\QtCourse` 管理 PlantCare |
| P0-B 部署 | 获取官方 qtmqtt 5.15.2 源码、使用现有 MinGW Kit 构建安装、编写最小探针并测试；整理 Git 归属与 `.gitignore` 检查；生成 `P0-B-qt-mqtt-and-git-report.md` 与 `qt-mqtt-probe/` | 用户授权方案 A、明确不执行 Git 写操作、不修改 `.gitignore`/旧项目 |
| P1 开发 | 按任务书生成工程骨架、`desktop/mqtt/` 通信与协议模块、`desktop/models/` 设备状态管理、最小主窗口、测试程序/脚本、文档与测试报告 | 用户给出 P1 范围与禁止事项（不提交 Git、不碰旧项目/硬件、不开发完整业务）；AI 执行编译与测试并如实记录结果 |
| P1-R 修正 | 按任务书将 `humidity` 改为 `air_humidity`，补充 telemetry 传感器字段校验（可选字段、数值范围、旧字段拒绝、硬件禁止 `soil_moisture`）、设备状态传感器字段与 UI 展示（缺失显示「暂无数据」）、更新测试数据和文档；在 P1 报告末尾追加 P1-R 记录 | 用户给出 P1-R 字段语义、硬件事实（E53-IA1 无土壤湿度传感器）、校验/测试/文档要求与 Git 禁止事项；AI 未修改 P0/P0-B 历史报告、原 P1 测试证据与 PurrWatch |
| 桌面端主界面 | 按任务书实现固定导航/状态栏/六页面、植物档案 CRUD 与阈值校验、模拟灌溉界面与 UI 自动化测试、截图与阶段报告 | 用户给出页面范围、固定中文文案、仅模拟执行与 Git 禁止事项；AI 编译并运行测试后如实记录 |
| SQLite 本地持久化 | 设计并实现 `DatabaseManager` 与四个仓储、遥测/灌溉记录模型、主窗口生命周期与各页面持久化集成、环境历史分页筛选与数据库趋势、隔离临时数据库的 `db_tests`/`app_tests`/集成脚本扩展；更新 README、测试报告与阶段报告 | 用户给出四类数据持久化范围、异常场景、历史查询、测试隔离、文档与不提交 Git 的要求；AI 实测并如实记录结果，未操作正式用户数据库与硬件 |
| MQTT 灌溉控制与自动灌溉 | 按任务书扩展灌溉命令/ACK 协议、实现独立模拟灌溉设备、灌溉控制服务与土壤湿度迟滞自动策略、改造智能灌溉页、升级 SQLite 灌溉记录 schema v2、补全单元/UI/集成测试与文档 | 用户给出协议字段、安全限制、测试范围与不提交 Git/不接触真实硬件的约束；AI 生成代码与测试并实测记录结果 |
| 缺水告警与异常处理（P6） | 实现基于 soil_moisture 的本地缺水告警监控与迟滞策略、告警持久化 SQLite schema v3（alarm_records + 迁移）、首页/灌溉页展示、MQTT 断开等待与异常提示加固、单元/数据库/UI/集成测试与阶段文档 | 用户确认 P5 因无实物暂缓、P6 触发/恢复规则、告警持久化与异常处理范围；AI 实测并记录结果 |
| 界面自适应与文案精简 | 启用 Qt 高 DPI，新增 `UiScale` 统一缩放 QSS/布局/表格/图表，默认最大化与 `--ui-scale`，清理冗余说明文字（保留页面与侧栏副标题），调整表格自适应列宽，更新 UI 自动化测试与文档/证据 | 用户选择“高 DPI + 动态缩放”方案、默认最大化、缩放系数 1.25，确认清理清单并明确保留副标题；AI 实测并记录结果 |

## 2. P1 中由 AI 生成的主要内容

- 桌面端源码：`desktop/PlantCare.pro`、`desktop/main.cpp`、`desktop/ui/mainwindow.*`、`desktop/mqtt/mqttmessage.*`、`mqttprotocol.*`、`mqttclient.*`、`desktop/models/devicestate.h`、`devicestatusmanager.*`。
- 测试：`desktop/tests/unit_tests/`（Qt Test 单元/集成测试）、`desktop/tests/test_publisher/`（独立外部测试发布器）、`desktop/tests/integration/run_integration.py`（临时 Broker + 真实程序 + 外部发布器集成测试）。
- 配置与文档：`broker/mosquitto.conf`、`broker/mosquitto.docker.conf`、`README.md`、`docs/*.md` 与 `docs/experiments/P1-mqtt-foundation-report.md`。

## 3. 验证与约束

- 所有 AI 生成的代码均通过当前 Qt 5.15.2 + MinGW 8.1.0 64-bit Kit 实际编译（0 warning）。原 P1 测试结果：单元测试无 Broker 58 passed/1 skipped、带 Broker 59 passed/0 failed，集成测试 30 项全部 PASS，证据保存在 `docs/experiments/p1-test-artifacts/`（原样保留，历史留档）。P1-R 修正后测试结果：单元测试无 Broker 86 passed/1 skipped、带 Broker 87 passed/0 failed，集成测试 37 项全部 PASS，证据保存在 `docs/experiments/p1r-test-artifacts/`。两次结果分别记录，未将 P1-R 结果冒充原 P1 测试。
- 测试数据由独立测试发布程序构造并明确为测试消息，**不冒充真实传感器/硬件数据**；界面与日志中的 `source=hardware/simulation` 语义由协议字段决定，而不是由 AI 编造。
- AI 未执行任何 Git 写操作（无 `add/commit/push/reset/checkout` 等），未执行 `git init`，未修改 `.gitignore`，未修改 Qt 安装目录或现有核心组件。
- AI 未连接、烧录或操作 BearPi/E53-IA1 实物；`docs/hardware-test.md` 明确记录 P1 无硬件操作。
- AI 未修改参考项目 `A:\桌面\purrwatch`；但需注意：P1 执行期间及结束时，PurrWatch 工作区出现了非本会话产生的 3 个已跟踪文件修改（`frontend/src/prototype/console.js`、`simulator/README.md`、`simulator/sensor_sim.py`，mtime 2026-12-27 15:10–15:13），应为其他并行工作所致；本阶段未对其进行回退、清理或任何写入。
- 存在 AI 辅助生成的测试脚本与文档，结论以实际命令输出、日志、截图和源码为准；未验证项已在 `docs/test-report.md` 与阶段报告中明确列出。
