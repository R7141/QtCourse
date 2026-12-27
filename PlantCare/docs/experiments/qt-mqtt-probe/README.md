# Qt MQTT 最小验证工程（PlantCare P0-B）

此目录仅用于验证本机 Qt 5.15.2 + MinGW 8.1.0 64-bit 环境中的 Qt MQTT 5.15.2 模块可用性。**不包含任何 PlantCare 业务代码**，不属于正式桌面端工程。

## 环境

- Qt：`A:\QT\5.15.2\mingw81_64`（Qt 5.15.2，MinGW 64-bit）
- qmake：`A:\QT\5.15.2\mingw81_64\bin\qmake.exe`
- 编译器：`A:\QT\Tools\mingw810_64\bin\g++.exe`（MinGW-W64 8.1.0 64-bit）
- Qt MQTT：5.15.2，已安装到上述 Qt 前缀（`QT += mqtt`）

## 文件

| 文件 | 说明 |
|---|---|
| `qt-mqtt-probe.pro` | 最小 qmake 工程：`QT += core mqtt` |
| `main.cpp` | 连接、订阅（QoS 1）、发布（QoS 1）、接收并解析 JSON、断开并检查状态变化 |
| `build/` | 本机构建产物与测试日志，被父仓库 `.gitignore` 的 `build/` 规则忽略，不纳入版本管理 |

## 构建（影子构建）

在 `docs/experiments/qt-mqtt-probe/build/probe` 下执行：

```powershell
& "A:\QT\5.15.2\mingw81_64\bin\qmake.exe" ../../qt-mqtt-probe.pro
& "A:\QT\Tools\mingw810_64\bin\mingw32-make.exe" -j4
```

## 运行

需要本机 Mosquitto 监听 `127.0.0.1:18883`（P0-B 使用临时 `eclipse-mosquitto:2` 容器，验证后已停止并移除）：

```powershell
$env:PATH = "A:\QT\5.15.2\mingw81_64\bin;A:\QT\Tools\mingw810_64\bin;$env:PATH"
.\build\probe\release\qt-mqtt-probe.exe 127.0.0.1 18883 plantcare/p0b/probe '{"msg":"plantcare-p0b-probe","seq":1}'
```

参数：`[host] [port] [topic] [payload]`，默认值即上面的 `127.0.0.1 18883 plantcare/p0b/probe {"msg":"plantcare-p0b-probe","seq":1}`。

## 预期输出

全部检查行为 `PASS`，最终输出：

```text
[P0B] SUMMARY PASS failures=0
```

进程退出码 `0`。测试覆盖：`QMqttClient` 实例化、连接状态（`Connecting → Connected`）、QoS 1 订阅、QoS 1 发布、消息接收（topic/payload/QoS/retain）、JSON 解析、断开连接状态（`Connected → Disconnected`）。

实现注意：断开连接通过 `QTimer::singleShot` 延迟到订阅消息回调返回之后执行，避免在 `messageReceived` 信号发射过程中同步销毁订阅对象；这是最小测试程序的稳定性处理，不改变 Qt MQTT 模块本身。
