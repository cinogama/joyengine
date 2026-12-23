# 架构与线程模型

> 返回：[编辑器的 MCP 服务总览](../mcp.md)

## 总览

```text
MCP 客户端（ZCode 等）                 编辑器进程
                    HTTP/1.1
  POST /mcp     ───────────────►  Host 线程        accept，为每条连接派发一个线程
  REST 端点       ◄───────────────  连接线程 × N    收请求 → 校验 → 路由 → 写应答
                                      │
                                      │ 只有「求值」与「工具调用」需要访问编辑器状态
                                      ▼
                                   主线程（每帧）   推进 MainQueue 中的任务（REPL 求值、工具调用）
```

四条设计原则：

- **只面向本机。** 服务只绑定 `127.0.0.1:23365`，拒绝带 `Origin` 头的请求，不提供任何令牌。
- **协议无状态，状态用显式句柄。** 每个请求自带处理它所需的全部信息；需要跨请求保留的状态（REPL 上下文）由客户端每次带来的会话句柄指代，与连接无关。
- **编辑器状态只在主线程访问。** 连接线程负责 HTTP；求值与工具交给主线程；应答仍由连接线程写回。
- **工具等得起。** 工具函数是 `async!` 函数：要等编辑器执行完才有结果的工具用 `yield!` 让出，主线程每帧推进它一步，等待期间编辑器照常运行。

### 模块结构

| 文件 | 职责 |
| --- | --- |
| `Service.wo` | 服务生命周期：`start()` / `shutdown()`。`main.wo` 里对它只有这两行调用 |
| `Host.wo` | 监听与连接管理：accept 循环、连接线程的登记 / 回收 / join、停止标记 |
| `Connection.wo` | 一条连接的处理：HTTP 循环、请求校验、路由、REST 端点、把求值与工具调用交给主线程 |
| `Mcp.wo` | MCP 端点：时代判定、请求校验、方法分发、`tools/call` 的结果与错误映射 |
| `Tool.wo` | 工具注册表：`Tool::register` 修改器、工具调用任务（解析参数、等待工具函数完成） |
| `Tools/Repl.wo` | REPL 的三个 MCP 工具 |
| `JsonRpc.wo` | JSON-RPC 2.0：消息解析、错误码、结果与错误应答的构造 |
| `Reply.wo` | 一条应答的业务内容：状态码 + JSON 正文（405 时附 `Allow`） |
| `Session.wo` | REPL 会话：会话表、打开 / 求值 / 关闭三个操作、求值结果 |
| `MainQueue.wo` | 主线程任务队列（编辑器单例）：每帧推进其中的任务 |
| `Shared.wo` | 跨线程共享的单格，以及等待回执的轮询 |

编辑器侧的工具不在这个目录里：每个领域一个文件，放在 `builtin/editor/Editor/MCPTools/`（`Log.wo`、`Panic.wo`、`Status.wo`、`Types.wo`、`ProjectInfo.wo`、`Resource.wo`、`World.wo`、`Entity.wo`，Phase 2 的 `WorldEdit.wo`、`Presets.wo`、`EntityEdit.wo`、`MaterialEdit.wo`、`PrefabEdit.wo`、`ResourceEdit.wo`、`AssetProps.wo`、`ProjectTools.wo`，Phase 3 的 `ViewportEdit.wo`、`DebugRunTools.wo`、`GameInputTools.wo`、`ModuleTools.wo`、`AnimationTools.wo`、`TilemapCommon.wo`、`TilemapTools.wo`、`TilesetTools.wo`、`WorkflowTools.wo`），共用辅助（路径/世界句柄/EUID 解析、动作等待、JSON 与 `dynamic_parser` 序列化值解码、忙碌守卫）在 `Shared.wo`（瓦片地图/图集共用的状态解析、属性/uniform 转换与 JSON 构造在 `TilemapCommon.wo`）；动画/瓦片编辑器的文档级操作分别放在 `Editor/Animation/DocumentApi.wo` 与 `Editor/TilemapEditor/DocumentApi.wo`；游戏输入部署与合成输入记账在 `Editor/GameInput.wo`（`GameInputTools.wo` 与 `DebugRun.wo` 共用）；由 `main.wo` 导入即注册。

### 依赖分层

`Mcp.wo` 不依赖 `Connection.wo`：`Mcp::handle` 通过一个回调（`Mcp::ToolRunner`）获得「把工具调用交给主线程推进」的能力，因此 MCP 协议层可以在没有 socket 的情况下单独驱动。三个 REPL 操作全部实现在 `Session.wo`，REST 路由与 MCP 工具只是同一份实现的两种绑定。

## 线程模型

```text
Host 线程        accept → 为新连接派发线程；每轮回收已经结束的连接线程
连接线程 × N     Connection::loop：收请求 → dispatch → 写应答
                   ├─ 不碰编辑器状态的（握手、发现、工具列表、开关会话、协议错误）→ 当场应答
                   └─ 要碰的（求值、工具调用）→ 投递 MainQueue，等主线程的回执
主线程（每帧）   MainQueue::flush：推进每个任务一步；未完成的任务留到下一帧
```

需要遵守的约束：

1. **编辑器状态只在主线程访问。** 连接线程上不能碰 Universe、世界、项目等编辑器数据；需要它们的工作一律交给主线程，并拿到结果：一次执行完的闭包用 `Connection::run_on_main(job)`，`async<T>` 任务用 `Connection::run_async_on_main(job)`。
2. **socket 只由连接线程读写。** 主线程不持有 socket：慢客户端只会拖住它自己的连接线程（最多一个发送超时），不会卡住编辑器。
3. **跨线程共享的数据必须放进 `Shared<T>`。** 脚本侧没有原子量，`Shared<T>` 用互斥锁保护一个格子；线程库也没有条件变量，所以等待回执只能每 1 ms 轮询一次。服务停止时，等待方根据停止标记放弃等待。
4. **不要嵌套 `apply` 序号不递增的编辑器单例。** 编辑器单例（`JEEditor::Singleton::apply`）嵌套时，外层的序号必须小于内层（重新进入同一个单例除外），否则运行时 panic。`MainQueue` 与 `Sessions` 都用默认序号，两者之间不能嵌套，所以它们各自带一把显式的互斥锁，并且：
   - `MainQueue::flush` 只在单例锁内**取出与放回**任务，任务在锁外执行；
   - `Sessions::eval` 只在单例锁内**查找**会话，求值在锁外执行。

   于是 REPL 代码与工具函数运行时手上没有任何单例锁，它自己再去 `Singleton::apply` 访问 `Project` 等编辑器单例是安全的。
5. **工具调用可以跨帧。** 工具函数是 `async!` 函数，`yield!` 时任务挂起并留在 `MainQueue` 里，下一帧继续；等待期间主线程照常更新窗口，其他连接的请求也照常处理。一次工具调用的每一步都落在主线程的 flush 里，排在同一帧全部窗口更新之前。

主线程被模态窗口或长耗时操作占住时，求值与工具请求会一直等到主线程下一次 flush；握手、发现、工具列表等其余请求不受影响。

### 超时与上限

| 常量 | 值 | 作用 |
| --- | --- | --- |
| `MCP_SERVER_HOST_PORT`（`Host.wo`） | `23365` | 监听端口，只绑定 `127.0.0.1` |
| `MCP_SERVER_ACCEPT_TIMEOUT`（`Host.wo`） | 500 ms | accept 超时；每次超时重新判断停止标记 |
| `MCP_SERVER_MAX_CONNECTIONS`（`Host.wo`） | 32 | 同时服务的连接数；超出时新连接被直接关闭 |
| `RECV_TIMEOUT`（`Connection.wo`） | 500 ms | 空闲连接的 recv 超时；每次超时重新判断停止标记 |
| `SEND_TIMEOUT`（`Connection.wo`） | 5000 ms | 单次写应答的超时；超时即结束该连接 |
| `MAX_SESSIONS`（`Session.wo`） | 64 | 同时存在的 REPL 会话数 |
| `WAIT_INTERVAL`（`Shared.wo`） | 1 ms | 等待回执的轮询间隔 |

## 生命周期

`Service::start()`：

1. 注册一个每帧任务，让主线程在窗口更新前调用 `MainQueue::flush()`（`JEEditor::GUI::Windows::impl::registerPreWindowsJob`）。任务只注册一次，服务再次启动时复用。
2. `Host::create()` 开始监听。失败只向引擎日志报一条错误，不影响编辑器启动。
3. 起 Host 线程运行 `Host::loop()`。

`Service::shutdown()`：

1. 置停止标记。Host 线程在下一次 accept 超时后退出；存量连接线程最迟在下一次 recv 超时后自行结束；正在等待求值或工具结果的连接线程放弃等待。
2. 主线程先 join Host 线程，再逐个 join 全部连接线程——保证没有线程活过引擎关闭。
3. 丢弃 `MainQueue` 中尚未完成的任务，包括还在等待的工具调用。
4. 释放会话表中全部 REPL 会话。

在 `builtin/editor/main.wo` 中，`start()` 在创建 Universe 之后调用；`shutdown()` 在 `u->wait()` 之后、`u->close()` 之前调用，这样 REPL 上下文在引擎仍然存活时释放。
