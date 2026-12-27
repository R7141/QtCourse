# PlantCare P0-B 阶段报告：Qt MQTT 环境部署与 Git 归属处理

| 项目 | 内容 |
|---|---|
| 项目名称 | PlantCare |
| 阶段 | P0-B：Qt MQTT 环境部署与 Git 归属处理 |
| 报告日期 | 2026-12-27 |
| 正式工作区 | `A:\QtCourse\PlantCare` |
| 父级 Git 仓库 | `A:\QtCourse` |
| 采用的 Qt MQTT 方案 | 方案 A：获取与 Qt 5.15.2 匹配的官方源码，用现有 Qt 5.15.2 + MinGW 8.1.0 64-bit Kit 自行构建并安装 |
| 测试 Broker | 临时 `eclipse-mosquitto:2` 容器（`127.0.0.1:18883`，验证后已删除） |
| **P0-B 最终状态** | **`P0_B_READY`** |

---

## 0. 结论摘要

1. **Qt MQTT 5.15.2 已部署成功**：
   - 源码：Qt 官方 Git `https://code.qt.io/qt/qtmqtt.git` 的 `5.15.2` 分支，commit `cade213f562049400da81e60762400df68d7c56b`（tag `v5.15.2`，2020-10-27，`Add changes file for Qt 5.15.2`）。
   - 使用 `A:\QT\5.15.2\mingw81_64\bin\qmake.exe`（Qt 5.15.2）与 `A:\QT\Tools\mingw810_64\bin\g++.exe`（MinGW-W64 8.1.0 64-bit）构建，**0 条编译警告**；`mingw32-make install` 退出码 0。
   - 已安装到现有 Qt 5.15.2 MinGW 前缀 `A:\QT\5.15.2\mingw81_64`（**共新增 46 个文件，约 11 MB**）；`Qt5Core`、`Qt5Network`、`qconfig.pri`、`qt_lib_core.pri` 等既有核心文件的 SHA-256 安装前后完全一致，未被覆盖。
2. **最小程序实测通过**：
   - 独立探针 `A:\QtCourse\PlantCare\docs\experiments\qt-mqtt-probe\` 使用 `QT += mqtt` 配置成功，`#include <QMqttClient>` 编译、链接成功，生成 `qt-mqtt-probe.exe`（导入 `Qt5Mqtt.dll`）。
   - 删除 Qt MQTT 临时源码/构建目录后重新 qmake + make，再次构建成功，证明已安装模块自包含可用。
   - 对临时 Mosquitto 完成实际测试：**连接 → QoS 1 订阅 → QoS 1 发布 → 接收并解析 JSON → 断开并检查状态变化**，14 项检查全部 `PASS`，`SUMMARY PASS failures=0`，退出码 0；Broker 日志记录到该 Client ID 的连接与断开。
3. **Git 归属确认**：
   - `A:\QtCourse` 是 PlantCare 唯一 Git 仓库（`main`，HEAD `9a6f3b2`，跟踪 `origin/main`）；PlantCare 内**没有** `.git`、没有嵌套仓库、没有子模块。
   - **未执行任何 Git 写操作**（无 `add/commit/push/merge/reset/checkout/clean`，未改远程、未切分支）；父仓库 `.gitignore` 未修改。
   - 既有 `.gitignore` 没有忽略 PlantCare；仅其既有通用 `build/` 规则（第 32 行）忽略了探针的构建产物目录 `qt-mqtt-probe/build/`，符合预期。
4. **合规**：未修改 PurrWatch 或 Nano2 固件，未连接/操作 E53-IA1 实物，未开始任何植物管理 UI、灌溉业务或正式模拟器开发；未修改系统 PATH 或全局环境变量。
5. **非阻塞说明**（不影响 `P0_B_READY`）：
   - Qt Creator GUI 未重新打开做界面级确认；已通过该 Kit 注册的同一 qmake、已安装的 `mkspecs/modules/qt_lib_mqtt.pri` 与探针成功配置/编译/运行完成等价验证。
   - 构建过程因本机 MSYS Perl 版 `syncqt.pl` 在盘符路径下生成转发头路径异常，采用了 `syncqt.pl -copy` 生成实体头文件的处理；已完整记录并保留日志，最终安装模块与临时源码目录无关。
   - 测试 Broker 为临时容器（匿名、仅绑定 `127.0.0.1:18883`），验证后已停止并移除；PlantCare 自己的持久 Broker 配置留待 P1 在 `broker/` 建立。

---

## 1. Qt 环境检查结果（部署前只读检查）

### 1.1 安装与工具链

| 检查项 | 结果 | 依据 |
|---|---|---|
| Qt 安装根 | `A:\QT`（含 `5.15.2`、`Tools`、`Docs`、`Examples`、`MaintenanceTool.exe` 等） | `ls A:\QT` |
| Qt 前缀 / 版本 | `A:\QT\5.15.2\mingw81_64`；Qt **5.15.2** | `qmake -v`：`Using Qt version 5.15.2 in A:/QT/5.15.2/mingw81_64/lib`；`qmake -query QT_VERSION` |
| qmake | QMake 3.1，`A:\QT\5.15.2\mingw81_64\bin\qmake.exe` | `which -a qmake` 首个命中即此路径 |
| 编译器 | `A:\QT\Tools\mingw810_64\bin\g++.exe`、`gcc.exe`；`g++ (x86_64-posix-seh-rev0, Built by MinGW-W64 project) 8.1.0` | `g++ --version`；`which -a g++` 首个为 Qt 自带 MinGW |
| make | `A:\QT\Tools\mingw810_64\bin\mingw32-make.exe`，GNU Make 4.2.1 | `mingw32-make --version` |
| 辅助工具 | `/usr/bin/perl`（MSYS/Cygwin Perl 5.42.2）；`A:\QT\5.15.2\mingw81_64\bin\syncqt.pl`、`moc.exe` 存在；QtCore/QtNetwork 私有头文件目录存在 | `which perl`、`ls` |
| Qt Creator | 20.0.1（沿用 P0 检查结果；本轮未启动 GUI） | 文件版本信息与 `qtversion.xml`/`profiles.xml` |
| Kit 配置 | `C:\Users\郭\AppData\Roaming\QtProject\qtcreator\qtversion.xml`：`QMakePath=A:/QT/5.15.2/mingw81_64/bin/qmake.exe`；`profiles.xml`：默认 Kit `qt.qt5.5152.win64_mingw81_kit`，QtInformation `SDK.qt.qt5.5152.win64_mingw81`，C/C++ 工具链 `ProjectExplorer.ToolChain.Mingw:qt.tools.win64_mingw810.gcc/g++` | 只读配置文件 |
| 已有组件结构 | `bin/`（Qt5Core.dll、Qt5Network.dll、Qt5Sql.dll、Qt5Widgets.dll、qmake、moc 等）、`include/`、`lib/`、`mkspecs/modules/`、`plugins/`、`lib/cmake/`、`lib/pkgconfig/` | `ls`/`find` |
| Qt 架构/构建类型 | `QT_ARCH = x86_64`，`QT_BUILD_ABI = x86_64-little_endian-lp64`；**release-only**（无 `Qt5Cored.dll`、`Qt5Networkd.dll`、`libQt5Cored.a`） | `mkspecs/qconfig.pri`；`ls bin/Qt5Cored.dll` 不存在 |
| Qt Charts | 仍缺失（`QT += charts` 失败，P0 已记录）；本阶段未处理 | 沿用 P0 探针结果；目录无 `include/QtCharts` |

### 1.2 其他 Qt MQTT 版本 / 残留模块检查

| 检查项 | 结果 |
|---|---|
| `include/QtMqtt` | 安装前不存在 |
| `lib/libQt5Mqtt.a`、`lib/libQt5Mqttd.a` | 安装前均不存在 |
| `bin/Qt5Mqtt.dll`、`bin/Qt5Mqttd.dll` | 安装前均不存在 |
| `mkspecs/modules/qt_lib_mqtt*.pri`（release/debug/private） | 安装前均不存在 |
| `find A:\QT -maxdepth 5 -iname "*mqtt*"` | 安装前无任何命中 |
| 其他 Qt 安装 | `C:\Qt` 不存在；PATH 与常见目录中未发现其他 qmake；`QtCreator.ini` 的 `LastMaxQtVersion=6.12.1` 只是历史设置项，本机无 Qt 6 安装 |
| 与 Kit 不匹配的 Qt MQTT 库（Qt6 / MSVC / 其他 ABI） | 未发现任何既有 MQTT 库；本次构建全部使用 Qt 5.15.2 MinGW 64-bit 工具链，无混用 |

### 1.3 权限、可写性与磁盘

| 检查项 | 结果 |
|---|---|
| Qt 目录可写性 | `A:\QT\5.15.2\mingw81_64` 下创建并立即删除临时探测目录成功 → `QT_DIR_WRITABLE=YES` |
| ACL | `icacls`：`Authenticated Users:(M)`、`Administrators:(F)`、`Users:(RX)`，当前用户可修改 |
| 磁盘剩余 | A 盘约 144 GB 可用（安装占用约 11 MB） |

### 1.4 环境变量与 PATH 冲突检查

- 当前进程环境变量中**没有** `QT*`、`QTDIR`、`QMAKESPEC`、`MINGW*` 相关变量（仅 `MSYSTEM=MINGW64`）；Windows Machine/User 级也没有 `QT|MINGW` 相关变量。
- `PATH` 中 `A:\QT\Tools\mingw810_64\bin` 在 `A:\QT\5.15.2\mingw81_64\bin` 之前；`which qmake` 指向 `A:/QT/5.15.2/mingw81_64/bin/qmake`，`which g++` 指向 `A:/QT/Tools/mingw810_64/bin/g++`。WinGet 的另一个 `g++/mingw32-make` 位于 PATH 更后位置，qmake 生成的 Makefile 明确使用 `A:/QT/Tools/mingw810_64/bin` 工具链，未发生冲突。
- 本轮**未修改** PATH、注册表或任何系统/用户环境变量。

### 1.5 安装前核心文件基线（用于验证未覆盖核心组件）

| 文件（相对 `A:\QT\5.15.2\mingw81_64`） | 安装前 SHA-256 |
|---|---|
| `mkspecs/qconfig.pri` | `471267e3ee7689ee2f5e8e349fecb2b77ff374cc9f93c20550f151c82680a02e` |
| `bin/Qt5Core.dll` | `858abb9ddcb3cd4fa15c01d3cd64ff4371a79516b02bc3df20590a82161fba55` |
| `bin/Qt5Network.dll` | `7660849b5647d0cd1c893fd0f977474df7b968bfae17cec79dbc77359f4e01f3` |
| `lib/libQt5Core.a` | `15bb7694c1713ebfd8e07f34ba90c5350ea63e143cbe588395b1c08b89705834` |
| `mkspecs/modules/qt_lib_core.pri` | `e836d4bdb79ed324bb22e5d9cbf61fcdbc56f136ce5d1785c310c4a0a63fa759` |

安装后重新计算上述 5 个文件 SHA-256，**全部与基线逐字节一致**；`qmake -query QT_VERSION/QT_INSTALL_PREFIX` 仍为 `5.15.2` / `A:/QT/5.15.2/mingw81_64`。

### 1.6 推荐路径（检查结论）

采用**方案 A：官方 qtmqtt 5.15.2 源码 + 现有 Qt 5.15.2 MinGW 64-bit Kit 构建并安装到当前 Qt 前缀**。理由：版本与模块版本精确对应（`MODULE_VERSION = 5.15.2`）；无需升级/重装 Qt 或更换编译器；与 Qt Creator 已注册 Kit 的 qmake 完全一致；安装只新增 QtMqtt 自身文件。

---

## 2. Qt MQTT 源码版本及来源

| 项目 | 内容 |
|---|---|
| 官方仓库 | `https://code.qt.io/qt/qtmqtt.git`（Qt 官方 Git） |
| 获取方式 | `git clone --depth 1 --branch 5.15.2 https://code.qt.io/qt/qtmqtt.git`（网络检查时 GitHub 连接超时/重置；`download.qt.io/.../submodules/qtmqtt-5.15.2.tar.*` 返回 404；`code.qt.io` 可访问且 `git ls-remote` 确认 `refs/heads/5.15.2`） |
| 分支 | `5.15.2`（跟踪 `origin/5.15.2`） |
| Commit | `cade213f562049400da81e60762400df68d7c56b`（`git ls-remote` 远端 `refs/heads/5.15.2` 同为该 SHA） |
| Tag | `v5.15.2`（`git describe --tags --exact-match HEAD` → `v5.15.2`） |
| Commit 日期 / 标题 | 2020-10-27 11:48:27 +0200 / `Add changes file for Qt 5.15.2` |
| 模块版本声明 | `.qmake.conf`：`MODULE_VERSION = 5.15.2`；`dist/changes-5.15.2` 说明“Qt 5.15.2 is a bug-fix release” |
| 运行时版本宏 | 安装后 `include/QtMqtt/qtmqttversion.h`：`QTMQTT_VERSION_STR "5.15.2"`、`QTMQTT_VERSION 0x050F02` |
| 源码结构 | `src/mqtt/`（16 个 `.cpp` 参与编译；qmake `TARGET = QtMqtt`，`QT = core network`，依赖 `core-private` 私有头） |
| 许可证 | 仓库含 `LICENSE.GPL3`、`LICENSE.GPL3-EXCEPT`；Qt MQTT 5.15 为 GPLv3/GPLv3 例外与商业双授权，课程/分发使用需遵守对应条款 |
| 本地源码处理 | 源码与构建目录放在被忽略的 `PlantCare/docs/experiments/qt-mqtt-probe/build/` 临时目录，安装完成后**已删除**；未复制进正式工程源码，也未提交 Git |

> 说明：未使用 Qt Maintenance Tool 安装附加组件（未验证当前在线源是否提供 Qt MQTT），而是按任务书授权的“与当前 Qt 版本匹配的 Qt MQTT 源码构建”。

---

## 3. 编译器与 Kit 匹配情况

| 匹配项 | 实际情况 | 结论 |
|---|---|---|
| Qt 版本 | 构建用 qmake = `A:\QT\5.15.2\mingw81_64\bin\qmake.exe`，报告 Qt 5.15.2；qtmqtt 源码 `MODULE_VERSION = 5.15.2` | 匹配 |
| 编译器 | `A:/QT/Tools/mingw810_64/bin/g++.exe`（MinGW-W64 8.1.0，`x86_64-posix-seh-rev0`） | 匹配 |
| qmake mkspec | `A:/QT/5.15.2/mingw81_64/mkspecs/win32-g++`（编译命令行中可见） | 匹配 |
| 目标 ABI | x86_64 MinGW 64-bit（`QT_ARCH = x86_64`，`QT_BUILD_ABI = x86_64-little_endian-lp64`） | 匹配 |
| QtMqtt 构建类型 | Release（Qt 安装本身为 release-only，无 debug DLL/静态库） | 一致 |
| 依赖库链接 | 编译命令行链接 `A:/QT/5.15.2/mingw81_64/lib/libQt5Network.a`、`libQt5Core.a`；`Qt5Mqtt.dll` 的 PE 导入表仅包含 `Qt5Core.dll`、`Qt5Network.dll`、`KERNEL32.dll`、`msvcrt.dll`、`libstdc++-6.dll` | 只依赖匹配的 Qt 5.15.2 MinGW 库，无 MSVC/Qt6 混用 |
| Qt Creator Kit | 该 Kit 的 `QMakePath` 指向同一 `A:/QT/5.15.2/mingw81_64/bin/qmake.exe` | 匹配 |

**明确排除**：未安装/使用 Qt 6 MQTT；未使用 MSVC 编译产物；未混用其他 Qt 版本或 ABI；未修改现有编译器/Kit。

---

## 4. 构建参数与过程

### 4.1 最终构建命令

在临时目录 `PlantCare/docs/experiments/qt-mqtt-probe/build/qtmqtt-src`（官方源码 commit `cade213f…` 的副本，位于父仓库 `.gitignore` 的 `build/` 忽略范围）执行：

```bash
# 1) 生成模块 Makefile（src/mqtt）与模块 pri；QTMQTT_BUILD_PARTS=libs 表示只构建库
"A:/QT/5.15.2/mingw81_64/bin/qmake.exe" qtmqtt.pro -r "QTMQTT_BUILD_PARTS=libs"

# 2) 重新生成同步头文件（使用实体拷贝，避开 MSYS Perl 的盘符相对路径问题）
perl "A:/QT/5.15.2/mingw81_64/bin/syncqt.pl" -copy -module QtMqtt -version 5.15.2 -outdir . -builddir . .

# 3) 编译（Release）并安装到当前 Qt 前缀
cd src/mqtt
PATH="/a/QT/5.15.2/mingw81_64/bin:/a/QT/Tools/mingw810_64/bin:$PATH" mingw32-make -j4
PATH="/a/QT/5.15.2/mingw81_64/bin:/a/QT/Tools/mingw810_64/bin:$PATH" mingw32-make install
```

实际结果：`mingw32-make -j4` 退出码 `0`，编译日志中 `warning:` 计数为 `0`；`mingw32-make install` 退出码 `0`。编译共 16 个编译单元（`.cpp` + moc 生成文件），最终产物 `lib/Qt5Mqtt.dll`（278,531 bytes）与导入库 `lib/libQt5Mqtt.a`（244,452 bytes）。

### 4.2 关键编译参数（日志摘录）

- 编译器：`g++`（MinGW 8.1.0）
- 优化/调试：`-O2 -g`
- 语言标准：`-std=c++1z`（模块 `.qmake.conf` 有 `CONFIG += warning_clean`，`mqtt.pro` 有 `CONFIG += c++11`，Qt 5.15 qmake 默认使用 C++17 兼容模式）
- 异常：`-fno-exceptions`（Qt 默认，qtmqtt 模块自身不使用异常）
- 警告选项：`-Wall -Wextra -Wextra -Wvla -Wdate-time -Wshift-overflow=2 -Wduplicated-cond -Wno-stringop-overflow`（无警告输出）
- 宏：`-DQT_BUILD_MQTT_LIB -DQT_BUILDING_QT -DQT_NO_DEBUG -DQT_NETWORK_LIB -DQT_CORE_LIB` 等
- 头文件路径：`A:/QT/5.15.2/mingw81_64/include`、`include/QtNetwork`、`include/QtCore`、`include/QtCore/5.15.2/QtCore`（私有头）
- 链接：`libQt5Mqtt.a` 依赖 `A:/QT/5.15.2/mingw81_64/lib/libQt5Network.a`、`libQt5Core.a`；`mingw32-make install` 通过 Qt 的 `qinstall` 安装
- 安装时未构建/安装 examples、tests、文档；未生成 debug 版 QtMqtt 库（与 release-only Qt 前缀一致）

### 4.3 构建过程问题与处理（如实记录）

1. **第一次影子构建失败**：在中文用户名临时目录中，qmake 无法正确传递含非 ASCII 的路径（`C:\Users\郭\...` 被替换为 `?`）；改用纯 ASCII 的 `A:\QtCourse\PlantCare\docs\experiments\qt-mqtt-probe\build` 后 qmake 正常。随后发现本机 MSYS/Cygwin Perl 的 `syncqt.pl` 生成的转发头文件（如 `include/QtMqtt/qmqttclient.h`）指向错误路径（形如 `../../../../../../../../../../a/QtCourse/...`），导致编译找不到头文件；这是**构建环境/工具路径问题，不是源码版本不兼容**。
2. **最终处理**：改为源码目录内构建；`qmake qtmqtt.pro -r "QTMQTT_BUILD_PARTS=libs"` 在读取 examples 时仍按 Qt 规则报错退出（`You cannot build examples inside the Qt source tree, except as part of a proper Qt build`，退出码 3），但此前的 `src/Makefile`、`src/mqtt/Makefile` 与模块 `.pri` 已正常生成；随后用 `syncqt.pl -copy` 将真实头文件复制进 `include/QtMqtt`（不再依赖错误的相对转发），在 `src/mqtt` 内 `mingw32-make -j4` 与 `mingw32-make install` 均成功。
3. **源码目录已清理后的复验**：删除临时 qtmqtt 源码/构建目录后，重新对探针工程执行 qmake 与 `mingw32-make -j4`，均成功（退出码 0），证明已安装模块不依赖临时源码目录。
4. **保留的构建/安装日志**（位于被忽略的探针构建目录，供复核）：
   - `docs/experiments/qt-mqtt-probe/build/logs/qmake_configure_insource.log`
   - `docs/experiments/qt-mqtt-probe/build/logs/syncqt_manual_copy.log`
   - `docs/experiments/qt-mqtt-probe/build/logs/build_qtmqtt.log`
   - `docs/experiments/qt-mqtt-probe/build/logs/install_qtmqtt.log`
   - 探针最终日志：`probe_qmake_final.log`、`probe_make_final.log`、`probe_run_final.log`、`mosquitto_broker.log`

---

## 5. 安装文件位置

安装前缀：`A:\QT\5.15.2\mingw81_64`。安装窗口（2026-12-27 14:35 之后）内新增文件共 **46 个**（约 11 MB），全部属于 QtMqtt 模块自身：

| 安装路径（相对 Qt 前缀） | 说明 | 大小 / 关键信息 |
|---|---|---|
| `bin/Qt5Mqtt.dll` | 运行时 DLL | 278,531 bytes；SHA-256 `6a8d5396d8a59dfdb74508f30fcd1bb7722cb3d968094fcde52329a9d876eff0` |
| `lib/libQt5Mqtt.a` | MinGW 导入库 | 244,452 bytes；SHA-256 `6ef3013a8aa02bdd79549d574a9c14a5f55e1d8d9b6ad4e80e99bc019e5f76cf` |
| `lib/Qt5Mqtt.dll.debug` | 分离调试符号（由 Qt 构建规则生成） | 10,828,821 bytes |
| `lib/Qt5Mqtt.prl` | qmake 模块元数据 | 1,179 bytes；`QMAKE_PRL_BUILD_DIR` 指向已删除的临时构建目录（仅元数据，不影响链接，已由清理后重新 qmake/make 验证） |
| `lib/pkgconfig/Qt5Mqtt.pc` | pkg-config 元数据 | 已安装，内容无临时路径 |
| `lib/cmake/Qt5Mqtt/Qt5MqttConfig.cmake`、`Qt5MqttConfigVersion.cmake` | CMake 配置 | 已安装，内容无临时路径 |
| `mkspecs/modules/qt_lib_mqtt.pri` | qmake 模块描述：`QT.mqtt.VERSION = 5.15.2`、`QT.mqtt.module = Qt5Mqtt`、`depends = core network`、`DEFINES = QT_MQTT_LIB` | 已验证无临时构建路径引用 |
| `mkspecs/modules/qt_lib_mqtt_private.pri` | 私有模块描述（QtMqtt 私有头路径） | 无临时构建路径引用 |
| `include/QtMqtt/`（共 37 个文件） | 公共头（`qmqttclient.h`、`qmqttmessage.h`、`qmqttsubscription.h`、`qmqtttopicname.h`、`qmqttglobal.h` 等 11 个）、生成头（`QMqttClient`、`QMqttSubscription`、`QtMqtt`、`QtMqttDepends`、`QtMqttVersion` 等）、`qtmqttversion.h`、私有头 `5.15.2/QtMqtt/private/*` 7 个 | 与源码/生成结果一致；`grep` 未发现对临时目录或 `QtCourse` 的引用 |

**未覆盖核心组件验证**：

- 安装前后 `mkspecs/qconfig.pri`、`bin/Qt5Core.dll`、`bin/Qt5Network.dll`、`lib/libQt5Core.a`、`mkspecs/modules/qt_lib_core.pri` 的 SHA-256 全部一致（见 1.5）。
- 通过按修改时间扫描 Qt 前缀，安装窗口内新增的 46 个文件全部为 QtMqtt 相关文件；未发现已有核心文件被改写。
- 未安装 debug 版 QtMqtt（`Qt5Mqttd.dll`/`libQt5Mqttd.a` 不存在）；与 Qt 前缀本身 release-only 状态一致。

---

## 6. Qt MQTT 最小测试结果

### 6.1 探针工程位置与文件

`A:\QtCourse\PlantCare\docs\experiments\qt-mqtt-probe\`（仅验证用途，不包含任何 PlantCare 业务代码）：

| 文件 | 说明 |
|---|---|
| `qt-mqtt-probe.pro` | `QT += core mqtt`、`QT -= gui`、`CONFIG += console c++11`、`TEMPLATE = app` |
| `main.cpp` | 连接 → 订阅（QoS 1）→ 发布（QoS 1）→ 接收并解析 JSON → 断开并检查状态 |
| `README.md` | 构建/运行说明与预期输出 |
| `build/`（被 `.gitignore` 的 `build/` 规则忽略） | 影子构建产物、探针可执行文件、构建/测试日志（`build/logs/`） |

### 6.2 配置与编译

在 `qt-mqtt-probe/build/probe` 中：

```bash
qmake ../../qt-mqtt-probe.pro     # 退出码 0
mingw32-make -j4                  # 退出码 0，无 error/warning
```

- qmake 成功识别 `mqtt` 模块：生成的编译命令行包含 `-DQT_MQTT_LIB`、`-IA:/QT/5.15.2/mingw81_64/include/QtMqtt`；链接命令行包含 `A:/QT/5.15.2/mingw81_64/lib/libQt5Mqtt.a libQt5Network.a libQt5Core.a`。
- 生成可执行文件：`qt-mqtt-probe/build/probe/release/qt-mqtt-probe.exe`（58,880 bytes，最终重建产物）；PE 导入表包含 `Qt5Mqtt.dll`、`Qt5Core.dll`、`libgcc_s_seh-1.dll`、`libstdc++-6.dll`、`KERNEL32.dll`、`msvcrt.dll`。
- 该次构建是在删除 qtmqtt 临时源码/构建目录之后完成的，确认模块安装独立可用。

### 6.3 运行结果（最终一次）

运行环境：`PATH` 临时包含 `A:\QT\5.15.2\mingw81_64\bin` 与 `A:\QT\Tools\mingw810_64\bin`；Broker 为临时 Mosquitto（`127.0.0.1:18883`）。

命令：

```powershell
.\release\qt-mqtt-probe.exe 127.0.0.1 18883 "plantcare/p0b/probe" '{"msg":"plantcare-p0b-probe","seq":1}'
```

结果（完整日志见 `qt-mqtt-probe/build/logs/probe_run_final.log`，退出码 **0**）：

```text
[P0B] Qt runtime=5.15.2  QtMqtt=5.15.2  host=127.0.0.1  port=18883  topic=plantcare/p0b/probe
[P0B] PASS client_instantiated | clientId=plantcare-p0b-probe-31968 state=0
[P0B] state -> Connecting
[P0B] state -> Connected
[P0B] PASS connected_signal | host=127.0.0.1 port=18883
[P0B] PASS subscribe_requested | topic=plantcare/p0b/probe qos=1
[P0B] subscription state -> 2
[P0B] PASS subscribed_qos1 | subscriptionState=2 grantedQos=1
[P0B] PASS publish_requested | id=3 qos=1 payload={"msg":"plantcare-p0b-probe","seq":1}
[P0B] PASS message_received | topic=plantcare/p0b/probe qos=1 retain=0 payloadBytes=37
[P0B] PASS payload_json_parsed | msg=plantcare-p0b-probe seq=1
[P0B] state -> Disconnected
[P0B] PASS connected_seen
[P0B] PASS subscribed_seen
[P0B] PASS publish_seen
[P0B] PASS received_seen
[P0B] PASS json_parse_seen
[P0B] PASS state_connected_recorded | stateTrace=Connecting>Connected>Disconnected
[P0B] PASS disconnected_seen | stateTrace=Connecting>Connected>Disconnected
[P0B] SUMMARY PASS failures=0
```

### 6.4 测试内容逐项对照

| 任务书测试内容 | 结果 | 证据 |
|---|---|---|
| 使用 `QT += mqtt` 成功配置工程 | 通过 | qmake 退出码 0；Makefile 引用 `Qt5Mqtt.prl`/`Qt5Mqtt.a`；编译含 `-DQT_MQTT_LIB` |
| 包含 `QMqttClient` 头文件 | 通过 | `#include <QMqttClient>` 编译成功 |
| 成功创建 MQTT 客户端实例 | 通过 | `PASS client_instantiated`，初始 `state=0`（Unconnected） |
| 设置 Broker 地址和端口 | 通过 | `setHostname("127.0.0.1")`、`setPort(18883)`；连接到测试 Broker 成功 |
| 建立 MQTT 连接 | 通过 | 状态 `Connecting → Connected`；`PASS connected_signal`；Broker 日志记录新客户端连接 |
| 成功订阅测试 Topic | 通过 | `PASS subscribe_requested`、`PASS subscribed_qos1`（`grantedQos=1`） |
| 成功发布测试消息 | 通过 | `PASS publish_requested`（`id=3`，QoS 1，37 字节） |
| 接收并解析测试消息 | 通过 | `PASS message_received`（topic 一致、QoS 1、retain=0、37 字节）；`PASS payload_json_parsed`（`msg=plantcare-p0b-probe`、`seq=1`） |
| 验证断开连接和连接状态变化 | 通过 | 状态 `Connected → Disconnected`；`PASS state_connected_recorded`、`PASS disconnected_seen`；`SUMMARY PASS failures=0`，退出码 0 |

### 6.5 测试程序调试说明

- 首次试运行：探针自身在 `connected` 回调内定义的局部回调对象被异步 `stateChanged` lambda 悬空引用，导致订阅成功后未继续执行；该问题属于探针代码生命周期错误，已修正（回调对象提升到 `main` 作用域）。
- 第二次试运行：全部业务步骤输出 PASS，但探针在 `messageReceived` 回调内同步调用 `client.disconnectFromHost()`，退出时发生 139 崩溃；改为延迟 100 ms 断开后，最终运行全部 PASS、退出码 0。该处理仅涉及测试程序的调用时序，未修改 Qt MQTT 模块。
- 上述过程记录在探针 `README.md` 中，最终结果以 `probe_run_final.log` 为准。

### 6.6 Qt Creator 识别情况

- Qt Creator 的默认 Kit 使用的 qmake 是 `A:/QT/5.15.2/mingw81_64/bin/qmake.exe`；该 qmake 现在能解析 `QT += mqtt`，并存在 `mkspecs/modules/qt_lib_mqtt.pri`（5.15.2）。
- 未启动 Qt Creator GUI 做界面截图确认；按 Qt Creator 通过 Kit 的 qmake/mkspecs 识别模块的机制，并依据探针实际配置、编译、运行结果，判定 `mqtt` 模块已可被当前 Kit 使用。建议后续首次在 Qt Creator 打开正式工程时顺带确认一次模块列表。

---

## 7. MQTT Broker 连接及消息收发结果

| 项目 | 结果 |
|---|---|
| Broker 软件 | 复用本机已有 Docker 镜像 `eclipse-mosquitto:2`（镜像 ID `fa12172a0513`，大小 42.4 MB） |
| 运行方式 | `docker run -d --rm --name plantcare-p0b-mosquitto -p 127.0.0.1:18883:1883 -v <探针 build/mosquitto.conf>:/mosquitto/config/mosquitto.conf:ro eclipse-mosquitto:2` |
| 临时配置 | `listener 1883 0.0.0.0`、`allow_anonymous true`、`persistence false`、`log_dest stdout`（仅用于本机 `127.0.0.1:18883` 临时测试，位于被忽略的 `qt-mqtt-probe/build/mosquitto.conf`） |
| 端口 | 主机 `127.0.0.1:18883` → 容器 `1883/tcp`；未占用/未改动 1883 默认端口与任何旧容器 |
| 连接证据 | 探针日志 `state -> Connected`、`PASS connected_signal`；Broker 日志（`qt-mqtt-probe/build/logs/mosquitto_broker.log`）：`New connection from 172.17.0.1:59596 on port 1883.`、`New client connected ... as plantcare-p0b-probe-31968 (p4, c1, k30).`、随后 `Client plantcare-p0b-probe-31968 ... disconnected.` |
| 订阅/发布/接收证据 | 探针日志：`PASS subscribed_qos1`（granted QoS 1）、`PASS publish_requested`（QoS 1）、`PASS message_received`（topic/payload/QoS 1/retain=0 完全一致）、`PASS payload_json_parsed`；`SUMMARY PASS failures=0` |
| 与旧容器的隔离 | 未启动、未修改、未删除 `purrwatch-mosquitto`；测试后核对 `purrwatch-mosquitto` 仍为 `Exited (0)`。临时容器 `plantcare-p0b-mosquitto` 已通过 `docker rm -f` 移除，`docker ps -a --filter name=plantcare-p0b` 无结果 |
| 当前状态 | 无正在运行的 PlantCare Broker；本阶段只做验证，PlantCare 自己的 Broker 配置与启动说明留待 P1 放入 `PlantCare/broker/` |

---

## 8. Git 父仓库归属检查结果

### 8.1 只读检查结果

| 检查项 | 结果 | 依据 |
|---|---|---|
| 父仓库路径 | `A:\QtCourse` | `git rev-parse --show-toplevel`（在 PlantCare 内执行） |
| 当前分支 | `main`，跟踪 `origin/main` | `git branch --show-current`、`git status --short --branch` |
| HEAD | `9a6f3b272f0f04ea430d826f07877291d227a82b`（`fix(lab4): 修复连接首包丢失并放大服务器日志字号`） | `git rev-parse HEAD`、`git log -1` |
| 暂存区 | 空（`git diff --cached --stat` 无输出） | `git diff --cached --stat` |
| 工作区修改 | 无已跟踪文件被修改（`git diff --stat` 无输出） | `git diff --stat` |
| 未跟踪文件 | 写入本报告前：`PlantCare/docs/experiments/P0-environment-and-mqtt-audit.md`、`PlantCare/docs/experiments/qt-mqtt-probe/{README.md,main.cpp,qt-mqtt-probe.pro}`；写入本报告后新增本报告。均在 `?? PlantCare/` 下 | `git status --short --branch --untracked-files=all` |
| PlantCare 跟踪状态 | 目前**未被跟踪（untracked）**，尚未 `git add`；由父仓库工作区管理，不属于任何其他仓库 | `git ls-files PlantCare` 无输出 |
| 嵌套 `.git` / `.gitmodules` | `find A:\QtCourse\PlantCare \( -name ".git" -o -name ".gitmodules" \)` 无结果 | 文件系统检查 |
| 子模块配置 | 无 `.gitmodules`；`git ls-files --stage` 中无 `160000` gitlink 条目；无 `submodule.<name>.path/url` 配置（`git config --get-regexp '^submodule\..*\.(path|url)$'` 无输出）。`git config --show-origin --get submodule.active` 仅为本地 `.git/config` 的默认 `submodule.active = .`，不代表存在任何子模块 | Git 只读命令 |
| 远程仓库 | 未改动；未切换分支；未执行 `git init` | 本轮无任何 Git 写操作 |
| PurrWatch 状态 | 分支 `feat/guobiru-n4-sensor-integration`，HEAD `5a299a0`，`git status --porcelain` 行数 0（干净） | `git -C "A:\桌面\purrwatch" status` |

### 8.2 归属结论

- **`A:\QtCourse` 是 PlantCare 的唯一 Git 仓库**；PlantCare 使用父仓库管理，不执行 `git init`，不创建独立/嵌套仓库，不添加 submodule，不修改远程地址，不切换分支。
- 当前 PlantCare 下所有交付文件均为父仓库中的未跟踪文件（`?? PlantCare/`），等待用户授权后再进行 `git add`/`commit`；本阶段未执行任何 Git 写操作。

---

## 9. `.gitignore` 检查结果

父仓库 `A:\QtCourse\.gitignore` **未修改**（`git diff --quiet -- .gitignore` 退出码 0）。现有规则与 PlantCare 的关系：

| 规则（节选） | 对 PlantCare 的影响 |
|---|---|
| `build/`（第 32 行） | 通用构建目录规则；命中 `PlantCare/docs/experiments/qt-mqtt-probe/build/` 下的编译产物与日志（`git check-ignore -v` 显示 `.gitignore:32:build/`）。**仅忽略构建输出目录，不影响源码与报告**，且与探针“源码入库、构建产物不入库”的预期一致 |
| `*.o`、`*.a`、`*.dll`、`moc_*`、`Makefile*`、`*.pro.user*`、`*.prl` 等 | 通用 Qt/C++ 产物规则；探针源码（`.pro`、`main.cpp`、`README.md`）与报告不被忽略 |
| 是否有忽略 `PlantCare/` 或其文档/源码的规则 | **没有**。`git check-ignore -v` 对 `P0-environment-and-mqtt-audit.md`、`qt-mqtt-probe.pro`、`main.cpp`、`README.md` 均无命中（未忽略）；没有添加任何 `PlantCare/` 整体忽略规则 |

`git ls-files --others --ignored --exclude-standard -- PlantCare` 的命中全部位于 `PlantCare/docs/experiments/qt-mqtt-probe/build/`（构建产物、日志、临时 Mosquitto 配置），未包含任何源码或文档。**未修改 `.gitignore`**；如需调整任何规则，将先展示差异并等待单独授权。

---

## 10. 本轮文件修改清单

### 10.1 Qt 安装目录（`A:\QT\5.15.2\mingw81_64`）

- **新增 46 个文件（约 11 MB）**：`bin/Qt5Mqtt.dll`；`lib/libQt5Mqtt.a`、`lib/Qt5Mqtt.dll.debug`、`lib/Qt5Mqtt.prl`、`lib/pkgconfig/Qt5Mqtt.pc`、`lib/cmake/Qt5Mqtt/*`；`mkspecs/modules/qt_lib_mqtt.pri`、`qt_lib_mqtt_private.pri`；`include/QtMqtt/` 下 37 个头文件（含私有头）。
- **未修改/未覆盖既有 Qt 核心组件**（SHA-256 对照一致，见 1.5）；未修改系统 PATH/全局环境变量；未新增/替换编译器；未动 Qt Creator 配置。

### 10.2 工作区新增（`A:\QtCourse\PlantCare`，均为父仓库未跟踪文件）

| 路径 | 类型 | 说明 |
|---|---|---|
| `docs/experiments/qt-mqtt-probe/qt-mqtt-probe.pro` | 新增源码（未跟踪） | 最小 Qt MQTT 探针工程文件 |
| `docs/experiments/qt-mqtt-probe/main.cpp` | 新增源码（未跟踪） | 最小 Qt MQTT 连接/订阅/发布/接收/断开测试 |
| `docs/experiments/qt-mqtt-probe/README.md` | 新增文档（未跟踪） | 探针构建/运行说明与预期输出 |
| `docs/experiments/qt-mqtt-probe/build/` | 新增构建目录（**被 `.gitignore` 忽略**） | 影子构建产物、探针 exe、构建/运行日志（`build/logs/`）与临时 `mosquitto.conf` |
| `docs/experiments/P0-B-qt-mqtt-and-git-report.md` | 新增报告（未跟踪） | 本文件 |

- 原 P0 报告 `docs/experiments/P0-environment-and-mqtt-audit.md` 保留、未修改（SHA-256 `250f354a47cca00a3bb407c6ee39c52964e02423e24ac24d4b3a6c131f1288dc`）。
- 探针源码哈希：`main.cpp` `c5a5bce5bae1f97288d48e61c430d7bba2df4346e5fb84e200730ce6ff3c3fc0`；`qt-mqtt-probe.pro` `53b77700cc8dec4601a2336b7980bf65f04e335369fde76b39c8a1a7dd983795`。

### 10.3 临时资源（已清理/停止）

| 资源 | 状态 |
|---|---|
| Qt MQTT 源码克隆（`C:\Users\郭\AppData\Local\Temp\opencode\plantcare_p0b\qtmqtt`）及源码/构建副本（探针 `build/qtmqtt-src`） | 已删除；仅保留安装后的模块与 `build/logs/` 构建日志 |
| 临时 Mosquitto 容器 `plantcare-p0b-mosquitto` | 已 `docker rm -f` 移除；旧 `purrwatch-mosquitto` 未触碰 |
| Qt 目录权限探测临时目录 | 已创建后立即删除 |
| 系统临时目录 `C:\Users\郭\AppData\Local\Temp\opencode\plantcare_p0b` | 已删除 |

### 10.4 明确未修改

- 未修改 `A:\桌面\purrwatch`（PurrWatch）任何文件；未修改其 Git 状态。
- 未修改 Nano2 固件、未连接/操作 E53-IA1、未烧录。
- 未修改 `A:\QtCourse\.gitignore` 或任何父仓库已有文件；未执行 Git 写操作。
- 未开发植物管理 UI、灌溉逻辑、正式模拟器或任何 PlantCare 业务代码。

---

## 11. 未解决问题和风险

| 编号 | 严重度 | 问题/风险 | 说明 | 建议 |
|---|---|---|---|---|
| N1 | 低（非阻塞） | Qt Creator GUI 未做界面级重启确认 | 已通过 Kit 注册的同一 qmake 与模块 `.pri` 验证可识别 `mqtt`；未实际打开 Creator GUI 截图 | 首次在 Qt Creator 打开正式工程时确认 Kit 模块列表；如未刷新，重启 Creator 后再次确认 |
| N2 | 低（已处理，需知悉） | 本机 MSYS Perl 下 `syncqt.pl` 生成转发头路径异常 | 采用 `syncqt.pl -copy` 生成实体头完成构建；安装后的模块与源码目录无关，已删除源码后重建探针验证通过 | 后续若重新安装/升级 QtMqtt，沿用相同 `-copy` 处理并保留日志；不要按失败的影子构建路径排查 |
| N3 | 低 | Qt MQTT 5.15.2 许可证 | 源码为 GPLv3 / GPLv3 例外 / 商业双授权；本阶段仅本地课程环境使用 | 课程提交/分发前确认许可证合规；不将 QtMqtt 源码副本纳入仓库（当前未纳入） |
| N4 | 低 | 无 debug 版 QtMqtt | 当前 Qt 前缀为 release-only，无 `Qt5Cored.dll` 等；仅构建了 release QtMqtt | 与现有 Kit 一致；如后续引入 debug Qt 前缀，需按同样方式补建 debug QtMqtt |
| N5 | 低 | `lib/Qt5Mqtt.prl` 的 `QMAKE_PRL_BUILD_DIR` 仍指向已删除的临时构建目录 | 仅 qmake 元数据；删除源码后重新 qmake + make 探针成功，链接使用安装路径库 | 可忽略；若未来 `qmake -r` 有洁癖需求再手动清理该元数据（非必要，本轮未额外改动） |
| N6 | 中 | 测试 Broker 为临时匿名明文容器 | 仅绑定 `127.0.0.1:18883`，验证后已删除；当前无 PlantCare 持久 Broker；TLS/用户名密码/ACL 未在 P0-B 测试范围 | P1 在 `PlantCare/broker/` 建立独立 Mosquitto 配置与说明；默认仅本机演示，如需局域网暴露另行评估认证/ACL |
| N7 | 中（沿用 P0） | Qt Charts 仍缺失 | 非 P0-B 范围，未安装；若后续历史曲线直接使用 `QtCharts` 需先决策（自绘或另行授权安装匹配模块） | P1 确定历史曲线技术方案；未经授权不安装 |
| N8 | 中（沿用 P0 审计） | 旧固件 QoS1 可靠性、LWT 独立验证、命令/ACK 缺口未在本阶段解决 | P0-B 不移植、不修改旧固件，仅新装 Qt MQTT 桌面模块 | 按 P0 报告 P1 方案在 PlantCare 工程内逐项实现与测试 |
| N9 | 低 | 交付文件尚未提交 Git | 本轮无 Git 写权限，所有新增文件为父仓库未跟踪状态 | 用户验收后授权 `git add`/`commit`；不要新增 `PlantCare/` 整体忽略 |
| N10 | 低 | 源码获取依赖外网 `code.qt.io` | 本轮未保存源码压缩包；GitHub 在检查时不可达；若将来需要重建模块，须重新访问 `code.qt.io` 获取同一 commit | 记录固定 commit `cade213f562049400da81e60762400df68d7c56b`；已有安装产物与构建日志可用于复核 |

---

## 12. P1 阶段建议

P0-B 已消除 P0 的两个前置阻塞（Qt MQTT 缺失、Git 归属未确认），**但本阶段不自动进入 P1**；需用户验收并明确授权后再开始。P1 建议如下：

1. **P1-0 工程初始化（需明确授权写 Git）**
   - 在 `A:\QtCourse\PlantCare` 按 P0 报告第 6 节建议创建目录与最小文件（`README.md`、`.gitignore`、`desktop/`、`firmware/`、`simulator/`、`broker/`、`docs/`、`gantt/`）；继续使用父仓库，**不执行 `git init`**，不加 submodule/subrepo。
   - 若需提交首个基线，由用户授权 `git add`/`commit`（建议提交信息明确标注 P0/P0-B 报告与探针；构建目录已被 `build/` 忽略，不会误入提交）。
2. **P1-1 协议先行**
   - 固化 `docs/protocol.md`：PlantCare Topic、统一信封（`device_id`/`msg_type`/`timestamp`/`seq`/`source`/`payload`）、QoS1、心跳/LWT、命令唯一 ID、ACK/去重/超时，以及硬件（`source=hardware`）与模拟器（`source=simulation`）数据来源边界；设备身份建议沿用 P0 报告（Nano2 如 `nano2-01` 与模拟器如 `sim-01` 分离）。
3. **P1-2 桌面端 Qt MQTT 基础层**
   - 在 `desktop/mqtt/` 基于已验证的 Qt MQTT 5.15.2 实现连接配置、心跳/重连、订阅路由、QoS1 发布与订阅、JSON 严格校验、LWT/离线状态和命令/ACK 状态机，不直接做完整 UI 业务。
   - 注意 Qt MQTT 5.15.2 API 细节：`QMqttClient::messageReceived(const QByteArray &, const QMqttTopicName &)` 与 `QMqttSubscription::messageReceived(const QMqttMessage &)` 信号不同；若在订阅消息回调内同步 `disconnectFromHost()`，建议延后到事件循环下一拍（探针已验证该调用时序更稳妥）。
4. **P1-3 PlantCare 独立 Broker**
   - 在 `broker/` 新增 PlantCare 专用 `mosquitto.conf`、启动/停止与自检命令、README；使用独立容器/服务名与端口，不复用或修改 PurRWatch 的 `purrwatch-mosquitto`；明确匿名/TLS 边界。
5. **P1-4 模拟器与固件移植（按 P0 方案）**
   - 模拟器先行为准：土壤湿度、水泵状态、灌溉执行反馈、命令订阅、唯一 ID 去重、ACK、LWT、`source=simulation`。
   - Nano2 固件：只读参考 PurrWatch 的 SHT30/BH1750 与 `pw_mqtt.c`/`pw_net.c`/`n5_policy.c` 等，选择性移植进 PlantCare 固件目录并补齐 QoS1 发布确认/重试、PlantCare 信封、设备身份、LWT 异常断真实测试；不改旧项目，不连接/烧录未经授权。
6. **P1 进入前可选的快速自检**
   - 在 Qt Creator 中用默认 Kit 打开 `docs/experiments/qt-mqtt-probe` 确认模块列表（验证 N1）；
   - 用 `qmake -v` 再次确认 Qt 仍为 5.15.2 且 `mkspecs/modules/qt_lib_mqtt.pri` 存在；
   - 若需要长期保留 QtMqtt 构建日志，当前 `qt-mqtt-probe/build/logs/` 已保留，注意该目录被 Git 忽略。

---

## 13. 最终验收核对

| 验收标准 | 状态 | 依据 |
|---|---|---|
| Qt MQTT 版本与 Qt 5.15.2 匹配 | [x] | 源码 `MODULE_VERSION = 5.15.2`、`QTMQTT_VERSION_STR "5.15.2"`；安装头/模块 pri 版本 5.15.2 |
| Qt MQTT 与 MinGW 8.1.0 64-bit Kit 匹配 | [x] | 使用 Kit 的 qmake + MinGW 8.1.0 64-bit g++ 构建；DLL/导入库仅依赖 Qt5Core/Qt5Network 与 MinGW 运行库 |
| Qt Creator 能正常识别 MQTT 模块 | [x]（机制验证） | 注册 Kit 的 qmake 成功配置 `QT += mqtt`，`mkspecs/modules/qt_lib_mqtt.pri` 已安装；未启动 Creator GUI（见 N1） |
| `QMqttClient` 最小工程编译成功 | [x] | 探针 qmake 退出码 0、make 退出码 0、无警告；exe 导入 `Qt5Mqtt.dll` |
| MQTT 客户端能够建立连接 | [x] | 探针 `PASS connected_signal`；Mosquitto 日志记录 `plantcare-p0b-probe-31968` 连接 |
| 测试 Topic 消息收发成功 | [x] | QoS 1 订阅/发布/接收/JSON 解析全部 PASS；`SUMMARY PASS failures=0`，退出码 0 |
| PlantCare 确认由 `A:\QtCourse` 父仓库管理 | [x] | 无独立仓库；所有新增文件为父仓库未跟踪文件 |
| 不存在嵌套 Git 仓库 | [x] | PlantCare 内无 `.git`/`.gitmodules`，无 gitlink；未执行 `git init` |
| `.gitignore` 规则已检查 | [x] | 未修改；无忽略 PlantCare 规则；既有 `build/` 仅忽略探针构建产物 |
| 生成 P0-B 阶段报告 | [x] | 本文件 |
| 未修改 PurrWatch | [x] | `git -C A:\桌面\purrwatch status --porcelain` 行数 0；未触碰其文件/容器 |
| 未执行未经授权的 Git 写操作 | [x] | 全程仅只读 Git 查询 |

**最终状态：`P0_B_READY`**。本报告提交后停止，等待用户验收与 P1 授权；未经明确授权，不开始 P1。
