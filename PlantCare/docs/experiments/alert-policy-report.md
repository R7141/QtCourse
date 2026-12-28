# PlantCare 缺水告警与异常处理阶段开发与验证报告（P6）

- 日期：2026-12-28
- 阶段：P6 缺水告警与异常处理（应用版本 `0.5.0`）
- 分支 / 起点 HEAD：`plantcare` / `9557768`
- 技术栈：Qt 5.15.2、C++11、Qt Widgets、Qt MQTT 5.15.2、Qt SQL（QSQLITE）、qmake、MinGW-W64 8.1.0 64-bit、SQLite、独立模拟灌溉设备
- 证据目录：`docs/experiments/alert-test-artifacts/`
- 前置说明：按用户确认，**P5 实物接入（BearPi-HM Nano2 + E53-IA1）暂缓**（暂无实物/烧录环境）；本阶段所有数据来自模拟灌溉设备/测试夹具，不冒充真实硬件。

## 1. 目标与范围

在自动灌溉已完成的基础上完成 P6：

1. **缺水告警**：独立于自动灌溉开关，基于 `soil_moisture` 和已保存土壤湿度阈值进行迟滞告警（低于下限触发、达到上限恢复），仅模拟设备可判定；缺失/过期/离线/硬件设备不误报、不误清除；
2. **告警持久化（SQLite schema v3）**：新增 `alarm_records` 表与索引，原位迁移不删不重建；持久化缺水告警触发/恢复与外部 MQTT `alarm`；重启恢复首页近期告警及活动告警状态；
3. **异常处理加固**：MQTT 未连接时自动策略/缺水告警等待；设备离线/心跳超时、土壤湿度缺失/过期、ACK 超时/迟到、发布失败、数据库失败等明确状态/日志/页面提示；
4. UI 展示（智能灌溉页缺水告警标签、首页近期告警持久化与恢复）及完整测试/文档/证据。

## 2. 数据库 schema v3

### 2.1 迁移（`DatabaseManager`）

- `kSchemaVersion = 3`；新增 `migrateToV3` / `validateSchemaV3`：
  - `migrateToV3` 在事务内 `CREATE TABLE IF NOT EXISTS alarm_records (...)` + `CREATE INDEX IF NOT EXISTS idx_alarm_timestamp ON alarm_records(timestamp)` + `CREATE INDEX IF NOT EXISTS idx_alarm_device_timestamp ON alarm_records(device_id, timestamp)`；
  - 不改动既有表与行（`plants`、`threshold_config`、`telemetry_records`、`irrigation_records` 保持）。
- 迁移路径：
  - v0 → 事务内 v1 DDL/校验 → v2 迁移/校验 → v3 迁移/校验 → `PRAGMA user_version=3`；
  - v1 → 先校验 v1 布局 → v2 迁移/校验 → v3 迁移/校验 → `user_version=3`；
  - v2 → 先校验 v2 布局 → v3 迁移/校验 → `user_version=3`；
  - v3 → 只校验表/列/索引，不清空不重建；版本 >3 拒绝打开且不修改文件；任意失败回滚。
- `validateSchemaV3`：在 v2 校验基础上要求 `alarm_records` 全部列与 2 个新索引存在；v2 校验仍要求原 4 表/列/7 索引。
- 完整索引（9 个）：`idx_plants_name`、`idx_telemetry_device_timestamp`、`idx_telemetry_timestamp`、`idx_telemetry_source_timestamp`、`idx_irrigation_timestamp`、`idx_irrigation_device_timestamp`、`idx_irrigation_command_id`、`idx_alarm_timestamp`、`idx_alarm_device_timestamp`。

### 2.2 `alarm_records` 表

```sql
CREATE TABLE alarm_records (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  timestamp TEXT NOT NULL,
  device_id TEXT NOT NULL CHECK(length(device_id) >= 1 AND length(device_id) <= 64),
  alarm_type TEXT NOT NULL CHECK(alarm_type IN ('water_shortage', 'mqtt_alarm')),
  event TEXT NOT NULL CHECK(event IN ('triggered', 'recovered')),
  level TEXT NOT NULL CHECK(level IN ('info', 'warning', 'critical')),
  source TEXT NOT NULL CHECK(source IN ('hardware', 'simulation')),
  soil_moisture REAL,
  threshold REAL,
  message TEXT NOT NULL CHECK(length(trim(message)) > 0),
  created_at TEXT NOT NULL,
  CHECK(soil_moisture IS NULL OR (soil_moisture >= 0 AND soil_moisture <= 100)),
  CHECK(threshold IS NULL OR (threshold >= 0 AND threshold <= 100)),
  CHECK(alarm_type <> 'water_shortage' OR (soil_moisture IS NOT NULL
        AND threshold IS NOT NULL AND source = 'simulation'))
);
```

- 模型 `models/alarmrecord.{h,cpp}`：`validateAlarmRecord` 校验时间格式、设备 ID、类型/事件/级别/来源枚举、土壤湿度与阈值存在标志及 0~100 范围、消息非空 ≤500 字符、`createdAt` 非空；`mqtt_alarm` 仅允许 `triggered`；`water_shortage` 必须含土壤湿度与阈值、来源必须是 `simulation`、消息必须含「模拟」。
- 仓储 `database/alarmrepository.{h,cpp}`：`insert`（校验 + 事务 + 取主键）、`loadRecent(1~1000)`（`ORDER BY timestamp DESC, id DESC`）；空字符串规范化为非 NULL；无删除接口（不自动清理历史）。

## 3. 缺水告警监控（`WaterShortageAlarmMonitor`）

位置：`desktop/services/watershortagealarmmonitor.{h,cpp}`。

- 输入：`DeviceStatusManager`、`CareThresholds`（仅使用 `soilMoistureMin/Max`）、目标设备（页面选中设备，未指定取首个模拟设备）、`soilMaxAgeSec`（默认 15 秒，与自动策略共用 `--auto-soil-max-age`）、Broker 连接状态。
- 评估（500 ms 定时 + 设备状态变化/阈值变化/选择变化/连接变化即时评估；测试可注入时钟并关闭定时器）：
  - 活动告警存在时：若 MQTT 未连接 → 状态「缺水告警保持：…（MQTT 未连接，无法获取新数据确认恢复）」；设备无状态/离线/硬件/缺少土壤湿度/过期 → 状态「缺水告警保持：…无法确认恢复」，不清除告警；有效新鲜 `soil_moisture >= soilMoistureMax` → 生成 `recovered` 记录（`level=info`，`soil_moisture`=当前值，`threshold`=上限，消息含「缺水告警恢复」与「模拟」），解除活动状态，并继续评估当前目标设备。
  - 无活动告警时：MQTT 未连接 → 等待；无模拟设备/未上报状态/硬件/离线/缺少 soil_moisture/缺少接收时间/过期 → 等待且不判定缺水；有效新鲜且 `soil < soilMoistureMin` → 生成 `triggered` 记录（`level=warning`，`threshold`=下限，消息明确「仅模拟土壤湿度」与恢复上限），进入活动状态；否则「正常」状态。
- 仅本地生成，不发布任何 MQTT 消息（不向 `system/alarm` 发布，避免桌面端自发自收重复告警）；不直接触发自动灌溉（自动策略独立运行）。
- `restoreFromHistory(records)`：按最近一条 `water_shortage` 事件恢复活动状态（`triggered` → 活动；`recovered` → 非活动），使应用重启后仍能在土壤湿度达到上限时产生恢复记录。
- 状态文本示例：
  - `正常：设备 PLANT_SIM_IRR_001 土壤湿度 32.5% 不低于下限 25.0%（仅模拟土壤湿度，上限 70.0%）`
  - `缺水告警：设备 PLANT_SIM_IRR_001 土壤湿度 20.0% 低于下限 25.0%（仅模拟土壤湿度），待恢复至上限 70.0%`
  - `缺水告警保持：设备 PLANT_SIM_IRR_001 土壤湿度数据已过期（超过 15 秒），无法确认恢复`
  - `等待：MQTT 未连接（禁止评估/触发缺水告警）`

## 4. 告警 UI 与持久化集成

- `IrrigationPage`：
  - 构造函数新增可选 `WaterShortageAlarmMonitor*`（默认 nullptr 保持兼容）；土壤湿度卡片新增标签 `irrigationDroughtAlarmLabel`（objectName），显示监控状态文本；样式：正常绿色、缺水告警/告警保持红色、等待灰色；新增 `droughtAlarmText()` 访问器；界面未改变其它卡片结构和整体风格。
- `HomePage`：
  - 新增 `setAlarmHistory(QVector<AlarmRecord>)`（启动恢复最近 50 条，保持最新在前）；`addAlarm` 继续用于新告警插入首行；首页近期告警表列保持 时间/设备/级别/告警内容。
- `MainWindow`：
  - 创建 `AlarmRepository`、`WaterShortageAlarmMonitor`；启动数据库就绪后加载最近 50 条告警 → `HomePage::setAlarmHistory` → `monitor.restoreFromHistory` → 日志「已加载告警记录 N 条」；
  - 连接 `monitor.alarmRecordCreated` → `handleAlarmRecord`：先通过 `AlarmRepository` 写库（成功记录 `[数据库] 告警记录已写入 SQLite：id=... type=... event=... device=... level=...`；失败记录「告警记录写入数据库失败：…」日志并继续显示当前会话首页表格）→ 首页插入新行；
  - 外部 MQTT `alarm` 消息（通过 `onMessageParsed` 且 DeviceStatusManager 接受）：构造 `AlarmRecord(alarm_type=mqtt_alarm,event=triggered,level 归一化为 info/warning/critical 未知按 warning, source=消息来源, message=payload.message 空则「（无告警内容）」)` → 走同一 `handleAlarmRecord` 持久化与首页显示（同时记录 `[告警] 外部 MQTT 告警 ...` 日志）；
  - 连接 `IrrigationPage::selectedDeviceChanged` → 同时设置自动策略与告警监控目标设备；阈值加载与 `thresholdsSaved` 同步更新监控阈值；`onDeviceStateChanged`、连接状态变化后触发监控评估；
  - 日志分类新增 `[告警]`（缺水触发/恢复/保持/等待状态由监控发出）。
- 与自动灌溉关系：完全独立开关。自动灌溉关闭或缺水告警触发时不会自动下发灌溉命令；开启自动灌溉后两者同时工作、日志分别以 `[自动灌溉]` 与 `[告警]` 输出。

## 5. 异常处理加固

- `AutoIrrigationPolicy::setBrokerConnected(bool)`（默认 true 兼容已有单元测试；`MainWindow::applyConnectionState` 按 `MqttClient` 状态同步，初始 false，Connected 为 true）：
  - 触发评估前 `!m_brokerConnected` → 状态「等待：MQTT 未连接（禁止自动触发/下发）」，不发布命令、不改变迟滞武装状态、不产生失败记录；
  - 执行中 `!m_brokerConnected` → 状态「自动灌溉执行中：…（MQTT 未连接，暂停自动停止命令）」，不调用 `requestStop`（避免发布失败误记停止失败/重复发布）；连接恢复后立即重新评估并按上限状态下发自动 stop；
  - 重连成功（Connected）后立即评估，低土壤湿度新鲜数据可正常触发。
- `WaterShortageAlarmMonitor::setBrokerConnected(bool)`：断开时不触发新告警；活动告警保持并提示无法确认恢复；恢复连接后立即评估。
- 既有异常处理保持并通过回归：设备离线/心跳超时、土壤湿度缺失/过期、ACK 超时/迟到/错误设备/错误命令/非法或重复 ACK、发布失败/执行失败/拒绝/停止失败/拒绝、数据库写入失败（植物/阈值/遥测/灌溉/告警）等。
- 页面提示范围：智能灌溉页缺水土卡片标签、结果标签、灌溉历史状态标签、自动策略状态标签、首页告警/灌溉记录与日志区/`--log-file`。

## 6. 测试与结果

| 测试集 | 结果 | 证据（`docs/experiments/alert-test-artifacts/`） |
|---|---|---|
| release 构建 app（版本 `0.5.0`） | qmake + 强制全量重建退出码 0；0 error / 0 warning；`PlantCare.exe` 817,152 bytes | `release-build-app*.log` |
| 构建 simulator / app_tests / db_tests / irrigation_tests / unit_tests | 强制全量重建全部退出码 0；0 error / 0 warning | `release-build-*.log` |
| `irrigation_tests`（18 功能槽 + 生命周期） | **20 passed, 0 failed, 0 skipped**（8286 ms） | `irrigation-tests.txt` |
| `db_tests`（13 功能槽 + 生命周期） | **15 passed, 0 failed, 0 skipped**（229 ms） | `db-tests.txt` |
| `app_tests`（13 功能槽 + 生命周期） | **15 passed, 0 failed, 0 skipped**（8714 ms） | `app-tests.txt` |
| MQTT 单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped**（3 ms） | `mqtt-unit-tests-no-broker.txt` |
| MQTT 单元测试（临时 Broker 18884） | **87 passed, 0 failed, 0 skipped**（395 ms） | `mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log` |
| 真实进程集成（临时 Broker 18883 + 临时 SQLite） | **TOTAL=86 PASS=86 FAIL=0** | `integration-summary.txt`、`integration-console.txt` |

### 6.1 新增/修改测试要点

- `irrigation_tests`（新增 3 槽）：
  - `autoPolicyBrokerDisconnectedWaits`：断开等待、重连触发、执行中断开暂停自动 stop 且不产生失败记录、重连后自动 stop；
  - `waterShortageAlarmTriggerRecoverAndHysteresis`：32.5% 正常；20% 触发一次（warning/simulation/20/25/消息含缺水告警+低于下限+模拟）；重复评估不重复；50% 保持；70% 恢复（info/70/70/消息含恢复+模拟）；19.5% 再次触发；
  - `waterShortageAlarmSafetyGating`：缺失（air_humidity=5、temp=8、light=50 不替代）、过期 16s 禁止/15s 边界允许、活动告警在缺失/过期/离线时保持且不产生恢复记录、硬件设备拒绝、MQTT 断开不触发、阈值更新（35/80 触发；20/25 恢复；空气湿度/温度/光照阈值不影响）、`restoreFromHistory` 活动状态恢复与恢复后 inactive。
- `db_tests`（新增 2 槽）：schema v3、5 表（含 `alarm_records`）、9 索引、`user_version=3`；`migrationV1ToV2PreservesData`（v1→v3 链式）、`migrationV2ToV3PreservesData`（真实 v2 布局 + 旧灌溉控制行原位升级、旧行保留、告警读写/重启）；`alarmRepositoryPersistenceAndRestart`（触发/恢复/MQTT alarm、排序、NULL、11 类非法拒绝、关闭连接错误、重启持久化）。
- `app_tests`（新增 1 槽）：
  - `irrigationAutoPolicyUiDefaults`：默认关闭/未连接等待；模拟连接后低土壤湿度 20% 触发缺水告警（标签/首页 warning/`alarm_records` 字段/日志），不发布灌溉命令；开启自动灌溉下发自动命令；取消立即停用；
  - `waterShortageAlarmUiPersistenceAndRecovery`：第一次运行触发并落库（18%<25%，标签/首页/日志/字段/`validateAlarmRecord`）；第二次重启恢复告警表与「已加载告警记录 1 条」；新鲜 75% 恢复并落库/更新首页与标签「正常」；
  - `mainWindowDeviceUpdatesAndSimulation`：外部 MQTT alarm 落库（`mqtt_alarm/triggered/PLANT_SIM_001/warning/simulation`，无 soil/threshold）与日志断言。
- 集成（`run_integration.py`）：
  - 默认输出 `docs/experiments/alert-test-artifacts/`、容器 `plantcare-alert-mosquitto-test`、截图 `alert-ui-mainwindow.png`，不覆盖历史证据；
  - 会话 1：schema v3、5 表、9 索引、`alarm_records` 列检查；外部 alarm 落库；
  - 会话 3c：自动灌溉会话同时由模拟土壤湿度 20% 触发缺水告警，日志/`alarm_records` 最新记录字段断言；
  - 会话 3d：重启日志「已加载灌溉记录 3 条」「已加载告警记录 2 条」（外部 alarm + 缺水触发），行数不变，截图保存。

## 7. 新增与修改文件

新增（未提交）：

- `desktop/models/alarmrecord.{h,cpp}`
- `desktop/database/alarmrepository.{h,cpp}`
- `desktop/services/watershortagealarmmonitor.{h,cpp}`
- `docs/experiments/alert-policy-report.md`
- `docs/experiments/alert-test-artifacts/`

修改（未提交）：

- `desktop/database/databasemanager.{h,cpp}`（kSchemaVersion=3、migrateToV3、validateSchemaV3、迁移路径）
- `desktop/services/autoirrigationpolicy.{h,cpp}`（Broker 连接门控与执行中断开处理）
- `desktop/ui/homepage.{h,cpp}`（setAlarmHistory、alarmrecord include）
- `desktop/ui/irrigationpage.{h,cpp}`（缺水告警标签、监控注入、`droughtAlarmText`）
- `desktop/ui/mainwindow.{h,cpp}`（AlarmRepository/Monitor 装配、告警加载/持久化、外部 alarm 落库、阈值/设备/连接同步、日志）
- `desktop/main.cpp`（版本 `0.5.0`）
- `desktop/PlantCare.pro`、`desktop/tests/app_tests/app_tests.pro`、`desktop/tests/db_tests/db_tests.pro`、`desktop/tests/irrigation_tests/irrigation_tests.pro`（新增告警源文件）
- `desktop/tests/db_tests/tst_db.cpp`、`desktop/tests/irrigation_tests/tst_irrigation.cpp`、`desktop/tests/app_tests/tst_app.cpp`
- `desktop/tests/integration/run_integration.py`
- `README.md`、`docs/test-report.md`、`docs/mqtt-protocol.md`、`docs/ai-usage.md`

未修改：`desktop/mqtt/mqttmessage.*`、`mqttclient.*`、`desktop/tests/unit_tests/*`、`desktop/tests/test_publisher/*`、`firmware/bearpi-hm-nano2/`；历史证据目录 `p1-test-artifacts/`、`p1r-test-artifacts/`、`ui-test-artifacts/`、`sqlite-test-artifacts/`、`irrigation-test-artifacts/` 未覆盖。

## 8. 限制与待办

- P5 暂缓（无实物）；未实现真实硬件采集与实板联调。
- 缺水告警数据库写失败仅写日志并继续会话内首页显示，未做失败重试/待写队列；外部 MQTT alarm 原始级别文本未单独保存（归一化为 info/warning/critical）。
- 缺水告警仅跟踪单个目标模拟设备；数据年龄复用 `--auto-soil-max-age`（默认 15 秒）；不发布 MQTT `system/alarm`。
- P7（功能/断线测试与问题修复汇总）、P8（Release 打包、最终报告、甘特图、README 最终整理）、P9（最终验收、演示视频、提交检查）尚未开始。
- 本阶段改动保留工作区；提交前先询问用户确认 commit message，经确认后再 add/commit/push。
