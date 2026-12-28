# PlantCare 桌面端主界面与基础业务功能开发报告

- 日期：2026-12-28
- 分支：`plantcare`（跟踪 `origin/plantcare`，HEAD `64634d362c45378b435c5c66f53a5b602039aea0`）
- 应用版本：`0.2.0`
- 结论：桌面端主界面、六个业务页面、植物档案内存 CRUD、基础养护阈值校验与保存、模拟灌溉记录、设备/环境数据展示均已实现；app 与测试 release 构建成功（0 error / 0 warning）；`app_tests` 10/10 通过；既有 MQTT 单元测试 86/87 通过、真实进程集成回归 37/37 通过。**本轮未执行任何 Git 写操作，全部改动保留在工作区未提交，等待审核与后续授权。**

## 1. 阶段目标与边界

本阶段在已验收的 P1-R MQTT 通信、协议解析与设备状态基础上，实现任务要求的桌面端主界面与基础业务功能：

- 清新自然风格（白 / 浅绿 / 自然绿）、简洁布局；界面固定文案为简体中文；产品名 `PlantCare`。
- 固定左侧导航 + 顶部状态栏 + 右侧内容区；导航顺序固定为 首页、环境监测、智能灌溉、设备管理、植物管理、系统设置。
- 植物档案七字段与新增/编辑/查看/删除；基础养护阈值配置与校验；设备、环境、告警与灌溉记录的页面展示。
- **严格保留 P1-R 数据语义与模块边界**：不改变 `desktop/mqtt/` 与 `models/devicestatusmanager.*` 的既有行为、信号契约、日志格式和原有 CLI 选项；不改变协议字段语义。
- **明确不做**（本阶段均未实现，并在界面/文档中标识）：SQLite 持久化与历史查询、完整 MQTT 灌溉控制闭环/ACK 校验、自动灌溉逻辑、真实水泵控制、正式模拟器、BearPi-HM Nano2 固件/接线/烧录/真机联调、云端/移动端。

数据语义约束继续生效：
- `temperature`、`air_humidity`、`light` 可来自 SHT30/BH1750 实测（`source=hardware`）；硬件不包含也不得包含 `soil_moisture`。
- `soil_moisture` 仅来自独立模拟数据（`source=simulation`）；当前无真实土壤湿度传感器，`air_humidity`（空气相对湿度）不得替代 `soil_moisture`。
- 缺失字段必须显示「暂无数据」，不得补 0 或用其他字段填充；模拟数据不得标为真实硬件数据。
- 未来自动灌溉判断只能依据 `soil_moisture`；本阶段不实现自动灌溉。

## 2. 完成功能

### 2.1 主窗口与导航

- 固定宽度 200 px 的左侧导航栏：顶部产品名 `PlantCare` 与副标题「植物养护与自动灌溉」，下方六个导航按钮按任务要求顺序排列；页脚注明「当前会话数据仅保存在内存中」「未接入 SQLite 持久化」。
- 顶部状态栏：`PlantCare`、MQTT 连接状态（含状态圆点与文字，状态变化由 `MqttClient` 信号驱动）、在线设备数（由 `DeviceStatusManager` 状态实时统计）、当前时间（1 秒定时刷新，`yyyy-MM-dd HH:mm:ss`）。
- 右侧 `QStackedWidget` 承载六个页面；每个页面放入独立 `QScrollArea`（仅垂直滚动，水平关闭），在默认 1280×840 与最小 1120×720 下均保持可用。首页在默认尺寸下无垂直滚动条。
- 统一浅色样式表：浅绿背景 `#f4faf6`、白色卡片、自然绿主色、圆角卡片与表头、清晰选中态。

### 2.2 首页

- 系统概览横幅：在线/接入设备数、植物档案数，以及 SHT30/BH1750 实测环境数据、无真实土壤湿度传感器、土壤湿度仅模拟数据、自动灌溉不得使用空气湿度替代等提示。
- 六张卡片：植物档案、在线设备、环境温度、空气湿度、环境光照、土壤湿度；环境/土壤卡片优先取在线设备最新遥测并显示来源（实测/模拟/暂无数据），土壤湿度卡片标明「当前无真实土壤湿度传感器」。
- 设备状态表：设备 ID、设备类型（真实硬件/模拟设备及 `hardware`/`simulation` 标识）、在线状态、温度、空气湿度、光照、土壤湿度、最近消息（UTC）。
- 近期告警：时间、设备、级别、内容；来自解析通过的 alarm 消息。
- 灌溉记录：时间、设备、方式、状态；空状态说明「本阶段仅支持模拟执行，不控制真实水泵」。接收来自智能灌溉页的本地模拟执行记录。

### 2.3 环境监测

- 四个指标卡：温度、空气湿度、光照、土壤湿度；每张卡片独立显示缺失值「暂无数据」和来源说明，不跨字段替代。
- 历史趋势：自绘 `TrendChartWidget`（本机未安装 QtCharts），支持在下拉框切换温度/空气湿度/光照/土壤湿度；无数据时显示空状态提示；仅使用当前会话内存记录。
- 数据记录表：当前会话接收的遥测记录（最多保留 500 条，超出移除最旧记录），明确标注「仅内存、未写入 SQLite、缺失字段不补 0」。

### 2.4 智能灌溉

- 顶部显著提示条：「当前能力：仅模拟执行（不代表真实硬件执行）」，并说明不实施完整 MQTT 控制闭环、ACK 校验、自动灌溉与真实水泵控制。
- 当前土壤湿度卡片：仅显示来源为 `simulation` 的 `soil_moisture`；无该字段或来源不是模拟时显示「暂无数据」，不使用其他字段替代。
- 「模拟执行灌溉（不控制真实水泵）」按钮：点击后仅追加本地记录「模拟执行（未下发命令）」，不发布任何 MQTT 消息，不调用 MQTT 发布接口；通过 `IrrigationPage::simulationRecorded` 同步至首页灌溉记录。
- 模拟执行记录表明确标明「仅当前会话内存」。

### 2.5 设备管理

- 11 列表格：设备 ID、设备类型、在线状态、温度、空气湿度、光照、土壤湿度、序号、最近消息（UTC）、最近心跳（UTC）、最近类型。
- 设备类型按消息 `source` 区分：真实硬件 `hardware`、模拟设备 `simulation`；设备在线状态按 `DeviceStatusManager` 计算（在线/超时/离线）。
- 表下两段说明：通信信息定义（最近消息/心跳来自信封 `timestamp` UTC；在线状态来自 status 与 heartbeat 及心跳超时规则）与数据来源边界（SHT30/BH1750 实测、无真实土壤湿度传感器、`soil_moisture` 仅模拟、缺失显示「暂无数据」）。
- 表格使用 12 px 字号与显式列宽，默认 1280 宽度下 11 列全部可见；最小宽度 1120 时提供横向滚动条。

### 2.6 植物管理（业务逻辑与界面分离）

- 数据与校验（`models/`）：
  - `PlantProfile`：字段为 `name`、`type`、`tempMin/tempMax`、`airHumidityMin/airHumidityMax`、`soilMoistureMin/soilMoistureMax`、`lightRequirement`、`notes`。
  - `validatePlantProfile`：名称必填且不超过 40 字符；类型必填；光照需求必填；备注不超过 500 字符；适宜温度范围限 -40~125 ℃、适宜空气湿度范围 0~100 %RH、土壤湿度目标范围 0~100 % 且下限不大于上限；拒绝非有限值。
  - `PlantProfileModel`：继承 `QAbstractTableModel`，表头严格为 **植物名称、植物类型、适宜温度范围、适宜空气湿度范围、土壤湿度目标范围、光照需求、备注**；在 `addPlant` / `updatePlant` 内统一校验并发出模型变更信号；显示时带单位，`ToolTipRole` 明确区分 `air_humidity` 与 `soil_moisture`。
- 界面（`ui/`）：
  - `PlantEditorDialog`：新增/编辑/查看三种模式，七字段编辑控件；新增/编辑点击确定后校验，失败时在对话框内显示简体中文错误且不关闭；查看模式只读并隐藏/禁用确定保存。
  - `PlantPage`：`QTableView` + 新增/编辑/查看/删除按钮；空状态提示与计数；删除前使用 `QMessageBox` 确认；通过 `plantCountChanged` 与首页同步植物数量。
  - 所有植物档案仅保存在当前会话内存，重启清空；页面副标题明确说明未接入 SQLite。

### 2.7 系统设置

- 基础养护阈值入口：温度、空气湿度、土壤湿度、光照四组下限/上限编辑框（带单位）；默认值温度 15~30 ℃、空气湿度 40~80 %RH、土壤湿度 25~70 %、光照 1000~20000 lx。
- `CareThresholds::defaults()` 与 `validateThresholds`：温度限 -40~125 ℃、空气湿度 0~100 %RH、土壤湿度 0~100 %、光照 0~65535 lx；拒绝非有限值、超范围和上下限倒置；上下限相等允许。
- 「保存阈值」：校验通过后才更新当前已保存阈值并显示状态；校验失败显示错误并保持原已保存阈值不变。阈值保存在 `MainWindow`/`SettingsPage` 内存并通过 `thresholdsSaved` 记录日志。
- 「恢复默认」：仅把编辑框恢复为默认值，不自动保存；仍需点击「保存阈值」才会更新当前阈值。
- MQTT 配置与日志展示：Broker 地址、端口、Client ID、连接/断开按钮、连接状态、订阅计数与日志视图；通过信号交由 `MainWindow` 调用既有 `MqttClient`，保留原有连接/重连/订阅逻辑。

## 3. 架构与关键实现

### 3.1 分层与文件

- **业务/模型层**（只依赖 Qt Core/Gui，不引用界面控件）：
  - `models/plantprofile.h/.cpp`、`models/plantprofilemodel.h/.cpp`、`models/thresholdconfig.h/.cpp`。
  - 既有 `models/devicestate.h`、`models/devicestatusmanager.h/.cpp` 保持未修改。
- **界面层**：
  - `ui/mainwindow.h/.cpp`：应用外壳、导航、顶部状态栏、页面刷新协调、MQTT 信号槽接线与可选日志文件输出。
  - `ui/displayutils.h`：连接状态文案/颜色、UTC 时间格式化、来源与指标格式化、`latestMetric` 逐字段取值与缺失处理。
  - `ui/homepage.*`、`environmentpage.*`、`irrigationpage.*`、`devicepage.*`、`plantpage.*`、`planteditordialog.*`、`settingspage.*`：各页面与对话框。
- **MQTT 层**：`mqtt/mqttmessage.*`、`mqttprotocol.*`、`mqttclient.*` **未修改**；窗口不直接调用 `QMqttClient`、不解析 JSON。
- **入口**：`main.cpp` 版本改为 `0.2.0`，新增可选参数 `--page <home|environment|irrigation|devices|plants|settings>` 与 `--window-size <WIDTHxHEIGHT>`（参数校验失败退出码 2）；原有 `--host`、`--port`、`--client-id`、`--autoconnect`、`--heartbeat-timeout`、`--log-file`、`--screenshot`、`--screenshot-delay-ms`、`--quit-after-ms` 行为保持不变。

### 3.2 信号与数据流

- `MqttClient::connectionStateChanged` → `MainWindow::applyConnectionState` → 顶部状态栏 + 设置页状态 + 日志。
- `MqttClient::messageParsed` → `MainWindow::onMessageParsed` → 保留原日志格式 + `DeviceStatusManager::applyMessage` → `deviceStateChanged`/`staleMessageIgnored` → `MainWindow::onDeviceStateChanged`/`onStaleMessageIgnored` → 刷新首页、环境监测、设备管理、智能灌溉页面；alarm 消息同时进入首页近期告警。
- `PlantProfileModel` 的增删改由模型统一校验；`PlantPage` 的增删改查通过模型接口完成并发出 `plantCountChanged`，首页更新植物数量。
- `SettingsPage` 的阈值保存由 `CareThresholds` 校验；`thresholdsSaved` 只在保存成功后触发。
- `IrrigationPage::simulationRecorded` 只同步本地记录到 `HomePage`，不经过 `MqttClient` 发布路径。

### 3.3 数据来源与缺失值处理

- 所有页面通过共享 `DisplayUtils::latestMetric` 按字段读取可用值，并分别使用 `hasTemperature`、`hasAirHumidity`、`hasLight`、`hasSoilMoisture` 独立判断。
- 无数据时统一显示「暂无数据」；来源标签区分「实测数据（hardware）」「模拟数据（simulation）」「暂无数据」；土壤湿度固定注明「模拟数据（当前无真实土壤湿度传感器）」。
- 不将 `air_humidity` 映射到 `soil_moisture`，不将缺失值格式化为 `0` 或 `0%`。

## 4. 文件变更清单

### 4.1 修改的已跟踪文件

- `PlantCare/desktop/PlantCare.pro`：加入新增模型/页面源文件与头文件。
- `PlantCare/desktop/main.cpp`：版本/描述更新，新增 `--page` 与 `--window-size` 可选参数及校验。
- `PlantCare/desktop/ui/mainwindow.h`、`ui/mainwindow.cpp`：重写为主窗口外壳与六页面协调，保留 MQTT 连接/日志行为。
- `PlantCare/desktop/tests/integration/run_integration.py`：新增 `PLANTCARE_INTEGRATION_ART`、`PLANTCARE_INTEGRATION_SHOT`、`PLANTCARE_INTEGRATION_CONTAINER`、`PLANTCARE_INTEGRATION_PORT` 环境变量覆盖项；默认值保持 P1-R 行为不变（证据目录、容器名、端口、截图名），便于本阶段回归写入独立证据目录而不覆盖 `p1r-test-artifacts/`。

### 4.2 新增源码与测试文件

- 模型：`desktop/models/plantprofile.h`、`.cpp`；`plantprofilemodel.h`、`.cpp`；`thresholdconfig.h`、`.cpp`。
- 界面：`desktop/ui/displayutils.h`；`homepage.h/.cpp`；`environmentpage.h/.cpp`；`irrigationpage.h/.cpp`；`devicepage.h/.cpp`；`plantpage.h/.cpp`；`planteditordialog.h/.cpp`；`settingspage.h/.cpp`。
- 测试：`desktop/tests/app_tests/app_tests.pro`、`tst_app.cpp`。

### 4.3 文档与证据

- 更新 `README.md`、`docs/test-report.md`（当前阶段结果在前，P1-R/P1 历史留档在后）。
- 新增本报告 `docs/experiments/desktop-ui-report.md`。
- 新增 `docs/experiments/ui-test-artifacts/`（本阶段证据目录）。
- 历史证据 `docs/experiments/p1-test-artifacts/`、`p1r-test-artifacts/` 及历史报告 `P0-*`、`P1-*` 未被修改；工作区存在 4 个历史/回归 stdout 空文件（P1、P1-R 各 2 个），为前序测试遗留未跟踪文件，未删除或覆盖。

### 4.4 未修改的关键文件

- `desktop/mqtt/mqttmessage.h/.cpp`、`mqttprotocol.h/.cpp`、`mqttclient.h/.cpp`。
- `desktop/models/devicestate.h`、`devicestatusmanager.h/.cpp`。
- `desktop/tests/unit_tests/`、`desktop/tests/test_publisher/`。
- `broker/` 配置、`firmware/`、`simulator/`。

## 5. 构建与测试结果

### 5.1 构建

- 桌面端：在 `desktop/build/app` 使用 `qmake.exe ../../PlantCare.pro -spec win32-g++ CONFIG+=release` 与 `mingw32-make.exe -f Makefile.Release -j4`；构建成功，0 error / 0 warning，产物 `desktop/build/app/release/PlantCare.exe`（398,848 bytes）。最终复检 qmake/make 退出码 0，make 输出 `Nothing to be done`（已最新）。
- 桌面测试：`desktop/tests/build/app_tests` 同样 release 构建成功，0 error / 0 warning，产物 `plantcare_app_tests.exe`（513,024 bytes）；最终复检同样为最新。
- 既有单元测试与测试发布器：重新执行 qmake/make 复检，退出码 0，0 error / 0 warning，可执行文件已是最新。
- 构建日志位于 `docs/experiments/ui-test-artifacts/compile-logs/`。

### 5.2 桌面自动化测试（`app_tests`）

- 运行方式：从 `desktop/tests/build/app_tests` 以默认 Windows QPA 执行 `./release/plantcare_app_tests.exe -o <path>,txt`。
- 结果：`Totals: 10 passed, 0 failed, 0 skipped, 0 blacklisted, 1940ms`（1940 ms 为当次输出；证据 `app-tests.txt`）。
- 8 个功能测试槽 + `initTestCase` / `cleanupTestCase`：
  - `plantProfileValidation`
  - `plantModelCrud`
  - `plantEditorDialogModes`
  - `plantPageAddEditViewDelete`
  - `thresholdValidation`
  - `settingsPageThresholdsAndMqttDisplay`
  - `mainWindowNavigation`
  - `mainWindowDeviceUpdatesAndSimulation`
- 说明：输出含 2 条 Windows QPA `setGeometry` `QWARN`（系统边框导致对话框/页面定位调整），不影响测试结果。`offscreen` 平台插件在模态 `QMessageBox` 的 `showEvent` 处崩溃，因此测试与截图均使用默认 Windows QPA；这是对测试环境的明确要求，不是隐藏失败。

### 5.3 既有 MQTT 单元测试回归

- 无 Broker：`Totals: 86 passed, 0 failed, 1 skipped, 0 blacklisted, 3ms`；`clientBrokerIntegration` 因未设置 `PLANTCARE_TEST_HOST/PORT` 跳过。证据 `mqtt-unit-tests-no-broker.txt`。
- 带 Broker：临时容器 `plantcare-ui-unit-mosquitto-test` 映射 `127.0.0.1:18884`，设置 `PLANTCARE_TEST_HOST=127.0.0.1`、`PLANTCARE_TEST_PORT=18884` 后运行；`Totals: 87 passed, 0 failed, 0 skipped, 0 blacklisted, 397ms`。证据 `mqtt-unit-tests-with-broker.txt`；容器日志 `broker-unit-tests.log`，容器已清理。
- 覆盖 P1-R 既有协议/设备状态测试（硬件/模拟字段语义、旧 `humidity` 拒绝、硬件携带 `soil_moisture` 拒绝、字段独立、心跳超时、旧序号过滤等）。

### 5.4 真实进程 MQTT 集成回归

- 运行：设置 `PLANTCARE_INTEGRATION_ART=A:/QtCourse/PlantCare/docs/experiments/ui-test-artifacts`、`PLANTCARE_INTEGRATION_SHOT=ui-home-mqtt.png`、`PLANTCARE_INTEGRATION_CONTAINER=plantcare-ui-mosquitto-test` 后执行 `python desktop/tests/integration/run_integration.py`。
- 结果：`TOTAL=37 PASS=37 FAIL=0`。证据 `integration-summary.txt`、`integration-run.log`。
- 会话 1（消息收发与 UI）：连接本地 Broker、5 个 Topic 订阅、硬件 `PLANT_HW_001` 无 `soil_moisture` 被接受、模拟 `PLANT_SIM_001` 四字段被接受、10 条非法消息被拒绝（含旧 `humidity`、非法 `air_humidity`/`soil_moisture` 类型、硬件携带 `soil_moisture`）、旧序号忽略且不覆盖状态、UI 进程正常退出并生成截图 `ui-home-mqtt.png`（1280×840，85,662 bytes）、stdout 捕获（0 字节，日志以 `--log-file` 为准）。
- 会话 2（断线与恢复）：初始连接与 5 订阅、断线前 heartbeat、停止 Broker 后检测到连接异常、Broker 宕机期间记录重新连接/失败、重启 Broker 后显示重连成功、重新订阅 5 个 Topic、恢复接收 `PLANT_AFTER_RECONNECT_001` 遥测。
- 证据未写入 `p1r-test-artifacts/`；原 P1-R 证据保持原样。

### 5.5 页面截图与视觉检查

- 通过 `--page` 与 `--window-size` 使用默认 Windows QPA 抓取六个页面：
  - 默认 1280×840：`screenshots/home.png`、`environment.png`、`irrigation.png`、`devices.png`、`plants.png`、`settings.png`。
  - 最小 1120×720：对应 `*-min.png`。
  - 另有一张真实进程 MQTT 联调截图 `ui-home-mqtt.png`（1280×840），展示 2 台在线设备、实际硬件来源与模拟数据标识。
- 逐页检查 12 张页面截图与联调截图：默认尺寸下首页无垂直滚动条，内容无重叠/截断；1120×720 下首页等较长页面可垂直滚动访问底部内容；设备管理表在最小宽度下通过横向滚动查看完整 11 列。固定 UI 文案为简体中文，协议遥测/告警内容保留原文。

## 6. 开发过程中发现并修复的问题

1. **在线设备数与状态颜色错误**：测试发现 `displayutils.h`、`mainwindow.cpp`、`homepage.cpp`、`devicepage.cpp` 中以 `QLatin1String("在线")` 等比较中文状态字符串，在 Qt 5.15 下与包含中文的 `QString` 比较失败，导致在线数恒为 0、颜色判断错误。已全部改用 `QStringLiteral` 并补充测试断言。
2. **设备管理 11 列表头被截断**：默认窗口宽度下等宽拉伸导致列宽不足、表头显示省略号。已调整表格字号为 12 px、改为交互列宽并设置显式列宽（总和适配默认内容区），最小宽度下保留横向滚动条。
3. **最小高度 720 下首页底部内容被裁切**：页面无滚动容器导致告警/灌溉记录底部不可见。已为六页面增加独立垂直 `QScrollArea`，并收紧首页边距与表格高度限制、为底部卡片增加伸缩项；复测 1280×840 首页无滚动条，1120×720 可滚动。
4. **QScrollArea 包装后首页在默认窗口出现滚动条**：通过测量实际布局尺寸，将首页边距/间距从 24/14/20 收紧为 24/12/12、卡片内边距与表格高度上限收紧，并调整底部卡片布局；最终默认尺寸下首页 `viewport` 高度 776、页面高度 776、无垂直滚动条。
5. **环境趋势标题切换冗余**：`EnvironmentPage::updateTrend` 原先在逐条记录循环内重复设置标题/单位，已移出循环，仅按当前下拉指标设置一次，行为不变。
6. **offscreen 测试崩溃**：`app_tests` 在 `QT_QPA_PLATFORM=offscreen` 下执行模态删除确认时崩溃；按 Windows QPA 运行后全部通过，并在 README/测试报告明确记录测试环境要求。

## 7. 当前阶段未完成事项与原因

| 未完成项 | 原因 / 说明 |
|---|---|
| SQLite 持久化、历史数据查询 | 任务明确不在本阶段范围；植物档案、阈值、环境记录、告警和灌溉记录仅存当前会话内存，界面已标注 |
| 完整 MQTT 灌溉控制闭环、命令下发、ACK 关联与超时 | 任务明确不在本阶段范围；智能灌溉页仅提供本地模拟记录，不发布 MQTT 命令 |
| 自动灌溉逻辑、真实水泵控制 | 任务明确不在本阶段范围；后续自动判断只能使用 `soil_moisture`，不得使用 `air_humidity` |
| 真实 BearPi-HM Nano2 + E53-IA1 固件、接线、烧录与真机联调 | 硬件联调不在本阶段范围；当前无真实土壤湿度传感器，`soil_moisture` 仅模拟数据 |
| 正式模拟器、云端/移动端、告警中心与更丰富图表 | 不在本阶段范围；趋势图为自绘、记录上限 500 条，仅会话内存 |
| 高 DPI / 触摸适配、人工鼠标交互与可访问性专项测试 | 本阶段以自动化测试与截图检查为主；最小宽度下设备表需横向滚动 |

## 8. 证据索引（`docs/experiments/ui-test-artifacts/`）

- `app-tests.txt`：`app_tests` 10 项通过输出。
- `mqtt-unit-tests-no-broker.txt`、`mqtt-unit-tests-with-broker.txt`：既有 MQTT 单元测试 86/87 项结果。
- `integration-summary.txt`、`integration-run.log`、`ui-messaging.log`、`ui-reconnect.log`、`publisher-*.log`、`broker*.log`、`broker-test.conf`：真实进程集成回归 37 项证据与日志。
- `ui-home-mqtt.png`：真实进程 MQTT 联调首页截图（1280×840）。
- `screenshots/`：六页面默认与最小尺寸截图共 12 张。
- `compile-logs/`：应用、`app_tests`、单元测试、测试发布器的 qmake/make 最终复检日志及最近一次增量构建日志。

## 9. Git 状态与保护要求

- 仓库：`A:\QtCourse`；分支：`plantcare`（跟踪 `origin/plantcare`）；HEAD：`64634d362c45378b435c5c66f53a5b602039aea0`。
- 本轮**未执行** `git add`、`git commit`、`git push`、分支切换/创建/合并、历史修改或清理工作区；全部改动保留为未提交/未跟踪状态。
- 预期工作区状态：
  - 已跟踪修改：`PlantCare/README.md`、`PlantCare/desktop/PlantCare.pro`、`PlantCare/desktop/main.cpp`、`PlantCare/desktop/tests/integration/run_integration.py`、`PlantCare/desktop/ui/mainwindow.h`、`PlantCare/desktop/ui/mainwindow.cpp`、`PlantCare/docs/test-report.md`。
  - 新增未跟踪：`PlantCare/desktop/models/` 下 6 个植物/阈值文件、`PlantCare/desktop/ui/` 下 15 个页面/工具文件、`PlantCare/desktop/tests/app_tests/` 2 个测试文件、`PlantCare/docs/experiments/desktop-ui-report.md`、`PlantCare/docs/experiments/ui-test-artifacts/`。
  - 另有 4 个前序遗留空 stdout 日志（`p1-test-artifacts/`、`p1r-test-artifacts/` 各 2 个），未删除或覆盖。
- 历史证据与历史报告未被本阶段覆盖；工作区中的 `p1-test-artifacts/`、`p1r-test-artifacts/` 保持原有内容。
- 若后续获得明确授权提交，建议提交信息按实际工作描述（不带迭代编号前缀），例如：`feat(desktop): 实现主界面、植物档案与养护阈值配置`；提交前需先确认是否连同文档/证据与 4 个遗留空日志一起纳入，或仅暂存源码与文档。
