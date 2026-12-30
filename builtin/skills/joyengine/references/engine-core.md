# 引擎核心概念（ECS、世界、系统、切片、变换、帧）

本文件与 [engine-features.md](engine-features.md)、[engine-render.md](engine-render.md) 总结 JoyEngine 的功能语义。都是用于开发游戏/操作编辑器所需的知识；更深的内部实现细节（引擎维护者向）不在此展开。

## 1. ECS 模型

- **组件（Component）**：纯数据结构（一组成员字段），没有游戏逻辑（允许简单访问器方法）。每个组件类型全局唯一命名（如 `Transform::LocalPosition`）；一个实体对同一组件类型至多一个实例。
- **实体（Entity）**：不是对象，而是**若干组件实例构成的集合**——没有固有 ID/类型/名字字段。实体“是什么”由它拥有的组件决定（带摄像机组件就是摄像机）。代码里用实体句柄引用实体（Woolang `je::entity`，C++ `jeecs::game_entity`），句柄只记录“去哪找这组组件”。
- **系统（System）**：纯逻辑；每帧通过*切片*观察满足条件的组件并读写数据。以类型注册引擎、以实例加入世界：同一世界每种系统类型至多一个实例，同类型加入两个世界是两个独立实例。
- **切片（Slice）**：按组件类型过滤实体得到的子集：视图（取出哪些组件）+ 过滤条件（必须包含 / 可有可无 / 多选一 / 排除）。预制体永不被选中；本帧新建实体/新加组件下一帧才出现在切片；本帧销毁/移除的实体/组件本帧剩余时间仍在切片中。遍历顺序取决于存储位置，不要依赖。
- **世界（World）**：容纳系统实例与组件实例的空间；每个世界属于且仅属于一个宇宙。世界之间并行执行，每个世界内同一更新阶段的系统也并行（Release 构建；Debug 串行）。跨世界协作不要直接访问另一个世界的实体。大多数与 ECS 无关的引擎操作是线程安全的，但**不要自行创建线程**（除非确实清楚在做什么）——世界/系统已经并行，业务逻辑写在系统里即可。
- **宇宙（Universe）**：容纳所有世界的容器与驱动者：一条专属更新线程，一帧接一帧调用注册的工作；差异时间、时间缩放、帧间隔都是宇宙级；图形管线以宇宙为单位挂接。通常一个程序一个宇宙（入口脚本创建）。
- **帧（Frame）**：宇宙循环调用所有注册到宇宙的*工作*（Job），完成一轮即一帧。帧分四步：0 世界更新（应用上一帧结构变更、处理宇宙动作）→ 计算差异时间 → 1 预先任务 → 2 常规任务（系统更新在这里，所有世界并行；主动限速时在此休眠）→ 3 提交任务（画面呈现，图形管线在此等待绘制完成）。同一时机的工作并行，时机之间串行。游戏逻辑通常写系统，不直接写宇宙工作（Job 目前只有 C 接口）。
- **差异时间（DeltaTime）**：`je::deltatime()`（实时）/ `je::smooth_deltatime()`（平滑）；宇宙可设 `timescale` 与 `max_deltatime`（默认上限 0.2s）。只能在脚本系统更新函数中调用。时间推进逻辑应始终乘以差异时间。

## 2. 世界与生命周期

- 创建：`world::create(universe)`（C++ `universe.create_world()`）。**创建后默认停用**；先装系统、建实体，再 `w->set_enable(true)`。
- 启用/停用：启用时依次触发各系统 `on_enable`，之后每帧系统更新；停用时触发 `on_disable`，世界完全暂停（系统更新包括渲染阶段都停止），实体/系统都还在，可随时重新启用。请求经命令缓冲下一帧生效。
- 销毁：`world::close(w)`（或 `je_ecs_world_close`）异步——下一帧开始先销毁系统再销毁实体，把世界从宇宙移除。向销毁中的世界创建内容会成功但随世界销毁，不报错。
- **结构变更在下一帧开始生效**：添加/移除组件、创建/销毁实体、添加/移除系统、启用/停用、销毁世界本身都进入世界命令缓冲，在下一帧第 0 步统一应用。同一帧对同一系统/组件类型的多次请求最后一次生效；添加已有组件=用新实例替换；移除没有的组件无事发生。
- 组件成员读写**即时生效**（不经命令缓冲），但组件内存会随结构变化/碎片整理搬动——组件指针、Woolang 组件结构体与成员句柄只在**当前帧**有效，不要跨帧保存。
- 系统/实体并行安全：同一阶段的系统并行且无锁，两个同阶段系统读写同一种组件会产生数据竞争；需要“B 依赖 A 本帧结果”时把它们放到不同阶段，而不是依赖同阶段顺序。

### 阶段与系统更新

每个世界一帧内按 1→8 执行以下阶段（阶段间串行，阶段内系统并行）：

| 顺序 | C++ 成员函数 | 脚本阶段宏 | 占用该阶段的内置 C++ 系统 |
| --- | --- | --- | --- |
| 1 | `PreUpdate` | `PRE_UPDATE!` | — |
| 2 | `StateUpdate` | — | `Animation::AnimatorSystem`、`Input::VirtualGamepadInputSystem`、`Tilemap::TilemapSystem` |
| 3 | `Update` | `UPDATE!` | — |
| 4 | `TransformUpdate` | — | `Translation::TranslationUpdatingSystem`（世界变换结算、UI 布局） |
| 5 | `PhysicsUpdate` | — | `Physics::Physics2DUpdatingSystem` |
| 6 | `LateUpdate` | `LATE_UPDATE!` | — |
| 7 | `CommitUpdate` | — | `Translation::TranslationUpdatingSystem`（`object2world` 矩阵）、`Particle::ParticleSystem`、`Audio::AudioUpdatingSystem` |
| 8 | `GraphicUpdate` | — | 三条渲染管线（UI、Unlit、DeferLight2D） |

脚本系统只能使用阶段 1/3/6；同阶段内脚本工作按声明顺序串行（每个系统内），但不同脚本系统之间仍并行。`je::deltatime()` 与 `current_script_game_system_instance` 只在阶段工作函数中有效。

### 系统生命周期

1. **构造**：`add_system` 时立即构造实例（脚本执行 `create` 返回 Context），但实例下一帧且世界启用时才真正加入世界参与更新。
2. **on_enable**：加入已启用世界或世界由停用转启用时；可多次调用（暂停/恢复语义）。
3. **每帧更新**：按上表阶段调用。
4. **on_disable**：世界停用，或启用状态下被移除/被同类型新实例替换/随世界销毁时。
5. **析构**：被移除/替换/随世界销毁（脚本执行 `close`）。
- 对**停用**世界添加/移除系统的请求会一直挂起，直到世界启用才生效（“先装系统、再启用”）。
- 脚本系统类型信息：`je::typeinfo::load("系统名")`（内置系统如 `Translation::TranslationUpdatingSystem`）；`w->add_system(tinfo)` 返回 `bool`（非系统类型返回 false）。
- 工作函数中 panic → 该实例 VM 关闭，此后不再执行更新（仍留在世界中）；脚本全局变量被同类型所有实例共享，状态必须放 Context。
- 同名系统的重复注册 = 替换为新实例（旧实例被析构）。

### 多世界与加载世界

- 一个宇宙可同时运行多个世界（每个世界有自己的系统与实体），它们并行执行；渲染系统各自绘制到窗口，同屏叠放按摄像机 `Renderer::Rendqueue` 升序，覆盖层摄像机不要挂 `Camera::Clear`。
- 加载世界：`JEGaming::Loading::World::load(u, path)` / `loadAsync(u, path)`（`import builtin::gaming::Loading::World;`，`u` 为已开启图形管线的宇宙）。`load` 返回 `result<world,string>`；`loadAsync` 是 `async!` 函数，返回 `async<result<world,string>>`，需在加载/过渡场景按帧 `dispatch()` 轮询，不要把 `IPromise::resolve` 用在游戏系统里。**加载出的世界默认停用**，必须 `w->set_enable(true)` 才会运行/渲染；旧世界直接 `w->close()`；常驻 UI/加载场景用 `set_enable(false/true)` 控制显隐（停用世界完全暂停，实体保留）。
- 导出向导可多选启动世界，导出入口会逐个加载并启用；未选世界仍打包但不自动加载。
- 跨世界共享数据用 `pkg::singleton`（label 进程唯一、同 label 同类型、`apply` 串行加锁；编辑器进程内跨调试运行保留，用完消费/清空），不要跨世界访问实体。详见 [scripting.md](scripting.md#多世界场景切换与共享状态)。

## 3. 组件与实体操作

### 实体

| 操作 | Woolang（`je::ecs`） | C++（`jeecs::game_entity`） |
| --- | --- | --- |
| 创建 | `w->add_entity([T::meta::typeinfo, ...])` 返回 `option<entity>`（空数组为 none） | `world.add_entity<CompTs...>()` |
| 销毁 | `e->close()`（异步，下一帧生效；本帧仍存在） | `e.close()` / `world.remove_entity(e)` |
| 取组件 | `e->towoo::get_component:<T>()`（`option<T>`）或 `e->get_component(typeinfo)` | `e.get_component<T>()` 返回指针或 `nullptr` |
| 加组件 | `e->towoo::add_component:<T>()` 返回临时实例，初值写在它上面；下一帧进入实体 | `e.add_component<T>()` 返回临时实例 |
| 删组件 | `e->towoo::remove_component:<T>()` | `e.remove_component<T>()` |
| 所在世界 | `e->get_world()` | `e.game_world()` |

- 创建返回时组件已在存储中构造完毕（默认值），可以立即写入；但实体下一帧才生效、可被切片选中。
- 加组件返回的临时实例**不在实体中**：当帧 `get_component` 查不到它（若已有旧组件查到的是旧的）；下一帧搬运完成后临时实例被释放，不要跨帧保存。
- **句柄有效期**：普通实体句柄只保证当帧有效（组件构成变化/碎片整理会搬动实体；失效句柄的操作不生效、`get_component` 为空，所在世界已销毁时可能崩溃，不要跨世界保存）。跨帧引用做法：每帧通过切片重新找到；或保存稳定标识（如 `Transform::Anchor` 的 uuid）在切片里匹配；或使用持久句柄的预制体。
- **实体之间的查找与交互**：实体没有固有 ID；跨实体逻辑用系统内多个 `system!` 分步收集到 `Context` 再处理，碰撞结果用各结果组件的 `all`（`CollisionResult::all` / `TriggerResult::all` / `RayResult::all`）+ `Rigidbody::get_id` 建立 `body_id → 组件` 映射表（详见 [scripting.md](scripting.md#实体之间的查找与交互ecs-范式)）。
- **隐藏/停用与动态创建**：引擎只提供世界级 `w->set_enable(bool)`；隐藏 UI 元素移除 `UserInterface::WorldLayout`（无状态必要组件，下一帧生效）；停用某类实体逻辑可移除切片必要组件或用组件开关字段；运行时动态生成实体用 `.je4entity` + `Loading::Entity::loadPrefab/load` + `w->instance(prefab)`（见 [scripting.md](scripting.md#运行时动态生成实体预设体)）。
- **实体名**：保存在内置组件 `Editor::Name` 中，服务编辑器与调试，不建议游戏逻辑依赖；`je::unsafe` 的 `e->unsafe::name()` / `set_name(name)` 读写（无该组件时会添加它，属于结构变更，下一帧生效且句柄失效）。
- 实体选择器：`w->create_selector([requirement::contains(T), except(T), anyof([...])])` 创建持久化切片选择器（无视图，遍历得实体，需要组件再自己取）；每次遍历时自动检查原型变化刷新缓存；遍历得到的实体句柄仍只当帧有效。
- 编辑器相关：`Editor::Name`（名称）、`Editor::EntityId`（调试 EUID，编辑器工具用它定位）、`Editor::Prefab`（预设体路径）、`Editor::Invisible`（不显示、不存档，如调试摄像机/内部实体）。

### 内置组件族

| 命名空间 | 内容 | 参考 |
| --- | --- | --- |
| `Transform` | 位置/旋转/缩放、父子层级（`LocalPosition/LocalRotation/LocalScale/LocalToWorld/LocalToParent/Anchor/Translation`） | 下文变换 |
| `Renderer` | `Shape`（网格）、`Shaders`（着色器列表）、`Textures2D`/`Textures2DArray`（纹理通道）、`UVTransform`（UV 平铺/偏移）、`Color`、`Rendqueue` | [engine-render.md](engine-render.md) |
| `Camera` | `Projection`、`OrthoProjection`、`PerspectiveProjection`、`Viewport`、`Clear`、`FrustumCulling`、`RendToFramebuffer` | [engine-render.md](engine-render.md) |
| `Light2D` | `Point`/`Parallel`/`Range`、`Gain`、`TopDown`、`ShadowOffset`、`ShadowBuffer`、`CameraPostPass`、阴影组件族 | [engine-render.md](engine-render.md) |
| `UserInterface` | `Element`、`WorldLayout`、`Rotation`、`Text`、`MouseOn` | [engine-render.md](engine-render.md) |
| `Physics2D` | `Scene`、`Rigidbody`、`DynamicBody`、`KinematicBody`、`Bullet`、速度/阻尼/重力/密度/摩擦/弹性/锁轴/偏移/`IsTrigger`/`CollisionResult`/`TriggerResult`/`RayResult`、`Collider::Box/Circle/Capsule/Mesh/Ray` | [engine-features.md](engine-features.md) |
| `Animation` | `Animator` | [engine-features.md](engine-features.md) |
| `Tilemap` | `Map`、`Wall`、`RenderPart`、`WallPart` | [engine-features.md](engine-features.md) |
| `Audio` | `Source`、`Spatial`、`Listener`、`Occluder`、`ReverbZone`、`Portal` | [engine-features.md](engine-features.md) |
| `Particle` | `Emitter` | [engine-render.md](engine-render.md) |
| `Input` | `VirtualGamepad` | [engine-features.md](engine-features.md) |
| `Editor` | `Name`、`Invisible`、`EntityId`、`Prefab`、`EditorWalker` | 编辑器内部 |

内置 C++ 系统的完整工作组件集合与执行阶段见 [engine-features.md](engine-features.md#内置系统与组件速查表)。

### 用 C++ 声明组件（模块）

结构体需删除赋值运算符、保留默认/拷贝/移动构造，在静态 `JERefRegsiter` 中登记反射成员：

```cpp
namespace MyGame
{
    struct Health
    {
        JECS_DISABLE_MOVE_AND_COPY_OPERATOR(Health);
        Health() = default;
        Health(const Health&) = default;
        Health(Health&&) = default;

        int32_t hp = 100;

        static void JERefRegsiter(jeecs::typing::type_unregister_guard* guard)
        {
            jeecs::typing::register_member(guard, &Health::hp, "hp");
        }
    };
}
// 模块 loader.hpp 中：jeecs::typing::register_type<MyGame::Health>(guard, "MyGame::Health");
```

`register_type<T>(guard, "名字")`：空名字视为基础类型；派生 `game_system` 的登记为系统，其余为组件。类型注册表按名字唯一标识；模块卸载时按 guard 注销自己注册的类型。函数名/反射接口写错不会编译报错，只会静默地不登记（`JERefRegsiter` 拼写就是源码原文，无 r）。

## 4. 变换（Transform）

没有大而全的变换组件，而是拆成小件：

| 组件 | 成员 | 作用 |
| --- | --- | --- |
| `Transform::LocalPosition` | `pos: vec3` | 局部位置（缺失按原点） |
| `Transform::LocalRotation` | `rot: quat` | 局部旋转（缺失按无旋转） |
| `Transform::LocalScale` | `scale: vec3` | 局部缩放（缺失按 (1,1,1)） |
| `Transform::LocalToWorld` | — | 标记**无父级**：局部变换即世界变换 |
| `Transform::LocalToParent` | `parent_uid`（uuid/字符串） | 标记**有父级**：相对 `parent_uid` 的父级 |
| `Transform::Anchor` | `uid` | 使实体可被引用为父级（创建时自动生成 uid） |
| `Transform::Translation` | 世界位置/旋转/缩放/`object2world` | 结算结果（输出） |

- 根实体带 `LocalToWorld` 且不带 `LocalToParent`；子实体反之。**两者都有或都没有的实体 `Translation` 不会更新**（保持旧值，引擎有意不报错）；父 uid 找不到 `Anchor`、或层级成环时相关实体 `Translation` 保持旧值。
- 世界旋转 = 父世界旋转 × 局部旋转；世界位置 = 父世界旋转 × 局部位置 + 父世界位置；**缩放不沿层级继承**（子缩放即自身局部缩放，父缩放不放大子局部位置）；`Translation` 中缩放字段名 `local_scale`。
- 层级：父实体挂 `Anchor{uid}`，子实体挂 `LocalToParent{parent_uid}` 且移除 `LocalToWorld`。编辑器的 `editor_entity_attach/detach` 一次完成组件变更并把子实体局部位置换算到新父级下（保持世界位置）；脚本中手工做组件变更（下一帧生效）。换算局部位置要用**父级**的世界变换（子实体自己的 `Translation` 还是旧层级结算结果）。
- 结算时机：`Translation::TranslationUpdatingSystem` 在阶段 4（TransformUpdate）由局部变换与层级结算 `Translation` 世界分量，在阶段 7（CommitUpdate）重建 `object2world` 矩阵。因此：`UPDATE!` 中改局部变换，`LATE_UPDATE!` 读到新世界变换；`object2world` 到阶段 7 才更新（`LATE_UPDATE` 及更早读到的是上一帧矩阵——需要当前位置读分量）。物理在阶段 5 运行，`LATE_UPDATE!` 读到物理之后的位置。
- 读写世界变换：直接改 `Translation` 分量会被下一次结算覆盖。应使用辅助方法（Woolang `import je::towoo;`）：

| Woolang | C++（`Transform::Translation`） | 说明 |
| --- | --- | --- |
| `trans->get_global_pos` / `get_global_rot` / `get_local_scale` | 成员 `world_position` / `world_rotation` / `local_scale` | 读世界位置/旋转/缩放 |
| `trans->get_parent_pos(lpos, lrot)` / `get_parent_rot(lrot)` | `get_parent_position(...)` / `get_parent_rotation(...)` | 由自身世界与局部反推父级 |
| `trans->set_global_pos(pos, lpos_opt, lrot_opt)` | `set_global_position(pos, LocalPosition*, LocalRotation*)` | 设置世界位置并换算回写局部 |
| `trans->set_global_rot(rot, lrot_opt)` | `set_global_rotation(rot, LocalRotation*)` | 设置世界旋转并换算回写局部 |

脚本里 `lpos`/`lrot` 是 `option<...>`（C++ 为可空指针）；没有局部组件时传 `none`——被设置项若没有局部组件可回写，就只改 `Translation`，下一次结算会被覆盖。脚本侧 `Transform::Translation` 不暴露成员字段，只能通过方法访问。

## 5. 预制体（Prefab）

运行时预制体是特殊实体：

- **不会被任何切片选中**（系统看不到、不渲染）；
- **不能增删组件**（构成固定，增删请求报错），但成员值可随时改；
- **句柄持久**（可跨帧保存、反复使用）。
- 创建：`w->add_prefab([...])`（`world.add_prefab<CompTs...>()`），立即写模板值。实例化：`w->instance(prefab)`（`world.add_entity(prefab)`）——调用时拷贝组件值，新实体是普通实体、下一帧生效，之后与预制体互不影响（各类型自己的拷贝语义，如 `Transform::Anchor` 拷贝会生成新 uuid）。传入失效句柄会记错误日志并返回无效实体句柄。任意有效当帧实体都可作实例化源；要长期模板就用预制体。销毁：`prefab->close()` 下一帧生效，实例不受影响。
- 从 `.je4entity` 加载（`import builtin::gaming::Loading::Entity;`）：`JEGaming::Loading::Entity::loadPrefab(w, path)`（`result<entity,string>`）把编辑器产出的实体文件还原为真正的预制体（`world::add_prefab` 持久模板）；`load(w, path)` 直接创建普通实体。两者都会沿 `prefab` 键递归展开预设体变体链。典型用法：`loadPrefab` 载入模板存入 `Context`，需要时 `w->instance(prefab)` 实例化；或 `load` 一次性创建。详见 [scripting.md](scripting.md#运行时动态生成实体预设体)。
- 编辑器中的“预设体”是资源侧概念：`.je4entity` 文件 + 实体上的 `Editor::Prefab` 关联 + 差异数据；把文件拖进世界创建普通实体实例（关联路径记录在 `Editor::Prefab::path`），保存时只记录与预设体差异。详见 [assets-project.md](assets-project.md)。

## 6. 宇宙、帧与入口

### 宇宙

- `universe::create()` 创建（更新线程立即开始）；`u->wait()` 阻塞直到宇宙退出；`u->close()` 无视生命计数立即退出并销毁（阻塞）；`u->grow()`/`u->trim()` 生命计数（创建时自带一次，归零开始退出；窗口关闭时图形管线调用一次 `trim()`）。
- 退出时：请求销毁所有世界，只要还有世界存活就继续运行；所有世界关闭后按注册的相反顺序调用退出回调并释放工作。退出过程中新创建的世界也会被销毁、拖长退出——不要在析构里做多余逻辑。
- 时间设置：`u->set_frame_deltatime(dt)`（默认 1/60；≤0 不主动限速）、`u->set_max_deltatime(dt)`（默认 0.2s）、`u->set_timescale(s)`（默认 1.0，负数按 0）。图形线程初始化/重启时若图形配置帧率为 0（垂直同步）会把帧间隔设为 0，否则设为 1/帧率——之前手动设置的帧间隔会被覆盖。
- 帧率：图形配置帧率 0 时启用垂直同步；否则主动限速休眠到本帧预定时刻（落后达到最大差异时间就重新计时，避免连续补帧）。帧率控制不改变差异时间计算方式。

### 入口

- 入口是引擎启动后执行的首个脚本。查找顺序：`@/builtin/main.wo`（运行时目录或资源镜像）→ 找不到则启动内置编辑器 `builtin/editor/main.wo`。导出的游戏入口由导出向导生成并打包为 `@/builtin/main.wo`。
- 入口脚本运行在独立线程；主线程负责图形同步循环。**项目游戏不要手写 `@/builtin/main.wo`**（该入口由导出向导生成，手写属于边界行为）；需要启动初始化时，建一个专用 entry 世界并挂系统（建议放启动系统 `play` 组），在系统里完成初始化后卸载该系统实例或关闭世界，导出向导把 entry 世界勾选为启动世界之一。
- 最小入口骨架（手写）：

```woolang
// builtin/main.wo
import pkg::std;
import je;
import je::ecs;
import je::unsafe;
using je;

func main()
{
    // 注册 ToWoo 组件 → 刷新声明 → 注册系统（不要在这里 import je::towoo）
    match (je::towoo::update_component("Player", "@/script/Player.je4component.wo")) { value(_)?; none? je::logerr("注册组件失败"); }
    je::towoo::update_api();
    let player_system = je::towoo::update_system("PlayerSystem", "@/script/PlayerSystem.je4system.wo");

    let u = universe::create();
    defer u->close();
    unsafe::init_graphic_pipeline_for_editor(u);   // 必须：开启宇宙图形管线（名字里的 editor 是历史遗留）

    let w = world::create(u);
    match (player_system) { value(t)? do w->add_system(t); none? je::logerr("注册系统失败"); }
    w->set_enable(true);
    u->wait();
}
main();
```

- 入口脚本 **不要 import `je::towoo` 或 `je::towoo::components`**（components.wo 在导入阶段按名字查找全部组件类型，此时项目类型尚未注册会 panic）；随后用 `update_api/update_component/update_system` 从 `je` 调用即可。手工从源码注册必须按“组件 → 刷新声明 → 系统”顺序；导出模板只先调用一次 `update_api()` 因为项目脚本通常已预编译。
- 命令行参数：`-gapi <名称>` 选择图形后端（`dx11`、`gl3`、`vk120`、`metal`、`none`，须编译时启用；未指定按 DX11 → Metal → Vulkan → OpenGL 系列 → none 的优先级）；全部参数同时传给 Woolang，`std::cmdlines()` 可读（第 0 项为可执行文件路径）。
- 路径前缀：`@/` 运行时目录（编辑器中是项目目录，导出后是可执行文件目录）；`!/` 宿主目录（可执行文件目录，存放 `builtin/`）。两者都优先真实文件、否则从默认资源镜像读。

## 7. 数学约定

| 概念 | Woolang 类型 | C++ 类型 | 说明 |
| --- | --- | --- | --- |
| 整数二维 | `(int, int)` | `math::ivec2` | 坐标/尺寸 |
| 浮点向量 | `vec2/vec3/vec4` = `(real,...)` 元组 | `math::vec2/3/4` | 位置、方向、UV |
| 四元数 | `quat` = 4 real 元组 | `math::quat` | 旋转；`quat::euler(x,y,z)`（度）、`quat::axis(axis, deg)`、`quat::ident`、`q1*q2`、`q*v`、`q->inverse`、`quat::slerp`、`quat::lerp`、`quat::delta_angle(a,b)` |
| 颜色 | `color` = 4 real 元组 | `math::color` | 线性空间保存；`color::from_srgb(v)` / `c->to_srgb` / `color::from_linear(v)` / `c->to_linear` |
| 矩阵 | `mat4`（16 real 元组） | `float[4][4]` | 列向量在右：`M × v`；`mat4 * mat4`、`mat4 * vec4`、`mat4::transform(pos, rot, scale)` = T×R×S |

- 向量运算：`a+b`、`a-b`、逐分量 `a*b`、`v*k`（**数乘只支持向量在左**）、`v/k`、`v->length`、`v->unit`、`a->dot(b)`、`a->cross(b)`（仅 vec3）；零向量的 `unit` 返回零向量。
- 引擎面向使用者的角度**一律是度**：欧拉角（`quat::euler`、编辑器 `rotation_euler_deg` 的 `yaw/pitch/roll`）、`Camera::PerspectiveProjection::angle`、`UserInterface::Rotation::angle`、粒子角度等。三角函数 `std::sin` / `je::mathf::sin` 接收弧度，用 `DEG2RAD` / `RAD2DEG` 换算（Woolang：`je::mathf::DEG2RAD`）。
- 矩阵一般不用手写：`Transform::Translation` 的 `object2world`、`Camera::Projection` 的 `view/projection/view_projection/inv_projection`（Woolang `get_view_mat` 等）每帧由引擎计算，只读。
- `ray`（Woolang `je::towoo::ray`、C++ `jeecs::math::ray`）：`ray::create(origin, direction)`、`ray::from(trans, proj, ndc, ortho)`（从摄像机按 NDC −1~1、y 向上构造；正交射线方向固定世界 +Z）、`ray::intersect(ray, trans, shape, consider_mesh)` 返回命中点 `option<vec3>`；C++ 另有三角形/四边形/OBB/网格求交。详见 [engine-render.md](engine-render.md#射线-ray)。
