# REPL 会话与 `je` API 代码片段

编辑器的 MCP 服务提供一组 Woolang REPL 工具（`woolang_repl_open` / `woolang_repl_eval` / `woolang_repl_close`），可在编辑器进程内、编辑器主线程上求值 Woolang 代码。它是结构化 `editor_*` 工具之外的“万能逃生口”：适合纯 Woolang 计算、调用 `je` 引擎 API、用 `pkg::*` 工具读写文件、测试脚本片段。**读写编辑器世界/实体/资源仍优先用结构化的 `editor_*` 工具**。

> 重要：REPL 是通过独立的 `dumpling::Repl` 上下文编译求值的；不要指望在 REPL 里 `import builtin::editor::...` 去访问编辑器单例（会得到一份独立的模块实例，拿不到编辑器真正的状态）。编辑器状态请走 `editor_*` 工具；若需要未工具化的编辑器能力，考虑在项目中写脚本/资产并通过已有工具重载。

## 1. 三个操作

| 操作 | 入参 | 成功结果 |
| --- | --- | --- |
| 打开会话 `woolang_repl_open` | — | `structuredContent: {"session": "<句柄>"}` |
| 求值 `woolang_repl_eval` | `session`、`code` | `{"status": "ok"}`；有回显时另有 `"value": "<回显>"` |
| 关闭会话 `woolang_repl_close` | `session` | `{"session": "<句柄>"}` |

用同一个会话句柄在多次工具调用之间保持上下文；用完关闭。

求值失败的 `status` 与 `message`：

| `status` | 含义 |
| --- | --- |
| `compile_error` | 代码编译不过；`message` 是编译器报错 |
| `incomplete` | 代码不完整：既不是以分号结尾的语句，也不是一个完整的表达式 |
| `runtime_error` | 执行过程中发生 Panic（`message` 是固定提示，原因用 `editor_panic_query` / 日志看） |
| `out_of_memory` | 内存不足 |

会话句柄不存在或已关闭不属于上面的求值结果：在 MCP 中表现为工具执行失败（`isError: true`），说明这次求值根本没有发生。

### 会话生命周期

- 句柄是不透明的 GUID 字符串。同一会话内 `import`、`using`、变量与函数定义跨多次求值持续有效。
- **新会话是全新上下文，默认没有 `import je;`**——使用引擎 API 前先执行 `import je;`（以及其他需要的 `import je::...;`）。
- 同时存在最多 64 个会话；超出时最早打开且未在关闭中的会话会被回收。
- **关闭是异步的，但语义立即生效**：关闭请求当场把会话标记为“关闭中”，此前已入队或之后到达的求值都视同句柄不存在；真正的上下文释放在主线程按入队顺序执行，不会用到已释放的内存。
- 编辑器退出时全部会话释放；客户端重连后要重新 `open`（会话句柄与连接无关，但不会跨编辑器进程存活）。
- REST 调试入口（`POST /repl/sessions`、`POST /repl/sessions/{句柄}/eval`、`DELETE /repl/sessions/{句柄}`）与这三个工具共用实现，详见 [workflow.md](workflow.md#手工验证与-rest-调试端点)。

## 2. REPL 求值语义（必须记住）

1. **以分号结尾是语句**：只执行，不回显。可以在一次提交里写多条语句（`import je; import je::ecs;`）。
2. **单独一个结尾不带分号的表达式**会被求值并回显，回显在 `value`（文本）。尾部空白/换行不影响。
3. **语句后面直接跟一个不带分号的表达式会被判 `incomplete`，而且整段不执行**——连前面的语句（如 `let b = 5`）也不会生效。要取值，把表达式**单独提交一次**：

   ```text
   eval:  let b = 5;
   eval:  b * 2          -> value: "10"
   ```

4. **表达式后面接语句是编译错误**。
5. `a + 2;` 这种带分号的非 void 表达式单独作语句是编译错误（要丢弃值写 `do a + 2;`）。
6. 代码在**编辑器主线程同步执行**：求值期间编辑器这一帧被占住；**死循环会冻结编辑器**，重计算也会卡界面。不要在 REPL 里跑长循环/无限等待/创建大资源。
7. `println` 等输出进入编辑器进程的标准输出，**模型看不到**；能回传的只有表达式的回显（`value`）。需要把多步计算的结果带回来：把结果存到会话变量，下一次单独提交变量名；或把结果 `je::log(...)` 后通过 `editor_log_query(contains="...")` 查（但日志可能延迟/混杂）。优先用表达式回显。
8. 求值期间可以读写项目文件（见下）；但不要通过 REPL 修改 `.je4world`/`.je4animation`/`.je4tilemap`/`.je4tileset` 原始文件，这类资产请用对应 `editor_*` 工具。
9. `je::deltatime()` / `je::smooth_deltatime()` 只在脚本系统更新函数中有意义（在 REPL 调用会 panic）。

## 3. 惯用模式

### 初始化与查询

```text
woolang_repl_open() -> session
eval: import je; import je::ecs; import je::typeinfo; import je::unsafe; import je::towoo; import je::towoo::types;
eval: je::typeinfo::get_all_components_types()->len        -> value: "..."
eval: "hello" + " world"                                   -> value: "hello world"
eval: je::unsafe::build_version()                            -> value: "..."
```

- 需要 `je` 的某个子模块就 `import je::graphic;` 等。
- 使用 `pkg::` 包需显式 `import pkg::std;`、`import pkg::fsys;`、`import pkg::filestream;`、`import pkg::toml;` 等。
- 函数/类型在会话内持久；定义一个 helper 函数（`func foo(...){ ... }`）后，下一次提交 `foo(...)` 可回显结果。

### 把多步结果带回来

```text
eval: let mut acc = 0;
eval: for (let i = 0; i < 10; i += 1) acc += i;
eval: acc                  -> value: "45"
```

```text
eval: func add_one(x: int)=> int { return x + 1; }
eval: add_one(41)  -> value: "42"
```

### 读文件

```text
eval: import je;
eval: func file_len(p: string)=> int { match (je::file::readall(p)) { value(s)? return s->len; none? return -1; } }
eval: file_len("@/resource/editor/types.wo")  -> value: "..."
```

`je::file::readall` 支持 `@/` / `!/` 前缀（真实文件优先，其次资源镜像）。要读取结果文本本身，把表达式单独提交即可（大文件不要整份回显，先取 `->len` 或片段）。

### 通过 REPL 写脚本文件

当客户端只有 MCP 工具（没有独立文件编辑工具）时，可用 `pkg::fsys` + `pkg::filestream` 写项目里的 `.wo` 源文件。`filestream` 不解析 `@/` 前缀，使用真实绝对路径（项目根 = `je::unsafe::get_runtime_path()`）：

```text
eval: import pkg::fsys; import pkg::filestream; import je; import je::unsafe;
eval: let scripts_dir = fsys::normalize(je::unsafe::get_runtime_path()) / "resource/scripts";
eval: do fsys::mkdir(scripts_dir);
eval: let path = scripts_dir / "Spin.je4component.wo";
eval: let text = "import je::towoo::component;\nimport je::towoo::types;\n\ncomponent!\n{\n    speed: float,\n}\n";
eval: func write_text(p: fsys::path_t, content: string)=> bool { match (filestream::open(p, filestream::mode::write)) { none? return false; value(f)? { let b = content as buffer; let ok = f->write(b, 0, b->len); do f->close(); return ok; } } }
eval: write_text(path, text)  -> value: "true"
```

- 写完后：新建脚本先调用 `editor_towoo_register(path)`（或 `editor_towoo_rescan()`）注册，再调用 `editor_towoo_recompile()`（或 `.shader` 用 `editor_shader_update`），并用 `editor_compile_error_query()`（编译错误摘要，`detail=true` 展开完整输出）、`editor_log_query()`（普通日志）、`editor_towoo_list()`（每项状态与最后编译时间）、`editor_type_list()` 验证。
- 若 `fsys::mkdir` 返回“已存在”的错误可忽略；目录已存在时继续即可。
- 写文件同样可以用 `editor_resource_create` 生成模板后只修改模板内容（不要对已有 ToWoo 脚本用 `overwrite=true`，会清空为空白模板；仅注册已有脚本用 `register_only=true` 或 `editor_towoo_register`）；或者客户端本身有文件系统工具时优先用文件工具编辑。
- `filestream::write` 的签名是 `write(data, offset, size)`，`data` 需为 `buffer`（`let b = text as buffer;`）。
- REPL 的 `pkg::filestream` 技术上能写任意文件，但图片/模型/音频/字体等素材应由用户自行放进项目目录，**不要用 REPL 写二进制素材**；REPL 写文件只用于脚本/文本。

### 使用 Woolang 包做数据处理

编辑器进程里已安装引擎的全部 `pkg::*` 包（`std`、`fsys`、`filestream`、`toml`、`regex`、`image`、`async` 等），可在 REPL 中做解析/转换（`import pkg::toml;` 后调用 `toml::parse` / `toml::load`，用 `pkg::image` 检查 PNG 等）；用法见各包源码（`pkg/<包名>/*.wo`）。

注意：REPL 不是第二个编辑器——它不能直接调用结构化 `editor_*` 工具，也不要通过 `import builtin::editor::...` 访问编辑器单例（会实例化一份独立模块）；需要编辑世界/实体/组件时就回到对应工具。

## 4. 常用 `je` API 片段（REPL 与脚本通用）

> REPL 里所有引擎 API 都来自 `je` 系列模块；签名以 `je/*.wo` 为准。下面给的是最常用的安全用法。

### 只读信息

```text
import je; import je::unsafe;
// 下列表达式各自单独提交以查看回显值（不要加分号）：
je::unsafe::get_runtime_path()        // 当前运行时路径（编辑器里是项目根）
je::unsafe::get_user_path()           // 用户数据目录
je::unsafe::build_version()
je::unsafe::build_commit()
je::get_current_platform()          // platform::WINDOWS 等
je::uid()                           // 生成新 uuid 字符串
```

### 类型与 ToWoo

```text
import je; import je::typeinfo;
je::typeinfo::get_all_components_types()          // array<typeinfo>
je::typeinfo::get_all_systems_types()
je::typeinfo::load("Transform::LocalPosition")    // option<typeinfo>
let t = je::typeinfo::load("Renderer::Color")->unwrap;
// 下一行单独提交：
t->name
t->script_name
t->is_component
t->is_system
```

`je::typeinfo` 的成员函数：`name`、`id`、`script_name`、`is_component`、`is_system`、`get_members_info` 等。`je::towoo::components` / `je::towoo::types` 是编辑器进程当前注册表的生成声明（在 REPL 导入后可使用 `Transform::LocalPosition::meta::typeinfo` 这类常量）。

### 数学（需要 `import je::towoo; import je::towoo::types;`）

```text
let a = (1., 2., 3.) as vec3;
let b = (0., 1., 0.) as vec3;
// 下列表达式各自单独提交以查看回显值（不要加分号）：
a + b                       // 逐分量
a * 2.                      // 数乘只支持 v * k
a->length
a->unit
a->dot(b)
a->cross(b)
quat::euler(0., 90., 0.)    // 度
quat::ident
```

### 日志与文件（会进入 `editor_log_query`）

```text
import je;
je::log("hello"); je::loginfo("..."); je::logwarn("..."); je::logerr("...");
// 表达式单独提交：
je::file::readall("@/resource/editor/types.wo")     // option<string>
```

在 REPL 里日志输出模型不可直接见（`je::log` 等会进引擎日志，可用 `editor_log_query(contains="hello")` 查询）；要回传结果请用表达式回显。

### 资源/缓存预生成（谨慎：有磁盘副作用）

```text
import je; import je::cache;
je::cache::generate_texture_cache("@/resource/tex/hero.png");
je::cache::generate_animation_cache("@/anim/hero.je4animation");
je::cache::generate_map_cache("@/maps/level1.je4tilemap");
```

导出前才需要；平时加载资源会自动生成缓存，不需要手动调用。

### 包与脚本工具

```text
import pkg::std; import pkg::fsys;
// 表达式单独提交：
std::cmdlines()               // 命令行参数
fsys::workpath()->to_string   // 当前工作目录
```

`std::println(...)` 输出到编辑器进程标准输出（看不到），不要用它回传结果。

## 5. 错误与排障

| 现象 | 处理 |
| --- | --- |
| `compile_error` | 读 `message`（编译器报错位置/原因）；常见原因：缺少 `import`、语句缺分号、非 void 表达式单独作语句、类型不匹配。修正后重新提交 |
| `incomplete` | 代码既不是语句也不是完整表达式。给语句补分号，或把要回显的表达式拆出来单独提交 |
| `runtime_error` | 代码 panic。用 `editor_panic_query` 看原因/调用栈，`editor_log_query` 看日志；换新会话重试（旧会话可能状态不明） |
| 会话句柄不存在或已关闭 | 重新 `woolang_repl_open()`；不要复用旧句柄 |
| 求值导致编辑器卡住 | 说明代码在同步段死循环/阻塞主线程；避免忙等，等待编辑器外部条件时用工具而非 REPL 轮询 |
| `println` 没看到输出 | 正常：只回传表达式 `value`；用单独表达式提交目标值，或 `je::log` 后用 `editor_log_query` |
| 看到 `Panic` 窗口 | 读 `editor_panic_query`；REPL 中的 panic 也会触发全局 Panic 回调；脚本 VM/session 状态可能需重开 |

`runtime_error` 的 `message` 只有固定提示（不含具体原因），真正的原因在 Panic 窗口记录与日志里。
