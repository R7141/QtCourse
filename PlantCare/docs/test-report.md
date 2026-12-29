# PlantCare 测试报告（界面自适应与文案精简当前结果 + 历史留档）

- 当前测试日期：2026-12-29
- 当前阶段：**界面自适应与文案精简（应用版本 `0.5.0`）**，分支 `plantcare`，基于 P6 提交 `1d6c567`，所有改动保留在工作区待确认提交
- 环境：Windows 10 x64；Qt 5.15.2（`A:\QT\5.15.2\mingw81_64`，含 Qt MQTT 5.15.2 与 Qt SQL QSQLITE）；MinGW-W64 8.1.0 64-bit；临时 Broker `eclipse-mosquitto:2`（测试后容器已移除）；独立模拟设备 `plantcare-irrigation-simulator.exe`
- 当前阶段证据：`docs/experiments/ui-scale-test-artifacts/`；详细记录见 `docs/experiments/ui-scaling-report.md`
- 历史证据：**P6 `alert-test-artifacts/`、P1 `p1-test-artifacts/`、P1-R `p1r-test-artifacts/`、UI 阶段 `ui-test-artifacts/`、SQLite 阶段 `sqlite-test-artifacts/`、灌溉闭环阶段 `irrigation-test-artifacts/` 均保持原样**；P6 测试结果保留在本文后续章节。
- 测试隔离：本轮全部使用 `QTemporaryDir` 或临时目录数据库；正式用户目录 `C:\Users\郭\AppData\Roaming\PlantCare` 在本轮开始前已存在（手工运行产生），本轮未打开或修改其正式数据库。
- P5 实物接入：按用户确认因暂无 BearPi-HM Nano2 + E53-IA1 实物暂缓，未进行真实硬件采集/烧录/实板验证，测试数据均为模拟设备/测试夹具（明确标记）。

## 0. 界面自适应与文案精简当前结果（2026-12-29）

| 测试集 | 结果 | 证据 |
|---|---|---|
| 桌面端 release 重建（`desktop/PlantCare.pro`，版本 `0.5.0`） | 强制全量重建（`-B`）退出码 0；**0 error / 0 warning**；`PlantCare.exe` 815,616 bytes | `ui-scale-test-artifacts/release-build-app*.log` |
| 模拟设备 / 外部测试发布器 / 四个测试程序重建 | 强制全量重建全部退出码 0；**0 error / 0 warning** | `ui-scale-test-artifacts/release-build-*.log` |
| 桌面端自动化测试（`app_tests`，14 功能槽 + 生命周期，含 `uiScaleAdjustsLayoutMetrics`） | **16 passed, 0 failed, 0 skipped**（8116 ms） | `ui-scale-test-artifacts/app-tests.txt` |
| 数据库测试（`db_tests`） | **15 passed, 0 failed, 0 skipped**（224 ms） | `ui-scale-test-artifacts/db-tests.txt` |
| 灌溉/自动策略/缺水告警测试（`irrigation_tests`） | **20 passed, 0 failed, 0 skipped**（8189 ms） | `ui-scale-test-artifacts/irrigation-tests.txt` |
| MQTT 单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped**（3 ms） | `ui-scale-test-artifacts/mqtt-unit-tests-no-broker.txt` |
| MQTT 单元测试（临时 Broker 18884） | **87 passed, 0 failed, 0 skipped**（372 ms） | `ui-scale-test-artifacts/mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log` |
| 真实进程集成（最大化 + `--ui-scale 1.25`，临时 Broker 18885 + 临时 SQLite） | **TOTAL=86 PASS=86 FAIL=0** | `ui-scale-test-artifacts/integration-summary.txt`、`integration-console.txt` |
| 真实进程截图 | `ui-scale-mainwindow.png`（167,872 bytes）；`sqlite-irrigation-manual.png`（235,925）；`sqlite-irrigation-stop.png`（238,014）；`sqlite-irrigation-auto.png`（245,960）；`sqlite-irrigation-restart.png`（206,903）；均为 2880×1480 物理像素（最大化、1.25 缩放） | `ui-scale-test-artifacts/*.png` |

### 0.1 验收点

| # | 要求 | 结果 | 关键证据 |
|---|---|---|---|
| 1 | 高 DPI 自适应 + 统一缩放（方案 A） | PASS | `main.cpp` 在 `QApplication` 前设置 `AA_EnableHighDpiScaling`、`AA_UseHighDpiPixmaps`、`PassThrough`；`ui/uiscale.*`；`uiScaleAdjustsLayoutMetrics` 断言 1.25 下 QSS 13px→16px、侧栏 250 px、顶栏 80 px、导航最小高 53 px；非法系数被拒绝；`cleanup()` 恢复 1.0 |
| 2 | 未指定 `--window-size` 时默认最大化，`--ui-scale` 可调（默认 1.25） | PASS | `main.cpp` `showMaximized()` / `--ui-scale 0.75..2.5`；真实进程集成截图均为最大化 2880×1480（逻辑约 1440×740）且界面无截断；显式 `--window-size` 保持普通显示 |
| 3 | 清理无意义文字，保留页面/侧栏副标题 | PASS | 删除顶栏重复 `PlantCare`、侧栏底部三行、首页系统概况横幅、智能灌溉黄色提示条、自动策略长配置说明、环境趋势长说明、设备页说明段、阈值/植物弹窗说明；`uiScaleAdjustsLayoutMetrics` 与 `mainWindowNavigation` 断言 `topBrand`/`brandFooter`/`homeOverviewLabel` 不存在、`brandTitle`/`pageSubtitle` 保留；截图目视检查通过 |
| 4 | 放大后整体整洁、关键列不截断 | PASS | 表格改为 `Stretch` + 关键列 `ResizeToContents`；设备类型短标签；`ui-scale-mainwindow.png` 中设备表、近期告警表时间/设备/内容完整显示；灌溉页截图正常 |
| 5 | 原有功能、schema v3 告警持久化与灌溉闭环无回归 | PASS | `app_tests` 16 passed、`db_tests` 15 passed、`irrigation_tests` 20 passed、MQTT 单元 86/87 passed、集成 86 项 PASS=86 FAIL=0；历史证据目录未覆盖 |
| 6 | 测试隔离与清理 | PASS | 全部临时数据库/临时 Broker；本轮临时容器 `plantcare-uiscale-unit-mosquitto-test`、`plantcare-uiscale-mosquitto-test` 已移除；未触碰 1883/其他项目容器；未修改正式用户数据库（既存手工数据保持） |

### 0.2 已知限制

- 未在多种 Windows 系统缩放（100%/125%/150%/200%）下逐一人工切换验证；本机为高 DPI 环境，已实测最大化 + `--ui-scale 1.25` 并提供 `--ui-scale` 调整入口。
- 页面高度不足时仍依赖原垂直滚动区；P5 实物接入暂缓；P7/P8/P9 尚未开始。

以下为 P6（2026-12-28）测试结果历史留档，证据目录 `docs/experiments/alert-test-artifacts/` 未被本轮覆盖。

## 1. P6 阶段测试结果总览（历史留档，2026-12-28）

| 测试集 | 结果 | 证据 |
|---|---|---|
| 桌面端 release 构建（`desktop/PlantCare.pro`，版本 `0.5.0`） | qmake 退出码 0；强制全量重建（`-B`）退出码 0；**0 error / 0 warning**；`PlantCare.exe`（817,152 bytes） | `alert-test-artifacts/release-build-app-qmake.log`、`release-build-app.log` |
| 独立模拟设备构建（`simulator/irrigation_device`） | 强制全量重建退出码 0；**0 error / 0 warning**；`plantcare-irrigation-simulator.exe`（155,648 bytes） | `release-build-simulator*.log` |
| 灌溉/自动策略/缺水告警测试（`irrigation_tests`，18 功能槽 + 生命周期） | **20 passed, 0 failed, 0 skipped**（8286 ms） | `alert-test-artifacts/irrigation-tests.txt` |
| 数据库测试（`db_tests`，13 功能槽 + 生命周期，含 v1/v2→v3 迁移与告警仓储） | **15 passed, 0 failed, 0 skipped**（229 ms） | `alert-test-artifacts/db-tests.txt` |
| 桌面端自动化测试（`app_tests`，13 功能槽 + 生命周期） | **15 passed, 0 failed, 0 skipped**（8714 ms；含 1 条不影响断言的 QPA `setGeometry` 警告） | `alert-test-artifacts/app-tests.txt` |
| MQTT 单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped**（3 ms） | `alert-test-artifacts/mqtt-unit-tests-no-broker.txt` |
| MQTT 单元测试（临时 Broker `127.0.0.1:18884`） | **87 passed, 0 failed, 0 skipped**（395 ms） | `alert-test-artifacts/mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log` |
| 真实进程集成回归（桌面应用 + 独立模拟设备 + 外部发布器 + 临时 Broker + 临时 SQLite） | **86 项检查全部 PASS，0 FAIL**（`TOTAL=86 PASS=86 FAIL=0`；含原灌溉阶段 81 项回归 + schema/告警新增检查） | `alert-test-artifacts/integration-summary.txt`、`integration-console.txt`、`ui-*.log`、`sim-irrigation-*.log` |
| 联调 UI 截图 | `alert-ui-mainwindow.png`（87,468 bytes）；`sqlite-irrigation-manual.png`（140,995）；`sqlite-irrigation-stop.png`（141,610）；`sqlite-irrigation-auto.png`（144,148）；`sqlite-irrigation-restart.png`（137,528） | `alert-test-artifacts/*.png` |
| 测试程序构建（app_tests / db_tests / irrigation_tests / unit_tests） | 强制全量重建退出码均为 0；均 **0 error / 0 warning** | `release-build-*-qmake.log`、`release-build-*.log` |

补充说明：
- 临时单元测试容器 `plantcare-alert-unit-mosquitto-test`（18884）与集成容器 `plantcare-alert-mosquitto-test`（18883）均由脚本创建并清理，未触碰宿主机 1883 与其他项目容器。
- 桌面 UI 测试使用默认 Windows QPA（未设置 `QT_QPA_PLATFORM=offscreen`）。
- 集成重启会话加载告警 2 条：1 条来自会话 1 外部 MQTT `alarm` 消息落库（`mqtt_alarm`），1 条来自自动灌溉会话 3c 低土壤湿度 20% 触发的缺水告警（`water_shortage`）。

## 2. 当前阶段验收点对照

| # | 要求 | 结果 | 关键证据 |
|---|---|---|---|
| 1 | 缺水告警仅依据 `soil_moisture`，使用已保存土壤湿度阈值，低于下限触发、达到上限恢复（迟滞） | PASS | `WaterShortageAlarmMonitor`（`desktop/services/watershortagealarmmonitor.*`）；`waterShortageAlarmTriggerRecoverAndHysteresis`（32.5% 正常；20% 触发一次；重复评估不重复；50% 介于上下限保持告警；70% 恢复；再次 19.5% 重新触发）；`waterShortageAlarmSafetyGating` c 段（阈值提升到 35/80 触发、调整为 20/25 恢复，空气湿度/温度/光照阈值变化不产生影响）；集成会话 3c（模拟设备 `soil_moisture=20.0` 低于下限 25 触发并写入 `alarm_records`） |
| 2 | 缺失/过期/离线/硬件设备不误判缺水，不误清除活动告警；空气湿度/温度/光照不得替代 | PASS | `waterShortageAlarmSafetyGating`：缺失 soil_moisture（即使 air_humidity=5）、过期（16s 禁止、15s 边界允许）、离线不触发；活动告警在缺失/过期/离线时保持并显示「告警保持…无法确认恢复」；硬件设备显示「仅模拟设备」拒绝；活跃告警仅有效新鲜上限读数才恢复 |
| 3 | 缺水告警结果写入 SQLite 并重启恢复，schema 原位迁移不删不重建 | PASS | Schema v3：`DatabaseManager::kSchemaVersion=3`、`migrateToV3` 创建 `alarm_records` + `idx_alarm_timestamp`/`idx_alarm_device_timestamp`；`AlarmRepository` insert/loadRecent；`migrationV1ToV2PreservesData`（v1→v3 链式保留旧行）；`migrationV2ToV3PreservesData`（真实 v2 布局 + 旧灌溉行升级 v3、旧数据保留、告警持久化/重启）；`alarmRepositoryPersistenceAndRestart`（3 条告警排序/NULL/非法拒绝/重启）；`waterShortageAlarmUiPersistenceAndRecovery`（第一次触发落库、第二次重启恢复告警表与 `已加载告警记录 1 条`，之后 75% 恢复记录落库并更新首页）；集成 `sqlite_drought_alarm_record_persisted`、`restart_session_restored_alarm_history`、`restart_did_not_clear_alarm_history` |
| 4 | 外部 MQTT `alarm` 消息纳入统一告警记录并显示/持久化 | PASS | `MainWindow::onMessageParsed` → `AlarmRecord(alarm_type=mqtt_alarm,event=triggered)` → `handleAlarmRecord` 写 `alarm_records` + 首页近期告警；`mainWindowDeviceUpdatesAndSimulation` 断言告警表与数据库 `mqtt_alarm` 字段及日志「告警记录已写入 SQLite」；集成会话 1 外部 alarm 落库并在重启会话加载 |
| 5 | 异常处理：MQTT 未连接时自动策略/缺水告警等待；离线/缺失/过期明确提示；ACK/发布/数据库失败处理与提示 | PASS | `AutoIrrigationPolicy::setBrokerConnected` 门控：`autoPolicyBrokerDisconnectedWaits`（断开等待不发布、重连触发；执行中断开暂停自动停止且无发布失败记录、重连后下发自动 stop）；`WaterShortageAlarmMonitor::setBrokerConnected`（断开不触发、活动告警保持）；`mainWindowDeviceUpdatesAndSimulation` / `waterShortageAlarmUiPersistenceAndRecovery` / `mainWindowDatabaseFailureVisible`；灌溉控制服务既有 ACK 超时/迟到/非法/重复、发布失败、停止失败/拒绝、数据库写入失败测试全部继续通过；`irrigationAutoPolicyUiDefaults` 验证 MQTT 未连接时缺水告警警告等待且不落库 |
| 6 | 异常处理时缺水告警不触发自动灌溉、不发布 MQTT `system/alarm`；自动策略与告警可独立/联动展示 | PASS | `waterShortageAlarmUiPersistenceAndRecovery` 与 `irrigationAutoPolicyUiDefaults` 中断言告警触发期间 `fakePublisher.published` 为空；`WaterShortageAlarmMonitor` 无 MQTT 发布接口；监控/页面仅本地生成记录；自动开关关闭时告警仍触发 |
| 7 | 界面：智能灌溉页展示缺水告警状态，首页近期告警更新，保持既有风格与页面布局 | PASS | `IrrigationPage` 新增 `irrigationDroughtAlarmLabel`（状态文本 + 正常绿色/告警红色/等待灰色）；`HomePage::setAlarmHistory` + 首页告警表同步；`waterShortageAlarmUiPersistenceAndRecovery` 断言告警标签/首页表/颜色语义文本；截图 `alert-ui-mainwindow.png`、`sqlite-irrigation-*.png`；`mainWindowNavigation` 继续验证标题/导航顺序/固定侧栏/六页切换 |
| 8 | 测试：协议/模拟设备/控制服务/自动策略/缺水告警/异常处理/数据库/UI/集成；临时数据库与独立 Broker；历史回归不退化 | PASS | `irrigation_tests` 20 passed；`db_tests` 15 passed；`app_tests` 15 passed；MQTT 单元测试 86/87 passed；集成 `TOTAL=86 PASS=86 FAIL=0`（原灌溉阶段 81 项回归全部保留并通过，schema 断言更新为 v3/9 索引/5 表 + 告警检查）；正式 AppData 目录未创建；历史证据目录未覆盖 |
| 9 | 范围与 Git：P5 按确认暂缓（无实物，不伪造实板验证）；不做真实水泵/云端/移动端等；提交前询问用户 | PASS | `firmware/bearpi-hm-nano2/` 仍为预留；文档明确 P5 暂缓；无真实硬件测试声明；本阶段改动保留工作区，待用户确认后再提交（见第 7 节） |

## 3. 测试槽变化明细

### `irrigation_tests`（20 passed，18 功能槽 + 生命周期）
- 既有 15 个功能槽全部保持通过（命令/ACK 协议、模拟设备故障/延迟/离线恢复、控制服务闭环/发布失败/超时/错误 ACK/停止失败/取消/数据库失败、自动策略默认关闭与安全门控/迟滞/最大时长/上限停止/失败锁定/超时锁定/冷却）。
- 新增 3 个功能槽：
  - `autoPolicyBrokerDisconnectedWaits`：MQTT 断开时自动策略等待；重连触发；执行中断开暂停自动停止命令（不发布、不产生失败记录）；恢复后下发自动 stop。
  - `waterShortageAlarmTriggerRecoverAndHysteresis`：正常/触发（warning、simulation、20%、阈值 25）/不重复/上下限间保持/上限恢复（info、75%、阈值 70）/再次触发。
  - `waterShortageAlarmSafetyGating`：缺失（空气湿度 5%、温度 8、光照 50 均不触发）、过期边界（16s 禁止 / 15s 允许）、活动告警在缺失/过期/离线时保持不清除、硬件来源拒绝、MQTT 断开不触发、阈值更新重新评估、`restoreFromHistory` 恢复活动告警并可在上限恢复。

### `db_tests`（15 passed，13 功能槽 + 生命周期）
- schema 版本全部更新为 v3（`PRAGMA user_version=3`）；4 表 → 5 表（新增 `alarm_records`）；索引 7 → 9（新增 `idx_alarm_device_timestamp`、`idx_alarm_timestamp`）；新增 `alarm_records` 字段检查。
- 原 `migrationV1ToV2PreservesData` 扩展为 v1→v3 链式迁移验证；新增 `migrationV2ToV3PreservesData`（真实 v2 数据库布局、旧灌溉控制行保留、创建 `alarm_records` 与索引、告警读写/重启保持）；新增 `alarmRepositoryPersistenceAndRestart`（触发/恢复/MQTT alarm、时间与 id 排序、NULL 语义、11 类非法记录拒绝、limit/输出参数/关闭数据库显式错误、重启持久化）。

### `app_tests`（15 passed，13 功能槽 + 生命周期）
- 原有 12 个功能槽全部保持通过并更新：schema 字符串/v3 检查；外部 MQTT 告警落库断言；`irrigationAutoPolicyUiDefaults` 增加 MQTT 断开等待、连接后缺水告警独立触发与落库、告警不触发灌溉命令断言。
- 新增 `waterShortageAlarmUiPersistenceAndRecovery`：第一次运行 MainWindow/监控/仓储全链路触发缺水告警（页面标签、首页告警表、日志、`alarm_records` 字段与 `validateAlarmRecord`）；第二次重启恢复告警表与日志；新鲜 75% 土壤湿度触发恢复并更新首页/日志/数据库；全程不发布 MQTT 灌溉命令。

### 真实进程集成（`TOTAL=86 PASS=86 FAIL=0`）
- 原灌溉阶段 81 项回归保留（schema 版本/索引更新为 v3/9 索引/5 表，新增 `alarm_records` 列检查）。
- 自动灌溉会话 3c 增加缺水告警检查：日志「缺水告警」「告警记录已写入 SQLite（type=water_shortage/event=triggered）」；`alarm_records` 最新记录字段（`PLANT_SIM_IRR_001 / water_shortage / triggered / warning / simulation / 20.0 / 25.0 / 含缺水告警与模拟`）。
- 重启会话 3d 增加告警恢复检查：启动日志「已加载告警记录 2 条」（1 条外部 MQTT alarm + 1 条缺水触发）、重启后 `alarm_records` 行数 2 → 2 不清空、截图保存。

## 4. 当前阶段证据文件（`docs/experiments/alert-test-artifacts/`）

| 文件 | 内容 |
|---|---|
| `irrigation-tests.txt` | 灌溉控制/模拟设备/自动策略/缺水告警测试输出（20 passed） |
| `db-tests.txt` | 数据库与 v1/v2→v3 迁移、告警仓储测试输出（15 passed） |
| `app-tests.txt` | 桌面 UI/告警持久化/自动策略测试输出（15 passed） |
| `mqtt-unit-tests-no-broker.txt` / `mqtt-unit-tests-with-broker.txt` | MQTT 回归单元测试（86 passed + 1 skipped / 87 passed） |
| `integration-summary.txt` / `integration-console.txt` | 真实进程集成 86 项汇总与控制台输出 |
| `ui-irrigation-manual.log` / `ui-irrigation-stop.log` / `ui-irrigation-auto.log` / `ui-irrigation-restart.log` | 手动/停止/自动/重启恢复 UI 日志（含 `[灌溉]`、`[自动灌溉]`、`[告警]`、`[数据库]`） |
| `sim-irrigation-manual.log` / `sim-irrigation-stop.log` / `sim-irrigation-auto.log` | 独立模拟设备进程日志 |
| `ui-messaging.log` / `ui-reconnect.log`、`publisher-*.log`、`broker*.log`、`broker-test.conf`、`broker-unit-test.conf` | P1/P1-R/SQLite/灌溉回归日志与临时 Broker 配置 |
| `alert-ui-mainwindow.png`、`sqlite-irrigation-manual.png`、`sqlite-irrigation-stop.png`、`sqlite-irrigation-auto.png`、`sqlite-irrigation-restart.png` | 真实进程截图 |
| `release-build-app*.log`、`release-build-simulator*.log`、`release-build-app-tests*.log`、`release-build-db-tests*.log`、`release-build-irrigation-tests*.log`、`release-build-unit-tests*.log` | 最终 qmake 与强制全量重建日志（全部 0 error / 0 warning；其中 `release-build-*.log` 被 `.gitignore` 的 `*build-*` 规则匹配，提交证据时需 `git add -f`） |

## 5. 当前阶段未完成项与限制

- P5 实物接入暂缓（无 BearPi-HM Nano2 / E53-IA1 实物与烧录环境）；未做固件、实板采集、LWT 实网验证；不将模拟数据冒充真实硬件。
- 告警数据库写入失败仅日志提示并保留会话内首页显示，未实现失败重试/待写队列；外部 MQTT 告警的原始 `level` 归一化为 `info/warning/critical`，原始文本未单独保存。
- 缺水告警当前只跟踪单个目标模拟设备（与自动灌溉一致）；多设备并行告警不在范围；告警数据年龄复用 `--auto-soil-max-age`（默认 15 秒），未在 UI 中单独配置；缺水告警不发布 MQTT `system/alarm`。
- 其余沿用上一阶段限制：仅模拟执行灌溉、无真实水泵/真实土壤湿度传感器；数据库/服务调用在 UI 线程；未引入后台线程/连接池；P7/P8/P9 尚未进行。

## 6. 分支 / 工作区与提交

- 分支：`plantcare`（跟踪 `origin/plantcare`）；P6 开始前 HEAD：`9557768`（P0–P4 与部分 P6 工作已提交并推送）。
- P6 改动目前保留在工作区，**尚未执行 git add/commit/push**；完成后先向用户汇报并询问是否提交及 commit message，经确认后按三个阶段式工作流提交并推送（不覆盖历史提交，不改写历史）。

---

# 历史留档四：MQTT 灌溉控制与自动灌溉阶段测试结果（原顶部报告保留；以下“当前阶段”均指该阶段）

- 当前测试日期：2026-12-28
- 当前阶段：**MQTT 灌溉控制与自动灌溉**（应用版本 `0.4.0`，分支 `plantcare`，所有改动保留在工作区未提交）
- 环境：Windows 10 x64；Qt 5.15.2（`A:\QT\5.15.2\mingw81_64`，含 Qt MQTT 5.15.2 与 Qt SQL QSQLITE）；MinGW-W64 8.1.0 64-bit；临时 Broker `eclipse-mosquitto:2`（测试后容器已移除）；独立模拟设备 `plantcare-irrigation-simulator.exe`
- 当前阶段证据：`docs/experiments/irrigation-test-artifacts/`；详细开发与验证记录见 `docs/experiments/irrigation-control-report.md`
- 历史证据：**P1 `p1-test-artifacts/`、P1-R `p1r-test-artifacts/`、UI 阶段 `ui-test-artifacts/`、SQLite 阶段 `sqlite-test-artifacts/` 均保持原样**；原 SQLite 阶段报告原文保留在本文「历史留档三」。
- 测试隔离：所有测试/集成仅使用 `QTemporaryDir` 或临时目录数据库；测试后确认正式用户目录 `C:\Users\郭\AppData\Roaming\PlantCare` 未被创建，正式数据库未被打开或修改。

## 1. 当前阶段测试结果总览

| 测试集 | 结果 | 证据 |
|---|---|---|
| 桌面端 release 构建（`desktop/PlantCare.pro`） | qmake 退出码 0；强制全量重建（`-B`）退出码 0；**0 error / 0 warning**；`PlantCare.exe`（765,440 bytes） | `irrigation-test-artifacts/release-build-app-qmake.log`、`release-build-app.log` |
| 独立模拟设备构建（`simulator/irrigation_device/irrigation_device.pro`） | qmake 退出码 0；强制全量重建退出码 0；**0 error / 0 warning**；`plantcare-irrigation-simulator.exe`（155,648 bytes） | `release-build-simulator-qmake.log`、`release-build-simulator.log` |
| 灌溉控制测试（`irrigation_tests`，15 个功能测试槽 + 生命周期） | **17 passed, 0 failed, 0 skipped**（8218 ms） | `irrigation-test-artifacts/irrigation-tests.txt` |
| 数据库测试（`db_tests`，11 个功能测试槽 + 生命周期，含 v1→v2 迁移） | **13 passed, 0 failed, 0 skipped**（260 ms） | `irrigation-test-artifacts/db-tests.txt` |
| 桌面端自动化测试（`app_tests`，12 个功能测试槽 + 生命周期） | **14 passed, 0 failed, 0 skipped**（8673 ms；含 1 条不影响断言的 QPA `setGeometry` 警告） | `irrigation-test-artifacts/app-tests.txt` |
| MQTT 单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped**（3 ms） | `irrigation-test-artifacts/mqtt-unit-tests-no-broker.txt` |
| MQTT 单元测试（含临时 Broker `127.0.0.1:18884`） | **87 passed, 0 failed, 0 skipped**（399 ms） | `irrigation-test-artifacts/mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log` |
| 真实进程集成回归（`PlantCare.exe` + 独立模拟设备 + 外部发布器 + 临时 Broker + 临时 SQLite） | **81 项检查全部 PASS，0 FAIL**（`TOTAL=81 PASS=81 FAIL=0`，含原 52 项回归 + 新增 29 项检查） | `irrigation-test-artifacts/integration-summary.txt`、`integration-console.txt`、`ui-irrigation-*.log`、`sim-irrigation-*.log` |
| 真实进程联调 UI 截图 | `irrigation-ui-mainwindow.png`（86,885 bytes）；`sqlite-irrigation-manual.png`（135,511）；`sqlite-irrigation-stop.png`（141,529）；`sqlite-irrigation-auto.png`（142,035）；`sqlite-irrigation-restart.png`（133,607） | `irrigation-test-artifacts/*.png` |
| 测试程序构建（app_tests / db_tests / irrigation_tests / unit_tests） | 强制全量重建退出码均为 0；均 **0 error / 0 warning** | `release-build-*-qmake.log`、`release-build-*.log` |

补充说明：
- 临时单元测试容器 `plantcare-irrigation-unit-mosquitto-test`（`127.0.0.1:18884`）与集成容器 `plantcare-irrigation-mosquitto-test`（`127.0.0.1:18883`）均由脚本创建并清理，未触碰宿主机 1883 与其他项目容器。
- 桌面 UI 测试使用默认 Windows QPA（未设置 `QT_QPA_PLATFORM=offscreen`）。
- 独立模拟设备在集成中作为独立控制台进程运行，不依赖桌面 UI 进程；所有日志明确 `source=simulation`、仅模拟、不代表真实硬件。

## 2. 当前阶段验收点对照

| # | 要求 | 结果 | 关键证据 |
|---|---|---|---|
| 1 | 灌溉命令协议：复用既有 Topic/信封；payload 含 `command_id/action/duration/mode`；唯一关联 ACK；命令序号管理；明确有效期；QoS 与发布失败处理；UI 不拼接/不发布 MQTT | PASS | `commandProtocolValidAndInvalid`（合法 start/stop 解析；缺字段、错误 msg_type、hardware 源、错误 Topic/设备、非法 command_id/action/duration/mode/expires_at 均拒绝；P1 通用解析器仍拒绝入站 command）；`controlServiceClosedLoopAndPersistence`（Topic `plantcare/v1/device/{id}/command`、QoS 1、`seq` 每设备递增、`expires_at=now+TTL`、command_id 唯一）；`mainWindowDeviceUpdatesAndSimulation` 通过页面按钮走注入发布器，真实 `MqttClient` 保持未连接；`IrrigationPage` 无 MQTT 发布代码 |
| 2 | ACK 协议：至少含 device_id/command_id/timestamp/seq/result/message；匹配待处理命令；重复 ACK 忽略；错误设备/错误 command_id/非法消息不确认成功；区分成功/失败/拒绝；超时明确且不认定已停止/成功 | PASS | `ackProtocolValidationAndLegacyCompatibility`（严格校验 success/failed/rejected + message，拒绝 `accepted`/缺 message/超长/非法 id；旧 P1 ACK 仍可被通用解析器接收）；`controlServiceWrongDuplicateInvalidAck`（错误设备、错误 command_id、非法 result、缺 message、无关 ACK 均忽略；重复 ACK 只处理一次；状态/记录不重复）；`controlServiceAckTimeoutAndLateAck`（start 超时明确「不视为执行成功/不认定设备已停止」，迟到 ACK 忽略；stop 超时「设备状态未知，不视为已停止」，完成定时器不覆盖超时）；`controlServiceStopFailureRejectedAndCancel`（拒绝/失败区分并记录） |
| 3 | 独立模拟灌溉设备：独立进程；使用现有协议与 Topic；订阅 command；校验格式/设备/有效期/参数；start/stop/按时长自动结束；ACK 返回结果；可模拟失败/拒绝/延迟/断线；清晰日志；明确 simulation | PASS | `simulatorNormalStartStopAutoEnd`（正常启动、运行中/自动结束、未运行 stop 拒绝、stop 成功、重复命令忽略、防御性非法参数拒绝）；`simulatorExpiredDelayFaultAndOffline`（过期拒绝、reject/fail 故障注入、延迟 ACK 实测 ≥120ms、离线忽略命令、链路恢复后正常执行）；集成会话 3a/3b/3c：独立进程 `plantcare-irrigation-simulator.exe` 日志含 `source=simulation`、收到同 `command_id`、ACK Topic、正常/停止/自动执行 |
| 4 | 灌溉控制服务：UI/自动策略请求入口；在线/能力/时长/冲突校验；command_id/seq 生成；发布；待处理跟踪；ACK 校验；ACK 超时；统一状态回调；状态：待发送/等待应答/执行中/成功/失败/超时/已取消；发布失败/离线/ACK 异常处理；无关 ACK 不更新状态 | PASS | `desktop/services/irrigationcontrolservice.*`；`controlServiceClosedLoopAndPersistence`（WaitingAck→Executing→Succeeded、stop 闭环、取消→Cancelled、等待 ACK 时禁止 stop、重复启动冲突、执行中禁止本地取消）；`controlServicePublishFailureOfflineHardwareDuration`（未连接 Broker/MQTT 拒绝→Failed + publish_failed 记录；离线/未知设备/硬件设备/非法时长全部拒绝）；`controlServiceAckTimeoutAndLateAck`；`controlServiceWrongDuplicateInvalidAck`；`controlServiceRecordDatabaseFailure` |
| 5 | 手动灌溉：选择模拟设备、设置时长、启动/停止、当前状态、最近结果；启动前在线检查；仅支持模拟设备检查；同一设备禁止重复启动；停止经 MQTT 命令+ACK；清晰显示等待/执行中/成功/失败/超时；发布成功≠成功；记录标注模拟 | PASS | `IrrigationPage` 改造（设备下拉仅列 `source=simulation` 设备并标注在线状态/模拟设备；时长 1~3600 秒；启动/停止按钮；状态卡、会话详情、自动策略卡、8 列记录表）；`mainWindowDeviceUpdatesAndSimulation`（UI 全流程：等待应答→执行中→1 秒完成成功→数据库/首页；停止按钮经命令+ACK→已停止；发布后未 ACK 前无记录）；`mainWindowRestartRecovery`（重启恢复记录）；集成 3a/3b 验证真实页面 CLI 钩子与模拟设备日志 |
| 6 | 自动灌溉策略：仅使用 `soil_moisture`；使用已保存阈值迟滞控制（低于下限触发、达到上限恢复）；考虑数据存在/来源/过期/在线/正在灌溉/冷却/单次最大时长；默认关闭；需用户启用；缺失禁止；模拟与硬件区分；过期禁止；离线禁止；重复启动禁止；单次最大时长；冷却时间；超时或失败停止自动重复下发；状态可查看可关闭；仅模拟设备 | PASS | `autoirrigationpolicy.*`；`autoPolicyDefaultOffAndSafetyGating`（默认关闭不触发；启用后 `mode=automatic` 且时长受最大值限制；缺失 soil_moisture 即使 air_humidity=5 也不触发；16s 过期不触发、15s 边界可触发；硬件设备拒绝；离线不触发；高于下限/达到上限不触发）；`autoPolicyHysteresisMaxDurationStopAndLockout`（执行中达上限自动 stop；失败锁定，停止自动重复下发，须禁用后重新启用；成功后保持解除武装由上限重新武装）；`autoPolicyHysteresisAfterNaturalCompletion`；`autoPolicyCooldown`（冷却期内重新武装后低湿度也不触发，冷却结束触发）；`autoPolicyTimeoutLockout`（ACK 超时锁定）；`irrigationAutoPolicyUiDefaults`（UI 默认关闭/配置文案/勾选触发自动命令/取消立即停用）；集成 3c（真实模拟土壤湿度 20 触发生成自动成功记录且运行期间仅 1 次启动命令） |
| 7 | SQLite 灌溉记录：设备 ID、命令 ID、执行时间、触发方式（手动/自动）、灌溉时长、命令结果、ACK 结果、数据来源、失败/超时原因；发布成功不等于成功；ACK 成功才记录成功；失败/拒绝/超时也记录；保留 simulation；数据库失败记录日志并提示；重启可查；必要时 schema 迁移不删不重建 | PASS | `irrigationrecord.*` v2 字段与校验；`IrrigationRepository` 扩展字段；`DatabaseManager::kSchemaVersion=2`、`migrateToV2` 原位 ALTER TABLE + 2 索引；`migrationV1ToV2PreservesData`（真实 v1 库保留旧行并升级；新字段持久化/重启；非法元数据拒绝）；`controlServiceClosedLoopAndPersistence` / `controlServiceStopFailureRejectedAndCancel` / `controlServiceAckTimeoutAndLateAck` / `controlServicePublishFailureOfflineHardwareDuration` / `controlServiceRecordDatabaseFailure`（各类终态记录与 DB 失败日志/事件）；`mainWindowDatabaseFailureVisible`（页面提示 + 日志）；`mainWindowRestartRecovery` 与集成 3d（新进程加载 3 条灌溉记录且行数不变） |
| 8 | 界面要求：保持清新自然风/白浅绿自然绿/简体中文/左导航+顶部栏/六页面顺序不变；智能灌溉页增加自动开关、当前设备与状态、手动控制、时长设置、自动策略状态、最近记录、模拟设备标识；不擅改其他页面整体布局风格 | PASS | 截图 `irrigation-ui-mainwindow.png`、`sqlite-irrigation-manual.png`、`sqlite-irrigation-stop.png`、`sqlite-irrigation-auto.png`、`sqlite-irrigation-restart.png`；`mainWindowNavigation`（标题/导航顺序/页面标题/固定侧栏/六页切换保持通过）；`irrigationAutoPolicyUiDefaults`（自动开关/状态/配置文案）；`IrrigationPage` 使用既有卡片样式与主窗口样式表 |
| 9 | 测试：协议、模拟设备、控制服务、自动策略、集成（真实进程、MQTT 连接/命令/ACK、SQLite 记录、重启恢复、P1/P2/SQLite 回归）；全部临时数据库与独立测试 Broker | PASS | `irrigation_tests` 17 passed；`db_tests` 13 passed；`app_tests` 14 passed；MQTT 单元测试 86/87 passed；集成 `TOTAL=81 PASS=81 FAIL=0`；正式 AppData 目录未被创建；历史 P1/P1-R/UI/SQLite 证据目录保持原样 |
| 10 | 范围限制与 Git：不实施真实水泵/真实土壤湿度传感器/固件修改烧录实板/云端/移动端/多设备远程/复杂 AI；不做 git add/commit/push/分支操作/历史修改 | PASS | 仅模拟设备执行灌溉，无真实硬件控制代码；`desktop/mqtt/` 既有 P1/P1-R 行为保持（`unit_tests` 86/87 通过，旧 ACK 兼容）；当前分支/HEAD 未变，全部改动在工作区（见第 7 节） |

## 3. `irrigation_tests` 测试槽明细（`irrigation-tests.txt`）

| 测试槽 | 覆盖内容 | 结果 |
|---|---|---|
| `initTestCase` / `cleanupTestCase` | 测试生命周期 | PASS |
| `commandProtocolValidAndInvalid` | 合法 start/stop 命令解析；缺失/错误字段、错误 msg_type/source、错误 Topic/设备、非法 command_id/action/duration/mode/expires_at 拒绝；P1 通用入站解析器继续拒绝 command 类型与 command Topic | PASS |
| `ackProtocolValidationAndLegacyCompatibility` | 严格 ACK 校验 success/failed/rejected + message；拒绝 accepted/缺 message/非字符串/超长/非法 command_id；旧 P1 ACK 仍可被通用解析器接收 | PASS |
| `simulatorNormalStartStopAutoEnd` | 核心模拟设备：正常启动 ACK、运行中剩余时长、到时长自动结束、未运行 stop 拒绝、stop 停止成功、重复 command_id 忽略、防御性非法参数拒绝 | PASS |
| `simulatorExpiredDelayFaultAndOffline` | 过期命令拒绝；reject/fail 故障注入；响应延迟（≥120ms 后 ACK）；离线忽略命令；链路恢复后正常执行 | PASS |
| `controlServiceClosedLoopAndPersistence` | 命令发布（Topic/QoS1/协议字段/seq/expires_at/command_id）；发布后无记录；ACK 成功→执行中；1 秒完成→成功并持久化 v2 记录；第二次 start seq 递增；stop 命令+ACK 成功记录；待处理启动命令禁止 stop、取消→Cancelled 记录；重复启动冲突；执行中禁止本地取消；非法请求不发布不写记录 | PASS |
| `controlServicePublishFailureOfflineHardwareDuration` | 未连接 Broker / MQTT 拒绝发布 → Failed + publish_failed 记录；离线设备、未知设备、硬件设备拒绝；时长上下限与最大时长；设备 ID 校验；合法边界成功发布 | PASS |
| `controlServiceAckTimeoutAndLateAck` | start ACK 超时→TimedOut + timeout 记录 + 明确不视为成功/不认定已停止；迟到 ACK 忽略且先记为重复；stop ACK 超时→TimedOut/设备状态未知/不视为已停止，完成定时器不覆盖超时 | PASS |
| `controlServiceWrongDuplicateInvalidAck` | 错误设备 ACK、错误 command_id、旧式 accepted、缺 message、无关设备 ACK 均忽略；正确 ACK 只接受一次；重复 start/stop ACK 忽略且不重复记录 | PASS |
| `controlServiceStopFailureRejectedAndCancel` | 启动拒绝/失败分别记录 rejected/failed；stop 失败/拒绝记录后继续执行并在时长结束记录成功；stop 发布失败记录并恢复执行；执行中不可本地取消；非法时长/最大时长 | PASS |
| `controlServiceRecordDatabaseFailure` | 执行完成时数据库已关闭：内存会话仍到 Succeeded，但 recordPersisted(false) + databaseError 日志，数据库无记录 | PASS |
| `autoPolicyDefaultOffAndSafetyGating` | 默认关闭不触发；启用触发且受最大时长限制；缺失 soil_moisture（即使 air_humidity 极低）不触发；16s 过期禁止 / 15s 边界允许；硬件来源拒绝；离线不触发；高于下限/达到上限不触发 | PASS |
| `autoPolicyHysteresisMaxDurationStopAndLockout` | 启动时长受 max 限制；执行中达到上限自动下发 stop（mode=automatic）并经 ACK 成功；成功后达到上限重新武装并再次触发；执行失败锁定且不再自动下发；禁用后重新启用清除锁定；中途禁用不再触发 | PASS |
| `autoPolicyHysteresisAfterNaturalCompletion` | 自然完成后土壤低于上限时保持解除武装，低湿度不立即再触发；达到上限后重新武装，随后低湿度再次触发 | PASS |
| `autoPolicyCooldown` | 成功完成后冷却期阻止触发（即使已重新武装）；冷却结束且数据新鲜时再次触发 | PASS |
| `autoPolicyTimeoutLockout` | 自动命令 ACK 超时→记录 timeout 并锁定，不重复下发；禁用后重新启用才清除锁定并再次触发 | PASS |

## 4. 其它测试集变化

- `db_tests`（13 passed）：schema 版本断言更新为 v2（`PRAGMA user_version=2`）；索引断言更新为 7 个（新增 `idx_irrigation_device_timestamp`、`idx_irrigation_command_id`）；新增 `migrationV1ToV2PreservesData`（真实 schema v1 库及旧灌溉行 → 原位升级 v2、旧行保留且默认值合法、新控制记录字段持久化/重启保持、非法元数据拒绝）；其余既有初始化/异常/植物/阈值/遥测/灌溉/WAL 测试全部通过。
- `app_tests`（14 passed，12 功能槽）：保留植物档案、阈值、环境历史、导航、数据库失败测试；原「模拟执行仅本地记录」相关断言更新为真实 MQTT 控制闭环（通过注入的 `FakeIrrigationPublisher` 驱动真实 `MainWindow`/`IrrigationPage`/`IrrigationControlService`，不连接 Broker）：发布成功≠成功、ACK 成功→执行中→时长完成成功、stop 命令+ACK、SQLite/首页记录；`mainWindowRestartRecovery` 重启恢复灌溉记录；新增 `irrigationAutoPolicyUiDefaults`（自动开关默认关闭/启用触发自动命令/取消即停用）；`mainWindowDatabaseFailureVisible` 更新为灌溉记录持久化失败显式提示。
- `unit_tests`（MQTT/P1/P1-R 回归）：无 Broker 86 passed / 1 skipped；临时 Broker 87 passed / 0 skipped（未修改 `desktop/mqtt/*` 既有 P1 行为与 `unit_tests` 源码）。
- 集成（81 passed）：原 52 项回归保留（schema 版本/索引断言更新为 v2、7 索引并新增 v2 列检查）；新增手动启动成功、手动停止、自动灌溉、重启恢复四个场景共 29 项检查。

## 5. 当前阶段证据文件（`docs/experiments/irrigation-test-artifacts/`）

| 文件 | 内容 |
|---|---|
| `irrigation-tests.txt` | 灌溉控制/模拟设备/自动策略测试输出（17 passed） |
| `db-tests.txt` | 数据库与 v1→v2 迁移测试输出（13 passed） |
| `app-tests.txt` | 桌面 UI/控制服务集成测试输出（14 passed） |
| `mqtt-unit-tests-no-broker.txt` / `mqtt-unit-tests-with-broker.txt` | MQTT 回归单元测试（86 passed + 1 skipped / 87 passed） |
| `integration-summary.txt` / `integration-console.txt` | 真实进程集成 81 项汇总与控制台输出 |
| `ui-irrigation-manual.log` / `ui-irrigation-stop.log` / `ui-irrigation-auto.log` / `ui-irrigation-restart.log` | 手动启动/手动停止/自动灌溉/重启恢复的桌面端 UI 日志（含 `[灌溉]`/`[自动灌溉]`/`[数据库]`/`[接收] ack`） |
| `sim-irrigation-manual.log` / `sim-irrigation-stop.log` / `sim-irrigation-auto.log` | 独立模拟设备进程日志（连接/订阅/收到命令/执行/发布 ACK，source=simulation） |
| `ui-messaging.log` / `ui-reconnect.log`、`publisher-*.log`、`broker*.log`、`broker-test.conf`、`broker-unit-test.conf` | P1/P1-R/SQLite 回归会话日志、发布器记录与临时 Broker 日志/配置 |
| `irrigation-ui-mainwindow.png`、`sqlite-irrigation-manual.png`、`sqlite-irrigation-stop.png`、`sqlite-irrigation-auto.png`、`sqlite-irrigation-restart.png` | 真实进程联调截图（主窗口与灌溉页各阶段） |
| `release-build-app*.log`、`release-build-simulator*.log`、`release-build-app-tests*.log`、`release-build-db-tests*.log`、`release-build-irrigation-tests*.log`、`release-build-unit-tests*.log` | 最终 qmake 与强制全量重建日志（全部 0 error / 0 warning） |

## 6. 当前阶段未覆盖项与限制

- 仅模拟执行：所有灌溉命令由独立模拟设备执行，不连接真实水泵；无真实土壤湿度传感器、无固件/开发板测试。
- 自动灌溉策略仅作用于单个目标模拟设备；不支持多设备并行自动策略；自动策略配置通过 CLI/代码设置，未在设置页提供持久化 UI；自动灌溉启用状态不持久化（每次启动默认关闭）。
- 告警记录与 MQTT 配置仍为会话数据；LWT 未接入；未实现历史自动清理（按要求不自动删除）。
- 所有服务/数据库调用仍在 UI 线程通过事件驱动、短超时与事务完成，未引入后台线程或连接池。
- 旧 P1 的 `accepted` ACK 仍被通用解析器接收用于历史回归，但不会被灌溉控制服务接受为合法 ACK。

## 7. 分支 / 工作区

- 分支：`plantcare`（跟踪 `origin/plantcare`）；HEAD：`64634d362c45378b435c5c66f53a5b602039aea0`（未变化）。
- 全部改动保留在工作区未提交；未执行 `git add` / `commit` / `push` / 合并 / 分支切换或历史修改。
- 说明：任务书提到「Commit message 直接描述实际完成的工作，不使用阶段编号前缀」，但本阶段明确不授权任何 Git 提交操作，因此未创建提交，仅在文档中使用描述性名称。

---

# 历史留档三：SQLite 本地持久化阶段测试结果（原顶部报告保留；以下“当前阶段”均指 SQLite 阶段）

- 当前测试日期：2026-12-28
- 当前阶段：**桌面端 SQLite 本地持久化**（应用版本 `0.3.0`，分支 `plantcare`，所有改动保留在工作区未提交）
- 环境：Windows 10 x64；Qt 5.15.2（`A:\QT\5.15.2\mingw81_64`，含 Qt MQTT 5.15.2 与 Qt SQL QSQLITE 驱动）；MinGW-W64 8.1.0 64-bit；临时 Broker `eclipse-mosquitto:2`（测试后容器已移除）
- 当前阶段证据：`docs/experiments/sqlite-test-artifacts/`；详细开发与验证记录见 `docs/experiments/sqlite-persistence-report.md`
- 历史证据：**P1 证据 `docs/experiments/p1-test-artifacts/`、P1-R 证据 `docs/experiments/p1r-test-artifacts/`、上一阶段 UI 证据 `docs/experiments/ui-test-artifacts/` 均保持原样**，仅作历史留档，本阶段回归写入独立的 `sqlite-test-artifacts/`。
- 测试隔离：`db_tests` 全部使用 `QTemporaryDir` 临时数据库；`app_tests` 每个涉及数据库的用例使用 `QTemporaryDir` 并通过 `MainWindow(path)` / `SettingsPage(&repository)` 注入；集成脚本每次创建 `%TEMP%\plantcare-sqlite-integration-*\plantcare-integration.db` 并在结束时删除。测试后确认正式用户目录 `C:\Users\郭\AppData\Roaming\PlantCare` 未被创建，正式用户数据库未被打开或修改。

## 1. 当前阶段测试结果总览

| 测试集 | 结果 | 证据 |
|---|---|---|
| 桌面端 release 构建（`desktop/PlantCare.pro`，`QT += sql`） | qmake 退出码 0；强制全量重建（`-B`）退出码 0；**0 error / 0 warning**；`PlantCare.exe`（591,872 bytes） | `sqlite-test-artifacts/release-build-app-qmake.log`、`release-build-app.log` |
| 数据库测试（`db_tests`，10 个功能测试槽 + 生命周期） | **12 passed, 0 failed, 0 skipped**（141 ms；0 QWARN） | `sqlite-test-artifacts/db-tests.txt` |
| 桌面端自动化测试（`app_tests`，11 个功能测试槽 + 生命周期） | **13 passed, 0 failed, 0 skipped**（4003 ms；含 1 条不影响的 QPA `setGeometry` QWARN） | `sqlite-test-artifacts/app-tests.txt` |
| MQTT/协议/设备状态单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped**（`clientBrokerIntegration` 未设置 Broker 环境变量时跳过） | `sqlite-test-artifacts/mqtt-unit-tests-no-broker.txt` |
| MQTT/协议/设备状态单元测试（含临时 Broker 集成槽） | **87 passed, 0 failed, 0 skipped**（400 ms） | `sqlite-test-artifacts/mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log` |
| 真实进程集成回归（`PlantCare.exe` + 外部发布器 + 临时 Broker + 临时 SQLite 数据库） | **52 项检查全部 PASS，0 FAIL**（`TOTAL=52 PASS=52 FAIL=0`，原 37 项 + 新增 15 项 SQLite 检查） | `sqlite-test-artifacts/integration-summary.txt`、`integration-console.txt` |
| 真实进程联调 UI 截图 | `sqlite-ui-mainwindow.png`（86,725 bytes） | `sqlite-test-artifacts/sqlite-ui-mainwindow.png` |
| 测试程序构建（app_tests / db_tests / unit_tests） | 强制全量重建退出码均为 0；均 **0 error / 0 warning** | `sqlite-test-artifacts/release-build-app-tests.log`、`release-build-db-tests.log`、`release-build-unit-tests.log` |

补充说明：
- `db_tests` 日志中 `defaultDatabasePath()` 实测输出：`C:/Users/郭/AppData/Roaming/PlantCare/PlantCare/plantcare.db`（`QStandardPaths::AppDataLocation/plantcare.db`）。
- 单元测试带 Broker 槽启动独立临时容器 `plantcare-sqlite-unit-mosquitto-test`（`127.0.0.1:18884`），日志保存后已删除容器；集成回归使用临时容器 `plantcare-sqlite-mosquitto-test`（`127.0.0.1:18883`）并由脚本自动清理；未触碰宿主机 1883 与其他项目容器。
- 桌面 UI 测试使用默认 Windows QPA（未设置 `QT_QPA_PLATFORM=offscreen`）。
- 集成会话 1 会话日志 `ui-messaging.log` 首行记录 `[数据库] 数据库已就绪：<临时路径>（schema v1，SQLite WAL）`，证明数据库路径与初始化结果写入可定位日志；`app_tests` 的 `mainWindowNavigation` 校验了启动日志行回放到 `--log-file`。

## 2. 当前阶段验收点对照

| # | 要求 | 结果 | 关键证据 |
|---|---|---|---|
| 1 | 实际数据库路径位于用户应用数据目录（`QStandardPaths::AppDataLocation/plantcare.db`），自动创建目录；不在源码/构建/工作目录；不存在则初始化；不覆盖清空既有数据库；日志记录路径与初始化结果 | PASS | `defaultPathUsesPerUserAppData`（路径 `C:/Users/郭/AppData/Roaming/PlantCare/PlantCare/plantcare.db`）；`initSchemaIdempotentAndIndexes`（缺失嵌套目录自动创建；二次打开保留四表数据）；`databaseOpenAndSchemaExceptions`；`mainWindowNavigation`（日志文件含 `数据库已就绪` / `schema v1`）；集成日志首行与 52 项检查 |
| 2 | 数据库层：`DatabaseManager` + 四个仓储；参数化 SQL、关键写入事务、明确中文错误；UI 无 SQL、无静默错误 | PASS | `desktop/database/`（`databasemanager.*`、`plantrepository.*`、`thresholdrepository.*`、`telemetryrepository.*`、`irrigationrepository.*`）；`db_tests` 全量断言错误文本与事务回滚；`grep` 确认 `desktop/ui/` 无 SQL 语句 |
| 3 | 表结构至少包含 `plants`、`threshold_config`、`telemetry_records`、`irrigation_records`；索引（设备 ID/时间戳等）；版本化升级 | PASS | `initSchemaIdempotentAndIndexes` 校验 4 表、5 个 `idx_*` 索引、`PRAGMA user_version=1`、`foreign_keys=1`、WAL、`integrity_check=ok`，并通过 `EXPLAIN QUERY PLAN` 验证设备索引 `idx_telemetry_device_timestamp` 与来源索引 `idx_telemetry_source_timestamp` 命中；`databaseOpenAndSchemaExceptions` 验证未来版本拒绝与 v1 缺列/缺索引拒绝 |
| 4 | 植物档案：新增/编辑/删除持久化；启动加载；保留既有校验；数据库失败回滚界面 | PASS | `plantRepositoryPersistenceAndRestart`（增改删、非法拒绝、无记录更新/删除错误、关闭连接后失败、两次重启恢复与删除持久化）；`plantModelCrud`；`plantPageAddEditViewDelete`；`mainWindowRestartRecovery`（重启后 2 份档案与首页计数）；`mainWindowDatabaseFailureVisible`（失败时模型不新增并显示错误） |
| 5 | 养护阈值：启动加载已保存值；首次写默认值；恢复默认仅回填编辑框；保存写库；校验/数据库失败不显示成功并保留旧配置 | PASS | `thresholdRepositoryDefaultsSaveRollback`（首次默认写入、二次不重写、保存/加载/重启、非法拒绝、恢复默认不改库、关闭连接保存失败后旧配置保持）；`settingsPageThresholdsAndMqttDisplay`（默认写入→界面保存入库→数据库失败无成功信号且状态/旧值不变）；集成 `sqlite_default_thresholds_written_on_first_run`、`restart_session_loaded_persisted_thresholds` |
| 6 | 遥测记录：仅保存有效消息（不存非法/旧序号/非法字段）；硬件缺 `soil_moisture` 存 NULL；模拟标记 `simulation`；保留原始设备 ID/时间戳/seq；不因当前 UI 展示丢弃有效字段；批量写入不丢失；设备/时间索引 | PASS | `telemetryRepositoryPersistenceAndNullSemantics`（硬件 `soil_moisture IS NULL` 且 `has_soil_moisture=0`；部分字段独立 NULL/存在标志；重启后 NULL 语义保持）；`telemetryRepositoryRejectsInvalidDataAndBatchFailure`（10 类非法输入拒绝、非法批整体回滚、批中触发器故障回滚、空批合法）；`telemetryRepositoryQueryFiltersSortPagination`；`mainWindowDeviceUpdatesAndSimulation`（有效遥测入库、旧序号与非法 999.0 不入库、环境页显示错误）；集成 `sqlite_persisted_only_valid_telemetry`、`sqlite_hardware_telemetry_soil_is_null`、`sqlite_simulation_telemetry_persisted_with_source`、`sqlite_stale_seq_not_duplicated`、`sqlite_null_soil_checked_in_sql` |
| 7 | 灌溉记录：模拟执行写库并标注模拟/不代表真实水泵；不发布 MQTT 命令；启动恢复灌溉历史并显示在灌溉页与首页 | PASS | `irrigationRepositorySimulationPersistence`（`source=simulation`、触发方式/结果/备注模拟标记、非法拒绝、重启恢复）；`mainWindowDeviceUpdatesAndSimulation`（点击后数据库 1 条模拟记录、灌溉页/首页表格同步、MQTT 客户端保持未连接）；`mainWindowRestartRecovery`（新窗口恢复灌溉页 1 行与首页 1 行）；`mainWindowDatabaseFailureVisible`（写入失败不新增行、不触发成功信号、不发布命令） |
| 8 | 环境历史：全部记录、设备筛选、来源筛选、起止时间、升/降序；索引；分页/单次上限；不自动删除；中文空状态与显式查询错误；趋势使用数据库历史且实时更新保留 | PASS | `telemetryRepositoryQueryFiltersSortPagination`（157 条种子：设备/来源/时间闭区间/组合筛选、排序与同时间 id 稳定次序、4 页无重复无遗漏、越界页返回空、空结果成功、8 类非法参数中文错误、`DISTINCT` 设备列表、关闭连接显式失败）；`environmentPageFiltersAndPaging`（100 条/页、第 1/2 页切换、硬件设备筛选 10 条、来源筛选、正序、时间区间 6 条、空状态中文、温度趋势 130 点、土壤湿度趋势 120 点且跳过硬件 NULL、关闭数据库显示「查询遥测记录失败：数据库尚未打开」）；`mainWindowDeviceUpdatesAndSimulation` / `mainWindowRestartRecovery` 校验实时卡片与历史表刷新 |
| 9 | 异常场景：数据库文件缺失、目录不可写、打开失败、Schema 初始化失败、增删改查失败、非法数据、重复启动、异常退出重启；不清空数据库；版本化升级；日志可定位 | PASS | `databaseOpenAndSchemaExceptions`（缺失自动创建、父路径为文件导致目录创建失败、路径为目录打开失败、冲突旧表导致 Schema 初始化失败并回滚保留旧表与 `user_version=0`、未来版本 99 拒绝且不修改、v1 缺索引拒绝、v1 缺列拒绝、关闭连接操作显式失败）；`plantRepositoryPersistenceAndRestart` / `thresholdRepositoryDefaultsSaveRollback` / `irrigationRepositorySimulationPersistence`（断开后写入/读取显式失败）；`walDataSurvivesAbnormalRestart`（连接未 checkpoint，复制 db+WAL 模拟异常退出，恢复植物/阈值/遥测/灌溉四类数据且 `integrity_check=ok`）；`mainWindowDatabaseFailureVisible`（初始化失败与运行中断开时页面显式中文错误、界面回滚）；`mainWindowNavigation`（日志回放含数据库路径与初始化结果） |
| 10 | 测试：新增数据库测试；隔离临时数据库，不使用正式用户数据库；重跑既有 MQTT、桌面端与集成测试证明无回归；更新 README 与文档 | PASS | `db_tests` 12 passed；`app_tests` 13 passed；MQTT 单元测试 86/87 passed；集成 `TOTAL=52 PASS=52 FAIL=0`；正式 AppData 目录未被创建；`README.md`、`docs/test-report.md`、`docs/experiments/sqlite-persistence-report.md` 已更新 |
| 11 | 无 Git 写操作；保留历史证据；既有 MQTT 协议/模块行为不变；不做范围外功能 | PASS | 仅工作区修改（`git status` 见报告末尾）；`desktop/mqtt/` 与 `models/devicestatusmanager.*` 未被修改；`p1-test-artifacts/`、`p1r-test-artifacts/`、`ui-test-artifacts/` 未被覆盖；未实现云同步/远程数据库/自动清理/完整灌溉闭环/自动灌溉/真实水泵/固件/移动端；智能灌溉无 MQTT 发布 |

## 3. `db_tests` 测试槽明细（`db-tests.txt`）

| 测试槽 | 覆盖内容 | 结果 |
|---|---|---|
| `initTestCase` / `cleanupTestCase` | 测试生命周期（设置应用名/组织名仅用于检查默认路径字符串） | PASS |
| `defaultPathUsesPerUserAppData` | 默认目录非空、文件名为 `plantcare.db`、路径位于 `AppData`/`PlantCare` 且不在当前工作目录；输出实测路径 | PASS |
| `initSchemaIdempotentAndIndexes` | 缺失嵌套目录自动创建；4 表、5 索引、`user_version=1`、外键、WAL、完整性检查；`EXPLAIN QUERY PLAN` 设备/来源索引命中；写入四表后关闭并以新连接重开，数据完整保留 | PASS |
| `databaseOpenAndSchemaExceptions` | 目录不可创建、路径为目录打开失败、冲突旧表迁移失败回滚且保留原表与 `user_version=0`、未来版本 99 拒绝、v1 缺索引（删除 `idx_telemetry_device_timestamp`）拒绝、v1 缺列拒绝、未打开连接执行语句/事务显式中文错误 | PASS |
| `plantRepositoryPersistenceAndRestart` | 空库加载；插入忽略外部 id 并生成时间戳；非法档案拒绝且不落库；不存在/无效 ID 更新与删除显式失败；更新保留 `created_at`；非法更新不改变旧行；关闭连接后增改删失败；重启加载全部字段；再次重启验证删除持久化 | PASS |
| `thresholdRepositoryDefaultsSaveRollback` | 首次启动写入默认阈值且仅一行；二次调用不重写；自定义保存/加载；上下限倒置拒绝且旧值保持；恢复默认不覆盖已存值；关闭连接保存失败后重开仍为旧配置；重启加载自定义阈值 | PASS |
| `telemetryRepositoryPersistenceAndNullSemantics` | 模拟四字段落库；硬件三字段落库且 `soil_moisture IS NULL`/`has_soil_moisture=0`；部分字段模拟记录独立 NULL/存在标志；查询保留原始设备/时间戳/seq/来源与独立存在性；重启后 NULL 语义与 3 条记录保持 | PASS |
| `telemetryRepositoryRejectsInvalidDataAndBatchFailure` | 10 类非法遥测拒绝（设备 ID 为空/非法、hardware 带土壤湿度、NaN 温度、空气湿度 100.1、光照 -1、土壤 101、时间戳 -1、序号 -1、来源枚举非法）且不落库；空批成功；含非法项批次整体拒绝（指明第 2 条）无部分写入；触发器导致批中失败时事务整体回滚；随后正常批成功；关闭连接显式失败 | PASS |
| `telemetryRepositoryQueryFiltersSortPagination` | 157 条种子：默认倒序有界；升降序与同时间按 id 稳定；设备筛选 20 条；来源筛选 hardware 20 / simulation 137（offset 100 返回 37）；时间闭区间 6 条及反序；组合筛选 21 条；4 页 50+50+50+7 无重复且全局有序；越界页空；空结果成功；8 类非法查询参数中文错误；`distinctDeviceIds` 排序；关闭连接显式失败 | PASS |
| `irrigationRepositorySimulationPersistence` | 模拟记录字段与模拟标记（`source=simulation`、触发方式含「模拟」「未下发命令」、结果含「仅模拟」「不代表真实硬件执行」、备注含未发布 MQTT/未控制真实水泵）；非法记录拒绝（无模拟标记、时间格式、空结果/触发方式、来源非法、时长≤0）；最近记录倒序；非法 limit/空输出参数显式错误；重启后标记保持；关闭连接读写显式失败 | PASS |
| `walDataSurvivesAbnormalRestart` | 连接打开且 WAL 非空未 checkpoint 时复制主库+WAL 模拟异常退出；新连接恢复植物、阈值、遥测（含 NULL 语义）与灌溉四类数据且完整性检查通过 | PASS |

## 4. `app_tests` 测试槽明细（`app-tests.txt`）

| 测试槽 | 覆盖内容 | 结果 |
|---|---|---|
| `initTestCase` / `cleanupTestCase` | 注册元类型与生命周期 | PASS |
| `plantProfileValidation` | 七字段默认值、名称空/超长、类型/光照为空、备注超长、三组范围上下限倒置与超范围、非有限值、合法边界 | PASS |
| `plantModelCrud` | 纯模型模式（无仓储）表头七字段、增删改、非法拒绝、显示单位、`ToolTip` 中 `air_humidity` 与 `soil_moisture` 语义区分 | PASS |
| `plantEditorDialogModes` | 新增/编辑/查看三种模式；查看只读；非法范围不关闭对话框并显示错误；编辑模式回填 | PASS |
| `plantPageAddEditViewDelete` | 真实 `PlantPage` 上通过按钮与模态对话框完成新增、编辑、查看、删除、删除取消；`plantCountChanged` 信号与空状态 | PASS |
| `thresholdValidation` | 默认阈值；四组阈值上下限倒置与超范围；`NaN`/无穷值；合法边界 | PASS |
| `settingsPageThresholdsAndMqttDisplay` | 临时数据库 + `ThresholdRepository` 注入：首次加载写入默认值、二次加载复用；界面非法输入不写库不改状态；合法保存写库并校验数据库值；恢复默认只重填不写库；数据库断开时保存失败无成功信号且状态/旧值不变、重开后仍为旧值；MQTT 配置展示与连接状态控件 | PASS |
| `environmentPageFiltersAndPaging` | 临时数据库 130 条（120 模拟四字段 + 10 硬件无土壤湿度）：默认倒序最新在前、每页 100 条、「下一页」30 条与翻页按钮状态；设备下拉来自数据库并筛选 10 条；hardware 来源筛选与土壤湿度「—」；土壤趋势跳过硬件 NULL 行（0 点）；来源/正序筛选；时间闭区间 6 条；空区间显示中文空状态且无趋势点；重置后温度趋势 130 点、土壤趋势 120 点；关闭数据库后显式查询失败状态并清空表格/趋势 | PASS |
| `mainWindowNavigation` | 临时数据库路径：数据库就绪、schema v1、文件存在、`databasePath()` 一致；启动日志回放到 `--log-file`（含「数据库已就绪」、`schema v1`、文件名、「已加载植物档案 0 份」）；标题、导航顺序/文字、固定侧栏宽度、顶部状态项、六页切换、设置页默认值 | PASS |
| `mainWindowDeviceUpdatesAndSimulation` | 临时数据库：模拟遥测四字段实时显示并入 SQLite（原始设备/seq/时间戳/字段）；硬件遥测缺少 `soil_moisture` 入库为 NULL、历史表按最新在前显示硬件 `—` 与模拟 `32.5 %`、数据库共 2 条；旧序号重放与非法温度 999.0 不落库、环境页与日志显示写入失败；告警路由与设备表；模拟灌溉写入数据库（1 条 `source=simulation`、模拟标记、无 MQTT 发布）、灌溉页与首页同步；植物写入数据库并同步首页（`本地 SQLite 数据库`）；保存阈值写入数据库并记日志 | PASS |
| `mainWindowRestartRecovery` | 同一临时数据库两次窗口生命周期：首次写入 2 条遥测、2 份植物、自定义阈值 16.5/29.5、模拟灌溉 1 条；第二次启动恢复植物 2 份（顺序/首页/表格）、阈值 16.5/29.5（界面与状态文案「已从本地数据库加载」）、遥测 2 条（硬件 `—`/模拟 `36.0 %`、计数「共 2 条」）、灌溉页与首页各 1 行且保留模拟标记与数据库 `source=simulation` | PASS |
| `mainWindowDatabaseFailureVisible` | 启动失败（数据库路径父级为普通文件）：`databaseReady=false`、明确错误、环境页/阈值/灌溉页显示中文失败且无成功文案；添加植物失败、模拟灌溉失败不新增行/不发命令。运行中断开数据库：模拟灌溉失败无新行无信号并提示「保存失败」「数据库尚未打开」、首页不新增；添加植物失败且计数不变；阈值保存失败显示错误且旧值不变；遥测写入失败环境页与日志提示「遥测记录写入数据库失败」 | PASS |

## 5. 当前阶段证据文件（`docs/experiments/sqlite-test-artifacts/`）

| 文件 | 内容 |
|---|---|
| `db-tests.txt` | 数据库测试输出（12 passed, 0 failed, 0 skipped） |
| `app-tests.txt` | 桌面 UI/模型/仓储集成测试输出（13 passed, 0 failed, 0 skipped） |
| `mqtt-unit-tests-no-broker.txt` / `mqtt-unit-tests-with-broker.txt` | MQTT 回归单元测试输出（86 passed + 1 skipped / 87 passed） |
| `integration-summary.txt` / `integration-console.txt` | 真实进程集成 52 项汇总与控制台输出 |
| `ui-messaging.log` / `ui-reconnect.log` | 集成会话 1（含数据库就绪/遥测写入 `[数据库]` 日志）与会话 2（重启加载日志、断线重连、恢复收消息并追加遥测）UI 日志 |
| `ui-messaging.stdout.log` / `ui-reconnect.stdout.log` | GUI 子系统标准输出捕获（0 字节；日志以 `--log-file` 为准） |
| `publisher-transcript.log` / `publisher-reconnect-transcript.log` | 外部测试发布器发布确认输出 |
| `broker.log` / `broker-session1.log` / `broker-unit-tests.log` / `broker-test.conf` / `broker-unit-test.conf` | 临时 Mosquitto 日志与配置 |
| `sqlite-ui-mainwindow.png` | 真实进程联调时 `PlantCare.exe` 首页截图（86,725 bytes） |
| `release-build-app*.log` / `release-build-app-tests*.log` / `release-build-db-tests*.log` / `release-build-unit-tests*.log` | 本阶段最终 qmake 与强制全量重建日志（全部 0 error / 0 warning） |

## 6. 当前阶段未覆盖项与限制

- 告警列表、界面日志与 MQTT 连接参数仍为会话内数据，未持久化；未实现云同步、远程/共享数据库与历史自动清理（按要求不自动删除历史）。
- 大量历史读取与高频遥测写入目前在 UI 线程通过有界分页（100 条/页、上限 1000 条/次、趋势最多 200 点）、单条小事务与 WAL 保证响应，未引入后台线程或连接池；更高吞吐场景留待后续优化。
- 智能灌溉仅模拟执行：未实现完整 MQTT 灌溉控制闭环、命令下发、ACK 校验、自动灌溉判断、真实水泵控制与正式模拟器。
- 未操作真实 BearPi-HM Nano2 / E53-IA1：无真实固件、接线、烧录或硬件联调；真实进程集成中的遥测由外部测试发布器生成，不代表真实硬件数据；当前无真实土壤湿度传感器，`soil_moisture` 仅来自模拟数据。
- 最小尺寸/布局回归沿用上一阶段结论；本阶段未新增最小尺寸截图测试。
- Schema 版本化迁移框架当前仅包含 v1（初始化与 v1 校验），尚无 v1→v2 升级路径；未来版本数据库会被明确拒绝且不修改文件。

---

---

# 历史留档一：P1-R 测试结果（2026-12-27，原报告内容保留）

- 历史测试日期：2026-12-27（P1-R 修正轮）
- 历史阶段：**P1-R（传感器数据语义与 MQTT 协议修正）**，基于已验收的 P1 MQTT 通信基础
- 历史环境：Windows 10 x64；Qt 5.15.2（`A:\QT\5.15.2\mingw81_64`）；MinGW-W64 8.1.0 64-bit；Qt MQTT 5.15.2；Broker `eclipse-mosquitto:2`（临时容器 `plantcare-p1-mosquitto-test`，`127.0.0.1:18883`，测试后已移除）
- P1-R 证据：`docs/experiments/p1r-test-artifacts/`；**原 P1 证据 `docs/experiments/p1-test-artifacts/` 保持原样，仅作历史留档**。详细过程见 `docs/experiments/P1-mqtt-foundation-report.md` 末尾的“P1-R 修正记录”。

## 1. P1-R 测试结果总览

| 测试集 | 结果 | 证据 |
|---|---|---|
| 桌面端构建（`desktop/PlantCare.pro`） | qmake 退出码 0；make 退出码 0；**0 error / 0 warning**；生成 `PlantCare.exe`（171,008 bytes） | `p1r-test-artifacts/compile-logs/app-qmake.log`、`app-make.log` |
| 单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped**（`clientBrokerIntegration` 未设置 Broker 环境变量时跳过） | `p1r-test-artifacts/unit-tests-no-broker.txt` |
| 单元测试（含 Broker 集成槽） | **87 passed, 0 failed, 0 skipped**（391 ms） | `p1r-test-artifacts/unit-tests-with-broker.txt` |
| 真实进程集成测试（UI + 外部发布器 + 临时 Broker） | **37 项检查全部 PASS，0 FAIL**（`TOTAL=37 PASS=37 FAIL=0`） | `p1r-test-artifacts/integration-summary.txt`、`integration-run.log` |
| UI 截图 | `p1-ui-mainwindow.png`（113,808 bytes，1240×840），见第 4 节说明 | `p1r-test-artifacts/p1-ui-mainwindow.png` |

## 2. P1-R 测试要求逐条对照

| # | 任务书测试要求 | 结果 | 关键证据 |
|---|---|---|---|
| 1 | 硬件消息包含 `temperature`、`air_humidity`、`light`，正常解析 | PASS | 单元测试 `parsesTelemetryHardware`（`PLANT_HW_001`：26.5 / 65.2 / 720）；集成日志 `[接收] telemetry device=PLANT_HW_001 source=hardware seq=101 timestamp=1798272000 payload={"air_humidity":65.2,"light":720,"temperature":26.5}`（不含 `soil_moisture` 键） |
| 2 | 硬件消息缺少 `soil_moisture`，正常接受 | PASS | 单元测试 `acceptsHardwareTelemetryWithoutSoilMoisture`（含仅 `temperature` 部分字段场景）；集成测试 `PLANT_HW_001` 遥测不含 `soil_moisture` 被接受，`exactly_ten_messages_rejected` 证明未被误拒；另测硬件携带 `soil_moisture` 被拒绝 |
| 3 | 模拟消息包含四个字段，正常解析 | PASS | 单元测试 `parsesTelemetrySimulation`、`acceptsSimulationTelemetryWithAllFourFields`（25.0 / 60.0 / 500 / 32.5）；集成 `PLANT_SIM_001` 四字段接收成功 |
| 4 | `air_humidity` 和 `soil_moisture` 分别保存，不发生字段混淆 | PASS | 单元测试 `parsesTelemetrySimulation`（60.0 vs 32.5）、`deviceTracksSensorsIndependently`（修改 `air_humidity` 不影响 `soil_moisture`；`hasSoilMoisture` 独立标志；旧序号不覆盖）；集成设备日志 `[设备] PLANT_SIM_001 ... 传感器[温度=25.0 ℃ 空气湿度=60.0 %RH 光照=500 lx 土壤湿度=32.5 %]`、`PLANT_HW_001` 为 `空气湿度=65.2 %RH ... 土壤湿度=暂无数据` |
| 5 | 非法类型的 `air_humidity` 被拒绝 | PASS | 单元测试 `rejectsInvalidSensorField`：`air_humidity` 为字符串/布尔/null/对象（`payload.air_humidity 必须为数值`）以及负数/大于 100（`payload.air_humidity 超出允许范围`）；集成测试 `[拒绝] ... 原因=payload.air_humidity 必须为数值`（air_humidity="60.0"） |
| 6 | 非法类型的 `soil_moisture` 被拒绝 | PASS | 单元测试 `rejectsInvalidSensorField`：`soil_moisture` 为字符串/布尔/null/数组（`payload.soil_moisture 必须为数值`）以及负数/大于 100（`payload.soil_moisture 超出允许范围`）；集成测试 `[拒绝] ... 原因=payload.soil_moisture 必须为数值`（soil_moisture="32.5"） |
| 7 | 旧字段 `humidity` 不得再被误认为土壤湿度 | PASS | 单元测试 `rejectsDeprecatedHumidityField`（旧字段单独出现、与 `air_humidity` 并存、硬件消息中使用均被拒绝，错误 `字段 humidity 已弃用...`，结果不含 `soil_moisture`/`humidity`）；集成测试 `[拒绝] ... 原因=字段 humidity 已弃用...`，并断言所有 `[接收]` 行均不含旧键 `"humidity":`；MqttClient 集成槽也验证旧字段被拒绝（rejectedSpy 第 3 项） |
| 8 | UI 能区分实测环境数据和模拟土壤湿度 | PASS | 截图 `p1r-test-artifacts/p1-ui-mainwindow.png`：`PLANT_HW_001` / `hardware` / `26.5 ℃` / `65.2 %RH` / `720 lx` / **`暂无数据`**（土壤湿度）；`PLANT_SIM_001` / `simulation` / `25.0 ℃` / `60.0 %RH` / `500 lx` / **`32.5 %`**；表下说明 SHT30/BH1750 实测、当前无真实土壤湿度传感器、土壤湿度仅来自模拟、缺失不以 0% 或空气湿度替代；日志 `[设备]` 传感器摘要一致 |
| 9 | 原 P1 MQTT 通信回归测试通过 | PASS | 保留原有全部 P1 测试（仅将测试数据字段按 P1-R 改名并补充新用例）：单元 86/87 通过；集成 37 项全 PASS（含连接、5 订阅、QoS1 发布/接收、6 类原有非法消息拒绝、旧序号忽略、Broker 停止→异常→重试→恢复→重新订阅→恢复收消息）；原 P1 的 30 项检查全部继续覆盖 |

补充验证：
- 硬件遥测携带 `soil_moisture`（即使为数值 32.5）→ 拒绝：`source=hardware 的遥测不允许包含 soil_moisture（当前硬件无土壤湿度传感器）`（单元 `rejectsHardwareSoilMoisture` + 集成 `[拒绝]` 第 10 条）。
- 边界值接受：`temperature` -40/125、`air_humidity` 0/100、`light` 0/65535、`soil_moisture` 0/100（单元 `acceptsSensorBoundaryValues`）；`temperature` 125.1/-40.1、`light` 65536/负数、`air_humidity`/`soil_moisture` 100.1/-0.1 拒绝。
- 模拟遥测缺少 `soil_moisture` 也被接受（字段可选，解析器不补值）；设备状态在下一条缺少 `soil_moisture` 的遥测到来时把 `hasSoilMoisture` 置 false（不沿用旧土壤值，不显示为 0%）。
- 设备表中硬件与模拟设备均正确显示来源、在线状态、序号；`PLANT_HW_001` 最终在线 seq 102（heartbeat），`PLANT_SIM_001` 最终在线 seq 106（alarm）；旧序号 seq 102（99.9 的 telemetry）被 `[忽略]`，未改变状态或传感器值。

## 3. 测试限制与未覆盖项

- 未连接真实 BearPi/Nano2 或 E53-IA1；所有遥测消息来自独立测试发布器 `plantcare-test-publisher.exe`，仅用于验证桌面端通信/解析与协议语义，**不代表真实硬件数据**。真实设备联调留待后续阶段。
- 未实现/未测试：植物档案、阈值、历史数据库、灌溉控制、正式模拟器、命令下发 UI、ACK 关联与超时、LWT（仅协议约定）、自动灌溉。
- 传感器范围校验仅用于协议健壮性（`temperature` -40…125 ℃、`air_humidity`/`soil_moisture` 0…100 %、`light` 0…65535 lx），不代表传感器已标定或计量级精度。
- 临时测试 Broker 仅监听 `127.0.0.1:18883`、匿名、无 TLS；测试后容器与数据目录已清理；未触碰宿主机 1883 上的其他项目容器。
- UI 截图由程序自身 `--screenshot` 在测试时间点通过 `MainWindow::grab()` 保存（默认 Windows 平台插件；为适配 10 列表格使用了 13px 表格字体与等宽列）；未进行人工鼠标交互测试。

## 4. P1-R 证据文件（`docs/experiments/p1r-test-artifacts/`）

| 文件 | 内容 |
|---|---|
| `unit-tests-no-broker.txt` | 无 Broker 单元测试输出（86 passed, 0 failed, 1 skipped） |
| `unit-tests-with-broker.txt` | 带临时 Broker 的单元测试输出（87 passed, 0 failed, 0 skipped） |
| `integration-run.log` / `integration-summary.txt` | P1-R 集成测试控制台输出与 37 项 PASS 汇总 |
| `ui-messaging.log` | 会话 1：UI 日志（连接、5 订阅、硬件/模拟 telemetry、10 条拒绝、旧序号忽略、设备状态与传感器摘要） |
| `ui-reconnect.log` | 会话 2：Broker 停止→异常→重试→恢复→重新订阅→恢复收消息 |
| `publisher-transcript.log` / `publisher-reconnect-transcript.log` | 外部测试发布器每次发布的连接/发布确认输出（含 P1-R 新测试数据） |
| `broker.log` / `broker-session1.log` / `broker-unit-tests.log` | 临时 Mosquitto 容器日志（测试后容器已删除） |
| `broker-test.conf` | 临时 Broker 配置（容器内 0.0.0.0:1883；宿主仅 127.0.0.1:18883） |
| `p1-ui-mainwindow.png` | P1-R UI 实际运行截图（1240×840，113,808 bytes） |
| `compile-logs/` | 桌面端、单元测试、发布器的 qmake/make 日志（0 error / 0 warning） |
| `ui-messaging.stdout.log` / `ui-reconnect.stdout.log` | GUI 子系统标准输出捕获（0 字节；日志以 `--log-file` 为准） |

---

# 历史留档二：原 P1 测试结果（2026-12-27 首轮）

> 以下为 **P1 验收时的原始测试结果**，记录的是当时使用旧字段 `humidity` 的协议与程序（`PlantCare.exe` 157,696 bytes）。原始证据保存在 `docs/experiments/p1-test-artifacts/`，**未被 P1-R 修改或覆盖**；P1-R 的 37 项/86–87 项结果不得冒充原 P1 测试结果。原 P1 报告正文保留在 `docs/experiments/P1-mqtt-foundation-report.md` 前半部分，P1-R 记录仅追加在其末尾。

| 原 P1 测试集 | 原始结果 | 原始证据 |
|---|---|---|
| 桌面端构建 | qmake/make 退出码 0；0 error / 0 warning；`PlantCare.exe` 157,696 bytes | `p1-test-artifacts/compile-logs/app-qmake.log`、`app-make.log` |
| 单元测试（无 Broker） | 58 passed, 0 failed, 1 skipped | `p1-test-artifacts/unit-tests-no-broker.txt` |
| 单元测试（含 Broker 集成槽） | 59 passed, 0 failed, 0 skipped（347 ms） | `p1-test-artifacts/unit-tests-with-broker.txt` |
| 集成测试（P1 首轮） | 30 项检查全部 PASS（TOTAL=30 PASS=30 FAIL=0） | `p1-test-artifacts/integration-summary.txt`、`integration-run.log` |
| UI 截图（P1 首轮） | `p1-ui-mainwindow.png`（84,532 bytes，1180×800）；显示 NANO2_001 hardware / PLANT_SIM_001 simulation 与日志 | `p1-test-artifacts/p1-ui-mainwindow.png` |
| 原 P1 协议字段 | 旧字段 `humidity` 表示空气湿度；`soil_moisture` 仅用于模拟数据 | 已被 P1-R 的 `air_humidity` 取代；旧证据仅作历史 |

原 P1 的 12 项通信测试（连接、订阅、外部发布 telemetry、JSON 解析、hardware/simulation 来源、非法 JSON、缺字段、未知类型、Topic/设备不一致、Broker 断线识别、恢复重连、UI 显示）均在当时通过；P1-R 保留并回归了这些能力（测试数据字段按新协议更新）。
