# 编辑器的 MCP 服务

JoyECS 编辑器内置一个本机 HTTP 服务，通过 [Model Context Protocol](https://modelcontextprotocol.io/)（MCP）把编辑器的能力开放给 AI 助手：支持 MCP 的客户端连上正在运行的编辑器之后，可以调用工具在编辑器进程内执行操作。目前提供的能力以 **Woolang REPL** 为主——让 AI 在编辑器主线程上求值一段 Woolang 代码，再经 `je` 脚本接口读写编辑中的项目；另有查询引擎日志与 Panic 窗口的工具。它与编辑器的「Woolang REPL」面板是同一种能力的两种形态：面板面向人，本服务面向 AI。

本文档描述这个服务的设计，以及在此基础上继续开发需要遵守的约定。代码位于 `builtin/editor/McpServer/`（命名空间 `JEEditor::McpServer`），随编辑器一起启动，目前没有开关。

> **术语**：MCP 规范把 `2026-07-28` 及之后的版本称为**现代版**（modern），把 `2025-11-25` 及更早、以 `initialize` 握手开场的版本称为**旧版**（legacy），同时支持两者的实现称为**双时代**（dual-era）。本文沿用这套术语。

---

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

编辑器侧的工具不在这个目录里：每个领域一个文件，放在 `builtin/editor/Editor/MCPTools/`（`Log.wo`、`Panic.wo`、`Status.wo`、`Types.wo`、`ProjectInfo.wo`、`Resource.wo`、`World.wo`、`Entity.wo`，Phase 2 的 `WorldEdit.wo`、`Presets.wo`、`EntityEdit.wo`、`MaterialEdit.wo`、`PrefabEdit.wo`、`ResourceEdit.wo`、`AssetProps.wo`、`ProjectTools.wo`，Phase 3 的 `ViewportEdit.wo`、`DebugRunTools.wo`、`ModuleTools.wo`、`ExportTools.wo`、`AnimationTools.wo`、`TilemapCommon.wo`、`TilemapTools.wo`、`TilesetTools.wo`），共用辅助（路径/世界句柄/EUID 解析、动作等待、JSON 与 `dynamic_parser` 序列化值解码、忙碌守卫）在 `Shared.wo`（瓦片地图/图集共用的状态解析、属性/uniform 转换与 JSON 构造在 `TilemapCommon.wo`）；动画/瓦片编辑器的文档级操作分别放在 `Editor/Animation/DocumentApi.wo` 与 `Editor/TilemapEditor/DocumentApi.wo`；由 `main.wo` 导入即注册。

### 依赖分层

`Mcp.wo` 不依赖 `Connection.wo`：`Mcp::handle` 通过一个回调（`Mcp::ToolRunner`）获得「把工具调用交给主线程推进」的能力，因此 MCP 协议层可以在没有 socket 的情况下单独驱动。三个 REPL 操作全部实现在 `Session.wo`，REST 路由与 MCP 工具只是同一份实现的两种绑定。

---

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

---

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

---

## HTTP 传输层

| 方法 | 路径 | 用途 |
| --- | --- | --- |
| POST | `/mcp` | MCP 端点 |
| POST | `/repl/sessions` | 打开会话 |
| POST | `/repl/sessions/{句柄}/eval` | 在会话中求值，正文 `{"code": "..."}` |
| DELETE | `/repl/sessions/{句柄}` | 关闭会话 |

三个 REST 端点是 REPL 操作的调试入口，与对应的 MCP 工具行为完全相同。

| 情形 | 状态码 | 正文 |
| --- | --- | --- |
| 打开成功 | 201 | `{"session": "<句柄>"}` |
| 求值完成（不论代码执行成败） | 200 | 求值结果（见下节） |
| 请求正文不是 JSON 对象，或缺少字符串字段 `code` | 400 | `{"error": "<原因>"}` |
| 句柄不存在或已关闭 | 404 | `{"error": "<原因>"}` |
| 服务正在停止 | 503 | `{"error": "<原因>"}` |
| 关闭成功 | 204 | 无 |
| 关闭不存在的句柄 | 404 | `{"error": "<原因>"}` |

通用规则：

- **连接**：HTTP/1.1 默认 keep-alive，客户端要求 `Connection: close` 时在应答后关闭；HTTP/1.0 只有客户端明确要求才保持。应答的 HTTP 版本与请求一致。
- **来源校验**：带 `Origin` 头的请求一律 403，且不返回任何 CORS 头——本服务只面向本机进程，不提供网页访问。这是 MCP 规范要求的 DNS 重绑定防护。
- **正文类型**：带正文的 POST，其 `Content-Type` 必须是 `application/json`（允许 `; charset=utf-8` 之类的参数），否则 415。
- **`Expect: 100-continue`**：先回 `100` 再读正文。curl 发送较大的正文时会先等这个确认。
- **路由失败**：路径不存在 → 404；路径存在但方法不支持 → 405，并带 `Allow` 头。
- **应答正文**：除 204 之外一律是 JSON（`Content-Type: application/json`）。空正文（如通知的 202）显式带 `Content-Length: 0`，否则客户端会一直等到连接关闭。

---

## REPL：三个操作

| 操作 | 入参 | 成功结果 |
| --- | --- | --- |
| 打开会话 | — | `{"session": "<句柄>"}` |
| 求值 | `session`、`code` | `{"status": "ok"}`，有回显时另有 `"value": "<回显>"` |
| 关闭会话 | `session` | `{"session": "<句柄>"}` |

求值失败时结果是 `{"status": "<种类>", "message": "<原因>"}`：

| `status` | 含义 |
| --- | --- |
| `compile_error` | 代码编译不过；`message` 是编译器的报错 |
| `incomplete` | 代码不完整：既不是以分号结尾的语句，也不是一个完整的表达式 |
| `runtime_error` | 执行过程中发生 Panic |
| `out_of_memory` | 内存不足 |

句柄不存在或已关闭不属于上表：它意味着这次求值根本没有发生，由各传输自行映射（REST → 404；MCP → 工具结果 `isError: true`）。

### 会话

- 会话是一个持久存在的 Woolang REPL 上下文。句柄是不透明的 GUID 字符串，可以直接放进 URL 路径。
- 同一会话内 `import`、`using`、变量与函数定义跨多次求值持续有效。新会话是全新的上下文——默认没有 `import je;`，要先执行 `import je;` 才能使用引擎 API。
- 同时存在的会话最多 64 个。超出时，最早打开且尚不在关闭中的会话被回收。
- **关闭是异步的，但语义是立即的。** 关闭请求当场把会话标记为「关闭中」：此后运行的求值任务（包括先前已经入队的）都视同句柄不存在。真正的释放作为任务交给主线程，与求值任务按入队顺序执行，所以不会用到已释放的上下文。
- 编辑器退出时全部会话释放。客户端重连后需要重新打开会话。

### REPL 语义

工具调用者（模型）必须知道下面几条，它们由 Woolang REPL 决定：

- 代码**带结尾分号**是语句：只执行，不回显。
- **单独一个结尾不带分号的表达式**会被求值并回显，回显就是结果里的 `value`。尾部有没有换行、空格不影响。
- 一次提交里**语句后面跟一个不带分号的表达式**（如 `let b = 5;\nb * 2`）会被判为 `incomplete`，而且整段不执行——连 `let b = 5` 也没有生效。表达式后面接语句则是编译错误。Woolang 没有带值的块表达式，所以要取值只能把表达式**单独提交一次**。
- `a + 2;` 这种带分号的表达式是编译错误（非 void 表达式不能单独作为语句）。
- 代码在编辑器主线程**同步**执行：求值期间编辑器的这一帧被占住，死循环会冻结编辑器；代码可以立即改动编辑中的项目。

---

## MCP 端点

`POST /mcp` 是唯一的 MCP 端点。每个请求是一条 JSON-RPC 消息，应答是一个 JSON 对象（本服务不使用 SSE 应答流）。

### 为什么是双时代

MCP 在 `2026-07-28` 做了不向下兼容的改动，只支持一边都会让另一类客户端连不上，所以端点在同一处同时服务两个时代：

| | 现代版（`2026-07-28`） | 旧版（`2025-03-26`、`2025-06-18`、`2025-11-25`） |
| --- | --- | --- |
| 开场 | 没有握手；每个请求在 `params._meta` 里声明协议版本与客户端能力 | `initialize` 握手，此后按协商出的版本工作 |
| 请求头 | `MCP-Protocol-Version`、`Mcp-Method`，`tools/call` 另有 `Mcp-Name`；都必须与正文一致 | 握手之后的请求带 `MCP-Protocol-Version` |
| 发现 | `server/discover` | `initialize` 的结果 |
| 结果 | 一律带 `resultType: "complete"`；`_meta` 里带服务端标识 | 旧版形状 |
| 缓存提示 | `server/discover`、`tools/list` 带 `ttlMs`、`cacheScope` | 没有 |
| `ping` | 不存在（按未知方法处理） | 有 |
| 未知方法 | HTTP 404 + `-32601` | HTTP 200 + `-32601` |

### 请求处理流程

传输层的校验（`Origin` → 403、`Content-Type` → 415、非 POST → 405）已在路由层完成，进入 `Mcp::handle` 之后：

1. **解析 JSON-RPC**（`JsonRpc::parse`）。正文不是合法 JSON → 400 + `-32700`；不是合法的 JSON-RPC 消息 → 400 + `-32600`。不支持数组形式的批量请求。无法得知请求 id 时，应答里的 `id` 写 `null`。
2. **通知与应答**。没有 `id` 的是通知，没有 `method` 的是客户端对服务端请求的应答（本服务不发出请求，收下即可）。两者都回 202，无正文。
3. **判定时代**（按每个请求独立判定，不依赖连接或此前请求）：
   - `params._meta` 里带有保留键 `io.modelcontextprotocol/protocolVersion`，或者请求头 `MCP-Protocol-Version` 的值是 `2026-07-28` → 现代版；
   - `initialize` 一律按旧版处理；
   - 其余 → 旧版。

   旧版请求也可以带 `_meta`（例如 `progressToken`），所以只有保留键才算数。现代版客户端漏写 `_meta` 时会因版本头被认成现代版，于是得到的是现代版的错误应答，而不是被按旧版语义处理。
4. **校验并分发**，见下两节。

### 现代版

请求按下面的顺序校验，任何一步失败都立即返回：

| 顺序 | 检查 | 失败时应答 |
| --- | --- | --- |
| 1 | `params._meta` 是对象，且含字符串 `io.modelcontextprotocol/protocolVersion` 与对象 `io.modelcontextprotocol/clientCapabilities` | 400 + `-32602` |
| 2 | 声明的版本是 `2026-07-28` | 400 + `-32022`，`data` 为 `{"supported": ["2026-07-28"], "requested": "<声明的版本>"}` |
| 3 | 请求头 `MCP-Protocol-Version`、`Mcp-Method` 与正文一致；`tools/call` 的 `Mcp-Name` 与 `params.name` 一致。头缺失也算不一致；比较前去掉首尾空白 | 400 + `-32020` |
| 4 | 方法已实现 | 404 + `-32601` |

| 方法 | 结果 |
| --- | --- |
| `server/discover` | 服务端支持的协议版本、能力、给模型的说明；`ttlMs: 3600000` |
| `tools/list` | 工具表；`ttlMs: 300000` |
| `tools/call` | 执行工具 |

所有结果都带 `resultType: "complete"` 与 `_meta["io.modelcontextprotocol/serverInfo"]`。列表类结果按规范带缓存提示，`cacheScope` 都是 `"public"`（内容对所有客户端相同）。`server/discover` 的结果：

```json
{
  "jsonrpc": "2.0", "id": 1,
  "result": {
    "resultType": "complete",
    "supportedVersions": ["2026-07-28"],
    "capabilities": { "tools": { "listChanged": false } },
    "instructions": "……给模型的使用说明……",
    "ttlMs": 3600000,
    "cacheScope": "public",
    "_meta": {
      "io.modelcontextprotocol/serverInfo": { "name": "JoyECS Editor", "version": "<引擎版本>" }
    }
  }
}
```

### 旧版

客户端以 `initialize` 开场，服务端回握手结果，之后客户端发 `notifications/initialized`（服务端回 202），再发其余请求。

`initialize` 的结果：

```json
{
  "protocolVersion": "2025-11-25",
  "capabilities": { "tools": { "listChanged": false } },
  "serverInfo": { "name": "JoyECS Editor", "version": "<引擎版本>" },
  "instructions": "……给模型的使用说明……"
}
```

`protocolVersion` 按协商决定：客户端请求的版本在受支持的旧版本之列就原样回显，否则回最新的旧版本 `2025-11-25`。

握手之后的请求如果带 `MCP-Protocol-Version`，其值必须是三个受支持的旧版本之一，否则 400 + `-32602`。

| 方法 | 结果 |
| --- | --- |
| `initialize` | 握手结果 |
| `ping` | `{}` |
| `tools/list` | `{"tools": [...]}` |
| `tools/call` | 执行工具 |

### 错误码汇总

| 情形 | HTTP 状态 | JSON-RPC 错误码 |
| --- | --- | --- |
| 正文不是合法 JSON | 400 | `-32700` |
| 不是合法的 JSON-RPC 消息（含批量请求、`jsonrpc` 不是 `"2.0"`、`id` 为 `null` 或类型不对） | 400 | `-32600` |
| 现代版：`_meta` 缺少必需字段 | 400 | `-32602` |
| 现代版：协议版本不支持 | 400 | `-32022` |
| 现代版：请求头缺失或与正文不一致 | 400 | `-32020` |
| 现代版：方法不存在 | 404 | `-32601` |
| 旧版：`MCP-Protocol-Version` 不是受支持的旧版本 | 400 | `-32602` |
| 旧版：方法不存在 | 200 | `-32601` |
| `tools/call`：参数不合法或工具不存在 | 200 | `-32602` |
| `tools/call`：服务正在停止 | 200 | `-32603` |

现代版把请求本身不合格（`_meta`、版本、请求头、未知方法）的情况映射成 4xx，其余仍是 200。这样双时代的客户端可以凭 HTTP 状态与应答体判断对端是不是现代版服务器。

### 不支持的 MCP 机制

- **SSE 应答流**：所有应答都是单个 JSON 对象，因此没有进度通知、服务端发起的交互（MRTR）与 `subscriptions/listen`。
- **协议级会话**：`Mcp-Session-Id` 被忽略；`GET`、`DELETE` `/mcp` 返回 405。
- **取消**：客户端断开连接不会中止已经入队、正在执行或等待中的求值与工具调用，只是应答写不回去。
- **批量请求**与已废弃的 HTTP+SSE 传输（`2024-11-05`）。
- **`x-mcp-header` 与 `Mcp-Param-*`**：工具表没有声明任何参数镜像到请求头。
- **`Mcp-Name` 的 Base64 哨兵编码**：比较 `Mcp-Name` 与正文时按原文比较。本服务的工具名都是 HTTP 头安全的 ASCII，合规客户端不会用到这种编码；将来若有非 ASCII 的工具名，需要先解码再比较。

---

## 工具

| 工具 | 参数 | 作用 |
| --- | --- | --- |
| `woolang_repl_open` | — | 打开新会话，返回句柄 |
| `woolang_repl_eval` | `session`、`code` | 在会话中求值 |
| `woolang_repl_close` | `session` | 释放会话 |
| `editor_log_query` | `count?` | 查询最近的引擎日志 |
| `editor_panic_query` | — | 查询正在展示的 Panic 窗口 |
| `editor_status_get` | — | 编辑器整体状态：项目是否就绪、世界冻结/恢复过渡、调试运行/过渡、窗口/世界计数、`busy`/`editable` |
| `editor_type_list` | `kind?`、`name_filter?` | 列出已注册的组件/系统类型 |
| `editor_type_get` | `name` | 某类型的成员列表与成员类型 |
| `editor_project_get` | — | 项目路径映射、editor 脚本是否存在、声明/已装载模块、ToWoo 清单 |
| `editor_resource_list` | `path?`、`include_hidden?` | 列出目录条目：资产种类、大小、隐藏标记、伴生文件 |
| `editor_world_list` | — | 所有已打开世界的句柄、路径、dirty/undo、实体/系统计数、聚焦 |
| `editor_world_get` | `world` | 单世界完整状态：系统、选中 EUID、相机、gizmo、锁定鼠标 |
| `editor_entity_list` | `world`、`include_internal?`、`name_filter?`、`component_filter?`、`offset?`、`limit?` | 列出实体：EUID、名称、父子关系、组件名、预设体、隐藏标记 |
| `editor_entity_get` | `world`、`euid`、`include_internal?` | 实体详情：组件成员序列化值/JSON 值、局部/世界变换、材质摘要 |
| `editor_world_create` | — | 新建空白世界（默认系统/摄像机），返回句柄 |
| `editor_world_open` | `path` | 从 `.je4world` 打开世界 |
| `editor_world_save` / `editor_world_save_as` / `editor_world_save_all` | `world`、`path?`、`overwrite?` | 保存、另存为、保存全部（无弹窗） |
| `editor_world_close` | `world`、`discard?` | 关闭世界视口并销毁世界（dirty 须显式 discard） |
| `editor_world_rename` | `world`、`name` | 仅改世界显示名（重建视口） |
| `editor_world_undo` / `editor_world_redo` | `world` | 撤销/重做并等待落实 |
| `editor_world_system_add` / `remove` / `move` | `world`、`system`、`group?` | 增删/移动世界系统（立即启用 / 调试运行） |
| `editor_entity_presets_list` | — | 实体快速创建预设与常用组件组合清单 |
| `editor_entity_create` | `world`、`name?`、`components`、`position?` | 新建实体（CreateEntity 可撤销） |
| `editor_entity_create_preset` | `world`、`preset`、`position?` | 按预设创建实体 |
| `editor_entity_instantiate_prefab` | `world`、`path`、`position?` | 从 `.je4entity` 实例化预设体 |
| `editor_entity_destroy` / `rename` | `world`、`euid`、`name?` | 销毁 / 重命名实体 |
| `editor_entity_copy` / `paste` | `world`、`euid` / `position?` | 共享实体剪贴板复制 / 粘贴 |
| `editor_entity_attach` / `detach` | `world`、`child_euid`/`parent_euid` 或 `euid` | 建立/解除父子挂接（保持世界位置） |
| `editor_entity_set_transform` | `world`、`euid`、`position?`、`rotation?`、`scale?`、`space?` | 便捷设置局部/世界变换 |
| `editor_component_add` / `add_preset` / `remove` | `world`、`euid`、`component` / `preset` | 添加/组合添加/移除组件 |
| `editor_component_set_member` / `set_members` | `world`、`euid`、`component`、`member`、`value: dynamic` | 设置单个/批量组件成员值（ModifyComponentMember） |
| `editor_material_set_shape` | `world`、`euid`、`path?` | 设置/清除模型（ModifyEntityShape） |
| `editor_material_add_shader` / `remove_shader` / `move_shader` | `world`、`euid`、`path`/`index`/`from`/`to` | 编辑着色器列表 |
| `editor_material_set_uniform` | `world`、`euid`、`shader_index`、`name`、`value: dynamic` | 设置可写 uniform |
| `editor_material_set_texture` | `world`、`euid`、`pass`、`path?` | 绑定/解绑纹理通道 |
| `editor_prefab_save` / `update` / `update_data` / `unlink` / `get` | `world`、`euid`、`path`、`overwrite?` | 预设体保存/更新/同步/解除/读取 |
| `editor_resource_mkdir` / `rename` / `move` / `delete` / `create` | `path`、`name?`、`target_dir?`、`kind?`、`overwrite?` 等 | 项目资源文件操作与按种类创建资产 |
| `editor_diagnostics_get` | — | 引擎/平台/项目/世界/模块诊断信息 |
| `editor_shader_update` | `path?` | 更新单个/全部着色器并刷新世界与瓦片地图引用 |
| `editor_types_reload` | — | 冻结世界并重载 `resource/editor/*.wo` |
| `editor_towoo_list` / `editor_towoo_recompile` | — | ToWoo 清单 / 强制重编译（冻结世界） |
| `editor_module_list` | — | 原生模块声明/装载/运行时动态库清单 |
| `editor_texture_properties_get` / `set` | `path`、`color_space?` | 读取/写入 `.je4texture` |
| `editor_audio_properties_get` / `set` | `path`、`streaming?`、`format?`、`quality?` | 读取/写入 `.je4audio` |
| `editor_audio_buses_get` / `set` / `reset` | `buses`（key + gain）、`save?` | 读取/设置/重置音频总线增益 |
| `editor_world_history_get` | `world` | 世界编辑历史：dirty/undo/redo、history_length/index、pending_operations、entries（index/description/applied） |
| `editor_viewport_camera_set` | `world`、`position?`、`rotation?`、`is_2d?`、`light_2d?`、`orthographic_scale?`、`perspective_fov?`、`lock_mouse?` | 调试相机位姿/2D 投影/2D 光照/锁鼠标 |
| `editor_viewport_gizmo_set` | `world`、`mode?`、`space?`、`layer?`、`lock_mouse?` | gizmo 模式/参考系/编辑层/锁鼠标 |
| `editor_viewport_select` | `world`、`euid?` | 按 EUID 选中实体；省略 euid 清空选中 |
| `editor_viewport_ui_view_set` | `world`、`zoom?`、`offset?`、`edit_locked?` | UI 编辑视图缩放/平移/编辑锁定 |
| `editor_entity_duplicate` | `world`、`euid`、`position?` / `offset?` | 复制实体（可撤销 CreateEntity，保留 prefab 差异） |
| `editor_collider_autofit` | `world`、`euid`、`circle_fit?` | Box/Circle/Capsule 碰撞体自动适配（ModifyComponentMember） |
| `editor_debug_run_start` / `stop` / `status` / `set_ui_visible` | — / `visible` | 调试运行开始/停止/状态/运行期编辑器 UI 显隐 |
| `editor_resource_open` | `path` | 用编辑器方式打开资源：世界/动画/瓦片/图集/图片属性/wav 属性/workflow 集 |
| `editor_resource_create_workflow` | `path`、`eval_nodes?`、`flow_nodes?`、`types?` | 创建 Workflow 集骨架与节点/类型模板、生成 nodes.wo 清单 |
| `editor_workflow_list` / `get` / `create` / `save` / `graph_edit` | `path`、`graph?`、`extra?`、`overwrite?`、`op`、`node_uid?`、`from_uid?`、`to_uid?`、`input?`、`value?`、`saved_data?`、`node_data?`、`position?` | 列出/读取/创建/保存 `.je4workflow` 原始图数据，以及节点删除/复制/连线/断线/输入值与节点数据/位置编辑 |
| `editor_towoo_vfs_generate` | — | 重新生成 `.temp/vfs` |
| `editor_module_build` | `module`、`config?` | 后台 CMake 构建；debug 冻结世界并热重载，release 仅编译 |
| `editor_module_create` | `name`、`directory?`、`build?` | 新建 `.je4module` 目录与模板文件，可选立即构建装载 |
| `editor_module_type_create` | `module`、`kind`、`name`、`members?`、`build?` | 生成组件/系统源文件并可选构建热重载 |
| `editor_export_worlds_list` / `settings_get` / `settings_set` | — / 设置字段 | 导出可选启动世界清单；导出设置读取/校验并保存 `.temp/export_settings.toml` |
| `editor_export_run` / `status` / `cancel` | `worlds?`、`resolution?`、`image_size_mb?`、`script_debug_level?` | 后台导出（删除重建 `.export`，等待完成）、状态/日志查询（含 `cancel_requested`）与协作式取消 |
| `editor_animation_get` / `status_get` | `path?`、`action?`、`max_keys_per_track?` | 读取动画文档（文件或打开的编辑器）与窗口状态 |
| `editor_animation_action_*` | `path?`、`action`、`loop?`、`duration?`、`new_name?`、`file`/`output` | 动作增删改/更新/复制/导入/导出 |
| `editor_animation_track_*` | `path?`、`action?`、`track_index?`、`component`/`member`/`uniform`、`type_name?`、`value?`、`additive?` | 组件成员/uniform 轨道增删与叠加设置 |
| `editor_animation_key_*` / `keys_*` | `path?`、`action?`、`track_index`、`key_index?`、`time?`、`value?`、`interp?`、`tangent?`、`tangent_in/out?`、`keys?`、`targets?` | 关键帧增改删、全轨道补帧、复制粘贴 |
| `editor_animation_event_*` / `spritesheet_generate` | 事件时间/名称/下标；`cols`/`rows`/`frame_time?` | 事件增改删；精灵表 offset/tiling 轨道生成 |
| `editor_animation_save` / `undo` / `redo` | `path?` | 保存动画文档（flush 值编辑）/快照撤销重做 |
| `editor_tilemap_get` / `create` / `save` / `save_as` / `resize` | `path?`、`layer?`、`region?`、`width?`、`height?`、`tile_px?`、`layer_name?`、`shader?`、`overwrite?`、`output?` | 地图读取/创建/保存另存/尺寸调整 |
| `editor_tilemap_layer_*` | `path?`、`layer`、`name?`、`visible?`、`locked?`、`z?`、`rend_queue?`、`selfshadow*?`、`blockshadow*?`、`shader?`、`uniforms?`、`slot?`、`texture?`、`new_position?` | 图层增删移与属性/样式着色器/纹理槽 |
| `editor_tilemap_tileset_ref_add` / `remove` | `path?`、`tileset` / `tileset_index` | 图集引用表维护 |
| `editor_tilemap_get_cell` / `set_cell` / `draw_rect` / `flood_fill` / `stamp` | `path?`、`layer`、坐标/区域、`clear?`、`value?`、`tileset_index?`、`tile_id?`、`auto?` 等 | 格子读取与可撤销绘制笔划（单格/矩形/填充/图章） |
| `editor_tilemap_get_cell_properties` / `set_cell_property` / `clear_cell_property` | `cells`、`name?`、`type_name?`、`value?` | 逐格属性覆盖读取/批量设置/清除（无撤销） |
| `editor_tilemap_undo` / `redo` | `path?` | 地图绘制笔划撤销/重做 |
| `editor_tileset_get` / `create` / `save` / `save_as` | `path?`、`tile_id?`、`offset?`、`limit?`、`name?`、`overwrite?`、`output?` | 图集读取（源/schema/瓦片元数据）与创建保存另存 |
| `editor_tileset_source_add` / `remove` / `source_extra_add` / `remove` / `set_pass` | `path?`、`source_index?`、`texture`、`tile_px?`、`pass?`、`extra_index?` | 图集源纹理与附加层级维护 |
| `editor_tileset_property_add` / `remove` / `set_default` | `path?`、`name`、`type_name?`、`default?`、`value?` | 图集属性 schema 与默认值 |
| `editor_tileset_tiles_set` / `tile_variants_*` / `tile_set_property` / `tile_clear_property` | `path?`、`tile_ids`、`tile_id?`、`variant_tile_id?`、`name?`、`walkable?`、`kind?`、`normal?`、`audio_*?`、`value?` | 瓦片元数据/自动图块变体/瓦片默认属性 |

工具在启动时注册到 `Tool.wo` 的注册表，运行期间不变。`capabilities` 里声明了 `tools.listChanged: false`，客户端可以缓存工具表。

### 结构化编辑器工具约定（Phase 1–3）

`editor_*` 结构化工具按 `MCP_TODO_LIST.md` 分阶段实现：Phase 1（P0）只读查询、Phase 2（P1）核心编辑闭环与 Phase 3（P2 专有编辑器与运行，及部分 P3）已落地；写操作一律走 Practice 可撤销动作并等待结果（不弹窗），文件/属性写入等不可撤销操作在工具描述中注明。公共约定：

- **世界句柄。** 统一由 `editor_world_list` 返回 `handle`：已保存世界为 `@/` 运行时路径；未保存世界分配会话句柄 `session:<n>`（首次出现在 `editor_world_list` 时按需分配，世界关闭即失效，仅本次编辑器会话内有效）。世界工具都按句柄解析 `WorldEditorViewport`，不依赖窗口标题；未知句柄返回 `isError`。也可直接传 `@/` 路径或 `!/` 路径。
- **资源路径。** 输入接受 `@/`（项目根）、`!/`（宿主数据目录）与绝对/相对路径；`editor_resource_list` 返回的 `path` 同样归一为 `@/`、`!/`（项目内/宿主数据目录外为绝对路径）。隐藏规则与资源管理器一致：`.` 开头的名称与 `.je4cache` / `.je4texture` / `.je4audio` / `.je4project` 视为隐藏；伴生文件通过 `satellites` 列在源文件条目上。
- **实体 EUID。** 实体用调试 EUID（整数）定位。没有调试 EUID 的编辑器内部实体不列出；工具内不跨 `yield!` 持有 `entity` 句柄，每次都重新按 EUID 查询。
- **动态值。** 组件成员同时返回 `serialized`（`dynamic_parser` 序列化原文）与 `value`（按成员类型解码的 JSON 值）：`bool` 为布尔，整数/浮点为数字，`string`/`uuid`/`file_resource` 保持字符串，枚举为整数，向量与自定义扁平结构为数值数组。需要写入动态值时使用 `Shared::json_to_serialized`（支持 bool / int / real / string / array<dynamic>）。
- **参数类型。** `mcp_object!` 支持 `int` / `real` / `bool` / `string` / `array<T>` / 嵌套 `mcp_object` / `dynamic`（任意 JSON 值，用于类型由运行时决定的成员值/uniform 值，schema 为空对象不限制类型）；可选字段在类型后加 `?`，缺省时字段为 `option::none`，`inputSchema` 里对应 `"type": "boolean"` 等标准 JSON Schema 类型且不列入 `required`。
- **忙碌守卫与等待。** `editor_status_get` 汇报 `project_ready` / `worlds_frozen` / `debug_run_active` / `busy` / `editable`。写工具在入口用 `Shared::busyReason()` 拒绝冻结/恢复过渡与调试运行期间的操作；结构变更用 `Practice::doActionTracked` 提交，再 `await! Shared::waitActionOnViewport(vp, ticket)` 等待动作落实（失败原因原样作为 `isError` 返回，不弹模态框）。
- **冻结类工具。** `editor_types_reload` 与 `editor_towoo_recompile` 直接调用 `WorldEditorViewport::freezeAllWorlds/restoreAllWorlds`（不经过模态 FreezeWorldsTodo），冻结期间重建世界与视口：已保存世界保持原 `@/` 句柄，未保存世界的会话句柄会变化。ToWoo 重编译在后台线程执行并在主线程逐帧等待。
- **资源写入边界。** `editor_resource_mkdir/rename/move/delete/create` 只允许操作项目根目录（`workpath()`）内的路径；删除 `.je4module` 目录需显式 `force=true`；资源重命名/移动会同步搬移 `.je4cache/.je4texture/.je4audio` 伴生文件，并对已打开的 `.je4world` 重定向视口路径。
- **不可撤销写入。** 实体/组件/材质/预设体关联/世界系统与撤销重做走 Practice 动作；资源文件读写、`.je4texture`/`.je4audio` 属性写盘、预设体文件本体写入、ToWoo 脚本编译、音频总线设置与导入/导出类操作不可撤销（相应工具描述已注明）。
- **空值。** 结果 JSON 字段统一 snake_case；缺省/空值字段以 JSON `null` 表示。
- **视口与调试运行。** `editor_viewport_camera_set` 按 CameraControl 规则切换 `Camera::OrthoProjection / PerspectiveProjection`（切到 2D 归零旋转并解除环视锁定；`orthographic_scale` / `perspective_fov` 直接写在新加组件句柄上），组件命令落地后重新查询调试相机返回状态。`editor_debug_run_*` 通过编辑器既有的 DebugRun 流程；停止后从运行前快照重建世界，运行期改动全部丢弃，未保存世界的 `session:<n>` 句柄会变化。
- **动画/瓦片文档工具。** 编辑类工具都接受可选 `path`：省略时操作当前打开的对应编辑器窗口（未打开报错），给出路径时打开或切换到该文件（编辑器当前打开另一个文件且有未保存修改时返回错误）；窗口创建是异步的，解析函数会逐帧等待窗口注册。编辑作用于编辑器窗口的 `EditorState`（同步 UI、dirty 与快照撤销）。动画动作级操作（新建/删除/改名/复制/导入/导出）不入撤销栈；瓦片地图仅绘制笔划（单格/矩形/填充/图章）可撤销，图层/尺寸/逐格属性/图集编辑不可撤销。`editor_tilemap_save` 同时保存地图会话中被修改的关联图集（须已有路径）；`editor_tileset_property_set_default` 因引擎无直接 setter，通过移除并重新添加 schema 定义实现，会把属性顺序移到末尾。大网格读取需用 `region` 并限制在 65536 格内。
- **模块与导出。** 模块构建使用隐藏的 `ModulePrepare` 工作线程执行 CMake，工具逐帧等待并可返回日志末尾；debug 配置成功后经冻结→后台线程热重载→解冻恢复世界（期间句柄变化同冻结工具），release 仅编译不装载；`editor_module_create` / `editor_module_type_create` 默认创建后立即 DEBUG 构建（可传 `build=false` 仅写文件）。`editor_export_run` 会先删除并重建项目 `.export`（破坏性），使用 `ExportSettings` 当前压缩设置，参数 `resolution`/`image_size_mb`/`script_debug_level`（调试等级覆盖仅本次生效，不写入设置）；后台打包并在工具内等待完成，失败返回含最近日志的错误；`editor_export_status` 可查询进行中/最近一次导出的日志与结果（含 `cancel_requested`，导出结束后复位）；`editor_export_cancel` 请求协作式取消（后台线程在下一个文件/阶段边界停止并中止资源镜像写入器），`editor_export_run` 随之以「导出已取消」失败返回且 `.export` 可能不完整；正在执行的单个大文件打包或 CMake 模块编译需完成后才响应取消；每次导出开始前取消标志自动重置。
- **Workflow 集。** `editor_resource_open` 对 `*.je4workflows` 目录调用 `Workflow::openWorkflowSet` 经 dumpling 加载集内 `editor.wo` 注册节点并打开编辑器；`editor_resource_create_workflow` 按模板生成 `.gitattributes`/`editor.wo`/`runtime.wo`/`nodes.wo` 与 `nodes/types/.gitkeepme`，可选 `eval_nodes`/`flow_nodes`/`types` 生成声明文件并在 `nodes.wo` 写入 `export import nodes::...` / `nodes::types::...`。`editor_workflow_list/get/create/save/graph_edit` 直接操作 `.je4workflow` 的 TOML 原始图数据（不依赖当前进程注册的节点类型，也不刷新已打开的 Workflow 编辑器窗口）：`list` 递归扫描集目录；`get` 返回 `graph`/`extra` 的 JSON；`create` 生成空图；`save` 可整体替换 `graph`（须含 `nodes`/`links` 数组）和/或 `extra`；`graph_edit` 支持 `remove_node`、`clone_node`（复制现有节点并生成全新 GUID/引脚 UID，位置取原位置偏移 (40,40) 或指定 `position`）、`connect`/`disconnect`（校验引脚归属；类型兼容性由引擎重新打开时校验，不兼容连线会被丢弃）、`set_input_data`（`saved_data` 原文优先，否则 `value` 经 `json_to_serialized` 写入，均省略则清除）、`set_node_data`、`set_position`。这些操作直接写盘、无撤销；不支持按节点类型新增节点（节点类型注册表在集内 `editor.wo` 的独立 dumpling 程序实例中，主进程不可见），可用 `save` 写入完整节点或 `clone_node` 复制现有节点。

每个工具结果都包含两部分：

- `content`：给模型看的文本，`[{"type": "text", "text": "……"}]`；
- `structuredContent`：结构化数据（求值结果 JSON 或 `{"session": ...}`），执行失败时没有。

失败分成两层，模型可据此决定下一步：

| 层次 | 表现 | 例子 |
| --- | --- | --- |
| 协议错误 | JSON-RPC 错误应答，`-32602` | 工具不存在；缺少必填参数，或参数类型不符 |
| 工具执行失败 | 正常应答，结果里 `isError: true` | 编译错误；代码不完整；句柄不存在或已关闭 |

句柄不存在属于后者：模型看到之后重新打开会话即可，不必重新拉取工具表。

`woolang_repl_eval` 成功时的结果（`result` 的内容；最后两项只在现代版出现）：

```json
{
  "content": [ { "type": "text", "text": "42" } ],
  "isError": false,
  "structuredContent": { "status": "ok", "value": "42" },
  "resultType": "complete",
  "_meta": {
    "io.modelcontextprotocol/serverInfo": { "name": "JoyECS Editor", "version": "<引擎版本>" }
  }
}
```

### 工具函数

工具函数是 `async!` 函数，用 `decorator![Tool::register(...)]` 注册；参数是一个 `mcp_object!` 类型，返回 `result<Tool::Response, string>`：

```wo
decorator![Tool::register("example", "给模型看的工具说明")]
async! func example(req: ExampleRequest)=> result<Tool::Response, string>
{
    // 在主线程上执行，可以直接访问编辑器状态
    // …发起一个要若干帧才完成的编辑器操作…

    // 要等编辑器执行完才有结果：让出若干帧，每帧推进一次
    while (!finished())
        yield!;

    return result::ok(Tool::Response::success("给模型看的文本", option::value(/* 结构化数据 */)));
}
```

- **等待。** `yield!` 让出一帧，`await!` 等另一个 async 任务（`pkg::async`）。等待期间编辑器照常运行，其他连接的请求照常处理；工具函数返回之后，结果才回给客户端。不等待的工具在第一次 flush 里执行完毕。
- **同步段。** 两次 `yield!` 之间是同步执行的，会占住主线程的这一帧：耗时的循环要么拆成多次 `yield!`，要么交给后台线程。
- **返回。** `result::ok` 是成功，`Response` 里的文本与结构化数据原样回给模型；`result::err` 是执行失败（`isError: true`），原因给模型看。参数不合法由框架判为协议错误，工具函数拿到的参数一定符合声明的类型。
- **没有超时。** 工具一直不返回，这次调用就一直等着，直到服务停止。

---

## 安全与限制

- **执行的是任意代码。** `woolang_repl_eval` 在编辑器主线程、以编辑器的全部权限运行，能读写文件、改动编辑中的项目。任何连上 `127.0.0.1:23365` 的本机进程都拥有这种权限。
- **没有鉴权。** 目前只有 `Origin` 校验与本机绑定，能防止网页经 DNS 重绑定发起的访问，防不了本机上的其他进程。MCP 规范建议 HTTP 传输实现鉴权。
- **没有请求体大小限制与速率限制**（以 `pkg::http` 自身的限制为准），只有连接数与会话数的上限。
- **求值会阻塞编辑器**，见「REPL 语义」。工具函数在两次 `yield!` 之间同理。

---

## 在此基础上开发

### 新增一个工具

1. 新建 `builtin/editor/Editor/MCPTools/<Tool>.wo`（命名空间 `JEEditor::Editor::MCPTools::<Tool>`），在 `main.wo` 里 `import` 它——导入即注册。文件需要 `import pkg::async;`、`import pkg::decorator;` 与 `McpServer::Tool`、`McpServer::Type`。
2. 用 `mcp_object!` 声明参数类型：每个字段写 `名字: 类型: "描述"`，类型后加 `?` 的是可选字段。支持 `int` / `real` / `bool` / `string` / `array<T>` / 嵌套 `mcp_object` / `dynamic`（任意 JSON 值）；字段与描述生成 `inputSchema`（如 `bool` → `"type": "boolean"`），也用来解析 `arguments`。
3. 写工具函数并用 `decorator![Tool::register("工具名", "描述")]` 注册（见「工具函数」）。描述是模型判断何时调用、如何传参的唯一依据，参数上的约束与容易踩的坑都要写进去（`woolang_repl_eval` 的描述就是范例）。
4. 工具函数在主线程上执行，可以直接访问编辑器状态；需要等待时 `yield!`，不要用阻塞的方式等。共用辅助在 `Editor/MCPTools/Shared.wo`：路径归一（`resolveResourcePath` / `runtimeResourcePath`）、世界句柄（`worldHandle` / `resolveWorld`）、实体查找（`findEntityByEuid`）、动态值解码（`serialized_member_to_json` / `json_to_serialized`）与忙碌守卫（`busyReason`）；动作落实用 `doActionTracked` + `await! Practice::waitAction(ticket)`。
5. 执行过程中可以预期的失败（找不到对象、操作不被允许）返回 `result::err`（`isError: true`）并说明原因；只有请求本身不合法才是协议错误，框架已经代为处理。

如果工具表在运行期间会变化，需要把 `capabilities` 里的 `tools.listChanged` 改成 `true`，并相应调整缓存提示——届时还需要给客户端推送变更通知的途径（`subscriptions/listen`），目前尚未实现。

### 新增一类 MCP 能力

resources、prompts 等能力除了各自的方法之外，还涉及三处：`capabilities()` 的声明、`dispatch_modern` 与 `legacy_request` 的方法分发，以及 `server/discover` 的结果。现代版的列表类结果必须经 `cacheable(...)` 补上 `ttlMs` 与 `cacheScope`。

### 新增一个 REST 路由

在 `Connection.wo` 的 `dispatch` 里按路径分发。路由只做传输层的事（校验、取路径参数、选状态码），业务逻辑放进 `Session.wo` 一类的模块，让它能同时被 MCP 工具复用。

### JSON 输出

- `nil` 序列化为 JSON 的 `null`，所以未知请求 id 的应答直接往 map 里放 `nil` 即可（见 `JsonRpc::reply_error_data`）。
- `option::none` 不能放进要序列化的结构：序列化会失败（`serialize` 返回 `none`）。可选成员要么放解包后的值，要么不放。
- F-string 不支持 `\"` 转义。含 JSON 引号的文本用普通字符串拼接，或用 `@"..."@` 原始字符串。
- 构造 JSON 对象的惯用写法是可变 map：

  ```wo
  let r = {}mut: map<dynamic, dynamic>;
  r->set("key" as dynamic, value as dynamic);
  return r as dynamic;
  ```

### 验证

- **编译检查**：在仓库根目录执行 `baozi check builtin/editor/main.wo`（按包入口检查；多个 check 必须串行）。
- **手动验证**：启动编辑器后用 curl 直接发请求。

  ```sh
  # REST
  S=$(curl -s -X POST http://127.0.0.1:23365/repl/sessions | sed 's/.*"session": *"\([^"]*\)".*/\1/')
  curl -s -H "Content-Type: application/json" -d '{"code":"import je;"}' http://127.0.0.1:23365/repl/sessions/$S/eval
  curl -s -H "Content-Type: application/json" -d '{"code":"1 + 1"}' http://127.0.0.1:23365/repl/sessions/$S/eval
  curl -i -X DELETE http://127.0.0.1:23365/repl/sessions/$S

  # MCP 旧版：握手
  curl -s -H "Content-Type: application/json" -d '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"curl","version":"0"}}}' http://127.0.0.1:23365/mcp

  # MCP 现代版：发现
  curl -s -H "Content-Type: application/json" -H "MCP-Protocol-Version: 2026-07-28" -H "Mcp-Method: server/discover" \
    -d '{"jsonrpc":"2.0","id":1,"method":"server/discover","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}}' \
    http://127.0.0.1:23365/mcp
  ```

- **客户端**：地址填 `http://127.0.0.1:23365/mcp`。建议写 `127.0.0.1` 而不是 `localhost`，后者可能先解析到 `::1`。
- **脱离引擎跑脚本**：导入了 `je` 的模块无法在引擎之外直接运行（`je/typeinfo.wo` 的全局初始化依赖引擎的原生函数），涉及编辑器状态或 `je` 的逻辑只能在编辑器进程里验证；`JsonRpc.wo`、`Reply.wo`、`Shared.wo` 这类不依赖 `je` 的模块可以用 `woolang` 解释器单独驱动。

---

## 已知限制与后续方向

以下是当前没有做、后续开发会碰到的事项：

- **编辑器的结构化工具。** Phase 1（P0 只读查询）、Phase 2（P1 核心编辑闭环）与 Phase 3（P2 及部分 P3）已落地：视口相机/gizmo/选中/UI 视图、调试运行、世界历史、实体复制、碰撞体自动适配、资源打开、Workflow 集创建、模块构建/创建/类型生成、VFS 生成、导出（世界列表/设置/执行/状态/取消）、动画编辑器全套、瓦片地图与图集编辑器全套、Workflow 原始图读取/创建/保存与节点/连线编辑，见上表与 `MCP_TODO_LIST.md`。尚未工具化：瓦片编辑器交互状态（活动图层/工具/画笔/缩放等纯 UI 状态）、Workflow 编辑器窗口内交互式节点类型浏览/按类型新增节点；系统资源管理器/VS Code/外部程序打开按设计不建议工具化；鉴权与高风险操作确认仍未实现。这些能力仍可通过 REPL 完成。
- **求值输出的回传。** `println` 等输出进入编辑器进程的标准输出，客户端看不到；目前能回传给模型的只有表达式的回显。`jedriver` 默认是没有控制台的 Win32 GUI 程序（`JE4_ENABLE_WIN32_CONSOLE` 关闭时），这些输出在编辑器里也无处可看。
- **鉴权。** 在开放更多会改动项目的工具之前，应当加上访问令牌之类的校验，以及在执行高风险操作前让用户确认的途径。
- **长耗时操作。** 工具可以 `yield!` 等待，但应答仍然只有最后的一次：没有进度通知，流式输出也做不了；除专用取消工具（目前仅 `editor_export_cancel`）外，通用工具调用没有取消机制。需要这些时要引入 SSE 应答流。
- **会话的空闲过期。** 现在只有数量上限，没有按时间回收；被客户端遗忘的会话要等到挤占上限或编辑器退出才释放。
- **`Mcp-Name` 哨兵解码、`x-mcp-header`**：见「不支持的 MCP 机制」。
- **服务开关。** 服务随编辑器无条件启动，没有配置项可以关闭或改端口。
