# 脚本编写（ToWoo 与 je API）

JoyEngine 的游戏逻辑以 Woolang 脚本（`.wo`）为主。本文件讲与引擎相关的脚本约定：ToWoo 组件/系统、类型扩展脚本、常用 `je` API 与编译/热更流程。Woolang 语言本身的语法细节请参考 `woolang-script` Skill 或官方文档；下面只列引擎开发中容易踩的 Woolang 点。

## 1. 项目脚本种类与布局

| 文件 | 作用 |
| --- | --- |
| `<组件名>.je4component.wo` | ToWoo 脚本组件；**文件名（去后缀）即组件类型名** |
| `<系统名>.je4system.wo` | ToWoo 脚本系统；**文件名（去后缀）即系统类型名** |
| `*.je4physics.wo` | 2D 物理场景配置脚本（`PHYSICS2D_LAYER!` / `PHYSICS2D_GROUP!` / `PHYSICS2D_COLLISIONS!`） |
| `resource/editor/types.wo` | 类型的序列化扩展（`namespace 类型 { pub type parser: void { saving/restoring } }`） |
| `resource/editor/editor.wo` | 类型在检视面板中的编辑控件扩展（`edit(val, tag)`） |
| `builtin/main.wo`（项目内） | 手写游戏入口时才需要；编辑器项目通常由导出向导生成入口（模板 `runtime_main.wo.template`） |
| `.shader` | 着色器源文件，本身也是 Woolang 脚本（woshader DSL），见 [engine-render.md](engine-render.md#着色器-shader) |

- 项目脚本通过 `import je;`、`import je::ecs;`、`import je::towoo;` 等 `je` 系列模块访问引擎能力；`import pkg::std;` 等使用随引擎提供的 Woolang 包（项目不需要 baozi）。
- 编辑器打开项目时扫描并注册全部 ToWoo 脚本；顺序是 **组件 → 刷新 towoo 声明（`je::towoo::update_api()`）→ 系统**。手工注册时必须遵守这个顺序。
- **运行期新增 ToWoo 脚本**：用文件工具直接写好的 `.je4component.wo` / `.je4system.wo` **不会被自动发现**。用 `editor_towoo_register(path)` 注册单个文件（不改文件内容），或用 `editor_towoo_rescan()` 扫描项目内全部未注册脚本（先组件后系统，已注册跳过）；也可 `editor_resource_create(kind=..., register_only=true)` 仅注册已有文件。**不要用 `editor_resource_create(kind=towoo_component|towoo_system, overwrite=true)` 注册已有脚本——它会用空白模板覆盖并清空原内容**。冻结/恢复过渡期间注册/重编译拒绝，调试运行中允许并返回 `warning` 提示（组件数据保留，系统实例与 `Context` 重建）。
- 修改已注册 ToWoo 脚本后编辑器每隔数秒检查修改时间并只重编译变化的脚本；组件结构改动后引用它的系统若没一起改不会被自动重编译，**用 `editor_towoo_recompile` 强制全重编译**（只重编译已注册脚本，不发现新文件）。`editor_towoo_list()` 可查看每项 `kind`、`status`（`ok` / `failed` / `stale` / `pending`）、`last_compile_time_ms`（Unix 毫秒）与路径。
- `je::towoo::update_component(name, path)` / `je::towoo::update_system(name, path)` 返回 `option<typeinfo>`；`je::towoo::update_api()` 重新生成脚本侧的 `je::towoo::types` / `je::towoo::components`（虚拟文件系统，不落盘）。
- 入口脚本（先于项目类型注册执行）**不要 import `je::towoo` 或 `je::towoo::components`**（后者导入阶段就会按名字查找全部组件类型，此时项目类型还未注册）。入口只需要 `import je;` 并使用 `je::towoo::update_api/update_component/update_system`。

## 2. 声明 ToWoo 组件

```woolang
// Player.je4component.wo —— 组件类型名是 Player
import pkg::std;

import je::towoo::component;
import je::towoo::types;

component!
{
    speed: float,
    hp: int32,
    max_hp: int32,
    spawn_point: vec3,
}
```

- 成员类型必须是引擎登记了脚本解析器的类型：`bool`、`int8`~`int64`、`uint8`~`uint64`、`float`/`real`、`string`、`vec2`/`vec3`/`vec4`、`ivec2`、`quat`、`color`、`uuid` 等（完整列表看 `je/towoo/types.wo` 或 `editor_type_get`）。**没有裸 `int`**，整数成员写成 `int32` 这类定宽类型。
- 也可以写 Woolang 值成员：`名字: woolang 类型 = 初值`（保存任意 Woolang 值，每个新实例以初值初始化）；该特性目前有已知问题，优先用基本类型成员。
- ToWoo 组件**不能与原生（C++）组件同名**，否则注册失败。
- 成员始终是“纯数据”；可以写访问器方法，但游戏逻辑放系统里。

### 在脚本里访问组件成员

Woolang 侧的组件结构体每个成员是指向组件内存的**成员句柄**：

- `comp.member->get` 读出**一份拷贝**；修改拷贝不影响组件。
- `comp.member->set(v)` 把新值写回组件。
- 成员句柄、组件结构体与指针只在**当前帧**有效（实体的组件构成变化或碎片整理会搬动内存），不要跨帧保存。
- 实体上取/增/删组件（`import je::towoo;`）：

```woolang
let maybe = e->towoo::get_component:<Health>();      // option<Health>
match (maybe)
{
    value(h)?
    {
        let v = h.hp->get;
        h.hp->set(v + 1);
    }
    none?;
}
let h = e->towoo::add_component:<Health>();          // 返回命令缓冲里的临时实例
h.hp->set(100);                                      // 初值写在临时实例上，下一帧进入实体
e->towoo::remove_component:<Health>();
```

- `add_component` / `remove_component` 是**结构变更**，下一帧才生效；`get_component` 当帧查不到刚添加的组件。成员 `get`/`set` 即时生效。
- 无类型反射接口（`e->get_component(typeinfo)` 等）返回 `component` 结构体，编辑器与序列化代码使用。

## 3. 声明 ToWoo 系统

```woolang
// PlayerSystem.je4system.wo —— 系统类型名是 PlayerSystem
import pkg::std;

import je;
import je::ecs;
import je::input;
import je::towoo;
import je::towoo::types;
import je::towoo::components;
import je::towoo::system;

using std;
using je;
using je::towoo;

pub type Context: struct{
    m_frame_count: mut int,
    m_space_was_down: bool,
};

// 必须：create 返回实例私有上下文；close 释放（可选 on_enable / on_disable）
extern func create(_: je::world)=> Context
{
    return Context{ m_frame_count = mut 0, m_space_was_down = false, };
}
extern func close(_: Context)
{
}

PRE_UPDATE!
{
    work! count_frame()
    {
        context.m_frame_count += 1;
    }
}
UPDATE!
{
    // 参数即切片视图：必须包含 T，可有可无 T?（option<T>）
    system! move_player(
        localpos: Transform::LocalPosition,
        player: Player,
        localscale: Transform::LocalScale?,
    )
    except Transform::LocalToParent;                // contains / except / anyof 子句
    {
        let mut step = (player.speed->get as real) * je::deltatime();
        match (localscale)
        {
            value(s)? step = step * s.scale->get[0];
            none?;
        }
        let p = localpos.pos->get;
        localpos.pos->set((p[0] + step, p[1], p[2]) as vec3);
    }
}
LATE_UPDATE!
{
}
```

要点：

- **系统脚本三部分**：`extern func create/close`（必需）与可选的 `on_enable`/`on_disable`；阶段宏 `PRE_UPDATE!` / `UPDATE!` / `LATE_UPDATE!`（必须按此顺序出现，同一阶段可多次出现；写在第一个阶段前的声明归入 `PRE_UPDATE`）；阶段块内用 `system!` / `work!` 声明工作。
- **`system! name(参数) 过滤子句 { 函数体 }`**：参数 `name: T` = 必须包含并取出；`name: T?` = 可有可无（`option<T>`）；子句 `contains A, B;`（只筛选不取出）、`except A, B;`、`anyof A, B;`（至少一个，可多组）。函数体对每个匹配实体执行一次；**函数体内隐式可用 `e`（当前实体）与 `context`（`create` 返回的 Context 实例），不要把它们写进参数表**。**切片是严格匹配**：实体缺少任一必需组件（或带 `except` 排除的组件）就不会进入该 `system!`，表现为整个 system 静默不执行——写完切片后用 `editor_entity_get` 核对目标实体组件是否齐全（例如运动系统要求 `Physics2D::LinearVelocity`，或直接给实体补组件）。
- **`work! name() { 函数体 }`**：不遍历实体，每阶段执行一次；函数体内隐式可用 `context`。
- 同一系统内同一阶段的多个 `system!`/`work!` 按声明顺序串行执行；**每个系统实例拥有独立 VM 与 Context**。脚本全局变量被同一系统类型的所有实例共享（不同世界并行执行），而且脚本热重载后未重载的模块/上下文可能残留上一次运行的值；**实例状态必须放 `Context` 并只用 `context` 读写，不要用全局变量代替**。
- **实体获取方式**：ToWoo 系统应使用 `system!` 的组件切片筛选场景中的实体（实体由 `editor_entity_create*`/场景/预设体创建）；**不要**在系统脚本里用 `create_selector`/手动遍历手动获取实体（`create_selector` 是编辑器内部高级用法），也不要在 `create` 中创建或查询实体：热重载或调试恢复会先重建系统、实体和系统在同一帧重建，而实体结构变更要到下一帧才进入可见集合，`create` 执行时看不到刚恢复的实体（用 `system!` 在后续 `UPDATE!`/`PRE_UPDATE!` 中按切片处理）。
- 脚本中的结构变更（增删实体/组件/系统）在下一帧生效；组件成员值 `->set`/修改立即生效。`create`/`on_enable` 不要依赖刚创建的实体或组件已可见。
- **调试运行中的热更新**：允许在调试运行中修改/重编译 ToWoo、着色器、模块与类型脚本；重载时世界的实体与组件数据会保存保留，但系统实例与 `Context` 会按新脚本重建。因此系统应保持无状态/弱状态，重要游戏状态放组件，不要把跨热更新的复杂状态放在系统内部或全局变量里（否则热更新行为会很复杂）。热更新工具在调试运行中会在结果里返回 `warning` 提示。
- 修改 `Context` 字段需要该字段声明为 `mut`（如 `m_frame_count: mut int`），并使用 `context.field = ...`。
- `je::deltatime()` / `je::smooth_deltatime()` 只能在脚本系统的更新函数里调用，在 `create`/`on_enable`/REPL 中调用会 panic。
- 工作函数（或 `on_enable`/`on_disable`）里一旦 panic，该实例的 VM 被关闭，**此后不再执行任何更新**（实例仍留在世界中）；在 REPL/日志里排查。
- 加入世界：`editor_world_system_add(handle, "PlayerSystem", group="play")`（启动系统：仅点击开始调试运行/导出游戏启动时装载；要在编辑器编辑态也运行则用 `group="always"` 常驻系统），或脚本里 `w->add_system(je::typeinfo::load("PlayerSystem")->unwrap)`。类型名就是系统脚本文件名。
- 阶段顺序与执行时机：`PRE_UPDATE`（阶段 1）→ 内置状态（动画/手柄/瓦片，阶段 2）→ `UPDATE`（阶段 3）→ 变换结算/UI 布局（阶段 4）→ 物理（阶段 5）→ `LATE_UPDATE`（阶段 6）→ 提交（矩阵/粒子/音频，阶段 7）→ 图形（阶段 8）。`UPDATE` 里改局部变换，`LATE_UPDATE` 才读到本帧结算后的世界变换；`UPDATE` 里改物理相关位姿是本帧瞬移。

## 4. 常用 `je` API 速查

> 完整签名看 `je/*.wo` 源码（例如 `je/ecs.wo`、`je/graphic.wo`、`je/towoo/towoo.wo`），或直接在 REPL 里试。

### 核心（`import je;`）

- 日志：`je::log(...)`、`je::loginfo(...)`、`je::logwarn(...)`、`je::logerr(...)`、`je::logfatal(...)` —— 进入引擎日志，可用 `editor_log_query` 查看；脚本/着色器编译失败在 `editor_compile_error_query` 里查看摘要。
- 时间：`je::time()`、`je::deltatime()`、`je::smooth_deltatime()`（后两个仅系统更新函数内）。
- 杂项：`je::uid()`、`je::get_current_platform()`、`je::file::readall("@/...")`（`option<string>`）、`je::load_module(name, path)` / `je::unload_module(h)`。
- 注册/热更：`je::towoo::update_component/update_system/update_api`。

### ECS（`import je::ecs;`）

| 接口 | 说明 |
| --- | --- |
| `universe::create()` / `u->close()` / `u->wait()` / `u->grow()` / `u->trim()` | 宇宙创建、立即销毁、阻塞等待、生命计数 |
| `u->get_all_worlds()`、`u->set_timescale(s)`、`u->set_frame_deltatime(dt)` | 宇宙查询与时间设置 |
| `world::create(u)` / `world::close(w)` / `world::set_enable(w, bool)` | 世界生命周期；创建后默认停用 |
| `w->add_system(tinfo)`、`remove_system`、`get_system` | 系统管理 |
| `w->add_entity([T::meta::typeinfo, ...])` | 创建实体（返回 `option<entity>`，组件列表不能为空） |
| `w->add_prefab([...])`、`w->instance(prefab)` | 创建预制体 / 实例化 |
| `w->create_selector([requirement::contains(...), requirement::except(...), requirement::anyof([...])])` | 持久化切片选择器，遍历得到实体 |
| `e->close()`、`e->get_world()` | 销毁实体、取所在世界 |
| `e->towoo::get_component:<T>()` / `add_component:<T>()` / `remove_component:<T>()` | 强类型组件访问（见上） |
| `e->get_shaders()` / `set_shaders(...)` / `get_textures()` / `bind_texture(pass, tex)` / `get_shape()` / `set_shape(...)` | 渲染组件便捷接口（实体须已挂对应组件，否则静默无效） |
| `e->get_component(typeinfo)` / `add_component(typeinfo)` / `remove_component(typeinfo)` | 无类型组件访问 |

### 变换与数学（`import je::towoo; import je::towoo::types;`）

- Woolang 数学类型都是元组：`vec2/vec3/vec4/quat/color` 是 `real` 元组，`ivec2` 是 `(int,int)`，`mat4` 是 16 个 `real` 的元组。构造：`(1., 2., 3.) as vec3`、`(1., 0., 0., 1.) as color`、`quat::euler(x, y, z)`（度）。
- 运算：`a + b`、`a - b`、逐分量 `a * b`；**数乘只支持 `v * k`、不支持 `k * v`**（Woolang 运算符重载限制）；`v->length`、`v->unit`、`a->dot(b)`、`a->cross(b)`；四元数 `q1 * q2`、`q * v`、`q->inverse`、`quat::slerp(a, b, t)`、`q->euler_angle`；颜色 `color::from_srgb(v)` / `c->to_srgb`。
- 三角函数：`je::mathf::sin/cos/tan/atan2/...`（参数弧度，角度用 `je::mathf::DEG2RAD` 换算）；`je::mathf::lerp`、`clamp`、`PI`、`DEG2RAD`、`RAD2DEG`。
- `Transform::Translation` 在脚本里不直接暴露字段，用方法：`trans->get_global_pos`、`trans->get_global_rot`、`trans->get_local_scale`、`trans->get_parent_pos(...)`、`trans->set_global_pos(pos, lpos_option, lrot_option)`、`trans->set_global_rot(rot, lrot_option)`。

### 输入（`import je::input;`）

- `input::keydown(keycode::A)` / `keycode::_`（空格）/ `keycode::UP` 等：返回**按住状态**（没有边沿事件，自己把上一帧状态存进 Context 比较）。
- `input::mousedown(group, mousecode::LEFT)`、`input::mousepos(group)`、`input::mouseviewpos(group)`（−1~1，y 向上）、`input::wheel(group)`、`input::windowsize()` / `windowpos()`、`input::set_lock_mouse(true)`。
- 手柄：`input::gamepad::last()`（`option`）、`pad->button(gamepadcode::A)`、`pad->axis(joystickcode::L)`、`input::gamepad::get_all()`；`input::gamepad::create(name)` 创建独立虚拟手柄、`pad->close()` 关闭。`Input::VirtualGamepad` 组件把键盘映射为手柄（方向键、Enter/Space、WASD 左摇杆默认映射）。

### 渲染资源（`import je::graphic;`）

- 加载：`graphic::shader::load(option::value(univ), "!/builtin/shader/Unlit.shader")`（引擎内置资源用 `!/` 前缀）、`graphic::texture2d::load(univ_opt, "@/tex/a.png")`、`graphic::vertex::load(univ_opt, "@/model/a.fbx")`；传 `option::none` 不参与按路径共享。
- 创建：`texture2d::create(w,h)` / `create_with_pixels(w,h,pixels)`、`vertex::create(type, vertices, indices, formats)`、`framebuffer::create(w,h,formats,contain_depth)`。
- uniform：`shader::set_uniform(shad, name, val)`、`set_uniform_color(shad, name, rgba)`、`get_uniforms(shad)`。
- 自定义绘制：`graphic_uhost` / `render_branch` / `command_buffer`（编辑器 gizmo 用的底层接口）。

### 动画、音频、瓦片（`import je::animation; import je::audio; import je::tilemap;`）

- 动画：`play(e, name)`、`crossfade(e, name, seconds)`、`stop(e)`、`pause(e)`、`resume(e)`、`is_playing(e)`、`current_action(e)`、`duration(e)`、`progress(e)`、`events(e)`（本帧事件名数组）。实体须有 `Animation::Animator`。
- 音频：`audio::buffer::load("@/sounds/a.wav")`（`option`）、`audio::play_once_at(buf, x, y)` / `play_once_at_3d(buf, x, y, z)`、`audio::bus::SE->set_gain(0.8)` / `->gain()`。实体音源用组件 `Audio::Source`（`buffer`/`volume`/`pitch`/`play`/`loop`/`bus`）+ 可选 `Audio::Spatial` + `Transform::Translation`；`src->play_oneshot(spatial_option, buf)` 复用实体音源参数播放一次性声音。
- 瓦片：`je::tilemap::Tilemap::open("@/maps/level1.je4tilemap")` → `map->tile_at_world(lx, ly)`、`map->walkable(cx, cy)`、`map->collect_cells(layer_or_-1, "spawn", true)`、`map->property_int/float/string(...)`；文档编辑接口也在 `je::tilemap`。

### 编辑器侧/内部接口（`import je::unsafe;`）

- 世界/实体枚举：`w->unsafe::get_all_entities()`、`w->unsafe::get_all_systems()`、`e->unsafe::name()` / `set_name(name)`、`e->unsafe::get_entity_uid()`、`e->unsafe::get_prefab_path()`、`e->unsafe::get_components_types()`。
- 路径与构建信息：`unsafe::get_runtime_path()` / `set_runtime_path(path)`、`unsafe::get_user_path()`、`unsafe::build_version()`、`unsafe::crc64file(path)` / `crc64str(s)`、`unsafe::getlogs()`、`unsafe::hooklog(...)`。
- 输入/窗口状态部署：`je::input::unsafe::key_state_deploy(key, down)`、`mouse_state_deploy(group, key, down)`、`mouse_pos_deploy(group, x, y)`、`wheel_deploy(group, x, y)`、`gamepad_button_state_deploy(pad, code, down)`、`gamepad_stick_deploy(pad, stickid, x, y)`；`je::unsafe::window_size_deploy(w, h)`、`window_pos_deploy(x, y)`、`window_state_deploy(unsafe::windowstate::...)`（直接写入引擎观察到的状态，模拟输入须配对按下/抬起）。
- 仅编辑器/导出内部使用：`unsafe::init_graphic_pipeline_for_editor(u)`（为宇宙开启图形管线；导出游戏也必须调用）、`fimg_writer` 等。

### 运行库（`builtin::gaming`）

```woolang
import builtin::gaming::Loading::World;   // JEGaming::Loading::World::load(u, "@/.je4world") -> result<world,string>
                                         // JEGaming::Loading::World::loadAsync(u, path) (async!)
import builtin::gaming::Loading::Entity;  // JEGaming::Loading::Entity::load(w, path) -> result<entity,string>
                                         // loadPrefab(w, path) -> result<entity,string>（运行时的预制体实体）
import builtin::gaming::Saving::World;    // JEGaming::Saving::World::save(w) -> Toml; restore(u, toml) -> world
import builtin::gaming::Saving::Entity;   // Entity::save(e) -> Toml; restore(w, toml) -> option<entity>
```

导出启动脚本的流程（`runtime_main.wo.template`）：注册 panic 窗口回调 → 装载原生模块（句柄保持到进程退出）→ `towoo::update_api()` → 注册项目 ToWoo 组件 → 注册项目 ToWoo 系统 → 装载 `resource/editor/types.wo` 序列化扩展 → 设置窗口尺寸/标题 → `universe::create()` + `init_graphic_pipeline_for_editor(u)` → 加载启动世界并启用 → `u->wait()`。

## 5. 类型扩展脚本（`resource/editor/types.wo` 与 `editor.wo`）

项目里的这两份脚本供编辑器做类型序列化与检视面板编辑控件（新建项目从 `!/builtin/script/` 拷贝）。只有当自定义 C++ 类型需要被编辑器/世界存档正确保存或提供专属编辑控件时才需要改。

- **`types.wo`**：在类型的命名空间下提供 `parser`：

```woolang
namespace MyModule::MyType
{
    pub type parser: void
    {
        pub extern func saving(val: MyModule::MyType)=> string
        {
            // 把 C++ 值转换为 dynamic_parser 可保存的文本（通常是数组/标量序列化）
            return ...;
        }
        pub extern func restoring(dat: string)=> MyModule::MyType
        {
            // 从保存的文本还原
            return ...;
        }
    }
}
```

- **`editor.wo`**：提供 `edit` 控件：

```woolang
namespace MyModule::MyType
{
    pub type parser: void
    {
        pub extern func edit(val: MyModule::MyType, tag: string)=> option<MyModule::MyType>
        {
            // 用 je::gui 控件绘制；返回 none 表示未修改，value(new) 表示新值
            return option::none;
        }
    }
}
```

- 参考现成例子：`builtin/script/types.wo` 中的 `Animation::Animator::animation_binding`（`[path, action]` 字符串二元组）与 `editor.wo` 中各类枚举/向量/文件选择控件。
- 修改后调用 `editor_types_reload()` 重编译装载（冻结世界、重建视口；未保存世界句柄变化）；脚本有错项目可能无法重新载入，先在 REPL/草稿中小心验证并用 `editor_compile_error_query` 看编译错误摘要。

## 6. 修改脚本文件并生效的流程

1. 用你的文件工具编辑项目目录内的 `.wo` 文件；如果只有 MCP 工具，可用 REPL 写文件（见 [repl.md](repl.md#通过-repl-写脚本文件)）。项目根从 `editor_project_get().project_root` 或 `je::unsafe::get_runtime_path()` 取。
2. ToWoo 脚本（`.je4component.wo` / `.je4system.wo`）：
   - 新建脚本请先用 `editor_towoo_register(path)` 注册单个文件，或用 `editor_towoo_rescan()` 扫描项目内全部未注册脚本（`editor_towoo_recompile()` 不会发现新文件）；
   - 等几秒自动检测**只重编译已注册且变化的脚本**；不同时改系统时组件结构变化可能留下旧系统 → **用 `editor_towoo_recompile()` 强制全重编译**；
   - `editor_towoo_recompile()` 强制全重编译（会冻结世界并重建视口；未保存世界会话句柄可能变化）；冻结/恢复过渡期间拒绝，调试运行中允许热更新并返回 warning 提示；
   - 检查 `editor_compile_error_query()`（编译失败摘要，`detail=true` 展开原始输出）/ `editor_log_query()`（普通运行日志）/ `editor_panic_query`；
   - `editor_towoo_list()` 查看每项 `kind`、`status`（`ok`/`failed`/`stale`/`pending`）与 `last_compile_time_ms`，`editor_type_list()` 确认注册名；
   - 未保存世界的 `session:<n>` 句柄会因冻结重建变化，重新 `editor_world_list`。
3. `.shader`：`editor_shader_update(path="@/resource/shader/Foo.shader")`，失败项在返回的 `failed` 与日志里。
4. `resource/editor/types.wo` / `editor.wo`：`editor_types_reload()`。
5. 物理配置 `.je4physics.wo`：由 `Physics2D::Scene::physics_config` 指向的文件提供；修改后重新进入调试运行（或重新加载项目）验证。运行期间只有 `physics_config` 路径变化才会自动重新加载脚本。
6. 门禁：所有脚本改动后至少跑一次 `editor_status_get` → `editor_compile_error_query()` / `editor_log_query()` → 必要时调试运行验证。

## 7. Woolang 语法要点（对引擎脚本尤其相关）

- `let x = expr;` 必须初始化；类型推断来自初始化器；类型断言写 `let v = expr: Type;`，转换写 `expr as Type`。
- `if (cond) { ... }` 条件必须有括号；三元 `a ? b | c` 用 `|` 分隔；`match` 分支以 `?` 结尾（`value(x)? ...`）。
- 格式化字符串用大写 `F"...{expr}..."`；`real` 插值默认 `%.17g`，不要直接 F 输出给用户看，需自行格式化。
- `do expr;` 丢弃值；非 void 表达式不能单独当语句（`a + b;` 是错误，用 `do a + b;`）。
- 匿名函数两种形式：`func(x){ ... }` 与 `\x = expr;`（后者分号是函数体的一部分，必须写）。
- 结构体不可用 `==` 比较；数组/字典用 `array<T>` / `dict<K,V>`；`vec` 用 `[]mut: vec<T>` 构造；可变字段/局部用 `mut`。
- 没有默认参数与函数重载；递归函数必须显式写返回类型。
- 常犯错误：`std::panic("msg")` 触发 Panic；`try!`/`throw!`/`return_ok!` 来自 `import pkg::try;`；`import pkg::async;` 的 `async!`/`yield!` 用于编辑器/工具协程，普通系统脚本不需要。
