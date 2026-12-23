# 传输层与 MCP 协议

> 返回：[编辑器的 MCP 服务总览](../mcp.md)；REPL 语义见 [REPL 会话与语义](repl.md)，工具清单见 [工具清单与约定](tools.md)。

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

## 工具调用结果

每个工具结果都包含：

- `content`：内容块数组。通常至少有一个文本块 `{"type": "text", "text": "……"}`；支持视觉捕获的工具（`editor_viewport_screenshot`、`editor_screen_screenshot`）还会附带标准 MCP 图片块 `{"type": "image", "data": "<base64 PNG>", "mimeType": "image/png"}`，由客户端解码为多模态图片输入；
- `structuredContent`：结构化数据（求值结果 JSON、`{"session": ...}` 或截图元数据），执行失败时没有。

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
