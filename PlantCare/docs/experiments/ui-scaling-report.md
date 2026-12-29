# PlantCare 界面自适应与文案精简验证报告

- 日期：2026-12-29
- 范围：桌面端 UI 高 DPI 自适应、统一视觉缩放、默认最大化、冗余文案清理
- 应用版本：`0.5.0`（功能与 schema v3 不变）
- 分支 / 起点 HEAD：`plantcare` / `1d6c567`
- 证据目录：`docs/experiments/ui-scale-test-artifacts/`

## 1. 用户确认的需求

1. 界面字体/控件整体偏小，需要可自适应的界面：采用 **高 DPI + 动态缩放**（方案 A），默认缩放系数 **1.25**；
2. 未指定 `--window-size` 时窗口默认 **最大化**；
3. 删除界面中无意义的说明性/重复文字，整体效果“大气、整洁”；
4. **页面副标题与侧栏副标题保留**，其余清理项按清单执行；
5. 保持原有白/浅绿/自然绿风格、简体中文与六个页面顺序不变。

## 2. 实现内容

### 2.1 高 DPI 与默认窗口行为（`desktop/main.cpp`）

- 在创建 `QApplication` 之前启用：
  - `Qt::AA_EnableHighDpiScaling`
  - `Qt::AA_UseHighDpiPixmaps`
  - `QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough)`
- 新增 `--ui-scale <factor>` 选项：允许范围 `0.75..2.5`，默认 `1.25`；`1.0` 可恢复旧基准尺寸；非法值退出码 2；
- 未指定 `--window-size` 时调用 `showMaximized()`；显式指定 `--window-size` 时保持指定尺寸并普通显示（兼容布局检查/测试）。

### 2.2 统一缩放工具（`desktop/ui/uiscale.h/.cpp`）

- `UiScale::factor()` / `setFactor(double)` / `reset()`；
- `UiScale::px(int)` / `px(double)`：按系数四舍五入缩放像素值；
- `UiScale::scaleStyleSheet(QString)`：将 QSS 中所有 `Npx` 数值按系数缩放；
- 可执行程序在构造 `MainWindow` 前设置默认系数 1.25；单元/UI 测试直接构造窗口时基线为 1.0，保持原有固定尺寸断言可验证。

### 2.3 窗口与页面尺寸缩放

- `MainWindow`：QSS 统一经 `UiScale::scaleStyleSheet` 缩放；侧栏宽 200→250、顶栏高 64→80、导航按钮最小高 42→53、侧栏边距/间距、顶部状态胶囊边距与状态点尺寸同步缩放；
- 默认窗口尺寸 1280×840→1600×1050；最小尺寸 1120×720→1400×900，并限制不超过主屏可用区域，避免小屏/高缩放下窗口无法显示；
- 六个页面、植物编辑对话框的 `setContentsMargins`、`setSpacing`、`addSpacing`、`setMinimum/Maximum/FixedWidth/Height`、`setFixedSize`、`setColumnWidth`、`setDefaultSectionSize`、`setMinimumSectionSize`、`setMinimumSize`、表格字体像素与日志等宽字体字号均按 `UiScale::px()` 缩放；
- 环境趋势图坐标区域、内边距与 `sizeHint` 同步缩放；
- 表格自适应优化：
  - 设备表、首页设备表/近期告警表/灌溉记录表、环境记录表、灌溉记录表使用 `Stretch` + 关键列 `ResizeToContents`（时间/设备 ID/命令 ID/来源等），避免放大后关键列被截断；
  - 设备类型显示精简为“真实硬件”“模拟设备”，设备表表头“最近消息（UTC）/最近心跳（UTC）”精简为“最近消息/最近心跳”（UTC 语义在数据与文档中保持）。

### 2.4 文案清理清单

保留：**侧栏副标题“植物养护与自动灌溉”与六个页面副标题**、设备/数据来源标记、在线/离线/MQTT 状态、告警与灌溉状态、错误/失败/超时原因、确认对话框。

删除/精简：

| 位置 | 处理 |
|---|---|
| 全局框架 | 删除顶栏重复的 `PlantCare`；删除侧栏底部“本地 SQLite 持久化 / 植物档案 · 养护阈值 · 遥测历史 · 灌溉记录” |
| 首页 | 删除绿色“系统概况”长横幅 `homeOverviewLabel`；植物卡脚注改为“暂无档案/已登记”；在线设备脚注改为“等待设备接入/共 N 台”；土壤湿度来源统一为“模拟数据 · 设备 ID”，缺失为“等待遥测数据”；灌溉空态改为“暂无灌溉记录” |
| 智能灌溉 | 删除页顶黄色“当前能力……”长提示条；土壤湿度说明改为“等待遥测数据/模拟数据 · 设备ID”；缺水告警初始提示改为“等待评估”；自动灌溉复选框改为“启用自动灌溉”；自动策略配置改为一行参数摘要（保留“单次自动时长/单次最大/冷却/仅使用 soil_moisture”）；当前设备后缀精简为“模拟设备 simulation · 在线”；记录标题改为“灌溉执行记录”；写入/加载状态改为简短提示；空态只保留“暂无灌溉执行记录”；来源列只显示 `simulation` |
| 环境监测 | 删除趋势说明长句；记录区标题改为“数据记录”，数量改为“共 N 条”；空态改为“暂无遥测历史记录/本页暂无记录”；趋势图空态改为“暂无历史数据”；查询成功状态去掉“历史记录不会自动清理”；土壤湿度来源统一为“模拟数据 · 设备ID/等待遥测数据” |
| 设备管理 | 删除表格下方两段说明（通信信息说明、数据来源说明）；设备类型改为短标签；保留表头 tooltip 说明 |
| 植物管理 / 编辑对话框 | 保留页面副标题；删除编辑对话框顶部填写说明 |
| 系统设置 | 保留页面副标题；删除阈值标题旁的长说明（保留保存状态提示） |

### 2.5 测试与适配调整

- `app_tests` 新增 `uiScaleAdjustsLayoutMetrics`（缩放工具函数、QSS 缩放、1.25 下侧栏 250 px/顶栏 80 px/导航最小高 53 px、QSS 16px 字体、已删除标签不存在、副标题保留），并通过 `cleanup()` 在每个测试后恢复 1.0；
- 更新既有断言：不再存在 `topBrand`、`homeOverviewLabel`、`homePlantSource` 旧长文案；设备类型短标签；首页土壤来源短文案；
- 测试证据输出目录为新的 `docs/experiments/ui-scale-test-artifacts/`，不覆盖 P0–P6 历史证据目录；集成测试通过环境变量使用临时容器 `plantcare-uiscale-mosquitto-test`（端口 18885）与临时 SQLite。

## 3. 测试与结果

| 项目 | 结果 | 证据（`docs/experiments/ui-scale-test-artifacts/`） |
|---|---|---|
| `PlantCare.exe` release 强制全量重建（`-B`） | 退出码 0；**0 error / 0 warning**；`PlantCare.exe` 815,616 bytes | `release-build-app-qmake.log`、`release-build-app.log` |
| 模拟设备 / 测试发布器 / 四个测试程序重建 | 全部退出码 0；**0 error / 0 warning** | `release-build-*.log` |
| `app_tests`（14 功能槽 + 生命周期，含新增缩放槽） | **16 passed, 0 failed, 0 skipped**（8116 ms） | `app-tests.txt` |
| `db_tests` | **15 passed, 0 failed, 0 skipped**（224 ms） | `db-tests.txt` |
| `irrigation_tests` | **20 passed, 0 failed, 0 skipped**（8189 ms） | `irrigation-tests.txt` |
| MQTT 单元测试（无 Broker） | **86 passed, 0 failed, 1 skipped**（3 ms） | `mqtt-unit-tests-no-broker.txt` |
| MQTT 单元测试（临时 Broker 18884） | **87 passed, 0 failed, 0 skipped**（372 ms） | `mqtt-unit-tests-with-broker.txt`、`broker-unit-tests.log` |
| 真实进程集成（临时 Broker 18885 + 临时 SQLite，最大化 + 1.25 缩放） | **TOTAL=86 PASS=86 FAIL=0** | `integration-summary.txt`、`integration-console.txt` |
| 真实进程截图（最大化 + 1.25 缩放） | `ui-scale-mainwindow.png`（2880×1480，167,872 bytes）、`sqlite-irrigation-manual.png`、`sqlite-irrigation-stop.png`、`sqlite-irrigation-auto.png`、`sqlite-irrigation-restart.png` | `*.png` |

补充说明：

- 本机屏幕为高 DPI（截图像素 2880×1480，最大化逻辑尺寸约 1440×740）；在 1.25 缩放系数下界面字体/控件明显增大，且窗口自动占满可用桌面并保留垂直滚动区；
- 真实进程集成 86 项全部通过，包含 schema v3、告警持久化、重启恢复、手动/自动灌溉闭环回归；
- 全部自动化测试使用临时数据库/临时 Broker，未打开或修改正式用户数据库；正式目录 `C:\Users\郭\AppData\Roaming\PlantCare` 为本轮开始前的既存手工运行数据（mtime 2026-12-29 09:18），本轮未写入；
- 临时容器 `plantcare-uiscale-unit-mosquitto-test`、`plantcare-uiscale-mosquitto-test` 已移除，未触碰 1883 端口或其他项目容器。

## 4. 已知限制

- 未在 100%/125%/150%/200% 多种 Windows 系统缩放下逐一人工切换验证；本轮实测为本机当前高 DPI 环境（最大化 + `--ui-scale 1.25`），并保留 `--ui-scale` 供不同屏幕调整；
- 页面较长内容在较小高度下依赖垂直滚动区显示（原有设计保持）；
- 缺水告警/自动策略状态文本中必要的功能性说明（如“仅模拟土壤湿度”）保留，以便用户判断安全边界；
- P5 实物接入仍按用户确认暂缓；P7/P8/P9 尚未开始。

## 5. 修改文件

新增：

- `desktop/ui/uiscale.h`、`desktop/ui/uiscale.cpp`
- `docs/experiments/ui-scaling-report.md`
- `docs/experiments/ui-scale-test-artifacts/`（本轮构建/测试/集成/截图证据）

修改：

- `desktop/main.cpp`（高 DPI、`--ui-scale`、默认最大化）
- `desktop/ui/mainwindow.cpp`（缩放、移除顶栏重复品牌与侧栏底部文字）
- `desktop/ui/homepage.cpp` / `.h`（移除系统概况横幅、精简文案、表格列宽策略）
- `desktop/ui/irrigationpage.cpp`（移除黄色提示条、精简文案与表格列宽策略）
- `desktop/ui/environmentpage.cpp`（移除趋势说明、精简文案、图表缩放与表格列宽策略）
- `desktop/ui/devicepage.cpp`（移除说明段落、短标签、自适应列宽）
- `desktop/ui/planteditordialog.cpp`、`desktop/ui/plantpage.cpp`（移除说明、缩放）
- `desktop/ui/settingspage.cpp`（移除阈值长说明、缩放）
- `desktop/ui/displayutils.h`（设备来源短标签）
- `desktop/PlantCare.pro`、`desktop/tests/app_tests/app_tests.pro`（加入 `uiscale`）
- `desktop/tests/app_tests/tst_app.cpp`（新增缩放测试、更新文案断言）
- `README.md`、`docs/test-report.md`、`docs/ai-usage.md`
