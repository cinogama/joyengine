# 物理（Physics）

本文档是[术语表](README.md)中「物理」一词的详细说明，内容分为两个层级：

* **第一部分·功能说明**——面向使用引擎开发游戏的开发者，描述 2D 物理的组件约定与用法；
* **第二部分·底层实现**——面向引擎维护者，描述上述行为在引擎内部是如何实现的。

开发者只需阅读第一部分；想深入理解行为背后的机制时，再下潜到第二部分。

---

## 第一部分 · 功能说明

### 物理是什么

物理（Physics）让实体像现实中的物体一样受力、碰撞、摩擦和反弹。JoyEngine 通过 Box2D（v3.1.1）模拟 **2D** 物理：*物理系统*（类型名 `Physics::Physics2DUpdatingSystem`）每帧读取物理组件、推进模拟，再把结果写回实体的[变换](transform.md)。

物理系统和其它[系统](system.md)一样需要注册进[世界](world.md)才会工作。在编辑器中通过系统列表添加：放进“启动系统”（`play`）的只在调试运行时才加入世界，编辑场景期间不会模拟；放进“常驻系统”（`always`）的编辑态就立即模拟。

### 物理场景与配置脚本

每个世界需要**恰好一个**挂有 `Physics2D::Scene` 组件的实体，其成员 `physics_config` 指向一份*物理配置脚本*（`.je4physics.wo`，可在编辑器资源浏览器中“新建→物理世界配置”生成）。这份脚本是该世界物理设置的唯一来源；世界中没有 Scene 实体时，所有物理模拟都会被拆除；存在多个时只使用第一个并报错。运行期间只有 `physics_config` 指向的路径变化时才会重新加载脚本。

配置脚本用 `je::physics2d::config` 提供的三个宏声明*层*、*碰撞组*与*碰撞关系*，编辑器生成的模板如下：

```woolang
import je::physics2d::config;

// 声明一个物理层，不同层的实体不会发生碰撞
PHYSICS2D_LAYER! 0
{
    gravity: (0.0, -9.8);
    substeps: 4;
    sleep: true;
    continuous: false;
}

// 碰撞组：满足指定组件特征的实体构成一个组（空列表匹配所有实体）
PHYSICS2D_GROUP! 默认组
{
}

// 碰撞关系：每行列出的组两两之间可以碰撞
PHYSICS2D_COLLISIONS!
{
    默认组, 默认组;
}
```

* **层**：每个层是一个独立的物理世界，层号与刚体的 `Rigidbody::layerid` 对应。字段均可省略，缺省值为 `gravity: (0.0, -9.8)`、`substeps: 4`（求解子步数）、`sleep: true`（允许刚体休眠）、`continuous: false`（全局连续碰撞检测）。
* **碰撞组**：花括号内逐项列出组件类型（以 `;` 结尾），默认是“必须包含”，前缀 `except` 表示“必须不含”。一个实体可以同时属于多个组；最多声明 **16** 个组，所有层共用同一张组表。实体之后增删组件改变了所属的组时，下一次物理更新会刷新它的过滤位。
* **碰撞关系**：每行（以 `;` 结尾）列出的组两两可碰撞；组要与自身碰撞，需在同一行写两次（如模板中的 `默认组, 默认组;`）。

⚠️ 注意 **不属于任何碰撞组的刚体不会与任何物体碰撞**；只声明了组、没有在碰撞关系中配对，同样不会碰撞。

### 刚体：参与模拟的组件集

一个实体要参与物理模拟，至少需要：

* `Transform::Translation`，以及用于写回结果的 `Transform::LocalPosition`、`Transform::LocalRotation`（编辑器“一般变换”预设已包含）；
* `Physics2D::Rigidbody`——刚体本体，`layerid` 指定所属的层；
* **恰好一种**碰撞体：`Collider::Box` / `Circle` / `Capsule` / `Mesh`，或特殊的查询型碰撞体 `Collider::Ray`。

> `Collider::Ray` 不创建 Box2D 刚体/夹具，实体不会被模拟也不会被写回，因此只需要 `Transform::Translation`（定位）与 `Physics2D::Rigidbody`（定层），不需要 `LocalPosition` / `LocalRotation` 也能工作。同时挂多个碰撞体时按 Box → Circle → Capsule → Mesh → Ray 的优先级取第一个（`Ray` 优先级最低，存在实体碰撞体时射线不生效）。

刚体类型由标记组件决定（至多一个）：

| 组件 | 刚体类型 | 说明 |
| --- | --- | --- |
| （无） | 静态 | 不运动，供地面、墙壁等使用 |
| `DynamicBody` | 动态 | 受重力与碰撞影响，由模拟驱动 |
| `KinematicBody` | 运动学 | 不受力，按速度运动 |

同时挂 `DynamicBody` 与 `KinematicBody` 时按动态处理并报错。`Bullet` 标记为高速物体开启单体连续碰撞检测，防止穿透。编辑器的“添加组件→2D物理”提供了静态刚体、动力学刚体、运动学刚体、触发器等常用组合。

### 碰撞体与材质

| 碰撞体 | 成员（默认值） | 说明 |
| --- | --- | --- |
| `Collider::Box` | `size`（1, 1） | 矩形，`size` 为全宽高 |
| `Collider::Circle` | `radius`（0.5） | 圆形 |
| `Collider::Capsule` | `radius`（0.25）、`height`（1） | 沿 Y 轴的胶囊，`height` 为总高；总高不超过直径时退化为圆 |
| `Collider::Mesh` | `vertices`（单位正方形） | 任意简单多边形（凹凸均可、绕序任意），自动分解为凸块 |
| `Collider::Ray` | `direction`（1, 0）、`length`（1） | 查询型碰撞体：从碰撞体框架中心沿 `direction` 方向（碰撞体局部空间，系统会归一化并叠加实体旋转与 `Offset::Rotation`）投射长度为 `length`（世界单位）的射线；不创建刚体/夹具 |

碰撞体尺寸直接以世界单位解释，**物理系统不读取实体的缩放**。`Offset::Position` / `Offset::Rotation`（角度）为刚体相对实体的局部偏移。

材质由三个可选组件描述：`Density`（密度，默认 1）、`Friction`（摩擦，默认 0.2）、`Restitution`（弹性，默认 0）。

⚠️ 注意 括号中是**组件被添加时**的默认值；**实体没有该组件时按 0 处理**。尤其是没有 `Density` 的动态刚体质量为零，Box2D 不会对它施加重力——编辑器的“动力学刚体”预设因此自带 `Density` 与 `Friction`。

`IsTrigger` 把碰撞体变为*触发器*（传感器）：不产生碰撞响应。触发器与普通刚体、触发器与触发器之间的重叠会**对称地**写入双方的 `TriggerResult`（每个重叠对方一条 `Overlap`，只含 `other_body_id`）。

### 运动状态与自由度锁定

* `LinearVelocity`（vec2）/ `AngularVelocity`（弧度/秒）是**双向**的：物理系统每帧把模拟后的速度写回组件；脚本写入新值后，下一次物理更新会把它设置给刚体。
* `LinearDamping`、`AngularDamping`、`GravityScale`（默认 1）是**单向**的，只从组件同步到刚体。
* `LockRotation` 禁止旋转；`LockTranslationX` / `LockTranslationY` 使对应轴的位置不被写回，该轴的线速度读数为 0。

### 物理与变换的关系

物理模拟在系统更新的物理阶段执行：**晚于变换结算、早于 `LATE_UPDATE!`**（阶段顺序见[世界](world.md#系统更新的八个阶段)）。每帧的数据流向是：

1. 读入：实体的世界位姿（叠加偏移）与刚体当前位姿不一致时，刚体被**瞬移**到实体位置——在 `UPDATE!` 中直接改 `LocalPosition` 就是瞬移；
2. 推进模拟；
3. 写回：把刚体的位置（x、y）与绕 Z 轴的旋转写回 `Translation`，并反算 `LocalPosition` / `LocalRotation`；z 坐标保持不变。刚体没有离开实体当前表达的位姿时（静态、休眠，或本帧刚被瞬移过去）不写回。

因此 `LATE_UPDATE!` 读到的是本帧的模拟结果，`PRE_UPDATE!` / `UPDATE!` 读到的是上一帧的。

### 读取碰撞结果

物理系统每帧把三类结果分别写进三个**互相独立**的结果组件；实体只添加自己关心的那个（没添加的组件不会收集结果）：

| 组件 | 结果 | 说明 |
| --- | --- | --- |
| `Physics2D::CollisionResult` | 实心物理接触 | 每个接触对方一条 `Contact`，含接触点集合 |
| `Physics2D::TriggerResult` | 触发器（传感器）重叠 | 每个重叠对方一条 `Overlap` |
| `Physics2D::RayResult` | `Collider::Ray` 射线命中 | 每个命中对方一条 `RayHit`，按距离从近到远排列 |

三类结果都只提供**当前帧状态**，不产生进入/离开事件；需要这类语义时由消费方自行比较前后两帧结果。所有条目都通过 `other_body_id` 标识对方刚体，与对方 `Rigidbody::body_id` 对应：

`Rigidbody::body_id` 由物理系统写入（尚未创建刚体时为 0），是数值而非指针，可以跨帧比较，并且在实体原型迁移或碎片整理后保持不变；复制实体不会继承它，副本会得到自己的标识。

### 实心接触（`Physics2D::CollisionResult`）

需要碰撞信息的实体请**自行添加** `Physics2D::CollisionResult` 组件。物理系统每帧清空并重新填写它：**每有一个接触的对方刚体就有一条 `Contact`**（同一对方最多一条；结果对称，A 的结果里有 B，B 的结果里也有 A）；`IsTrigger` 传感器不产生实心接触（其重叠写入 `TriggerResult`）：

| 字段 | 含义 |
| --- | --- |
| `other_body_id` | 对方刚体的标识，与对方 `Rigidbody::body_id` 对应 |
| `points` | 接触点数组；每个 `ContactPoint` 含 `point`（世界空间接触点）、`normal`（从自身指向对方的法线）、`normal_impulse` / `tangent_impulse`。包含 Box2D 流形给出的全部接触点（同一对方的不同形状接触合并到同一条 `Contact`） |

C++ 侧可用 `CollisionResult::find(rigidbody)` 按对方刚体查找整条 `Contact`。

#### Woolang（`je::towoo::components`）

| 函数 | 说明 |
| --- | --- |
| `Rigidbody::get_id(rb)` | 取刚体标识，尚未创建刚体时为 `none` |
| `CollisionResult::all(cr)` | 以对方标识为键的全部实心接触点（`dict<Rigidbody::Id, array<solid_result>>`），每个对方一条，数组为该对方的全部接触点 |
| `CollisionResult::check(cr, another)` | 与给定刚体接触时的全部接触点（`option<array<solid_result>>`），与 `all` 共用同一份数据 |

`solid_result` 含 `position`（世界接触点）与 `normal`（自身指向对方的法线），每个接触点一项；冲量等其余字段只在 C++ 侧可见。

```woolang
UPDATE!
{
    // 与普通刚体接触时，给动态刚体一个向上的速度
    system! bounce(
        vel: Physics2D::LinearVelocity,
        contacts: Physics2D::CollisionResult,
    )
    contains Physics2D::DynamicBody;
    {
        for (let (other_id, points) : contacts->all)
        {
            // other_id 是对方刚体的标识，points 是与它的全部接触点
            std::println(F"与刚体 {other_id} 接触，共 {points->len} 个接触点");

            let v = vel.value->get;
            vel.value->set((v[0], 5.0) as vec2);
            break;
        }
    }
}
```

#### C++（`jeecs/components.hpp`）

```cpp
using namespace jeecs;
using namespace jeecs::slice_requirement;

struct BounceSystem : public game_system
{
    BounceSystem(game_world w) : game_system(w) {}

    void LateUpdate() // 晚于物理阶段，读到本帧结果
    {
        for (auto&& [vel, result] : query<view typesof(
            Physics2D::LinearVelocity&, Physics2D::CollisionResult&)>())
        {
            for (auto& contact : result.contacts)
                for (auto& point : contact.points)
                    if (point.normal.y < -0.5f) // 对方在下方：着地
                        vel.value.y = 5.f;
        }
    }
};
```

### 触发器重叠（`Physics2D::TriggerResult`）

需要感知 `IsTrigger`（传感器）重叠的实体请**自行添加** `Physics2D::TriggerResult` 组件。物理系统每帧清空并重新填写它：**每有一个重叠的对方刚体就有一条 `Overlap`**（同一对方最多一条；结果对称，A 的结果里有 B，B 的结果里也有 A）。`IsTrigger` 与普通刚体、`IsTrigger` 与 `IsTrigger` 之间的重叠都会写入；重叠没有几何数据，也不产生碰撞响应：

| 字段 | 含义 |
| --- | --- |
| `other_body_id` | 对方刚体的标识，与对方 `Rigidbody::body_id` 对应 |

C++ 侧可用 `TriggerResult::contains(rigidbody)` 判断是否与给定刚体重叠。

#### Woolang（`je::towoo::components`）

| 函数 | 说明 |
| --- | --- |
| `TriggerResult::all(tr)` | 全部重叠对方的标识（`array<Rigidbody::Id>`） |
| `TriggerResult::check(tr, another)` | 是否与给定刚体重叠（`bool`） |

```woolang
UPDATE!
{
    system! check_doors(
        trigger: Physics2D::TriggerResult,
    )
    {
        for (let other_id : trigger->all)
        {
            // other_id 为对方 Rigidbody::Id；按 Rigidbody::get_id 建立的映射查表
            std::println(F"触发器与刚体 {other_id} 重叠");
        }
    }
}
```

### 射线检测（`Collider::Ray`）

`Collider::Ray` 是特殊的查询型碰撞体，不参与物理模拟。物理系统在每帧物理阶段末尾（刚体步进并写回之后）为每条射线投射一次，把命中写入同实体的 `Physics2D::RayResult`——需要射线结果的实体请**自行添加** `Physics2D::RayResult`（与碰撞/触发器结果互相独立）：

* **原点与方向**：原点为碰撞体框架中心（实体世界位姿叠加 `Offset::Position`）；方向为 `direction`（碰撞体局部空间，默认 `(1, 0)`；零向量不投射）归一化后叠加实体旋转与 `Offset::Rotation` 的世界方向；长度 `length` 取绝对值，单位为世界单位。
* **层与过滤**：射线在 `Rigidbody::layerid` 对应的物理层中投射，并遵守场景配置的碰撞组规则（与实体形状使用同一套位掩码计算）：不属于任何组、或与对方组无碰撞关系时不会命中。
* **命中语义**：沿射线收集所有命中形状，忽略初始重叠（起点已在形状内不计命中）；传感器（`IsTrigger`）也会被命中；同一对方刚体的多个形状（如 `Collider::Mesh` 的复合凸块）只保留最近一次命中；命中按距离从近到远排列；不会对称写入被命中方的 `RayResult`。
* **命中记录**：每个命中对方一条 `RayHit`：`other_body_id`（对方 `Rigidbody::body_id`）、`point`（命中点）、`normal`（表面法线）、`distance`（距射线原点的距离）。没有有效射线（缺少 `Collider::Ray`、被更高优先级碰撞体覆盖、无对应层等）时 `hits` 为空。
* **时机**：射线读取本帧刚体步进并写回后的位姿；`LATE_UPDATE!` 及之后阶段读到本帧结果。在 `UPDATE!` 中改射线实体的 `LocalPosition` / 旋转会在本帧变换阶段结算后参与本帧投射。

#### Woolang（`je::towoo::components`）

射线结果通过 `RayResult::all(rr)` / `RayResult::check(rr, another)` 读取：`all` 以对方 `Rigidbody::Id` 为键返回 `dict<Rigidbody::Id, ray_hit>`（不保证遍历顺序，需要最近命中时按 `distance` 取最小；C++ 侧 `hits` 已按距离排好序），`check` 返回 `option<ray_hit>`。`ray_hit` 含 `position`（命中点）、`normal`（表面法线）、`distance`（距射线原点的距离）。

```woolang
UPDATE!
{
    system! check_ray(
        result: Physics2D::RayResult,
    )
    {
        for (let (other_id, hit) : result->all)
        {
            // other_id 为对方 Rigidbody::Id，可按映射查到对方实体/组件
            std::println(F"命中刚体 {other_id}，距离 {hit.distance}");
        }
    }
}
```

#### C++（`jeecs/components.hpp`）

物理阶段之后读取 `Physics2D::RayResult::hits`：已按 `distance` 升序排列（`front()` 为最近命中），命中点、法线与距离在 `hit.point` / `hit.normal` / `hit.distance` 中；C++ 侧可用 `RayResult::find(rigidbody)` 按对方刚体查找命中的 `RayHit`。

### 相关术语

参见[术语表](README.md)：

* [变换](transform.md)——物理写回的对象；
* [系统](system.md)、[世界](world.md)——物理系统的注册与执行阶段；
* [差异时间](deltatime.md)——每帧模拟推进的时长；
* [瓦片地图](tilemap.md)——`Tilemap::Wall` 自动为地图生成静态碰撞体。

---

## 第二部分 · 底层实现

> 本部分面向引擎维护者。实现主体位于 `src/jeecs_core_physics_system.cpp` / `.hpp`，Box2D 为子模块 `3rd/box2d`（v3.1.1），配置宏见 `je/physics2d/config.wo`，Woolang 绑定见 `je/towoo/towoo.wo` 与 `src/jeecs_woolang_towoo_script_basic.cpp`。

### PhysicsUpdate 的六个子阶段

`Physics2DUpdatingSystem` 只实现 `PhysicsUpdate`（占用 `m_physics_update` 槽位），内部顺序为：

```
1. phase_sync_worlds        解析 Scene 配置，创建 / 复用 / 更新每层的 b2World
2. phase_sync_bodies_in     组件 → Box2D：创建刚体、同步类型/速度/位姿、按需重建形状
3. phase_step               各层并行：回收本帧未出现的刚体，再 b2World_Step；随后 m_worlds = this_frame
4. phase_sync_bodies_out    Box2D → 组件：写回位姿与速度
5. phase_collect_contacts   填写 CollisionResult（实心接触）与 TriggerResult（触发器重叠）
6. phase_cast_rays          投射 Collider::Ray，命中写入同实体的 RayResult
```

写回改动的是 `Translation` 的 `world_position` / `world_rotation`；物体矩阵 `object2world` 由变换系统在随后的 `CommitUpdate` 阶段统一重算，所以本帧渲染即可看到物理结果。

### 配置脚本的加载

`load_scene_physics_config_from_path` 用 `je_file_open` 读入脚本，`wo_load_binary` 编译，在**独立的临时 VM** 中 `woort_bootup` 执行（`woort_vm_session_guard` 负责换回原 VM 并关闭临时 VM），然后按**字段下标**解析返回值：`SceneConfig` 的 0 号字段为层列表、1 号为组列表；`LayerInfo` 依次为层号、重力、子步数、休眠、连续碰撞。改动 `config.wo` 中的结构体字段顺序必须同步修改加载器。

结果按路径缓存：路径不变不重载；加载失败时记住这个坏路径（不逐帧重试），并保留此前成功加载的配置。组数超过 `MAX_GROUP_COUNT`（16）时截断并告警。

### 层与 b2World

`m_worlds` 以层号为键持有 `PhysicsWorld`（`b2WorldId`、配置快照、组表、刚体表）。`b2CreateWorld` / `b2DestroyWorld` 会操作 Box2D 进程级的世界槽池且没有内部同步，而多个 ECS 世界可能在并行工作线程中同时启动物理，因此世界的创建与销毁由全局互斥量 `b2_world_lifecycle_mutex` 串行化；创建完成后各世界的步进与设置互相独立。

配置变化按快照做差量应用：重力改变时唤醒该层全部刚体，使新重力立即生效；休眠与连续碰撞开关变化时调用对应的 Box2D 设置；重复的层号报错并忽略后者。

层从配置中消失、Scene 实体被移除或系统析构时，`PhysicsWorld` 随 `m_worlds` 的替换被丢弃，其析构函数在全局生命周期锁下调用 `b2DestroyWorld` 释放 Box2D 世界槽（上限 `B2_MAX_WORLDS` = 128）。

### 刚体记录与形状重建

每个刚体对应一条 `BodyRecord`：实体句柄、`b2BodyId`、形状 id、形状/材质的差量缓存、`last_seen_frame`、上一次见到的 `Rigidbody` 组件地址，以及本帧输入阶段算出的实体位姿。`phase_sync_bodies_in` 以 `Rigidbody::body_id` 在 `pw->bodies` 中直接查找记录（不再按实体句柄匹配），找不到则按当前位姿新建 b2Body 并把新标识写回 `body_id`。`body_id` 不随实体复制——`Rigidbody` 的拷贝构造把它清零，副本会得到自己的刚体；同一条记录一帧只会被一个实体认领（本帧已认领过的记录不再匹配），所以旧物理世界的槽位被新世界复用时残留的旧 id 不会把实体绑到别人的刚体上。刚体类型、Bullet 与固定旋转只取决于实体带有哪个标记组件，因此只在实体的组件存储迁移时（含首次出现）设置；速度、阻尼、重力缩放与位姿的取值不经迁移也能改变，所以每帧与 Box2D 当前值比较，不一致才写入。

因此实体发生原型迁移（增删组件）或被碎片整理搬动、实体句柄改变后，仍会复用原来的 b2Body，`body_id` 保持不变。若刚体被回收（实体移除碰撞体、不再满足切片或所在层消失），记录会从 `pw->bodies` 移除；实体若留着旧的 `body_id` 且之后重新进入切片，系统找不到旧 body 便新建一个并覆盖 `body_id`。各阶段按 `body_id` 取到记录后都会校验它属于当前实体（`phase_sync_bodies_in` 以“本帧尚未被认领”表达这一点），校验不过就按没有刚体处理。

形状只在碰撞体种类、几何参数、材质或触发器标记变化时重建；重建时 `b2ShapeDef::enableSensorEvents` 统一置为 `true`（见下文接触收集）。`Collider::Mesh` 的分解：凸且顶点数不超过 `B2_MAX_POLYGON_VERTICES`（8）时生成单个凸包多边形，否则用耳切法三角化，作为同一刚体上的复合形状；无法生成任何形状时报错。

碰撞过滤位在两个时机计算并应用到刚体的全部形状：形状重建时，以及实体的组件存储发生迁移时。迁移的检测方式是比对组件地址——`BodyRecord::rigidbody_address` 记录上一次物理更新时 `Rigidbody` 组件的地址，物理系统每次更新把它与切片给出的当前地址比较，不同即判定为迁移，并把新地址写回。地址变化有两种来源：实体增删组件导致原型迁移（组归属可能改变），或碎片整理搬动实体（组归属不变）；后者重算出的过滤位与原来相同，`b2Shape_SetFilter` 对未变化的过滤位直接返回。只取决于“实体带有哪些组件”的状态（刚体类型、Bullet、固定旋转、碰撞组过滤位）都只在迁移时求值；取值可以不经迁移就改变的状态（几何、材质、速度、阻尼、位姿）仍每帧比较，不一致才写入。计算规则：实体匹配的每个组 i 置 `categoryBits` 的第 i 位，`maskBits` 为所匹配各组碰撞掩码的并集。

### 步进与回收

`phase_step` 对各层 `parallel_foreach`：先扫描刚体表，`last_seen_frame` 不是本帧的记录（实体已销毁或不再满足切片）随即 `b2DestroyBody`；再以系统的 `deltatime()` 和该层子步数（0 视为 1）调用 `b2World_Step`——**没有固定步长累加器**，模拟步长随帧时间变化。回收必须先于步进：Box2D 的传感器重叠快照要到下一次步进才会剔除已销毁的形状，先回收才能保证 `phase_collect_contacts` 读到的重叠都对应存活的刚体记录。

### 写回与接触收集

写回只在刚体位姿离开实体本帧表达的位姿时发生：`phase_sync_bodies_in` 把该位姿记在 `BodyRecord::synced_pos` / `synced_rot_deg`，写回阶段用与输入阶段瞬移判断相同的比较去核对，所以静态、休眠或刚被瞬移的刚体不会触碰变换组件；速度组件同样只在值变化时写入。`phase_sync_bodies_out` 的切片**强制要求** `LocalPosition` 与 `LocalRotation`，借助 `Translation::set_global_position` / `set_global_rotation` 反算局部量；偏移在这里被扣除，锁定轴保留原世界坐标，锁定轴的速度写为 0。

`phase_collect_contacts` 分两步，分别写进实体的 `CollisionResult::contacts` 与 `TriggerResult::overlaps`，没有中间表：

* **实心接触**：遍历 `Rigidbody* + CollisionResult&`（Rigidbody 可选，缺失时清空结果），按 `layerid` 找物理世界、按 `Rigidbody::body_id` 校验记录属于本实体。非传感器刚体用 `b2Body_GetContactCapacity` / `b2Body_GetContactData` 读取自己的接触（复用 `m_contact_data_scratch`），跳过没有接触点的流形，把法线翻转为“自身指向对方”，按 `other_body_id` 聚合成一条 `Contact`，多个流形点收集在 `points`。每个刚体只读自己的接触列表，双方各自读取，所以结果天然对称。
* **触发器重叠**：只有传感器形状持有重叠列表，所以由触发器把每一对投递给双方。所有形状创建时都设置 `sdef.enableSensorEvents = true`（Box2D 只有在传感器和被探测方都开启该标志时才记录 overlap）。先统一清空本帧所有 `TriggerResult`，再遍历 `phase_sync_bodies_in` 记下的本帧触发器刚体（`trigger_bodies`），对它的每个形状（含 `Collider::Mesh` 分解出的复合形状）调用 `b2Shape_GetSensorCapacity` / `b2Shape_GetSensorOverlaps` 读取**当前重叠快照**（不读取传感器事件），把 `(触发器, 对方)` 这一对分别写进两侧实体的 `TriggerResult::overlaps`，没有该组件的一侧跳过：每个对方一条 `Overlap`（只含 `other_body_id`）。同一对方的多条重叠（复合形状、触发器对触发器）按 `other_body_id` 去重为一条。

`CollisionResult::contacts` 的写入是**就地**的：已有槽位按 `other_body_id` 认领并清空 `points`（保留缓冲），没被认领的旧槽位丢弃，所以每条 `Contact` 的 `points` 缓冲跨帧复用，稳定场景下没有堆分配。`TriggerResult::overlaps` 每帧清空后重填（保留缓冲）。收集的工作量只与带 `CollisionResult` / `TriggerResult` 的实体和触发器重叠数有关。

### 射线投射

`phase_cast_rays` 先清空所有 `RayResult`，再遍历带 `RayResult&` 的实体（`Collider::Ray`、`Rigidbody`、`Translation`、偏移与四类实体碰撞体均为可选组件），只对有效射线追加命中：跳过缺少 `Collider::Ray` / `Rigidbody` / `Translation`、被 Box/Circle/Capsule/Mesh 覆盖、方向为零或长度为 0 的实体（被实体碰撞体覆盖时不产生射线命中）。位姿复用 `compute_body_pose`（含 `Offset::Position` / `Offset::Rotation`），`direction` 经 `vec2::unit()` 归一化后再按包含偏移的世界旋转（`vec2::rotate`）转到世界空间。过滤位由 `compute_collision_filter` 每帧现算并作为 `b2QueryFilter` 交给 `b2World_CastRay`。

回调忽略 `fraction == 0` 的初始重叠（返回 `-1` 跳过该形状）、命中时返回 `1.0f` 不做裁剪，从而收集路径上的全部形状；通过 `b2Shape_GetBody` 找到所属刚体。每个命中的对方刚体对应 `RayResult::hits` 中一条 `RayHit`：`other_body_id`、`point`（命中点）、`normal`（表面法线）、`distance = fraction * length`；同一刚体的多个形状（`Collider::Mesh` 复合形状）只保留 `distance` 最近的一次。投射结束后对 `hits` 按 `distance` 升序排序，因此射线实体的 `hits` 从近到远排列。`Collider::Ray` 不创建 `BodyRecord`；射线实体本身没有可被其它射线命中的夹具，命中也不会回写被命中方的任何结果组件。

三个结果组件都是普通结构体，不再有标签联合：`CollisionResult::contacts` 里的 `Contact` 只存实心接触点，`TriggerResult::overlaps` 只存对方 body id，`RayResult::hits` 只存命中几何。Woolang 绑定中的 `Rigidbody::Id` 是把 `body_id` 数值伪装成 handle 的不透明值。`CollisionResult::all` / `check` 与 `RayResult::all` / `check` 读同一份组件数据：`all` 以对方 id 为键构造字典（每个对方一条），`check` 走对应的 `find` 返回同一记录；`TriggerResult::all` 返回对方 id 数组，`check` 走 `contains`。Woolang 侧 `solid_result` 是 `CollisionResult::ContactPoint` 的 `position` / `normal` 投影（`all` / `check` 返回该对方全部接触点组成的数组），`ray_hit` 是 `RayResult::RayHit` 的投影。

### 关键源码位置

| 内容 | 位置 |
| --- | --- |
| 物理组件与字段注释 | `include/jeecs/components.hpp`（`namespace Physics2D`：`CollisionResult` / `TriggerResult` / `RayResult` 等） |
| 物理系统与六个子阶段 | `src/jeecs_core_physics_system.cpp` / `.hpp` |
| 配置脚本宏与 SceneConfig 结构 | `je/physics2d/config.wo` |
| 配置脚本模板 | `builtin/editor/Editor/Template/physics.je4physics.wo.template` |
| Woolang 绑定 | `je/towoo/towoo.wo`、`src/jeecs_woolang_towoo_script_basic.cpp` |
| 编辑器组件预设 | `builtin/editor/Editor/ComponentPresets.wo` |
| Box2D 源码 | `3rd/box2d`（v3.1.1） |
