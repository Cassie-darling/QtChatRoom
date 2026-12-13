# 实验四 多线程程序设计 —— 基于多线程技术的多用户聊天室

- 课程：Qt 应用程序开发
- 姓名 / 学号：许龙奇 / 2024414290337
- 开发环境：Qt 6.11.2 (MinGW 13.1.0 64-bit) + CMake 3.30 + Windows 10/11
- 工程类型：subdirs（common / server / client 三个子工程，CMake 组织）
- GitHub 仓库：<https://github.com/Cassie-darling/QtChatRoom>

## 一、功能一览

| 实验要求 | 完成情况 |
| --- | --- |
| 客户机 / 服务器模型 | QTcpServer + QTcpSocket，TCP 长连接，JSON 报文 |
| 消息广播到聊天室所有成员 | 服务器集中广播，发送者也能收到（客户端不做本地回显，不会重复） |
| 客户之间私发消息（选做） | 已实现：双击用户列表选择私聊对象，消息经服务器中转，仅收发双方可见 |
| 线程池提高并发能力（选做） | 已实现：QThreadPool + QRunnable 解析报文，主线程只做 socket 读写与界面刷新 |
| 服务器启停状态明确 | 状态标签（未启动 / 监听中 0.0.0.0:端口）、启动/停止按钮互斥、停止时断开所有客户端 |
| 连接失败 / 服务器断开提示 | 中文提示（拒绝连接、超时、服务器已关闭连接），并自动回到登录界面 |
| 用户列表一致性 | 用户加入、主动退出、异常断开都会广播最新 `userlist`，各客户端列表保持同步 |
| 广播不重复、不遗漏 | 同一会话的报文串行处理（会话内队列 + 忙标志），实测连续 10 条消息 10/10 到达 |
| 单客户端异常退出不崩溃 | 断开统一走 `disconnected` 流程，堆上的会话由 `deleteLater` 延迟回收 |
| 界面不卡死 | 网络读写全异步；报文解析在池线程；日志写文件在独立线程 |

## 二、目录结构

```
QtChatRoom/
├── CMakeLists.txt              # 顶层 subdirs 工程
├── common/                     # 公共模块：聊天协议（JSON 编解码）
│   ├── protocol.h
│   └── protocol.cpp
├── server/                     # 服务器端
│   ├── main.cpp
│   ├── serverwindow.ui/.h/.cpp # 服务器界面（日志、启停、在线人数）
│   ├── chatserver.h/.cpp       # 监听、用户表、广播/私聊路由
│   ├── clientsession.h/.cpp    # 单个客户端连接（拆包、写数据）
│   ├── messagetask.h/.cpp      # 线程池任务：JSON 解析
│   └── serverlogwriter.h/.cpp  # 日志线程（QThread 派生 + 信号量生产者/消费者）
├── client/                     # 客户端
│   ├── main.cpp
│   ├── clientwindow.ui/.h/.cpp # 登录页 + 聊天页（QStackedWidget）
│   └── chatclient.h/.cpp       # 网络对象（moveToThread 到工作线程）
└── docs/
    ├── screenshots/            # 实测运行截图
    ├── server-log-sample.log   # 服务器日志样例
    └── test-evidence.txt       # 自动化测试输出（断言结果）
```

## 三、线程模型（本实验重点）

| 线程 | 承担的任务 | 拥有的对象 |
| --- | --- | --- |
| 主线程（GUI） | 界面刷新、接受连接、socket 读写、用户表增删 | `ServerWindow`、`ChatServer`、`ClientSession`（含 `QTcpSocket`）、`ClientWindow` |
| 线程池（默认 `max(4, CPU 核数)` 个线程） | 报文 JSON 解析与校验（纯计算，不碰 UI 与 socket） | `ParseTask`（`QRunnable`，自动回收） |
| 日志线程（`QThread` 子类） | 把日志写入 `logs/*.log` 文件 | `ServerLogWriter`、`QFile` |
| 客户端网络线程（每个客户端一个） | 建连、收发、拆包、登录握手 | `ChatClient`、`QTcpSocket`（`moveToThread` 后在工作线程创建） |

跨线程通信方式：

1. **线程池 → 主线程**：`QMetaObject::invokeMethod(server, lambda, Qt::QueuedConnection)`，参数按值拷贝，主线程内再修改用户表、写 socket，因此共享数据只被一个线程访问，不存在竞态。
2. **日志线程 → 界面**：`QSemaphore` + 队列（生产者/消费者），日志落盘后通过 `lineLogged` 信号（自动排队连接）回到界面显示。
3. **客户端网络线程 → 界面**：`ChatClient` 的 `loginSucceeded / connectionFailed / chatClosed / messageReceived` 信号全部为跨线程排队连接。

两种多线程实现方式都用到了：

- `QThread` 派生方式：`ServerLogWriter : public QThread`，重写 `run()`；
- 工作对象 + `moveToThread` 方式：客户端 `ChatClient` 移动到独立 `QThread`，socket 在该线程创建，界面通过信号交互。

同步与并发控制：

- 同一客户端报文串行：`m_busy` 会话忙标志 + `m_pending` 会话内队列，保证消息不乱序、不重复广播；
- 日志队列用两个信号量（空闲槽位 / 已用条目）实现有界缓冲，队列满时业务线程最多等待 50ms，避免界面卡顿；
- 用户表 `QHash<ClientSession*, QString>` 由主线程独占（线程所有权），不需要额外加锁；
- 服务器停止时先 `waitForDone()` 等线程池任务结束，再清理会话，避免任务回调到已销毁对象。

## 四、通信协议

一行一个 JSON（`\n` 结尾），`QJsonDocument` 会把消息体内的换行转义，因此按行拆包不会破坏内容。

客户端 → 服务器：

```json
{"type":"login","username":"张三"}
{"type":"message","sender":"张三","text":"大家好"}
{"type":"private","sender":"张三","target":"李四","text":"私聊内容"}
{"type":"logout"}
```

服务器 → 客户端：

```json
{"type":"login_ok","username":"张三","userlist":["张三","李四"]}
{"type":"login_failed","reason":"昵称 张三 已被占用"}
{"type":"newuser","username":"李四"}
{"type":"user_left","username":"李四"}
{"type":"userlist","userlist":["张三","李四"]}
{"type":"message","sender":"李四","text":"你好"}
{"type":"private","sender":"张三","target":"李四","text":"私聊内容"}
{"type":"private_failed","target":"李四","reason":"用户 李四 不在线"}
{"type":"system","text":"张三 加入了聊天室"}
```

## 五、编译与运行

### 方式一：Qt Creator

1. 用 Qt Creator 打开根目录的 `CMakeLists.txt`；
2. 选择 Qt 6.x MinGW 64-bit 套件，构建 `chatroom_server` 与 `chatroom_client`；
3. 先运行 `chatroom_server`，点击“启动服务器”（默认端口 8888）；
4. 再运行多个 `chatroom_client`，填写服务器 IP、端口、昵称后登录。

### 方式二：命令行

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="C:/Qt/6.11.2/mingw_64"
cmake --build build
:: 复制 Qt 运行库（如需脱离 Qt Creator 直接运行）
windeployqt --release build/bin/chatroom_server.exe
windeployqt --release build/bin/chatroom_client.exe
```

聊天时：输入框回车或点“发送”广播；双击右侧用户列表中的某个用户即进入私聊，再双击同一用户（或双击自己）取消。

## 六、实测结果

自动化脚本依次验证了 9 个场景，输出见 `docs/test-evidence.txt`，截图见 `docs/screenshots/`：

| 场景 | 结果 |
| --- | --- |
| 服务器未启动时客户端连接 | 3.5s 后弹出“目标主机拒绝连接（服务器未启动或端口不正确）” |
| 3 个客户端同时在线 | 三个客户端用户列表均为“在线用户（3）” |
| 广播消息 | 三端各收到 1 条，无重复无遗漏 |
| 私聊 | 发送方显示“[私聊] 我 → 李四”，李四收到 1 条，王五 0 条 |
| 连续快速发 10 条 | 接收端 10 条，去重后仍为 10 条 |
| 客户端主动退出 | 其余客户端列表变为“在线用户（2）”，日志记录 `{"type":"logout"}` |
| 客户端被强制结束 | 服务器未崩溃，列表变为“在线用户（1）”，日志记录断开 |
| 服务器停止 | 服务器状态回到“未启动”，客户端弹窗提示并回到登录界面 |
| 服务器重启后重连 | 客户端重新登录成功，列表恢复 |

截图清单（docs/screenshots）：

- `00/00b` 连接失败提示；`01` 服务器启动；`02` 登录界面；`03` 三端在线；`04` 广播；`05/05b` 私聊；
- `06` 服务器日志（含 JSON 收发记录）；`07` 客户端退出后列表；`08/09` 异常断开；`10` 服务器停止；`11/11b` 断线提示；`12/13` 重连。

## 七、已知取舍

- 报文采用“一行一个 JSON”的文本协议，便于观察日志与调试，代价是比二进制长度前缀协议略大；
- 私聊对象选择用双击列表，交互比下拉框更直接，但没有独立的私聊窗口；
- 服务器用户表由主线程独占，因此广播在消息量极大时会集中在主线程执行；如需进一步扩展可按会话分片到多个网络线程。
