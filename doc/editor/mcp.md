# 编辑器的 MCP 服务

JoyECS 编辑器内置一个本机 HTTP 服务，通过 [Model Context Protocol](https://modelcontextprotocol.io/)（MCP）把编辑器的能力开放给 AI 助手：支持 MCP 的客户端连上正在运行的编辑器之后，可以调用工具在编辑器进程内执行操作。目前提供的能力以 **Woolang REPL** 为主——让 AI 在编辑器主线程上求值一段 Woolang 代码，再经 `je` 脚本接口读写编辑中的项目；另有引擎日志与 Panic 窗口查询，以及编辑器的结构化编辑工具。它与编辑器的「Woolang REPL」面板是同一种能力的两种形态：面板面向人，本服务面向 AI。

服务代码位于 `builtin/editor/McpServer/`（命名空间 `JEEditor::McpServer`），随编辑器一起启动，只绑定 `127.0.0.1:23365`，目前没有开关，也没有鉴权。本文档只作总览与索引，具体内容拆分为以下分主题文档：

| 文档 | 内容 |
| --- | --- |
| [架构与线程模型](mcp/architecture.md) | 总览与设计原则、模块结构、依赖分层、线程模型、超时与上限、生命周期 |
| [传输层与 MCP 协议](mcp/transport.md) | HTTP 传输层、双时代 MCP 端点（现代版/旧版）、错误码、不支持的机制、工具调用结果与错误层次 |
| [REPL 会话与语义](mcp/repl.md) | REPL 三个操作、会话生命周期、Woolang REPL 求值语义 |
| [工具清单与约定](mcp/tools.md) | 全部 MCP 工具清单、结构化编辑器工具约定 |
| [开发指南](mcp/development.md) | 工具函数、新增工具/能力/REST 路由、JSON 输出、验证方法 |
| [安全、限制与后续方向](mcp/limitations.md) | 安全边界、已知限制与后续开发方向 |

> **术语**：MCP 规范把 `2026-07-28` 及之后的版本称为**现代版**（modern），把 `2025-11-25` 及更早、以 `initialize` 握手开场的版本称为**旧版**（legacy），同时支持两者的实现称为**双时代**（dual-era）。文档沿用这套术语。

## 快速连接

- **MCP 客户端**：地址填 `http://127.0.0.1:23365/mcp`。建议写 `127.0.0.1` 而不是 `localhost`，后者可能先解析到 `::1`。
- **REST REPL 调试入口**：`POST` / `DELETE` `/repl/sessions` 等端点，见 [传输层与 MCP 协议](mcp/transport.md#http-传输层)。
- **手动验证**：curl 示例与编译检查命令见 [开发指南](mcp/development.md#验证)。
