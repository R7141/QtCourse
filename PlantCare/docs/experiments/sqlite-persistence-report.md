# PlantCare SQLite 本地持久化阶段开发与验证报告

- 日期：2026-12-28
- 阶段：桌面端 SQLite 本地持久化（应用版本 `0.3.0`）
- 分支 / HEAD：`plantcare` / `64634d362c45378b435c5c66f53a5b602039aea0`（全部改动保留在工作区未提交，未执行任何 Git 写操作）
- 技术栈：Qt 5.15.2、C++11、Qt Widgets、Qt MQTT 5.15.2、**Qt SQL（QSQLITE）**、qmake、MinGW-W64 8.1.0 64-bit、SQLite（Qt 自带驱动）
- 证据目录：`docs/experiments/sqlite-test-artifacts/`

## 1. 目标与范围

在上一阶段已完成的桌面端六页面主界面（固定左侧导航、顶部状态栏、植物/阈值/环境/灌溉/设备/设置页面）基础上，将四类业务数据从会话内存切换为本地 SQLite 持久化：

1. 植物档案（新增、编辑、删除、启动加载、失败回滚）；
2. 基础养护阈值（首次默认写入、保存、启动加载、校验/数据库失败保留旧配置、恢复默认仅回填）；
3. 遥测记录（仅保存有效且被接受的遥测、硬件缺失 `soil_moisture` 为 NULL、模拟来源标记、原始设备/时间戳/seq 保留、批量事务、索引）；
4. 灌溉记录（模拟执行写库并标注模拟、不发布 MQTT 命令、启动恢复并显示在灌溉页和首页）。

同时将环境监测页的历史表格与趋势图改为读取数据库历史，支持设备/来源/起止时间/排序筛选与分页，并补齐数据库测试、桌面端测试、既有 MQTT 回归与真实进程集成回归。

**不在本阶段范围**：云同步、远程/共享数据库、历史自动清理、完整 MQTT 灌溉闭环/ACK、自动灌溉、真实水泵、固件/接线/开发板测试、移动端/Web。告警列表与界面日志仍为会话内数据。

## 2. 数据库路径与生命周期

- 默认路径：`QStandardPaths::AppDataLocation/plantcare.db`。本机实测 `DatabaseManager::defaultDatabasePath()` 返回 `C:/Users/郭/AppData/Roaming/PlantCare/PlantCare/plantcare.db`（Windows 实际路径 `C:\Users\郭\AppData\Roaming\PlantCare\PlantCare\plantcare.db`），不在源码/构建/工作目录。
- `DatabaseManager` 构造时解析路径；`open()` 时：
  1. `ensureDirectory()`：父目录不存在则 `QDir::mkpath` 创建，失败返回「无法创建数据库目录：…」；
  2. 添加唯一命名的 `QSQLITE` 连接并打开数据库文件（缺失则创建）；
  3. 配置 `PRAGMA busy_timeout=5000`、`foreign_keys=ON`、`journal_mode=WAL`、`synchronous=NORMAL`；
  4. `migrateOrInitialize()`：读取 `PRAGMA user_version`：
     - 等于当前支持版本 `1`：只做 `validateSchema()`（表、列、索引），不清空不重建；校验失败返回明确中文错误并关闭连接；
     - 大于 `1`：拒绝打开（「数据库版本 N 高于当前程序支持的版本 1，无法打开」），不修改文件；
     - 等于 `0`：在事务中执行 `migrateToV1()`（4 表 + 5 索引）→ `validateSchema()` → `PRAGMA user_version = 1` → 提交；任何一步失败回滚事务并释放连接，已有旧表/数据不被清空。
- 应用关闭/对象销毁时回滚未提交事务并关闭、移除连接。
- 测试/集成通过 `--database <path>` 或 `MainWindow(path)` 指定隔离数据库；正式 AppData 目录在测试后确认未被创建。

## 3. Schema v1 与索引

```sql
CREATE TABLE plants (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  name TEXT NOT NULL CHECK(length(trim(name)) > 0 AND length(trim(name)) <= 40),
  type TEXT NOT NULL CHECK(length(trim(type)) > 0),
  temperature_min REAL NOT NULL, temperature_max REAL NOT NULL,
  air_humidity_min REAL NOT NULL, air_humidity_max REAL NOT NULL,
  soil_moisture_min REAL NOT NULL, soil_moisture_max REAL NOT NULL,
  light_requirement TEXT NOT NULL CHECK(length(trim(light_requirement)) > 0),
  remark TEXT NOT NULL DEFAULT '' CHECK(length(remark) <= 500),
  created_at TEXT NOT NULL, updated_at TEXT NOT NULL,
  CHECK(temperature_min >= -40 AND temperature_min <= temperature_max AND temperature_max <= 125),
  CHECK(air_humidity_min >= 0 AND air_humidity_min <= air_humidity_max AND air_humidity_max <= 100),
  CHECK(soil_moisture_min >= 0 AND soil_moisture_min <= soil_moisture_max AND soil_moisture_max <= 100)
);

CREATE TABLE threshold_config (
  id INTEGER PRIMARY KEY CHECK(id = 1),
  temperature_min REAL NOT NULL, temperature_max REAL NOT NULL,
  air_humidity_min REAL NOT NULL, air_humidity_max REAL NOT NULL,
  soil_moisture_min REAL NOT NULL, soil_moisture_max REAL NOT NULL,
  light_min REAL NOT NULL, light_max REAL NOT NULL,
  updated_at TEXT NOT NULL,
  CHECK(temperature_min >= -40 AND temperature_min <= temperature_max AND temperature_max <= 125),
  CHECK(air_humidity_min >= 0 AND air_humidity_min <= air_humidity_max AND air_humidity_max <= 100),
  CHECK(soil_moisture_min >= 0 AND soil_moisture_min <= soil_moisture_max AND soil_moisture_max <= 100),
  CHECK(light_min >= 0 AND light_min <= light_max AND light_max <= 65535)
);

CREATE TABLE telemetry_records (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  device_id TEXT NOT NULL CHECK(length(device_id) >= 1 AND length(device_id) <= 64),
  source TEXT NOT NULL CHECK(source IN ('hardware', 'simulation')),
  timestamp INTEGER NOT NULL CHECK(timestamp >= 0),
  seq INTEGER NOT NULL CHECK(seq >= 0),
  temperature REAL, air_humidity REAL, light REAL, soil_moisture REAL,
  has_temperature INTEGER NOT NULL DEFAULT 0 CHECK(has_temperature IN (0, 1)),
  has_air_humidity INTEGER NOT NULL DEFAULT 0 CHECK(has_air_humidity IN (0, 1)),
  has_light INTEGER NOT NULL DEFAULT 0 CHECK(has_light IN (0, 1)),
  has_soil_moisture INTEGER NOT NULL DEFAULT 0 CHECK(has_soil_moisture IN (0, 1)),
  received_at TEXT NOT NULL,
  CHECK((has_temperature = 1 AND temperature IS NOT NULL) OR (has_temperature = 0 AND temperature IS NULL)),
  CHECK((has_air_humidity = 1 AND air_humidity IS NOT NULL) OR (has_air_humidity = 0 AND air_humidity IS NULL)),
  CHECK((has_light = 1 AND light IS NOT NULL) OR (has_light = 0 AND light IS NULL)),
  CHECK((has_soil_moisture = 1 AND soil_moisture IS NOT NULL) OR (has_soil_moisture = 0 AND soil_moisture IS NULL)),
  CHECK(NOT (source = 'hardware' AND has_soil_moisture = 1))
);

CREATE TABLE irrigation_records (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  timestamp TEXT NOT NULL, trigger_type TEXT NOT NULL, duration INTEGER,
  result TEXT NOT NULL,
  source TEXT NOT NULL CHECK(source IN ('hardware', 'simulation')),
  remark TEXT NOT NULL DEFAULT '',
  CHECK(duration IS NULL OR duration > 0),
  CHECK(source <> 'simulation' OR (instr(trigger_type, '模拟') > 0 AND instr(result, '模拟') > 0))
);
```

索引：

| 索引 | 列 | 用途 |
|---|---|---|
| `idx_plants_name` | `plants(name)` | 植物名称检索 |
| `idx_telemetry_device_timestamp` | `telemetry_records(device_id, timestamp)` | 按设备的历史查询与排序 |
| `idx_telemetry_timestamp` | `telemetry_records(timestamp)` | 时间范围/默认排序 |
| `idx_telemetry_source_timestamp` | `telemetry_records(source, timestamp)` | 按来源筛选与排序 |
| `idx_irrigation_timestamp` | `irrigation_records(timestamp)` | 灌溉历史最近记录排序 |

**字段对齐说明**：实际植物模型/界面中 `light_requirement` 为文本（喜光/明亮散射光/半阴/耐阴），因此 `plants.light_requirement` 保持 TEXT；数值化的光照上下限属于系统养护阈值，存放在 `threshold_config.light_min/light_max`。`plants.remark` 保存植物档案的备注字段 `notes`。`telemetry_records` 同时保存可空传感器列与 `has_*` 存在标志，并由 CHECK 约束保证「存在标志=1 ⇔ 值非 NULL」，从而在数据库层也强制保持独立存在性语义，硬件记录 `soil_moisture` 必为 SQL NULL。

## 4. 数据访问层

- `DatabaseManager`：连接管理、`defaultDatabaseDirectory()/defaultDatabasePath()`、`open()/close()`、`beginTransaction()/commitTransaction()/rollbackTransaction()`、`executeStatement()`（仅执行内部固定 SQL）、`formatSqlError()`。
- `PlantRepository`：`loadAll`、`insert`、`update`、`remove`。写入前调用 `validatePlantProfile`；更新/删除在事务中执行并检查记录存在性；失败返回中文错误（如「更新植物档案失败：记录不存在或已被删除（id=…）」）。
- `ThresholdRepository`：`load`、`loadOrInitializeDefaults`、`save`。单行 `id=1`；首次无记录时在事务中写入默认值；已有记录时绝不覆盖；保存在事务内先 `UPDATE … WHERE id = 1`，无更新行时再 `INSERT`（固定 `id=1`）。
- `TelemetryRepository`：`insert`、`insertBatch`（先逐条校验并标注第几条非法，再单事务写入；任一失败整体回滚）、`query`（动态 WHERE：设备、来源、起止时间闭区间；`ORDER BY timestamp DESC/ASC, id DESC/ASC` 稳定次序；`LIMIT/OFFSET` 有界 1~1000 与总数 `COUNT(*)`；非法参数返回明确错误且不返回部分记录）、`distinctDeviceIds`。无删除/清理接口。
- `IrrigationRepository`：`insert`（校验 + 事务 + 取新主键）、`loadRecent(limit 1~1000)`（按 timestamp 倒序、id 倒序）。本阶段没有发布 MQTT 命令的仓储方法。
- 模型层：`models/telemetryrecord.{h,cpp}`（`telemetryRecordFromDeviceState` 保留全部有效字段与独立存在性；`validateTelemetryRecord` 校验设备 ID、来源、时间戳、序号、各字段范围与 hardware 禁止 soil_moisture）、`models/irrigationrecord.{h,cpp}`（校验、模拟记录生成与模拟标记检查）。
- 所有 SQL 仅在 `desktop/database/` 中；`desktop/ui/` 不包含 SQL 语句，只调用仓储接口。所有仓储错误均有中文上下文，并由调用页面/主窗口展示或记录日志，不静默忽略。

## 5. 页面集成

| 页面/模块 | 集成内容 |
|---|---|
| `main.cpp` | 版本 `0.3.0`；新增 `--database <path>`（空值退出码 2）；构造 `MainWindow(databasePath)` |
| `MainWindow` | 构造时先创建 `DatabaseManager` 与四个仓储、构建界面，然后 `open()` 数据库；成功记录 `[数据库] 数据库已就绪：<路径>（schema v1，SQLite WAL）`，失败记录 `[数据库] 数据库初始化失败：<原因>（路径：<路径>）`；随后加载植物档案、阈值（首次写默认值）、灌溉历史、首页灌溉记录（最近 50 条）、遥测历史（环境页默认第一页与趋势）；数据库不可用时设置页/灌溉页/环境页显示显式失败文案。日志行被缓存并在 `setLogFilePath()` 时回放到 `--log-file`，因此启动时的数据库路径与初始化结果可定位。 |
| `PlantProfileModel` / `PlantPage` | 模型接受 `PlantRepository*`；`addPlant`/`updatePlant`/`removePlant` 先写库成功再修改模型行并发出模型信号；失败时返回中文错误、不改变模型。植物页显示警告框并发出 `databaseError`（主窗口写入日志）。启动时 `load()` 加载已有档案。无仓储时保留纯内存模型行为用于纯模型单元测试。 |
| `SettingsPage` | 接受 `ThresholdRepository*`；`loadThresholds()` 加载或首次写入默认阈值，失败保留当前配置并发出 `databaseError`；保存时先校验，再写库，成功才更新内存阈值并发出 `thresholdsSaved`；数据库失败显示「保存失败：…」且不发出成功信号、不更新阈值；恢复默认只回填编辑框。 |
| `EnvironmentPage` | 构造注入 `TelemetryRepository*`；四个实时指标卡继续由 `updateLatestDevices()` 使用 `latestMetric` 驱动；趋势图与历史表格通过 `TelemetryRepository::query()` 读取；筛选栏（设备下拉来自数据库、来源、排序、可选开始/结束 `QDateTimeEdit`）、「查询历史」、上一页/下一页与页码标签；每页 100 条、趋势最多 200 点；表格 7 列（时间 UTC、设备 ID、来源、温度、空气湿度、光照、土壤湿度；缺失显示 `—`）；中文空状态与查询失败状态；数据库错误时清空表格/趋势并显示红色错误；遥测写入成功后自动 `reloadHistory()` 保持筛选刷新。 |
| `IrrigationPage` | 构造注入 `IrrigationRepository*`；`loadHistory()` 启动加载最近 200 条模拟记录（失败显示错误并发出 `databaseError`）；点击模拟执行先生成 `makeSimulatedIrrigationRecord(QDateTime::currentDateTime())` 并 `insert()`，只有写库成功才插入表格、更新结果标签并发出 `simulationRecorded`；失败显示「保存失败：…（未写入记录，未向 MQTT 发布任何命令）」，不新增行、不发出成功信号、发出 `databaseError`。页面与主窗口均无 MQTT 发布调用。 |
| `HomePage` | 植物来源文案改为「已保存到本地 SQLite 数据库」；新增 `setIrrigationHistory()` 用数据库最近 50 条模拟记录恢复首页灌溉表；模拟执行成功后继续通过既有信号追加一行。 |
| 侧栏/文案 | 左侧栏底部改为「本地 SQLite 持久化 / 植物档案 · 养护阈值 · 遥测历史 · 灌溉记录」；清除界面与模型注释中的「仅会话内存 / 未接入 SQLite」旧文案（仅设置页保留无仓储时的内存模式回退文案）。 |

## 6. 异常处理与日志

| 场景 | 行为与证据 |
|---|---|
| 数据库文件不存在（含嵌套目录不存在） | 自动创建目录并初始化 schema v1；`initSchemaIdempotentAndIndexes`、`databaseOpenAndSchemaExceptions` #1 |
| 目录不可创建（父路径为普通文件） | `open()` 失败并返回「无法创建数据库目录：…」；`databaseOpenAndSchemaExceptions` #2；`mainWindowDatabaseFailureVisible`（界面显式失败） |
| 打开失败（路径为目录） | 返回「数据库打开失败：…」；`databaseOpenAndSchemaExceptions` #3 |
| Schema 初始化失败（`user_version=0` 且已有冲突 `plants` 表） | 事务回滚，旧表与 `user_version=0` 保留，返回含「数据库表结构初始化失败」的错误；`databaseOpenAndSchemaExceptions` #4 |
| 版本过高（`user_version=99`） | 拒绝打开且不修改文件；`databaseOpenAndSchemaExceptions` #5 |
| 已有 v1 缺索引 / 缺列 | 显式中文错误（含缺失索引/列名），不清空不重建；`databaseOpenAndSchemaExceptions` #6/#7 |
| 未打开连接执行语句/事务/仓储读写 | 返回「数据库尚未打开」类中文错误；`databaseOpenAndSchemaExceptions` #8、各仓储关闭连接断言、`mainWindowDatabaseFailureVisible` |
| 非法数据（植物、阈值、遥测、灌溉） | 仓储层拒绝并返回中文校验错误，不写入/不覆盖旧数据；`plantRepositoryPersistenceAndRestart`、`thresholdRepositoryDefaultsSaveRollback`、`telemetryRepositoryRejectsInvalidDataAndBatchFailure`、`irrigationRepositorySimulationPersistence` |
| 批量写入部分失败/数据库故障 | 事务整体回滚，无部分行；`telemetryRepositoryRejectsInvalidDataAndBatchFailure`（非法批与触发器故障批） |
| 植物新增/编辑/删除失败 | 模型不修改，页面显示中文警告并记录 `databaseError` 日志；`mainWindowDatabaseFailureVisible` |
| 阈值保存失败 | 不显示成功、不发出 `thresholdsSaved`、旧阈值保持；`settingsPageThresholdsAndMqttDisplay`、`mainWindowDatabaseFailureVisible` |
| 模拟灌溉写入失败 | 不新增行、不发出 `simulationRecorded`、提示「保存失败…未写入记录，未向 MQTT 发布任何命令」；`mainWindowDatabaseFailureVisible` |
| 遥测写入失败 | 不写入，记录 `[数据库] 遥测记录写入数据库失败：…`，环境页显示错误；`mainWindowDeviceUpdatesAndSimulation`、`mainWindowDatabaseFailureVisible` |
| 重复启动（已有数据） | 只校验不重建、不清空，加载既有植物/阈值/遥测/灌溉；`initSchemaIdempotentAndIndexes`、`plantRepositoryPersistenceAndRestart`、`thresholdRepositoryDefaultsSaveRollback`、`irrigationRepositorySimulationPersistence`、`mainWindowRestartRecovery`、集成会话 2 |
| 异常退出（WAL 未 checkpoint） | 复制主库+WAL 后新连接恢复四类数据且 `integrity_check=ok`；`walDataSurvivesAbnormalRestart` |
| 历史不自动清理 | 仓储无 DELETE/清理接口；查询只是分页读取；集成会话 2 追加第 3 条遥测后历史仍完整 |
| 日志定位 | UI 日志区 + `--log-file` 包含 `[数据库]` 行：路径、schema 版本、各数据加载结果、每条遥测写入 id、错误原因；`mainWindowNavigation` 断言启动日志回放；`ui-messaging.log` 首行含临时数据库路径 |

历史查询性能措施：分页（默认 100 条/页、`limit` 上限 1000）、趋势最多 200 点、设备/来源/时间条件配合 5 个索引、单条遥测小事务、WAL + `synchronous=NORMAL` + `busy_timeout`。当前所有数据库调用仍在 UI 线程执行，依赖有界查询与小事务避免长阻塞；未引入后台线程或连接池（在报告限制中注明）。

## 7. 测试与结果

| 测试集 | 结果 | 证据 |
|---|---|---|
| release 构建（app） | 0 error / 0 warning；`PlantCare.exe` 591,872 bytes | `release-build-app-qmake.log`、`release-build-app.log` |
| `db_tests`（10 功能槽 + 生命周期） | **12 passed, 0 failed, 0 skipped**（141 ms） | `db-tests.txt` |
| `app_tests`（11 功能槽 + 生命周期） | **13 passed, 0 failed, 0 skipped**（4003 ms） | `app-tests.txt` |
| MQTT 单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped** | `mqtt-unit-tests-no-broker.txt` |
| MQTT 单元测试（临时 Broker `127.0.0.1:18884`） | **87 passed, 0 failed, 0 skipped**（400 ms） | `mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log` |
| 真实进程集成（临时 Broker `127.0.0.1:18883` + 临时数据库） | **52 项检查全部 PASS（TOTAL=52 PASS=52 FAIL=0）**，其中原 37 项 + 新增 15 项 SQLite 检查 | `integration-summary.txt`、`integration-console.txt` |
| 测试程序构建（app_tests / db_tests / unit_tests） | 0 error / 0 warning | `release-build-app-tests.log`、`release-build-db-tests.log`、`release-build-unit-tests.log` |

集成脚本改动：`run_integration.py` 每次创建 `tempfile.mkdtemp(prefix="plantcare-sqlite-integration-")` 下的临时数据库并追加 `--database` 参数，脚本结束时删除；会话 1 退出后用 Python 标准库 `sqlite3` 直接断言临时库中仅 2 条有效遥测（硬件 `soil_moisture IS NULL`、模拟 `source=simulation`、旧序号不重复）、schema/表/索引/默认阈值；会话 2 启动日志断言重启加载阈值与 2 条遥测历史、加载灌溉/植物日志，重连后新增遥测成为第 3 条且仅心跳的设备不产生遥测行。历史 P1/P1-R/UI 证据目录未被修改。

测试隔离确认：`db_tests`/`app_tests` 均用 `QTemporaryDir`；集成用临时目录并清理；测试后 `C:\Users\郭\AppData\Roaming\PlantCare` 不存在。

## 8. 新增与修改文件

新增（相对 HEAD `64634d3`，均为未跟踪/未提交）：

- `desktop/database/databasemanager.{h,cpp}`
- `desktop/database/plantrepository.{h,cpp}`
- `desktop/database/thresholdrepository.{h,cpp}`
- `desktop/database/telemetryrepository.{h,cpp}`
- `desktop/database/irrigationrepository.{h,cpp}`
- `desktop/models/telemetryrecord.{h,cpp}`
- `desktop/models/irrigationrecord.{h,cpp}`
- `desktop/tests/db_tests/db_tests.pro`、`desktop/tests/db_tests/tst_db.cpp`
- `docs/experiments/sqlite-persistence-report.md`、`docs/experiments/sqlite-test-artifacts/`

修改（未提交）：

- `desktop/PlantCare.pro`（`QT += sql`，加入数据库层与新模型源文件）
- `desktop/main.cpp`（版本 `0.3.0`、`--database`）
- `desktop/ui/mainwindow.{h,cpp}`（数据库生命周期、仓储注入、启动加载、遥测/灌溉/植物/阈值持久化协调、日志回放）
- `desktop/tests/integration/run_integration.py`（临时数据库、新增 SQLite 断言）
- `README.md`、`docs/test-report.md`

上一 UI 阶段遗留的未提交文件（`desktop/ui/*page*`、`planteditordialog.*`、`displayutils.h`、`models/plantprofile*`、`models/thresholdconfig*`、`tests/app_tests/`、`docs/experiments/desktop-ui-report.md`、`docs/experiments/ui-test-artifacts/`）继续保持未提交状态，本阶段在其上增量修改（`plantprofile.*`、`plantprofilemodel.*`、`plantpage.*`、`settingspage.*`、`homepage.*`、`environmentpage.*`、`irrigationpage.*`、`app_tests/*`）。

未修改：`desktop/mqtt/*`、`desktop/models/devicestatusmanager.*`、`desktop/models/devicestate.h`、`desktop/tests/unit_tests/*`、`desktop/tests/test_publisher/*`、`docs/experiments/p1-test-artifacts/`、`p1r-test-artifacts/`、`ui-test-artifacts/`。

## 9. 未完成事项与限制

- 告警记录与 MQTT 配置未持久化；不做云同步/远程数据库/历史自动清理。
- 所有数据库操作在 UI 线程执行，依赖分页/上限/小事务/WAL 控制阻塞；未做后台线程或连接池。
- 智能灌溉仅本地模拟执行，无 MQTT 命令下发、无 ACK、无自动灌溉、无真实水泵；集成中的遥测来自测试发布器，非真实硬件。
- Schema 版本化迁移目前只包含 v1；尚无 v1→v2 升级迁移用例（未来版本数据库被显式拒绝）。
- 无真实 BearPi-HM Nano2 / E53-IA1 联调；真实土壤湿度传感器不存在，`soil_moisture` 仅来自模拟数据。
