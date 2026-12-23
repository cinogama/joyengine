# 开发指南

> 返回：[编辑器的 MCP 服务总览](../mcp.md)；工具清单见 [工具清单与约定](tools.md)，安全与限制见 [安全、限制与后续方向](limitations.md)。

## 工具函数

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
- **写操作约定。** 直接编辑世界/实体/组件/材质/预设体/世界系统的写工具入口检查 `Shared::busyReason()`（冻结/恢复过渡与调试运行停止过渡期间拒绝；调试运行中允许直接编辑运行期临时世界，句柄一律为唯一 `session:<n>`）；资源写入与热更新工具检查 `Shared::freezeReason()`（仅冻结/恢复过渡期间拒绝，调试运行中允许并可用 `Shared::warnIfDebugRun(r, detail)` 写入 `warning` 字段，提示组件数据保留但系统实例与 Context 重建）。写操作成功时在结构化结果里用 `Shared::putEffect(r, effect, detail)` 标注生效时机：`Shared::EFFECT_APPLIED`（已生效，可直接读回）、`Shared::EFFECT_NEXT_FRAME`（下一帧生效）、`Shared::EFFECT_FREEZE_REBUILD`（世界已冻结并重建完成，未保存世界句柄可能变化）；`effect_note` 写成“<时机>，<说明>”，说明只陈述返回时已成立的事实，不要再解释引擎何时应用变更（那是时机标记的事）；`Tool::Response::success` 会自动在文本末尾追加“生效时机：…”与“注意：…”（若带 `warning`）。调试运行中 `editor_world_create/open` 创建的是运行期临时世界，保存/另存/重命名运行期临时视口仍拒绝。
- **没有超时。** 工具一直不返回，这次调用就一直等着，直到服务停止。

## 在此基础上开发

### 新增一个工具

1. 新建 `builtin/editor/Editor/MCPTools/<Tool>.wo`（命名空间 `JEEditor::Editor::MCPTools::<Tool>`），在 `main.wo` 里 `import` 它——导入即注册。文件需要 `import pkg::async;`、`import pkg::decorator;` 与 `McpServer::Tool`、`McpServer::Type`。
2. 用 `mcp_object!` 声明参数类型：每个字段写 `名字: 类型: "描述"`，类型后加 `?` 的是可选字段。支持 `int` / `real` / `bool` / `string` / `array<T>` / 嵌套 `mcp_object` / `dynamic`（任意 JSON 值）；字段与描述生成 `inputSchema`（如 `bool` → `"type": "boolean"`），也用来解析 `arguments`。
3. 写工具函数并用 `decorator![Tool::register("工具名", "描述")]` 注册（见[工具函数](#工具函数)）。描述是模型判断何时调用、如何传参的唯一依据，参数上的约束与容易踩的坑都要写进去（`woolang_repl_eval` 的描述就是范例）。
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

- **脱离引擎跑脚本**：导入了 `je` 的模块无法在引擎之外直接运行（`je/typeinfo.wo` 的全局初始化依赖引擎的原生函数），涉及编辑器状态或 `je` 的逻辑只能在编辑器进程里验证；`JsonRpc.wo`、`Reply.wo`、`Shared.wo` 这类不依赖 `je` 的模块可以用 `woolang` 解释器单独驱动。
