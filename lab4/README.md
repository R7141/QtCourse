# 实验 4：多线程程序设计 —— 多用户聊天室

Qt 5.15.2 + QTcpServer/QTcpSocket + QThreadPool 实现的多用户聊天室。

## 功能

- 客户端登录：服务器 IP、昵称；重复昵称拒绝
- 多客户端同时在线，服务器广播消息
- 在线用户列表实时更新
- 客户端主动退出、异常断开时服务器清理会话
- 服务器停止/重启，客户端断开提示
- 私聊：双击用户列表选择目标，服务器中转
- JSON 行协议（一行一个 JSON 对象）
- 客户端与服务器界面由 Qt Designer 的 `mainwindow.ui` 定义
- 服务器日志显示连接、登录、广播、私聊、退出和错误

## 线程模型

- 服务器使用 `QThreadPool`（最大 32 个线程）处理连接；
- 每个连接对应一个 `ClientTask`（`QRunnable`），在线程池线程中创建 `QTcpSocket` 并运行事件循环；
- 网络读写和 JSON 解析只发生在该客户端线程；
- 客户端线程通过 queued signal 把登录、消息、私聊、断开事件交给 `ChatServer` 主线程；
- 主线程维护 `用户名 -> ClientWorker` 用户表和在线状态，负责广播与用户列表；
- 主线程向指定客户端发送消息时使用 `QMetaObject::invokeMethod(..., Qt::QueuedConnection)`，不在主线程直接操作 socket；
- 停止服务器时通知所有 worker 关闭连接，并等待线程池任务退出。

## 协议示例

```json
{"type":"login","username":"alice"}
{"type":"login_ok","username":"alice"}
{"type":"login_fail","reason":"昵称已存在"}
{"type":"message","text":"大家好"}
{"type":"private","target":"bob","text":"私聊内容"}
{"type":"userlist","users":["alice","bob"]}
{"type":"system","text":"alice 加入聊天室"}
```

服务器转发消息时补充 `sender`；私聊同时发给发送方与目标方。

## 构建

```bat
set PATH=A:\QT\5.15.2\mingw81_64\bin;A:\QT\Tools\mingw810_64\bin;%PATH%
cd /d A:\QtCourse\lab4
mkdir build\verify
cd build\verify
qmake ..\..\lab4.pro
mingw32-make -j8
```

生成：

```
build\verify\ChatServer\release\ChatServer.exe
build\verify\ChatClient\release\ChatClient.exe
```

## 运行

1. 先启动 `ChatServer.exe`，默认监听 `12345`；
2. 启动多个 `ChatClient.exe`；
3. 服务器 IP 填 `127.0.0.1`，分别输入不同昵称登录；
4. 在输入框发送广播消息；
5. 双击右侧在线用户设置私聊目标，再次发送即私聊；
6. 点击“取消私聊”恢复广播。

## 测试场景

| 场景 | 预期 |
|---|---|
| 3 个客户端同时在线 | 用户列表均显示 3 人 |
| 广播消息 | 所有客户端收到且只收到一次 |
| 客户端主动退出 | 其他客户端列表更新 |
| 客户端异常结束进程 | 服务器不崩溃，列表更新 |
| 重复昵称 | 登录失败并提示 |
| 私聊 | 仅发送方和目标收到 |
| 目标离线私聊 | 发送方收到“用户不在线” |
| 服务器停止 | 客户端提示断开并回到登录页 |
| 服务器重启 | 客户端可重新连接 |
| 连续快速发送 | 消息不丢失、不重复，界面不卡死 |

## Git 提交阶段

1. `chore(lab4): 创建多线程聊天室项目结构与界面`
2. `feat(lab4): 实现服务器监听、线程池会话与客户端登录`
3. `feat(lab4): 实现 JSON 消息广播与在线用户列表`
4. `fix(lab4): 完善客户端退出、异常断开与服务器状态`
5. `feat(lab4): 实现私聊转发与聊天界面完善`
