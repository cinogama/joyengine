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
- 脚本/预制体/素材的摆放推荐见 [assets-project.md](assets-project.md#项目文件摆放约定推荐)：世界专属脚本放世界目录的 `script/`，跨世界共享的放 `@/resource/script/`。
- **项目内脚本 import 搜索顺序**（Woolang 语言规则，不是引擎专属机制；详见 `woolang-script` Skill/官方文档）：
  - 脚本文件：当前脚本所在路径 → 逐级上级脚本所在路径（直到入口脚本）→ 当前进程工作目录（编辑器中即项目根）→ 可执行文件所在路径 → 把指定名字当完整路径按 OS 规则加载 → 从虚拟文件加载（导出镜像内脚本）。任一步命中即停止。
  - 库文件：已加载的库缓存（按库名）→ 当前脚本所在目录 → 工作目录 → 可执行文件目录 → 完整路径 → OS 库搜索规则。
  - 因此共享脚本可放在当前脚本相对路径、世界目录或 `@/resource/script/` 下，通过相对/模块名 import；具体 import 语法以 Woolang 文档为准。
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
- 也可以写 **Woolang 值成员**：`名字: woolang 类型 = 初值`（`component!` 宏支持 `woolang` 关键字；可保存任意 Woolang 值，包括自定义 `struct`/`enum`，每个新实例以该初值初始化）。代价是 towoo 会为这类成员创建一个 `pinValue` 来存储，访问/拷贝开销高于基本类型成员；一般成员优先用基本类型，确需复合结构时可用，按业务需要取舍。这类成员是**纯运行期数据，无法存读档**（不写入 `.je4world`/预设体，也不参与编辑器序列化）。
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
- **线程模型**：引擎大多数与 ECS 无关的操作是线程安全的，但**不要自行创建线程**（除非确实清楚自己在做什么）——世界之间以及同一阶段的系统之间已经并行；业务逻辑写在系统里即可，无需自己开线程。
- **实体来源与创建**：场景实体在编辑态用 `editor_entity_create*` 创建（或场景/预设体），系统用 `system!` 的组件切片筛选；**不要**在系统脚本里用 `create_selector`/手动遍历取实体（`create_selector` 是编辑器内部高级用法），也不要在 `create` 中创建或查询实体（热重载或调试恢复时系统 `create` 与实体重建同帧，实体结构变更下一帧才进入可见集合，`create` 执行时看不到刚恢复的实体）。**运行时动态生成**（子弹/敌人/掉落物）推荐用预设体 `.je4entity`，不要在系统里用大段 `w->add_entity([...])` 硬编码组件集（见下文“运行时动态生成实体”）。
- 脚本中的结构变更（增删实体/组件/系统）在下一帧生效；组件成员值 `->set`/修改立即生效。`create`/`on_enable` 不要依赖刚创建的实体或组件已可见。
- **调试运行中的热更新**：允许在调试运行中修改/重编译 ToWoo、着色器、模块与类型脚本；重载时世界的实体与组件数据（含运行期生成的实体）会保存保留，但系统实例与 `Context` 会按新脚本重建。因此系统应保持无状态/弱状态，重要游戏状态放组件，不要把跨热更新的复杂状态放在系统内部或全局变量里（否则热更新行为会很复杂）。热更新工具在调试运行中会在结果里返回 `warning` 提示。
- 修改 `Context` 字段需要该字段声明为 `mut`（如 `m_frame_count: mut int`），并使用 `context.field = ...`。
- `je::deltatime()` / `je::smooth_deltatime()` 只能在脚本系统的更新函数里调用，在 `create`/`on_enable`/REPL 中调用会 panic。
- 工作函数（或 `on_enable`/`on_disable`）里一旦 panic，该实例的 VM 被关闭，**此后不再执行任何更新**（实例仍留在世界中）；在 REPL/日志里排查。
- 加入世界：`editor_world_system_add(handle, "PlayerSystem", group="play")`（启动系统：仅点击开始调试运行/导出游戏启动时装载；要在编辑器编辑态也运行则用 `group="always"` 常驻系统），或脚本里 `w->add_system(je::typeinfo::load("PlayerSystem")->unwrap)`。类型名就是系统脚本文件名。
- 阶段顺序与执行时机：`PRE_UPDATE`（阶段 1）→ 内置状态（动画/手柄/瓦片，阶段 2）→ `UPDATE`（阶段 3）→ 变换结算/UI 布局（阶段 4）→ 物理（阶段 5）→ `LATE_UPDATE`（阶段 6）→ 提交（矩阵/粒子/音频，阶段 7）→ 图形（阶段 8）。`UPDATE` 里改局部变换，`LATE_UPDATE` 才读到本帧结算后的世界变换；`UPDATE` 里改物理相关位姿是本帧瞬移。

### 实体之间的查找与交互（ECS 范式）

JoyEngine 是 ECS：实体没有固有身份，跨系统/跨帧保存实体句柄或组件指针都不可靠。跨实体逻辑（敌人追玩家、子弹命中敌人、UI 显示分数）按“多个 `system!` 分步收集 + 处理”的范式写：

```woolang
pub type Context: struct{
    m_enemy_trans_list: vec<(Transform::LocalPosition, Transform::Translation)>,
};

extern func create(_: je::world)=> Context
{
    return Context{ m_enemy_trans_list = []mut, };
}
extern func close(_: Context) {}

UPDATE!
{
    work! 清除敌人清单()
    {
        context.m_enemy_trans_list->clear();
    }
    system! 获取敌人清单(localPosition: Transform::LocalPosition, translation: Transform::Translation)
        contains EnemyFlag;                  // 示例标记组件：实际换成项目自己的组件
    {
        context.m_enemy_trans_list->add((localPosition, translation));
    }
    system! 敌人移动到玩家(translation: Transform::Translation)
        contains PlayerFlag;                 // 示例标记组件
    {
        for (let (enemy_local_pos, enemy_trans) : context.m_enemy_trans_list)
        {
            let dir = (translation->get_global_pos - enemy_trans->get_global_pos)->unit;
            enemy_local_pos.pos->set(enemy_local_pos.pos->get + dir * deltatime());
        }
    }
}
```

- 同一阶段、同一系统的多个 `work!`/`system!` 按声明顺序串行执行，所以先收集到 `Context`，再由后续 `system!` 消费。
- 收集进 `Context` 的组件结构体/成员句柄只在**当帧**有效，每帧重新收集（示例每帧清空）。不要跨帧保存普通实体句柄（需要长期模板用预制体）。
- 结构变更（创建/销毁实体、增删组件）下一帧生效，不要在收集阶段依赖本帧新建的实体。

**碰撞结果映射**：实心碰撞、触发器与射线分别写入 `Physics2D::CollisionResult` / `Physics2D::TriggerResult` / `Physics2D::RayResult` 三个独立组件，各自只包含各自的条目（每个对方一条 `other_body_id`）；Woolang 侧：`CollisionResult::all(cr)` 返回 `dict<Rigidbody::Id, array<solid_result>>`（每个接触点一项，`solid_result` 含 `position` / `normal`）、`CollisionResult::check(cr, another)` 返回 `option<array<solid_result>>`；`TriggerResult::all(tr)` 返回 `array<Rigidbody::Id>`、`TriggerResult::check(tr, another)` 返回 `bool`；`RayResult::all(rr)` 返回 `dict<Rigidbody::Id, ray_hit>`（`ray_hit` 含 `position` / `normal` / `distance`，`hits` 按 `distance` 从近到远）、`RayResult::check(rr, another)` 返回 `option<ray_hit>`。在收集阶段用 `Physics2D::Rigidbody::get_id(rb)`（`import je::towoo;`，返回 `option<Physics2D::Rigidbody::Id>`）建立 `body_id → 组件/实体` 映射，处理阶段按 `other_id` 查表：

```woolang
// Context 中：
//     m_bodies: map<Physics2D::Rigidbody::Id, Transform::Translation>,
// create 中：
//     m_bodies = {}mut: map<Physics2D::Rigidbody::Id, Transform::Translation>,
UPDATE!
{
    work! clear_bodies()
    {
        context.m_bodies->clear();
    }
    system! collect_bodies(
        rb: Physics2D::Rigidbody,
        trans: Transform::Translation,
    ) contains Physics2D::DynamicBody;
    {
        match (Physics2D::Rigidbody::get_id(rb))
        {
            value(id)? context.m_bodies->set(id, trans);
            none?;
        }
    }
    system! check_hits(
        contacts: Physics2D::CollisionResult,
        rb: Physics2D::Rigidbody,
    )
    {
        for (let (other_id, points) : contacts->all)
        {
            for (let hit : points)
            {
                match (context.m_bodies->get(other_id))
                {
                    value(other_trans)?
                    {
                        let other_pos = other_trans->get_global_pos;
                        do (other_pos, hit.position, rb);
                    }
                    none?;
                }
            }
        }
    }
}
```

### 运行时动态生成实体（预设体）

子弹、敌人、掉落物等运行时生成的对象，用编辑器保存的预设体 `.je4entity`（`editor_prefab_save`），经 `builtin::gaming::Loading::Entity` 加载（`import builtin::gaming::Loading::Entity;`）：

```woolang
// ① 载入持久预制体模板（result<entity,string>；模板句柄跨帧有效，可存入 Context 复用）
let mut prefab_opt = option::none: option<entity>;
match (JEGaming::Loading::Entity::loadPrefab(w, "@/GameWorld/prefab/bullet.je4entity"))
{
    ok(prefab)? prefab_opt = option::value(prefab);
    err(msg)?
    {
        je::logerr(msg);
        // 载入失败：推荐记录日志后从当前世界卸载当前系统，不要带着无效模板继续运行
        // w->remove_system(je::typeinfo::load("BulletSpawnSystem")->unwrap);
    }
}

// ② 每次需要时实例化（新实体下一帧进入 ECS；模板与实例互不影响）
match (prefab_opt)
{
    value(prefab)?
    {
        let bullet = w->instance(prefab);
        // 创建返回时组件已构造，可在当帧写入成员值
        match (bullet->towoo::get_component:<Transform::LocalPosition>())
        {
            value(lp)? lp.pos->set((1., 2., 0.) as vec3);
            none?;
        }
    }
    none?;
}

// ③ 只创建一次、不需要模板时直接创建普通实体
match (JEGaming::Loading::Entity::load(w, "@/GameWorld/prefab/boss.je4entity"))
{
    ok(e)? { /* e 是普通实体 */ }
    err(msg)? je::logerr(msg);
}
```

- `loadPrefab` 创建预制体模板（`world::add_prefab` 的持久实体，可反复 `w->instance(prefab)`）；`load` 直接创建普通实体。两者都会沿 `.je4entity` 的 `prefab` 键递归展开预设体变体链。
- 长期复用模板时把模板句柄保存在 `Context`，只在需要时实例化；不要每帧 `loadPrefab`（每次都新建模板）。`create` 中不要创建/查询实体，模板加载放首次 `UPDATE!`/`work!`。
- 调试运行中生成的实体在热重载时随世界快照保留；停止调试运行时全部运行期改动（含运行期生成的实体）会被丢弃。

### 运行时显示/隐藏与停用

- **世界级**：引擎只提供 `w->set_enable(false/true)` 整体停用/启用世界（停用后系统更新含渲染全部停止，实体/组件/系统保留，可随时重新启用）。
- **隐藏 UI 元素**：推荐移除 `UserInterface::WorldLayout`（无状态的必要组件；未挂它元素不参与布局与渲染，重新添加即恢复；增删组件下一帧生效）。也可把元素移出屏幕（调整偏移等）。
- **停用敌人等玩法逻辑**：让系统 `system!` 切片要求的某个必要组件不在实体上（`e->towoo::remove_component:<T>()`，下一帧退出切片），或使用组件成员作开关字段由系统检查；两种都允许，项目内保持统一风格。

### 多世界、场景切换与共享状态

- 引擎支持同时运行/渲染多个世界（每个世界有自己的系统与摄像机）；渲染结果叠加到同一窗口。
- **加载世界**（`import builtin::gaming::Loading::World;`）：
  - `JEGaming::Loading::World::load(u, path)` 同步加载，返回 `result<world,string>`；**加载出的世界默认停用**，需 `w->set_enable(true)` 才参与更新/渲染。
  - `JEGaming::Loading::World::loadAsync(u, path)` 是 `async!` 函数（`import pkg::async;`），在后台线程加载、协程内 `yield!`；调用返回 `async<result<world,string>>`。在系统脚本里不要 `IPromise::resolve` 阻塞等待；在常驻的加载/过渡场景 `UPDATE!` 中每帧调用 `->dispatch()` 轮询：`none` 表示未完成，`value(result)` 表示完成。也可以把异步对象通过 `pkg::singleton` 传给加载场景。
- **切换流程建议**：
  - 关卡/地图等不常驻世界：用 `loadAsync`，配一个常驻的 Loading/过渡场景；加载完成后 `set_enable(true)` 新世界、关闭旧世界（`old->close()`）并关闭/隐藏 Loading 世界自身。UI 过渡可用半透明遮罩。
  - UI、加载场景这类简单常用场景：惰性加载一次后常驻，用 `w->set_enable(false/true)` 控制显隐，避免每次切换重新加载。
  - 不推荐把 UI 和玩法写进同一个世界；把它们放在不同世界同时渲染，共享数据走 `singleton`。
- **异步与序列逻辑**：延时、冷却、过场序列等推荐用 `pkg::async` 的 `async!` 函数（函数内可 `yield!`），代码比状态机/计时字段清晰。引擎**不会自动推进** async 对象：需要由一个系统在 `UPDATE!` 里每帧调用 `->dispatch()`（`none` 未完成，`value` 完成）——由哪个世界的哪个系统负责按项目决定。也可以用 `Context` 计时字段实现。原则上**不要用 `je::gui::launch_coroutine` 承载常规游戏逻辑**（见 [engine-render.md](engine-render.md) 的 GUI 说明）。
- **多世界同屏与导出**：导出向导可勾选一个或多个启动世界（未勾选的仍打包但不自动加载）；导出后的启动脚本逐个 `Loading::World::load` 并 `set_enable(true)`，多个世界并行运行。世界间画面叠放由摄像机 `Renderer::Rendqueue` 升序控制；绘制在上层的覆盖摄像机**不要挂 `Camera::Clear`**（`Clear` 会清空整个颜色附件 0，抹掉下层画面；只让最底层摄像机清屏）。
- **跨世界共享状态**：用 `pkg::singleton`（`import pkg::singleton;`），不要直接访问另一个世界的实体。`singleton` 的 `label` 是全进程唯一键（建议加项目/模块前缀），同一 label 必须使用相同类型：

```woolang
import pkg::std;
import pkg::singleton;
using std;

// 任意世界/脚本使用相同 label 即共享同一实例；creator 只在首次创建时调用
let s_score = singleton::create("MyGame::SharedScore", 0, func(){ return mutable::create(0); });

s_score->apply(func(v){ v->set(v->get + 100); });   // 写入（同一 label 的 apply 串行加锁）
let score = s_score->apply(func(v){ return v->get; }); // 读取
```

  - `singleton` 在编辑器进程内跨调试运行保留，不会随调试停止自动重置；用完请消费/清空（或设计为每次进入关卡/开始时覆盖），不要依赖它自动复位。`singleton::unsafe::reset_all_singleton` 是测试/编辑器清理用，游戏脚本不要调用。只传必要的轻量状态，不要滥用。

### 存档与用户目录（暂定）

- 引擎暂无专门的存档/读档 API；**暂定做法**：游戏存档写到 `je::file::get_user_path()` 返回的用户可写目录下（`import je;` 后调用，返回路径字符串；建议在其下按项目/游戏名建子目录并自行管理文件名与版本）。
- 读写自行用 `pkg::fsys`、`pkg::filestream`（或 `pkg::toml` 等）完成；存档格式与兼容/迁移策略属于游戏业务。
- 编辑器与导出运行时共用同一套用户目录机制；调试运行/导出游戏读写的是本机用户目录，不是项目目录。

## 4. 常用 `je` API 速查

> 完整签名看 `je/*.wo` 源码（例如 `je/ecs.wo`、`je/graphic.wo`、`je/towoo/towoo.wo`），或直接在 REPL 里试。

### 核心（`import je;`）

- 日志：`je::log(...)`、`je::loginfo(...)`、`je::logwarn(...)`、`je::logerr(...)`、`je::logfatal(...)` —— 进入引擎日志，可用 `editor_log_query` 查看；脚本/着色器编译失败在 `editor_compile_error_query` 里查看摘要。
- 时间：`je::time()`、`je::deltatime()`、`je::smooth_deltatime()`（后两个仅系统更新函数内）。
- 杂项：`je::uid()`、`je::get_current_platform()`、`je::file::readall("@/...")`（`option<string>`；非缓存项目文件也会随导出打包，`@/` 读取在编辑器与导出后行为一致）、`je::file::get_runtime_path()` / `get_user_path()`（运行时路径 / 用户数据目录）、`je::load_module(name, path)` / `je::unload_module(h)`。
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
- `input::mousedown(group, mousecode::LEFT)`、`input::mousepos(group)`（窗口坐标）、`input::mouseviewpos(group)`（−1~1，y 向上）、`input::wheel(group)`、`input::windowsize()` / `windowpos()` / `input::screensize()`（画面逻辑尺寸）/ `input::framebuffer_size()`（帧缓冲像素尺寸）、`input::set_lock_mouse(true)`。
- 窗口控制：`input::set_window_size(w, h)`（窗口坐标）、`input::set_framebuffer_size(w, h)`（帧缓冲像素分辨率，后端按平台像素比换算窗口尺寸）、`input::set_window_state(windowstate::MAXIMIZED)`（`WINDOWED` / `MAXIMIZED` / `MINIMIZED` / `FULLSCREEN` / `FULLSCREEN_NATIVE`）、`input::set_window_title(title)`。
- 手柄：`input::gamepad::last()`（`option`）、`pad->button(gamepadcode::A)`、`pad->axis(joystickcode::L)`、`input::gamepad::get_all()`；`input::gamepad::create(name)` 创建独立虚拟手柄、`pad->close()` 关闭。`Input::VirtualGamepad` 组件把键盘映射为手柄（方向键、Enter/Space、WASD 左摇杆默认映射）。

### 渲染资源（`import je::graphic;`）

- 加载：`graphic::shader::load(option::value(univ), "!/builtin/shader/Unlit.shader")`（引擎内置资源用 `!/` 前缀）、`graphic::texture2d::load(univ_opt, "@/tex/a.png")`、`graphic::vertex::load(univ_opt, "@/model/a.fbx")`；传 `option::none` 不参与按路径共享。
- 创建：`texture2d::create(w,h)` / `create_with_pixels(w,h,pixels)`、`vertex::create(type, vertices, indices, formats)`、`framebuffer::create(w,h,formats,contain_depth)`。
- uniform：`shader::set_uniform(shad, name, val)`、`set_uniform_color(shad, name, rgba)`、`get_uniforms(shad)`。
- 自定义绘制：`graphic_uhost` / `render_branch` / `command_buffer`（编辑器 gizmo 用的底层接口）。

### 动画、音频、瓦片（动画用组件方法，`je::towoo` 已由系统模板导入；`import je::audio; import je::tilemap;`）

- 动画：在系统中声明参数取得组件（`system! hero_anim(animator: Animation::Animator)`），调用方法：`animator->play(name)`、`animator->crossfade(name, seconds)`、`animator->stop()`、`animator->pause()`、`animator->resume()`、`animator->is_playing()`、`animator->current_action()`、`animator->duration()`、`animator->progress()`、`animator->events()`（本帧事件名数组）。
- 音频：`audio::buffer::load("@/sounds/a.wav")`（`option`）、`audio::play_once_at(buf, x, y)` / `play_once_at_3d(buf, x, y, z)`、`audio::bus::SE->set_gain(0.8)` / `->gain()`。实体音源用组件 `Audio::Source`（`buffer`/`volume`/`pitch`/`play`/`loop`/`bus`）+ 可选 `Audio::Spatial` + `Transform::Translation`；`src->play_oneshot(spatial_option, buf)` 复用实体音源参数播放一次性声音。
- 瓦片：`je::tilemap::Tilemap::open("@/maps/level1.je4tilemap")` → `map->tile_at_world(lx, ly)`、`map->walkable(cx, cy)`、`map->collect_cells(layer_or_-1, "spawn", true)`、`map->property_int/float/string(...)`；文档编辑接口也在 `je::tilemap`。

### 编辑器侧/内部接口（`import je::unsafe;`）

- 世界/实体枚举：`w->unsafe::get_all_entities()`、`w->unsafe::get_all_systems()`、`e->unsafe::name()` / `set_name(name)`、`e->unsafe::get_entity_uid()`、`e->unsafe::get_prefab_path()`、`e->unsafe::get_components_types()`。
- 路径与构建信息：`unsafe::set_runtime_path(path)` / `set_user_path(path)`、`unsafe::build_version()`、`unsafe::crc64file(path)` / `crc64str(s)`、`unsafe::getlogs()`、`unsafe::hooklog(...)`。
- 输入/窗口状态部署：`je::input::unsafe::key_state_deploy(key, down)`、`mouse_state_deploy(group, key, down)`、`mouse_pos_deploy(group, x, y)`、`wheel_deploy(group, x, y)`、`gamepad_button_state_deploy(pad, code, down)`、`gamepad_stick_deploy(pad, stickid, x, y)`；`je::unsafe::window_size_deploy(w, h)`、`window_pos_deploy(x, y)`、`window_state_deploy(je::windowstate::...)`（直接写入引擎观察到的状态，模拟输入须配对按下/抬起）。
- 仅编辑器/导出内部使用：`unsafe::init_graphic_pipeline_for_editor(u)`（为宇宙开启图形管线；导出游戏也必须调用）、`fimg_writer` 等。

### 运行库（`builtin::gaming`）

```woolang
import builtin::gaming::Loading::World;   // JEGaming::Loading::World::load(u, "@/.je4world") -> result<world,string>（默认停用，需 set_enable(true)）
                                         // JEGaming::Loading::World::loadAsync(u, path) (async!，返回 async<result<world,string>>)
import builtin::gaming::Loading::Entity;  // JEGaming::Loading::Entity::load(w, path) -> result<entity,string>（普通实体）
                                         // loadPrefab(w, path) -> result<entity,string>（预制体模板；两者都展开变体链）
import builtin::gaming::Saving::World;    // JEGaming::Saving::World::save(w) -> Toml; restore(u, toml) -> world
import builtin::gaming::Saving::Entity;   // Entity::save(e) -> Toml; restore(w, toml) -> option<entity>
```

导出启动脚本的流程（`runtime_main.wo.template`）：注册 panic 窗口回调 → 装载原生模块（句柄保持到进程退出）→ `towoo::update_api()` → 注册项目 ToWoo 组件 → 注册项目 ToWoo 系统 → 装载 `resource/editor/types.wo` 序列化扩展 → 设置窗口尺寸/标题 → `universe::create()` + `init_graphic_pipeline_for_editor(u)` → 逐个加载所选启动世界并 `set_enable(true)` → `u->wait()`。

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

1. 用你的文件工具编辑项目目录内的 `.wo` 文件；如果只有 MCP 工具，可用 REPL 写文件（见 [repl.md](repl.md#通过-repl-写脚本文件)）。项目根从 `editor_project_get().project_root` 或 `je::file::get_runtime_path()` 取。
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
