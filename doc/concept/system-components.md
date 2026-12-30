# 内置系统·工作组件集合·执行顺序

本文档根据 C++ 源码中的系统声明（`src/jeecs_core_*_system.{hpp,cpp}`、`include/jeecs/graphic.hpp`）与内置系统注册表（`src/jeecs_core_systems_and_components.cpp`）整理，汇总 JoyEngine 内置 C++ 系统的：

* **执行顺序**——各系统占用八个更新阶段中的哪一个，阶段之间与阶段内部的先后关系；
* **工作组件集合**——每个系统通过切片（`query` / `query_entity`）读取和写入哪些组件，以及各组件在该系统中的用途；
* **系统产生的组件集合**——例如瓦片地图系统为自己的分片/墙体子实体装配的组件。

> 范围说明：本文只覆盖引擎内置的 C++ 系统。Woolang 脚本系统（`.je4system.wo`）的切片由脚本自己声明，本文只说明脚本系统能占用的更新阶段（详见[系统](system.md)）。系统本身的通用机制（注册、生命周期、并行）见[系统](system.md)，各领域的行为约定见对应概念文档。

## 记号

| 记号 | 含义 |
| --- | --- |
| **必须** | 切片中的 `T&`：实体缺少该组件时不会被该系统选中 |
| **可选** | 切片中的 `T*`：实体可以没有；系统对空指针走缺省路径 |
| **多选一** | `anyof typesof(...)`：至少持有其中一种组件才会被选中 |
| **排除** | `except typesof(...)`：持有任一这些组件的实体会被过滤掉 |
| **输出** | 由系统写入、或由系统在创建子实体时装配的组件 |

⚠️ 工作组件集合只描述系统“会处理哪些实体”。实体缺少某个必须组件时只是不被该系统处理（例如缺 `Renderer::Shaders` 的 UI 元素不会被绘制），并不是错误；除 `TilemapSystem` 为自己的子实体装配组件外，系统不会自动补齐实体缺失的组件。

---

## 一、执行顺序

### 1.1 系统更新的八个阶段

每个世界一帧内按 **1 → 8** 的顺序执行以下阶段。阶段之间是同步屏障，同一阶段内所有系统并行调用：

| 顺序 | 更新器槽位 | C++ 成员函数 | 脚本阶段宏 | 占用该阶段的内置 C++ 系统 |
| --- | --- | --- | --- | --- |
| 1 | `m_pre_update` | `PreUpdate` | `PRE_UPDATE!` | — |
| 2 | `m_state_update` | `StateUpdate` | — | `Animation::AnimatorSystem`、`Input::VirtualGamepadInputSystem`、`Tilemap::TilemapSystem` |
| 3 | `m_update` | `Update` | `UPDATE!` | — |
| 4 | `m_transform_update` | `TransformUpdate` | — | `Translation::TranslationUpdatingSystem`（世界变换结算、UI 布局） |
| 5 | `m_physics_update` | `PhysicsUpdate` | — | `Physics::Physics2DUpdatingSystem` |
| 6 | `m_late_update` | `LateUpdate` | `LATE_UPDATE!` | — |
| 7 | `m_commit_update` | `CommitUpdate` | — | `Translation::TranslationUpdatingSystem`（`object2world` 矩阵）、`Particle::ParticleSystem`、`Audio::AudioUpdatingSystem` |
| 8 | `m_graphic_update` | `GraphicUpdate` | — | `Graphic::UserInterfaceGraphicPipelineSystem`、`Graphic::UnlitGraphicPipelineSystem`、`Graphic::DeferLight2DGraphicPipelineSystem` |

补充说明：

* 阶段之间串行，**同一阶段内各系统并行、执行顺序没有保证**。若系统 B 依赖系统 A 本帧的结果，应依赖阶段顺序，而不是依赖同阶段内的先后（详见[系统·并行与数据安全](system.md)）。
* 并行只在 Release 构建中启用（Debug 构建退化为串行执行），因此依赖同阶段顺序的代码只有在 Release 下才会暴露问题。
* 多个世界在宇宙层面并行；一个世界里的系统只能看到本世界的实体。
* 脚本系统只能占用第 1（`PRE_UPDATE!`）/ 3（`UPDATE!`）/ 6（`LATE_UPDATE!`）三个阶段；同一脚本系统内的工作按声明顺序串行执行。
* 系统阶段由 C++ 成员函数名决定（无参 `void`）。`TranslationUpdatingSystem` 头文件里的 `TransformStageUpdate()` / `UserInterfaceStageUpdate()` 是 `TransformUpdate()` 内部调用的辅助函数，**不是独立的更新阶段**。

### 1.2 跨阶段数据流

| 阶段 | 关键产物 | 后续阶段 / 系统的可见性 |
| --- | --- | --- |
| 2 `StateUpdate` | 动画系统把采样值写回组件成员 / 着色器 uniform；瓦片地图系统建立/重建渲染分片与墙体碰撞体实体；虚拟手柄合成手柄状态 | 脚本 `UPDATE!` 读到的已是本帧动画后的值；`PhysicsUpdate` 与 `GraphicUpdate` 当帧即可看到瓦片地图新生成的分片/墙体实体 |
| 4 `TransformUpdate` | 变换系统结算 `Translation` 的 `world_position` / `world_rotation` / `local_scale`；随后 UI 布局阶段重建 `WorldLayout` | `PhysicsUpdate` 读取本帧 `Translation`；`LATE_UPDATE!` 及之后的阶段读到本帧结算后的世界变换与 UI 布局 |
| 5 `PhysicsUpdate` | 把刚体模拟结果写回 `Translation`、`LocalPosition`、`LocalRotation`、速度组件，并填写 `CollisionResult`（实心接触）、`TriggerResult`（触发器重叠）与 `RayResult`（射线命中） | `LATE_UPDATE!` 及之后的阶段读到物理结果；刚体实体的子实体本帧不会重新结算（已在阶段 4 处理），要到下一帧变换阶段才跟上，详见[变换·CommitUpdate](transform.md) |
| 7 `CommitUpdate` | 变换系统重建 `Translation::object2world`；粒子系统定型 `Renderer::Shape` 的顶点/索引数量与包围盒；音频系统提交听者与声源状态 | 三个系统同阶段并行，但写入的数据互不相交；`GraphicUpdate` 的各渲染管线读取 `object2world` 与 `Shape` |
| 8 `GraphicUpdate` | 三条渲染管线各摄像机录制绘制命令（并不立即执行） | 绘制命令在帧的提交任务阶段交给图形线程执行 |

⚠️ `Translation::object2world` 直到第 7 阶段才更新：在 `LATE_UPDATE!` 及更早阶段读取它得到的是上一帧的矩阵；逻辑需要当前位置时应读取 `world_position` 等分量（见[变换](transform.md)）。

### 1.3 系统速查

| 系统（注册类型名） | 阶段 | 切片必须组件（要点） | 关键可选组件 |
| --- | --- | --- | --- |
| `Animation::AnimatorSystem` | 2 `StateUpdate` | `Animation::Animator` | `Renderer::Shaders` |
| `Input::VirtualGamepadInputSystem` | 2 `StateUpdate` | `Input::VirtualGamepad` | — |
| `Tilemap::TilemapSystem` | 2 `StateUpdate` | 根：`Tilemap::Map`；系统自身分片/墙体：`Tilemap::RenderPart` / `Tilemap::WallPart` | `Tilemap::Wall`、根 `Transform::LocalScale` |
| `Translation::TranslationUpdatingSystem` | 4 `TransformUpdate`、7 `CommitUpdate` | 世界变换：`Translation` + `LocalToWorld` 或 `LocalToParent`；UI 布局：`Element` + `WorldLayout`；矩阵提交：`Translation` | `Anchor`、`LocalPosition`、`LocalRotation`、`LocalScale`、`Rotation` |
| `Physics::Physics2DUpdatingSystem` | 5 `PhysicsUpdate` | 输入：`Translation` + `Rigidbody` + 任一 `Collider::*`；回写：`Translation` + `LocalPosition` + `LocalRotation` + `Rigidbody`；另有 `Physics2D::Scene`、`CollisionResult` / `TriggerResult` / `RayResult` | 刚体类型/速度/阻尼/材质/偏移/锁轴、射线投射等（见详表） |
| `Particle::ParticleSystem` | 7 `CommitUpdate` | `Particle::Emitter` + `Renderer::Shape` | `Transform::Translation` |
| `Audio::AudioUpdatingSystem` | 7 `CommitUpdate` | 各音频组件 + `Transform::Translation`；`Audio::Source` 单独查询 | `Audio::Spatial`、`Translation`（对 `Source` 可选） |
| `Graphic::UserInterfaceGraphicPipelineSystem` | 8 `GraphicUpdate` | UI 实体：`Element` + `WorldLayout` + `Shaders` +（`Shape` 或 `Text`）；相机：`Projection` | `Rotation`、`Textures2D`、`UVTransform`、`Rendqueue`、`Color`、`MouseOn` 等 |
| `Graphic::UnlitGraphicPipelineSystem` | 8 `GraphicUpdate` | 渲染体：`Translation` + `Shaders` + `Shape`；相机：`Projection`（实际还需投影方式与 `Translation` 才更新矩阵） | `Textures2D`、`Textures2DArray`、`UVTransform`、`Rendqueue`、`Color`、`Viewport`、`RendToFramebuffer`、`FrustumCulling`、`Clear` |
| `Graphic::DeferLight2DGraphicPipelineSystem` | 8 `GraphicUpdate` | 相机：`Translation` + `Projection`；渲染体同 Unlit；光源：`Translation` + `Shape` + `Shaders` + 任一 `Point`/`Parallel`/`Range`；遮挡物：`Translation` + `Shape` + 任一阴影组件 | `CameraPostPass`、`TopDown`、`ShadowBuffer`、`ShadowOffset`、`Gain`、`Textures2DArray`、`UVTransform`、`PerBlockSelfShadow` 等 |

---

## 二、各系统的工作组件集合

以下按执行阶段顺序逐一说明。除特别说明外，“必须 / 可选 / 多选一 / 排除”均对应系统更新函数中的切片查询原文。

### 2.1 `Animation::AnimatorSystem`

* 实现：`src/jeecs_core_animation_system.{hpp,cpp}`
* 阶段：`StateUpdate`（第 2 阶段）
* 切片：`query_entity<view typesof(Animation::Animator&, Renderer::Shaders*)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Animation::Animator` | 必须 | 动画集绑定（`m_animation` 路径与 autoplay 动作）、播放速度 `speed`、运行时播放状态句柄 `m_state`（不透明，含当前动作/进度、过渡、已加载动画集与本帧事件）。系统负责绑定路径变化时重载动画资源、触发 autoplay、推进时间与循环/反向、处理 crossfade 与帧事件，并把采样结果写回实体 |
| `Renderer::Shaders` | 可选 | 动画的 **uniform 轨道**写入实体的着色器列表（`set_uniform`）；实体没有 `Shaders` 时 uniform 轨道被跳过，成员轨道不受影响 |

说明：

* 动画的**成员轨道**通过“组件类型 + 成员”定位实体上的组件并写值；实体上没有该组件时，该轨道在本实体上无效果。这类被写组件不在切片条件中（例如动画可以驱动 `Transform::LocalPosition`、`Light2D::Gain` 或任意带反射成员的组件），系统只要求实体有 `Animator`。
* `Animator` 的运行时状态（`m_state` 不透明句柄：已加载动画集、播放状态、本帧事件等）由本系统维护，不参与序列化。
* 详细行为见[动画](animation.md)。

### 2.2 `Input::VirtualGamepadInputSystem`

* 实现：`src/jeecs_core_input_system.{hpp,cpp}`
* 阶段：`StateUpdate`（第 2 阶段）
* 切片：`query<view typesof(Input::VirtualGamepad&)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Input::VirtualGamepad` | 必须 | 虚拟手柄的句柄、键位映射表 `keymap` 与左摇杆四方向键位 `left_stick_up_left_down_right`。系统读取全局键盘状态（`input::keydown`），把左摇杆方向与映射后的按钮状态通过 `je_io_gamepad_*_deploy` 写入该虚拟手柄 |

说明：

* 系统不查询任何其它 ECS 组件；键盘输入是当前输入子系统的全局状态，不需要组件。
* 详细行为见[输入](input.md)。

### 2.3 `Tilemap::TilemapSystem`

* 实现：`src/jeecs_core_tilemap_system.{hpp,cpp}`
* 阶段：`StateUpdate`（第 2 阶段）
* 职责：把地图文档实例化为“图层 × 32×32 分块 × 图集源纹理”的渲染分片子实体；根实体挂 `Tilemap::Wall` 时另行生成静态碰撞体墙子实体。

#### 输入切片

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Tilemap::Map` | 必须（根实体切片） | 地图根实体的标识与 `map_path`（指向 `.je4tilemap` 文档）；系统据此观察/持有文档并比对版本戳，决定分片增删与顶点重建 |
| `Tilemap::Wall` | 可选（根实体） | 挂上即启用碰撞体墙生成：`layerid` 写入墙体 `Physics2D::Rigidbody::layerid`，`block_empty` 控制严格模式（无图块空格与地图外缘并入墙体），`restitution` / `friction` 同步到墙体的 `Physics2D::Restitution` / `Friction` |
| `Tilemap::RenderPart` | 必须（分片切片） | 系统生成的渲染分片标记（`owner_id`、图层、分块坐标、图集源）。每帧用该查询定位全部分片、配对跨帧簿记并回收根实体已不存在的孤儿分片；系统不跨帧缓存实体句柄 |
| `Tilemap::WallPart` | 必须（墙体切片） | 系统生成的墙体标记（`owner_id` 与地图局部矩形几何）。每帧用该查询定位全部墙体、回收孤儿，并据根实体缩放同步墙体位置与碰撞盒尺寸 |
| `Transform::Anchor`（根） | 按需自动挂载 | 分片/墙体通过 `LocalToParent::parent_uid` 挂到根实体下；根实体缺少 `Anchor` 时系统在创建子实体前为其添加 |
| `Transform::LocalScale`（根） | 可选读取 | 作为整张地图的比例尺，复制到各分片的 `LocalScale`，并按比例缩放墙体碰撞体的局部位置与尺寸（变换系统的缩放不沿父链复合，故由本系统显式同步） |

#### 输出：渲染分片实体（`RenderPart`）的组件集合

| 组件 | 在本系统中的用途 |
| --- | --- |
| `Transform::LocalPosition` | 分片在根层级中的位置；`z` 取图层 `z` |
| `Transform::LocalRotation` | 默认局部旋转（系统不修改，惯例初始化） |
| `Transform::LocalScale` | 每帧与根实体 `LocalScale` 同步 |
| `Transform::LocalToParent` | 分片挂接到根实体的 `Anchor` 下 |
| `Transform::Translation` | 分片的世界变换结果，由变换系统每帧结算，供渲染管线使用 |
| `Renderer::Shape` | 分块顶点缓冲（每格最多 4 个子四边形的动态顶点数据：位置、uv（含数组层号）、法线、块底边 `bottom`）；文档版本变化时重建并收缩激活索引数量 |
| `Renderer::Shaders` | 图层样式（`LayerStyle::shader`）指定的着色器；未配置样式则为空列表，渲染端回退默认着色器 |
| `Renderer::Textures2DArray` | 图集纹理数组：pass 0 为主图集数组，pass ≥ 1 为图集的附加层级（如法线图集）；每帧与文档/图集对齐；层号编码在顶点 `uv.z`，不使用组件的 `layer` 成员 |
| `Renderer::Textures2D` | 图层样式的附加 2D 纹理（槽位 ≥ 1）；每帧与样式对齐 |
| `Renderer::Rendqueue` | 取自图层 `rend_queue`，决定同一摄像机内的绘制顺序 |
| `Tilemap::RenderPart` | 系统簿记标记 |
| `Editor::Invisible` | 不在编辑器实体列表显示，不参与世界保存；加载/重载后由系统自动重建 |
| `Light2D::SelfShadow` + `Light2D::PerBlockSelfShadow` | 图层自阴影为 ON/AUTO 时挂载（`factor` 取图层强度，`auto_disable` 按 ON/AUTO 固定为 false/true）；顶点携带块底边，TopDown 光源下用于逐块自阴影判定 |
| `Light2D::BlockShadow` | 图层遮挡阴影为 ON/AUTO 时挂载；`m_block_mesh` 由系统按该层有效瓦片的实心格边界生成阴影体条带，`vertex_priority = true`；每帧随图层模式/强度对齐 |

#### 输出：碰撞体墙实体（`WallPart`）的组件集合

| 组件 | 在本系统中的用途 |
| --- | --- |
| `Transform::LocalPosition` / `LocalRotation` / `LocalScale` / `LocalToParent` / `Translation` | 墙体在根实体层级中的局部变换与世界变换；系统每帧按根比例尺同步局部位置与碰撞盒尺寸 |
| `Physics2D::Rigidbody` | 让墙体进入物理系统；没有 `DynamicBody` / `KinematicBody` 标记，因此是静态刚体；`layerid` 跟随 `Tilemap::Wall::layerid` |
| `Physics2D::Collider::Box` | 不可通行格贪心合并出的矩形碰撞盒 |
| `Physics2D::Friction` / `Physics2D::Restitution` | 墙体摩擦力 / 弹性，每帧从 `Tilemap::Wall` 同步 |
| `Editor::Invisible` | 同上，不显示、不保存 |
| `Tilemap::WallPart` | 系统簿记标记（所属根实体 id 与地图局部矩形中心/尺寸） |

说明：

* 系统每帧先回收孤儿分片/墙体，再逐根比对版本戳（地图版本与所引用图集实例身份合成）。版本戳未变时只对齐着色器、纹理、缩放与阴影组件；变化时重扫网格、增删分片并重写顶点。墙体另有掩码哈希，通行性未变时即使版本变化也不重建。
* 分片/墙体的组件增删（如自阴影/遮挡阴影挂载）走命令缓冲，下一帧才迁移生效；因此遮挡轮廓在组件挂载后的下一帧写入。
* 详细行为见[瓦片地图](tilemap.md)。

### 2.4 `Translation::TranslationUpdatingSystem`

* 实现：`src/jeecs_core_translation_system.{hpp,cpp}`
* 阶段：`TransformUpdate`（第 4 阶段，内部先世界变换结算、再 UI 布局）与 `CommitUpdate`（第 7 阶段，重建矩阵）

#### 2.4.1 `TransformStageUpdate`：世界变换层级结算

根实体切片：`view typesof(Anchor*, Translation&, LocalToWorld&, LocalPosition*, LocalRotation*, LocalScale*)`，**排除** `LocalToParent`。
子实体切片：`view typesof(Anchor*, Translation&, LocalToParent&, LocalPosition*, LocalRotation*, LocalScale*)`，**排除** `LocalToWorld`。

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Transform::Translation` | 必须（两组切片） | **输出**：写入 `world_position`、`world_rotation`、`local_scale`。根实体取 `LocalToWorld` 的结果；子实体按父级世界变换复合得到 |
| `Transform::LocalToWorld` | 必须（根切片） | 无父级路径的中间缓存：每帧由 `LocalPosition` / `LocalRotation` / `LocalScale`（缺失取默认值：原点、无旋转、单位缩放）拷贝而来，再写入 `Translation`；存在该组件且无 `LocalToParent` 的实体按根处理 |
| `Transform::LocalToParent` | 必须（子切片） | 有父级路径的中间缓存：`parent_uid` 关联父实体的 `Anchor::uid`，其余字段保存本帧局部位姿；`Translation` 由父级世界变换复合（`world_rotation = parent.world_rotation * l2p.rot`、`world_position = parent.world_rotation * l2p.pos + parent.world_position`、`local_scale = l2p.scale`，缩放不沿父链复合）；父级未解析前留在待处理表中 |
| `Transform::Anchor` | 可选（两组切片） | 以 `uid` 作为本实体在本帧“已结算表”中的键；父实体需要挂 `Anchor`，子实体的 `LocalToParent::parent_uid` 才能找到它 |
| `Transform::LocalPosition` | 可选（两组切片） | 局部位置输入；存在时拷入 `LocalToWorld` / `LocalToParent`，缺失按原点处理 |
| `Transform::LocalRotation` | 可选（两组切片） | 局部旋转输入；存在时拷入中间缓存，缺失按无旋转处理 |
| `Transform::LocalScale` | 可选（两组切片） | 局部缩放输入；存在时拷入中间缓存，缺失按 `(1,1,1)` 处理 |

说明：

* 同时持有 `LocalToWorld` 与 `LocalToParent`、或两者都没有的实体不会被任一切片选中，其 `Translation` 保持不变（引擎有意不报错，让问题立即暴露）。
* `parent_uid` 找不到父级 `Anchor` 或层级成环时，相关实体保持旧值。
* 根切片先执行，子切片后按“逐轮消解”推进，直到某一轮没有新实体可解析。

#### 2.4.2 `UserInterfaceStageUpdate`：UI 布局

切片：`view typesof(Anchor*, LocalToParent*, Element&, WorldLayout&, Rotation*)`。

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `UserInterface::Element` | 必须 | 布局输入（锚点、枢轴、`unit_kind`、绝对/相对偏移与尺寸）；系统只读 |
| `UserInterface::WorldLayout` | 必须 | 布局派生结果（参考系 `base`/`offset`/`unit`、已复合显示矩形仿射系数 `center`/`size`/`pivot_offset`/`anchor`、有效旋转角 `rotation`）；系统每帧重建，UI 渲染与命中测试只读。**没有 `WorldLayout` 的实体不参与 UI 布局** |
| `Transform::Anchor` | 可选 | 作为父级布局的查找键；UI 子元素通过父级的 `uid` 找到父布局 |
| `Transform::LocalToParent` | 可选 | 存在即视为子元素（`parent_uid` 关联父元素），相对量以父元素矩形为参照；不存在视为根元素，相对量以显示区为参照；父链缺失的孤儿按根语义回退 |
| `UserInterface::Rotation` | 可选 | 元素自身旋转角（度）；子元素有效角 = 父级有效角 + 自身角，逐级缓存进 `WorldLayout::rotation`；缺省按 0 计 |

说明：

* UI 布局复用 `Transform::Anchor` + `Transform::LocalToParent` 的父子关系，但与 2.4.1 的变换结算相互独立：变换结算处理 `Translation`，UI 布局处理 `Element` → `WorldLayout`。
* 详细行为见[UI](ui.md)。

#### 2.4.3 `CommitUpdate`：重建物体到世界矩阵

切片：`view typesof(Translation&)`（即所有持有 `Translation` 的实体）。

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 由 `world_position`、`world_rotation`、`local_scale` 计算 `object2world` 矩阵。此后 `GraphicUpdate` 的渲染管线以该矩阵作为模型矩阵 |

说明：之所以放在第 7 阶段，是因为第 5 阶段物理和第 6 阶段脚本 `LATE_UPDATE!` 都可能通过 `set_global_*` 改写变换分量。

### 2.5 `Physics::Physics2DUpdatingSystem`

* 实现：`src/jeecs_core_physics_system.{hpp,cpp}`
* 阶段：`PhysicsUpdate`（第 5 阶段）
* 内部顺序：`phase_sync_worlds`（创建/更新/销毁各层 Box2D 世界）→ `phase_sync_bodies_in`（组件写进 Box2D）→ `phase_step`（回收刚体并步进）→ `phase_sync_bodies_out`（Box2D 结果写回组件）→ `phase_collect_contacts`（填写 `CollisionResult` 与 `TriggerResult`）→ `phase_cast_rays`（清空并投射 `Collider::Ray`，命中写入同实体 `RayResult`）。

#### 2.5.1 子阶段 1：`phase_sync_worlds`

切片：`query_entity<view typesof(Physics2D::Scene&)>`。

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Physics2D::Scene` | 查询（每个世界应恰有一个） | `physics_config` 指向场景物理配置脚本，定义物理层（重力、子步数、休眠、连续碰撞）与所有层共享的碰撞组规则表。没有 `Scene` 实体时销毁全部物理世界；存在多个时报错（仅使用首个场景的配置路径） |

#### 2.5.2 子阶段 2：`phase_sync_bodies_in`

切片：`query_entity<view typesof(...), anyof typesof(Collider::Box, Collider::Circle, Collider::Capsule, Collider::Mesh)>`。

必须组件：

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 读取实体的世界位置/旋转作为刚体位姿（与偏移组件合成，见下） |
| `Physics2D::Rigidbody` | 必须 | `layerid` 指定所属物理层（对应场景配置声明的层）；系统以 `body_id` 关联刚体记录并把 Box2D 刚体的稳定标识写入 `body_id`（不随实体复制），供其它阶段/系统作为跨帧标识；刚体记录用 `rigidbody_address` 记住上一次见到的 `Rigidbody` 组件地址，物理系统每次更新比对它来发现地址变化（实体增删组件或被碎片整理搬动），并据此重新设置刚体类型、Bullet、固定旋转与碰撞组过滤位 |
| `Physics2D::Collider::Box` | 多选一（四选一） | 矩形碰撞体，`size` 为局部尺寸 |
| `Physics2D::Collider::Circle` | 多选一 | 圆形碰撞体，`radius` 为半径 |
| `Physics2D::Collider::Capsule` | 多选一 | 胶囊碰撞体，`radius` / `height` |
| `Physics2D::Collider::Mesh` | 多选一 | 任意简单多边形轮廓（`vertices`）；系统将其分解为凸多边形（顶点数不超过上限时）或耳切三角化的复合形状 |

> 同时挂多个碰撞体时按 **Box → Circle → Capsule → Mesh → Ray** 的优先级取第一个。`Collider::Ray` 是查询型碰撞体，不参与本切片、不创建/保留 Box2D 刚体（详见 2.5.6）。没有实体碰撞体的 `Rigidbody` 不会创建 Box2D 刚体。

可选组件：

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Physics2D::DynamicBody` | 可选 | 刚体类型标记：动态刚体。与 `KinematicBody` 同时存在时报错并移除 `KinematicBody`，按动态处理 |
| `Physics2D::KinematicBody` | 可选 | 刚体类型标记：运动学刚体。两者都没有则为静态刚体 |
| `Physics2D::Bullet` | 可选 | 启用该刚体的连续碰撞检测（CCD） |
| `Physics2D::LockTranslationX` | 可选 | X 轴锁：写回阶段保留 X 轴原有位置，并把 `LinearVelocity` 的 X 分量归零（见 2.5.4） |
| `Physics2D::LockTranslationY` | 可选 | Y 轴锁，语义同上 |
| `Physics2D::LockRotation` | 可选 | 固定旋转（`b2Body_SetFixedRotation`）；写回阶段不覆盖旋转，角速度归零 |
| `Physics2D::LinearVelocity` | 可选 | 线速度（双向）：输入阶段把组件值同步到 Box2D；回写阶段从 Box2D 更新组件值 |
| `Physics2D::AngularVelocity` | 可选 | 角速度（双向），同上 |
| `Physics2D::LinearDamping` | 可选 | 线性阻尼 |
| `Physics2D::AngularDamping` | 可选 | 角阻尼 |
| `Physics2D::GravityScale` | 可选 | 重力缩放 |
| `Physics2D::Density` | 可选 | 形状密度（默认 0） |
| `Physics2D::Friction` | 可选 | 摩擦系数（默认 0） |
| `Physics2D::Restitution` | 可选 | 弹性系数（默认 0） |
| `Physics2D::IsTrigger` | 可选 | 传感器形状：不产生碰撞响应；与普通刚体或其它触发器的重叠会对称写入双方的 `TriggerResult`（每个重叠对方一条 `Overlap`，形状统一开启 `enableSensorEvents` 以读取重叠快照） |
| `Physics2D::Offset::Position` | 可选 | 实体位姿到刚体/碰撞体的局部位置偏移（按世界旋转变换到世界空间后叠加，输入阶段加上、回写阶段减掉） |
| `Physics2D::Offset::Rotation` | 可选 | 局部旋转偏移（度），语义同上 |

#### 2.5.3 子阶段 3：`phase_step`

无组件切片。按层并行：先回收本帧未在 `phase_sync_bodies_in` 出现的刚体（实体销毁或不再满足切片），再调用 `b2World_Step`（使用系统 `deltatime()` 与层配置的子步数）。先回收是为了让步进生成的传感器重叠快照只含存活的形状，供 `phase_collect_contacts` 安全读取。

#### 2.5.4 子阶段 4：`phase_sync_bodies_out`

切片：`query_entity<view typesof(Translation&, LocalPosition&, LocalRotation&, Physics2D::Rigidbody&, ...可选)>`。

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 用模拟结果写回 `world_position` / `world_rotation`（经 `set_global_position` / `set_global_rotation`）；仅当刚体位姿离开了输入阶段记录的实体位姿，静态、休眠或刚被瞬移的刚体不写 |
| `Transform::LocalPosition` | 必须 | 接收由世界位置换算回的局部位置（`set_global_position` 的回写目标）；缺少该组件的实体不会进入回写切片 |
| `Transform::LocalRotation` | 必须 | 接收由世界旋转换算回的局部旋转（`set_global_rotation` 的回写目标）；缺少该组件的实体不会进入回写切片 |
| `Physics2D::Rigidbody` | 必须 | 按 `layerid` 找到物理世界、按 `body_id` 定位该实体的刚体记录 |
| `Physics2D::LinearVelocity` | 可选 | 回写 Box2D 的线速度；锁轴分量置零 |
| `Physics2D::AngularVelocity` | 可选 | 回写角速度；`LockRotation` 时置零 |
| `Physics2D::LockTranslationX` / `LockTranslationY` | 可选 | 写回时对应轴保留原坐标（不使用模拟值） |
| `Physics2D::LockRotation` | 可选 | 写回时跳过旋转覆盖，保留原旋转 |
| `Physics2D::Offset::Position` / `Offset::Rotation` | 可选 | 从模拟位姿中扣除局部偏移，得到实体自身位姿后再写回 |

> 物理只改写刚体实体自身的 `Translation` 与局部变换；其子实体已在第 4 阶段按物理前的父变换结算过，本帧不会再算，因此比父刚体滞后一帧。

#### 2.5.5 子阶段 5：`phase_collect_contacts`

切片：`query_entity<view typesof(Physics2D::Rigidbody*, Physics2D::CollisionResult&)>`（实心接触）；触发器重叠另行遍历所有 `Physics2D::TriggerResult&`。

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Physics2D::Rigidbody` | 可选（缺失时清空结果） | 按 `layerid` 找物理世界，按 `body_id` 校验刚体记录属于本实体；`body_id` 用作跨帧标识 |
| `Physics2D::CollisionResult` | 必须（实心接触） | **输出**：每帧清空并填入当前实心接触（每个对方一条 `Contact`：`other_body_id` 对应对方 `Rigidbody::body_id`，`points` 为接触点/法线/冲量数组）；`IsTrigger` 传感器不产生实心接触；脚本或其它系统在 `LATE_UPDATE!` 及之后阶段可读取本帧结果 |
| `Physics2D::TriggerResult` | 必须（触发器输出） | **输出**：每帧清空并填入当前触发器重叠（每个重叠对方一条 `Overlap`，仅 `other_body_id`；结果对称）；没有该组件的实体不接收触发器重叠 |

> 收集分两步，结果分别写进组件：实心接触由切片中的每个实体读取自己刚体的 `b2Body_GetContactData`（双方各读各的，天然对称）；传感器重叠只有 `IsTrigger` 形状自己持有（`b2Shape_GetSensorOverlaps` 快照，所有形状均设 `enableSensorEvents = true`），因此由触发器把每一对投递给双方的 `TriggerResult`。`CollisionResult::contacts` 槽位按 `other_body_id` 就地认领、`points` 清空复用缓冲；`TriggerResult::overlaps` 每帧清空后重填。

#### 2.5.6 子阶段 6：`phase_cast_rays`

切片：`query_entity<view typesof(Physics2D::RayResult&, Physics2D::Collider::Ray*, Physics2D::Rigidbody*, Transform::Translation*, Offset::Position*, Offset::Rotation*, Collider::Box*, Collider::Circle*, Collider::Capsule*, Collider::Mesh*)>`。

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Physics2D::RayResult` | 必须 | **输出**：本阶段开始先清空所有 `RayResult`；为有效射线填入命中 `RayHit`（每个对方刚体一条，含 `other_body_id`、`point` 命中点 / `normal` 表面法线 / `distance` 距射线原点），最后按 `distance` 从近到远排序 |
| `Physics2D::Collider::Ray` | 可选（实际投射必需） | 射线参数：`direction`（碰撞体局部空间，系统归一化并叠加实体旋转与 `Offset::Rotation`；零向量不投射）与 `length`（世界单位，取绝对值）；缺失时无操作 |
| `Physics2D::Rigidbody` | 可选（实际投射必需） | 按 `layerid` 找物理层；缺失时无操作 |
| `Transform::Translation` | 可选（实际投射必需） | 提供实体世界位姿（与偏移组件合成碰撞体框架，原点即框架中心） |
| `Physics2D::Collider::Box` / `Circle` / `Capsule` / `Mesh` | 可选 | 存在任一实体碰撞体时射线不生效（优先级更高），不产生射线命中 |
| `Physics2D::Offset::Position` / `Offset::Rotation` | 可选 | 与刚体同一套碰撞体框架偏移 |

> 射线在 `Rigidbody::layerid` 对应层的 Box2D 世界中用 `b2World_CastRay` 投射，过滤位由 `compute_collision_filter` 每帧现算（遵守碰撞组规则）。忽略初始重叠（`fraction == 0`）；回调不裁剪地收集路径上全部形状，同一刚体只保留最近一条（`distance` 最小），随后按 `distance` 排序；`IsTrigger` 形状也计入。射线不创建 `BodyRecord`，不会对称写入被命中方的任何结果组件。

说明：详细行为见[物理](physics.md)。

### 2.6 `Particle::ParticleSystem`

* 实现：`src/jeecs_core_particle_system.{hpp,cpp}`
* 阶段：`CommitUpdate`（第 7 阶段，**先于**第 8 阶段的所有绘制管线）
* 切片：`query_entity<view typesof(Particle::Emitter&, Translation*, Shape&)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Particle::Emitter` | 必须 | 发射器参数（发射形状、速率/爆发、寿命/速度/散布/重力/阻尼、尺寸/颜色/旋转渐变、模拟空间等）与运行时标记 `m_clear_particles`；系统据此生成、积分、交换删除粒子 |
| `Transform::Translation` | 可选 | 发射器位姿：`world_rotation` 旋转发射主方向；世界空间模拟时把发射偏移按 `world_position` / `world_rotation` / `local_scale` 变换到世界，并把世界粒子位置经逆变换转回局部网格；缺失时按单位变换（原点、无旋转、单位缩放）处理 |
| `Renderer::Shape` | 必须 | 参与模拟的前提条件；系统在此组件的 `Shape::vertex` 上创建/持有动态顶点缓冲，逐帧写入存活粒子的公告板四边形（每粒子 4 顶点 6 索引）并更新包围盒。缺少 `Shape` 的发射器不参与模拟，系统也不会自动补组件 |

说明：

* 粒子几何始终在发射器局部空间构建（世界空间模拟的粒子在构建网格时转回局部），公告板朝向由粒子着色器用视图矩阵展开，因此多摄像机自动正确。
* 粒子系统只负责模拟与写入 `Shape::vertex`；要让粒子实际被画出来，发射器实体还需要被常规渲染管线收集（`Shaders` + `Textures2D`，粒子纹理绑定在 `Textures2D` 的 pass 0；混合模式由着色器决定），这些组件不在粒子系统的切片中。
* 粒子系统占 `CommitUpdate` 而不占 `GraphicUpdate`：同在 `GraphicUpdate` 的并行系统没有先后保证，管线录制时捕获的 `m_index_count` 可能与本帧上传的顶点前缀错位；在 `CommitUpdate` 定型后，第 8 阶段的管线可以安全地读取本帧的激活索引数与包围盒。
* 详细行为见[粒子](particle.md)。

### 2.7 `Audio::AudioUpdatingSystem`

* 实现：`src/jeecs_core_audio_system.{hpp,cpp}`
* 阶段：`CommitUpdate`（第 7 阶段）
* 说明：系统按 5 个切片组收集数据：听者、实时音频环境（房间 + 门洞）、遮挡体与瓦片地图、声源；所有空间化/遮挡/混响计算均逐帧实时完成。

#### 听者

切片：`query<view typesof(Audio::Listener&, Transform::Translation&)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Audio::Listener` | 必须 | 听者存在性与参数：`volume`、`use_2d`、`distance_model`、`doppler_factor`、`face` / `up`；同时保存运行时上次位置 `last_position` 用于计算速度。系统据此更新 OpenAL 听者状态 |
| `Transform::Translation` | 必须 | 提供听者世界位置（以及由位置差 / `deltatime` 求出的速度）与世界旋转（`world_rotation` 旋转 `face` / `up` 得到朝向）；`use_2d` 时位置/速度 z 归零 |

#### 音频环境：房间与门洞

切片：
* 房间：`query_entity<view typesof(Audio::ReverbZone&, Transform::Translation&)>`
* 门洞：`query_entity<view typesof(Audio::Portal&, Transform::Translation&)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Audio::ReverbZone` | 必须（房间切片） | 定义一个声学空间：局部尺寸 `size`、外侧衰减距离 `fade`、湿声上限 `send_gain`、EAX 混响预设或自定义参数（`decay_time` / `gain` / `gain_hf` / `diffusion`） |
| `Audio::Portal` | 必须（门洞切片） | 定义连接两个声学空间的门洞：尺寸、局部法线 `normal`、整体透射 `transmission`、高频损失 `muffle`、开关 `enabled`；`enabled = false` 时跳过 |
| `Transform::Translation` | 必须（两组切片） | 房间：世界中心、旋转，以及由 `size × local_scale` 得到的半尺寸 OBB。门洞：中心、`world_rotation * normal` 作为世界法线、由 `size.z × local_scale.z` 得到的半厚度 |

系统用房间与门洞快照实时构建音频环境图（输入签名变化时重建），供声源的混响发送使用；房间效果槽按需创建、未使用的在帧末回收。

#### 遮挡体与瓦片地图

切片：
* 遮挡体：`query<view typesof(Audio::Occluder&, Transform::Translation&)>`
* 瓦片地图：`query<view typesof(Tilemap::Map&, Transform::Translation&)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Audio::Occluder` | 必须（遮挡体切片） | 盒形遮挡体的局部尺寸 `size`、`occlusion`（增益衰减）与 `muffle`（高频衰减）；听众到声源的线段穿过它时累乘衰减 |
| `Tilemap::Map` | 必须（地图切片） | `map_path` 指向地图文档；系统按地图版本戳把图集瓦片的 `audio_occlusion` / `audio_muffle` 平整化成 `width × height` 网格缓存（同格所有图层取最大值），供射线 DDA 遍历 |
| `Transform::Translation` | 必须（两组切片） | 遮挡体：OBB 中心、旋转与 `size × local_scale` 的半尺寸。地图：把世界坐标转换到地图局部网格（`gx = local.x`、`gy = -local.y`，1 格 = 1 单位），使用 `world_position` / `world_rotation` / `local_scale` |

#### 声源

切片：`query<view typesof(Audio::Source&, Audio::Spatial*, Transform::Translation*)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Audio::Source` | 必须 | 持久声部：音频缓冲 `buffer`、`volume` / `pitch` / `play` / `loop` / `bus`，以及运行时播放状态 `state` 与绑定标记。系统据此提交参数并驱动播放状态机（停止/播放/暂停/自然结束） |
| `Audio::Spatial` | 可选 | 空间化标记与空间参数（距离衰减 `reference_distance` / `max_distance` / `rolloff` / `min_gain` / `max_gain`、锥形 `direction` / `cone_*`、`air_absorption`），并承载运行时空间状态（上次位置、遮挡平滑值、低通滤波器、混响发送槽）。**只有同时具备 `Spatial` 与 `Translation`** 才按空间化声源处理；缺少任一则按相对听者播放 |
| `Transform::Translation` | 可选 | 空间化声源的世界位置/旋转：位置与由位置差求出的速度用于空间化，`world_rotation * Spatial::direction` 作为锥形指向 |

说明：

* 系统不查询 `Camera` 组件；听者通常挂在渲染摄像机实体上，但系统只依赖 `Audio::Listener + Transform::Translation`。
* 详细行为见[音频](audio.md)。

### 2.8 `Graphic::UserInterfaceGraphicPipelineSystem`

* 实现：`include/jeecs/graphic.hpp`（头）与 `src/jeecs_core_graphic_system.hpp`、`src/jeecs_core_graphic_ui_system.cpp`、`src/jeecs_core_graphic_system.cpp`
* 阶段：`GraphicUpdate`（第 8 阶段）
* 职责：清零 `MouseOn`、完成逐字文本布局、逐摄像机做 UI 命中测试，并绘制 UI 四边形与逐字文本。

#### 帧首：清除 MouseOn

切片：`query<view typesof(MouseOn&)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `UserInterface::MouseOn` | 必须（清零点切片） | **输出**：每帧首先把 `is_mouse_on` 统一置为 false，随后由各摄像机的命中测试置位（多个摄像机命中同一元素时保持 true） |

#### 摄像机

切片（公共 `collect_cameras`）：`query<view typesof(Projection&, Rendqueue*, Viewport*, RendToFramebuffer*, FrustumCulling*, Clear*)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Camera::Projection` | 必须 | 提供 `default_uniform_buffer`（UI 默认 uniform 缓冲）；UI 使用像素空间的固定视图矩阵与单位投影，不使用相机的世界变换或正交/透视参数 |
| `Renderer::Rendqueue` | 可选 | 决定多个摄像机画面的绘制先后（升序排序，缺省 0） |
| `Camera::Viewport` | 可选 | 归一化子视口：裁剪本摄像机的 UI 绘制区域，并限定鼠标命中测试范围（鼠标必须落在视口内） |
| `Camera::RendToFramebuffer` | 可选 | 指定离屏帧缓冲目标；渲染到帧缓冲（非窗口）的摄像机不参与 `MouseOn` 命中测试 |
| `Camera::FrustumCulling` | 可选 | 公共相机切片携带，UI 管线不使用它做剔除 |
| `Camera::Clear` | 可选 | 开启相机 pass 时清颜色附件 0（深度固定清为 1.0） |

> UI 摄像机只需要 `Projection` 即可被收集；`Translation`、`OrthoProjection` / `PerspectiveProjection` 虽会由公共的 `update_camera_matrices()` 更新相机矩阵，但 UI 绘制并不使用这些矩阵。

#### 文本布局

切片：`query<view typesof(Text&, Element&, WorldLayout&)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `UserInterface::Text` | 必须 | 文本内容 `content`、字体 `font`、对齐 `alignment`、换行策略 `wrap`；系统按窗口分辨率做标记解析、字形度量、折行与放置，结果写入 `Text::runtime_layout` 缓存（仅脏文本重建） |
| `UserInterface::Element` | 必须 | 提供元素的 `unit_kind`、尺寸等布局输入，用于确定文字基准字号与矩形 |
| `UserInterface::WorldLayout` | 必须 | 提供已解析的布局矩形，用于确定文本块的尺寸与位置基准 |

#### UI 渲染体

切片：`query<view typesof(Element&, WorldLayout&, Rotation*, Text*, Textures2D*, UVTransform*, Shaders&, Shape*, Rendqueue*, Color*), anyof typesof(Shape, Text)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `UserInterface::Element` | 必须 | 布局输入；绘制时用于 `resolve_display_rect` 解析本相机目标尺寸下的元素矩形 |
| `UserInterface::WorldLayout` | 必须 | 布局派生结果（仿射系数与有效旋转角）；绘制矩阵与命中测试的唯一布局来源 |
| `Renderer::Shaders` | 必须 | 渲染用着色器列表：四边形路径按列表逐 pass 绘制；文本路径取列表第一个着色器（空列表或未就绪时回退默认着色器）。**缺少 `Shaders` 的 UI 元素（含文本）不会被收集和绘制** |
| `Renderer::Shape` | 多选一（Shape 或 Text 至少一个） | 常规四边形背景板：`Shape::vertex` 提供网格（为空时用默认单位四边形）；有 `Text` 时先画板再画字 |
| `UserInterface::Text` | 多选一（Shape 或 Text 至少一个） | 逐字文本路径：使用 `Text::font`、`alignment` 与 `runtime_layout` 生成字形四边形（整段色调乘 `Color`），叠加在背景板之上；不需要 `Shape` / `Textures2D` |
| `UserInterface::Rotation` | 可选 | 元素自身旋转角；与 `WorldLayout::rotation`（祖先累计 + 自身）配合建立绕枢轴的旋转矩阵；缺省按 0 计 |
| `Renderer::Textures2D` | 可选 | 四边形路径的 2D 纹理绑定；不影响文本路径 |
| `Renderer::UVTransform` | 可选 | 四边形路径的 UV 平铺 `tiling` / 偏移 `offset`（`JE_UV_TILING` / `JE_UV_OFFSET`）；不影响文本路径 |
| `Renderer::Rendqueue` | 可选 | 同一摄像机内 UI 渲染体的绘制顺序（升序稳定排序，缺省 0） |
| `Renderer::Color` | 可选 | 四边形路径作为 `JE_COLOR` 传入；文本路径作为整段文本的色调乘入顶点色；缺省白色 |

#### 命中测试（逐摄像机，窗口目标）

切片：`query<view typesof(Element&, WorldLayout&, MouseOn&)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `UserInterface::Element` | 必须 | 布局输入，用于 `resolve_display_rect` 计算元素矩形 |
| `UserInterface::WorldLayout` | 必须 | 提供已复合的显示矩形与有效旋转角 |
| `UserInterface::MouseOn` | 必须 | **输出**：命中时把 `is_mouse_on` 置为 true（帧首已统一清零） |

说明：只有目标为窗口的摄像机参与命中测试，鼠标必须位于摄像机 `Viewport` 内（无 `Viewport` 则整个目标）；不参与渲染的元素（无 Shape/Text/Shaders）只要带 `Element + WorldLayout + MouseOn` 同样参与测试，可作为不可见按钮热区。`MouseOn` 在帧末图形阶段写入，脚本 `UPDATE!` 读到的是上一帧结果。详细行为见[UI](ui.md)。

### 2.9 `Graphic::UnlitGraphicPipelineSystem`

* 实现：`include/jeecs/graphic.hpp`、`src/jeecs_core_graphic_system.{hpp,cpp}`、`src/jeecs_core_graphic_unlit_system.cpp`
* 阶段：`GraphicUpdate`（第 8 阶段）
* 职责：无光照前向渲染，按摄像机绘制世界空间中的普通实体。

#### 相机

* 收集切片（`collect_cameras`）：`view typesof(Projection&, Rendqueue*, Viewport*, RendToFramebuffer*, FrustumCulling*, Clear*)`
* 矩阵更新切片（`begin_frame` → `update_camera_matrices`）：`view typesof(Translation&, Projection&, OrthoProjection*, PerspectiveProjection*, Viewport*, RendToFramebuffer*, FrustumCulling*)`，**多选一** `anyof typesof(OrthoProjection, PerspectiveProjection)`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Transform::Translation` | 必须（矩阵更新切片） | 相机世界位置与旋转：`world_rotation` 的逆旋转与 `-world_position` 组合成视图矩阵 `view`；`world_position` 同时用于视锥平面计算 |
| `Camera::Projection` | 必须 | 提供 `znear` / `zfar` 与矩阵字段（`view` / `projection` / `view_projection` / `inv_projection`），并提供默认 uniform 缓冲（每相机将视图/投影/VP/时间四元组写入缓冲 0） |
| `Camera::OrthoProjection` | 多选一（与 Perspective 二选一） | 正交投影参数 `scale` |
| `Camera::PerspectiveProjection` | 多选一（与 Ortho 二选一） | 透视投影参数 `angle`（视场角） |
| `Camera::Viewport` | 可选 | 归一化子视口；参与目标像素尺寸计算（视口大小 × 目标缓冲/窗口尺寸）与绘制视口 |
| `Camera::RendToFramebuffer` | 可选 | 指定离屏帧缓冲目标；缺省渲染到窗口；目标帧缓冲未就绪或尺寸为 0 时跳过该相机 |
| `Camera::FrustumCulling` | 可选 | 系统根据相机投影矩阵写入 6 个视锥平面，并在绘制时按实体包围球做测试（`test_circle`） |
| `Camera::Clear` | 可选 | 开启相机 pass 时清除颜色附件 0（深度固定清为 1.0） |
| `Renderer::Rendqueue` | 可选 | 多个摄像机的绘制先后（升序，缺省 0） |

#### 渲染体

切片：`query<view typesof(Translation&, Shaders&, Textures2D*, Textures2DArray*, UVTransform*, Shape&, Rendqueue*, Color*), except typesof(Light2D::Point, Light2D::Parallel, Light2D::Range, UserInterface::Element)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 提供模型矩阵 `object2world`（第 7 阶段已更新）、`local_scale`（作为 `JE_LOCAL_SCALE` uniform 传入）与 `world_position`（视锥剔除中心） |
| `Renderer::Shape` | 必须 | 网格顶点资源；为空时回退引擎内置单位四边形；其包围盒与 `local_scale` 用于计算视锥剔除半径 |
| `Renderer::Shaders` | 必须 | 着色器列表：每个 pass 各绘制一次该实体的网格；列表为空时回退默认着色器，非内置/未就绪的 pass 回退默认着色器 |
| `Renderer::Textures2D` | 可选 | 按通道号（`m_pass_id`）绑定 2D 纹理；通道 0 先绑定默认纹理，再被实体纹理覆盖 |
| `Renderer::Textures2DArray` | 可选 | 按通道号绑定纹理数组，`layer` 成员作为 `JE_ARRAY_LAYER` 传入（缺省 0）；在 `Textures2D` 之后绑定，同通道后者覆盖前者（瓦片地图分片用它绑定图集） |
| `Renderer::UVTransform` | 可选 | 提供 `JE_UV_TILING` / `JE_UV_OFFSET`；缺省不平铺不偏移 |
| `Renderer::Rendqueue` | 可选 | 同一摄像机内渲染体的绘制顺序（升序稳定排序，缺省 0） |
| `Renderer::Color` | 可选 | 转为线性空间后作为 `JE_COLOR` 传入；缺省白色 |
| （排除）`Light2D::Point` / `Parallel` / `Range` | 排除 | 光源实体由 DeferLight2D 的光照 pass 处理，不进入普通渲染体列表 |
| （排除）`UserInterface::Element` | 排除 | UI 元素由 UI 管线处理 |

说明：绘制时先按相机 `FrustumCulling` 做包围球测试，再对每个 pass 设置模型/MV/MVP/uniform 并 `draw_indexed`。详细渲染模型见[渲染](render.md)。

### 2.10 `Graphic::DeferLight2DGraphicPipelineSystem`

* 实现：`include/jeecs/graphic.hpp`、`src/jeecs_core_graphic_system.{hpp,cpp}`、`src/jeecs_core_graphic_defer_light2d_system.cpp`
* 阶段：`GraphicUpdate`（第 8 阶段）
* 职责：在相同世界渲染体集合上增加 2D 延迟光照：G-buffer → 逐光源光照 → 阴影遮挡物 → 相机合成。

#### 2.10.1 相机（`l2dcamera_arch`）

切片：`query<view typesof(Translation&, Projection&, Rendqueue*, Viewport*, RendToFramebuffer*, Light2D::CameraPostPass*, Shaders*, Textures2D*, UVTransform*, FrustumCulling*, Clear*, Color*)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 相机世界变换，供 `begin_frame` 的 `update_camera_matrices` 计算视图矩阵与视锥平面（同时还需任一 `OrthoProjection` / `PerspectiveProjection` 才能更新投影矩阵） |
| `Camera::Projection` | 必须 | 相机投影/视图/VP 矩阵、`znear` / `zfar` 与默认 uniform 缓冲（光照 pass、阴影 pass、合成 pass 共用） |
| `Light2D::CameraPostPass` | 可选 | 延迟光照开关与运行时缓冲：持有 `post_rend_target`（G-buffer，4 个颜色附件：漫反射/自发光/视空间位置/视空间法线）与 `post_light_target`（光照结果）以及 `light_rend_ratio`。系统按相机目标尺寸与比例创建/重建这些帧缓冲；挂上它才走 G-buffer 与光照合成流程，否则该相机只做普通前向绘制 |
| `Renderer::Shaders` | 可选（`CameraPostPass` 的合成必需） | 当挂有 `CameraPostPass` 时作为最终合成着色器（将光照结果与 G-buffer 合成到相机目标）；同时存在 `CameraPostPass` 与 `Shaders` 才执行光照/合成；只有 `CameraPostPass` 没有 `Shaders` 时系统告警并跳过合成 |
| `Renderer::Textures2D` | 可选 | 合成 pass 中额外绑定的 2D 纹理 |
| `Renderer::UVTransform` | 可选 | 合成 pass 的 `JE_UV_TILING` / `JE_UV_OFFSET`；缺省不平铺不偏移 |
| `Renderer::Color` | 可选 | 合成 pass 的 `JE_COLOR` 色调；缺省白色 |
| `Renderer::Rendqueue` | 可选 | 多个相机画面的绘制先后（升序） |
| `Camera::Viewport` | 可选 | 子视口/目标像素尺寸来源 |
| `Camera::RendToFramebuffer` | 可选 | 离屏渲染目标；缺省渲染到窗口 |
| `Camera::FrustumCulling` | 可选 | 用于渲染体剔除，以及非平行光源的包围球剔除 |
| `Camera::Clear` | 可选 | 开启相机 pass 时清颜色附件 0（深度固定清 1.0） |

#### 2.10.2 渲染体（`world_renderer_arch`）

切片：与 Unlit 完全相同——`query<view typesof(Translation&, Shaders&, Textures2D*, Textures2DArray*, UVTransform*, Shape&, Rendqueue*, Color*), except typesof(Light2D::Point, Light2D::Parallel, Light2D::Range, UserInterface::Element)>`

各组件用途同 2.9：`Translation` 提供模型矩阵/缩放/位置，`Shape` 提供网格与剔除包围盒，`Shaders` 提供绘制 pass（G-buffer 模式下通常使用写出 G-buffer 的着色器），`Textures2D` / `Textures2DArray` 绑定纹理（`Textures2DArray.layer` 作为 `JE_ARRAY_LAYER`），`UVTransform` 提供平铺/偏移，`Rendqueue` 排序，`Color` 传色调。相机挂 `CameraPostPass` 时这些实体被绘制到 G-buffer；否则绘制到相机渲染目标（与 Unlit 行为一致）。

#### 2.10.3 光源（`light2d_arch`）

切片：`query<view typesof(Translation&, TopDown*, Point*, Parallel*, Range*, ShadowOffset*, Gain*, ShadowBuffer*, Color*, Shape&, Shaders&, Textures2D*, UVTransform*), anyof typesof(Point, Parallel, Range)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 光源世界位姿与模型矩阵；`world_rotation * (0,-1,0)` 作为平行光方向；`world_position`（或 ShadowOffset 偏移后）作为阴影计算点与光源剔除中心；光照本身始终从原始 `world_position` 渲染 |
| `Renderer::Shape` | 必须 | 点光/平行光的默认光照网格（`Shape::vertex`）；`Range` 光源改用 `Range::shape.m_light_mesh`，但切片仍要求实体带 `Shape`（并用于尺寸/回退） |
| `Renderer::Shaders` | 必须 | 光照着色器列表（逐 pass 绘制光照几何，写入光照缓冲） |
| `Light2D::Point` | 多选一 | 点光源类型标记与衰减参数 `decay` |
| `Light2D::Parallel` | 多选一 | 平行光类型标记；覆盖全屏，方向取实体局部 -Y（随 `world_rotation` 旋转） |
| `Light2D::Range` | 多选一 | 范围光类型标记与衰减参数 `decay`；`shape` 提供分层轮廓点与强度，系统在缺省时按 `m_positions` / `m_strength` 构建 `m_light_mesh` |
| `Light2D::TopDown` | 可选 | 俯视角光源标记：阴影高度判定改用实体包围盒底边世界 Y，painter key 改用世界 Y（否则用世界 Z） |
| `Light2D::ShadowOffset` | 可选 | 阴影计算点偏移：`shadow_cast_pos = world_position + world_rotation * offset`（不乘 `local_scale`），只影响阴影投射与高度判定，不改变光照位置 |
| `Light2D::Gain` | 可选 | 光源强度增益：乘入光照颜色的 alpha 分量（`light_color.w *= gain`） |
| `Light2D::ShadowBuffer` | 可选 | 挂上才为该光源投射阴影：`resolution_ratio` 决定阴影缓冲分辨率，`block_shadow_length` 为 BlockShadow 挤出长度，`buffer` 是系统创建/复用的阴影帧缓冲（颜色 R 存强度、深度存 painter key） |
| `Renderer::Color` | 可选 | 光照颜色（线性化后作为 `JE_COLOR` RGB，缺省白色） |
| `Renderer::Textures2D` | 可选 | 光照 pass 绑定的纹理 |
| `Renderer::UVTransform` | 可选 | 光照 pass 的平铺/偏移（`JE_UV_TILING` / `JE_UV_OFFSET`）；也用于阴影遮挡物的 `tiling` / `offset` |

#### 2.10.4 遮挡物 / 阴影（`block2d_arch`）

切片：`query<view typesof(Translation&, BlockShadow*, ShapeShadow*, SpriteShadow*, WallShadow*, SelfShadow*, PerBlockSelfShadow*, Textures2D*, UVTransform*, Textures2DArray*, Shape&), anyof typesof(BlockShadow, ShapeShadow, SpriteShadow, WallShadow, SelfShadow)>`

| 组件 | 要求 | 在本系统中的用途 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 遮挡物世界位姿：模型矩阵、世界包围盒底/顶边中点（TopDown key、`auto_disable` 高度判定、SpriteShadow 接触点）、与光源的距离测试 |
| `Renderer::Shape` | 必须 | 遮挡物几何：ShapeShadow / SpriteShadow / SelfShadow 使用 `Shape::vertex`（为空回退默认四边形）；其包围盒用于光源范围剔除 |
| `Light2D::BlockShadow` | 多选一 | 多边形轮廓硬阴影：`shape.m_block_mesh` 为轮廓条带（缺省由系统从 `shape.m_block_points` 生成，瓦片地图分片由 TilemapSystem 写入），沿背光方向挤出；`factor` 强度、`reverse` 着色器变体、`auto_disable` 高度自动开关、`vertex_priority` 供 TopDown 逐段 key |
| `Light2D::ShapeShadow` | 多选一 | 按实体贴图不透明轮廓投影的阴影；`factor` / `distance` / `tiling_scale` / `auto_disable` |
| `Light2D::SpriteShadow` | 多选一 | 角色接触阴影：世界包围盒底边中点的椭圆 + 背光尾迹；`factor` / `distance` / `ellipse_major` / `ellipse_minor` / `fade_distance`。只做 MAX 叠加、不写深度，并推迟到同光源其它阴影之后绘制 |
| `Light2D::WallShadow` | 多选一 | 墙状遮挡阴影：把精灵背光锚边挤出成条带；`factor` / `distance` |
| `Light2D::SelfShadow` | 多选一 | 自阴影接收面：把实体自身覆盖为阴影色（受光时写 0 以清除其后方阴影）；`factor` / `auto_disable`；作为接收面总会参与绘制 |
| `Light2D::PerBlockSelfShadow` | 可选（修饰） | 与 `SelfShadow` 同挂时生效：标记分块大网格（如瓦片地图分片），TopDown 光源下改为按网格顶点携带的块底边逐块判定高度与排序 |
| `Textures2D` | 可选 | 遮挡阴影/自阴影采样纹理 |
| `UVTransform` | 可选 | 遮挡阴影/自阴影的 `tiling` / `offset`（`JE_UV_TILING` / `JE_UV_OFFSET`）；缺省不平铺不偏移 |
| `Textures2DArray` | 可选 | 瓦片地图分片的图集数组纹理（槽 0），自阴影接收面 pass 用数组采样版着色器 |

说明：

* 遮挡物/阴影实体不需要 `Renderer::Shaders`，系统使用内置阴影着色器绘制到光源的 `ShadowBuffer`。
* 遮挡物本身只要同时满足普通渲染体切片（`Translation + Shaders + Shape` 且无光源组件），仍会被当帧作为普通渲染体绘制；阴影组件只决定它在阴影 pass 中的行为。
* 相机挂 `CameraPostPass` 与 `Shaders` 时，系统依次执行：阴影 pass（每个带 `ShadowBuffer` 的光源单独一个命令缓冲）→ G-buffer pass（渲染体）→ 光照 pass（逐光源叠加贡献）→ 合成 pass（光照结果 + G-buffer → 相机目标）。没有 `CameraPostPass` 的相机只走普通渲染体绘制。
* 详细光照与阴影语义见[光照](light.md)。

---

## 三、按组件归纳：哪些系统使用它

下表从组件视角快速反查（仅列出主要使用方）：

| 组件 | 使用该组件的内置系统 |
| --- | --- |
| `Transform::Translation` | `TranslationUpdatingSystem`（写）、`Physics2DUpdatingSystem`（读写）、`ParticleSystem`（读）、`AudioUpdatingSystem`（读）、`UnlitGraphicPipelineSystem`（读，相机/渲染体）、`DeferLight2DGraphicPipelineSystem`（读，相机/渲染体/光源/遮挡物）。`UserInterfaceGraphicPipelineSystem` 不直接使用它 |
| `Transform::LocalPosition` / `LocalRotation` / `LocalScale` | `TranslationUpdatingSystem`（读）、`Physics2DUpdatingSystem`（回写 LocalPosition/Rotation）、`TilemapSystem`（读根 LocalScale，为子实体装配并同步局部组件） |
| `Transform::LocalToWorld` / `LocalToParent` / `Anchor` | `TranslationUpdatingSystem`（变换结算与 UI 布局）、`TilemapSystem`（根 Anchor + 分片/墙体 LocalToParent） |
| `Transform::LocalToWorld` / `LocalToParent` 的 `parent_uid` | `TranslationUpdatingSystem` 沿 `Anchor::uid` 建父子链；`UserInterfaceGraphicPipelineSystem` 不直接读它们（布局已在 `WorldLayout` 中复合） |
| `UserInterface::Element` / `WorldLayout` | `TranslationUpdatingSystem`（UI 布局写 `WorldLayout`）、`UserInterfaceGraphicPipelineSystem`（渲染、文本布局、命中测试） |
| `UserInterface::Rotation` / `Text` / `MouseOn` | `TranslationUpdatingSystem`（Rotation 参与布局）、`UserInterfaceGraphicPipelineSystem`（Rotation 矩阵、Text 布局与绘制、MouseOn 清零与命中写入） |
| `Renderer::Shape` | `UnlitGraphicPipelineSystem`、`DeferLight2DGraphicPipelineSystem`（渲染体/光源/遮挡物）、`UserInterfaceGraphicPipelineSystem`（UI 四边形）、`ParticleSystem`（写粒子网格）、`TilemapSystem`（写分片网格） |
| `Renderer::Shaders` | `UnlitGraphicPipelineSystem`、`UserInterfaceGraphicPipelineSystem`、`DeferLight2DGraphicPipelineSystem`（渲染体/光源/相机合成）、`Animation::AnimatorSystem`（uniform 轨道）、`TilemapSystem`（写分片着色器） |
| `Renderer::Textures2D` / `Textures2DArray` | `UnlitGraphicPipelineSystem`、`DeferLight2DGraphicPipelineSystem`（渲染体/光源/遮挡物/相机合成）、`UserInterfaceGraphicPipelineSystem`（Textures2D）、`TilemapSystem`（写分片与附加纹理）、`Animation::AnimatorSystem`（`Textures2DArray.layer` 成员轨道） |
| `Renderer::UVTransform` | `UnlitGraphicPipelineSystem`、`DeferLight2DGraphicPipelineSystem`（渲染体/光源/遮挡物/相机合成）、`UserInterfaceGraphicPipelineSystem`、`Animation::AnimatorSystem`（成员轨道） |
| `Renderer::Rendqueue` / `Color` | 三条渲染管线（排序/色调）、`TilemapSystem`（写分片 Rendqueue） |
| `Camera::Projection` / `Camera::OrthoProjection` / `Camera::PerspectiveProjection` | `UnlitGraphicPipelineSystem`、`DeferLight2DGraphicPipelineSystem`、`UserInterfaceGraphicPipelineSystem`（仅 Projection）、公共矩阵更新（需要 Translation + 任一投影方式） |
| `Camera::Viewport` / `Camera::RendToFramebuffer` / `Camera::Clear` / `Camera::FrustumCulling` / `Renderer::Rendqueue` | 三条渲染管线（各自用途见 2.8–2.10） |
| `Light2D::Point` / `Parallel` / `Range` / `TopDown` / `Gain` / `ShadowOffset` / `ShadowBuffer` | `DeferLight2DGraphicPipelineSystem` |
| `Light2D::BlockShadow` / `ShapeShadow` / `SpriteShadow` / `WallShadow` / `SelfShadow` / `PerBlockSelfShadow` | `DeferLight2DGraphicPipelineSystem`；`TilemapSystem` 会为分片挂载 `SelfShadow` / `PerBlockSelfShadow` / `BlockShadow` |
| `Light2D::CameraPostPass` | `DeferLight2DGraphicPipelineSystem` |
| `Physics2D::Scene` | `Physics2DUpdatingSystem` |
| `Physics2D::Rigidbody` / `Collider::*` / `DynamicBody` / `KinematicBody` / `Bullet` / 速度 / 阻尼 / 材质 / 锁轴 / 偏移 / `IsTrigger` | `Physics2DUpdatingSystem`；`TilemapSystem` 为墙体装配 `Rigidbody` / `Collider::Box` / `Friction` / `Restitution` |
| `Physics2D::CollisionResult` / `Physics2D::TriggerResult` / `Physics2D::RayResult` | `Physics2DUpdatingSystem`（写） |
| `Animation::Animator` | `Animation::AnimatorSystem` |
| `Particle::Emitter` | `Particle::ParticleSystem` |
| `Audio::Listener` / `ReverbZone` / `Portal` / `Occluder` / `Source` / `Spatial` | `AudioUpdatingSystem` |
| `Tilemap::Map` / `Wall` | `TilemapSystem`；`Tilemap::Map + Translation` 也被 `AudioUpdatingSystem` 用于瓦片音频遮挡 |
| `Tilemap::RenderPart` / `WallPart` | `TilemapSystem` |
| `Input::VirtualGamepad` | `Input::VirtualGamepadInputSystem` |

---

## 四、源码位置

| 内容 | 位置 |
| --- | --- |
| 内置系统类型注册 | `src/jeecs_core_systems_and_components.cpp` |
| 系统阶段执行顺序 | `src/jeecs_basic_arch_system.cpp`（`default_job_for_execute_sys_update_for_worlds_in_universe`） |
| 组件定义 | `include/jeecs/components.hpp` |
| 变换结算 + UI 布局 | `src/jeecs_core_translation_system.{hpp,cpp}` |
| 2D 物理 | `src/jeecs_core_physics_system.{hpp,cpp}` |
| 动画 | `src/jeecs_core_animation_system.{hpp,cpp}` |
| 粒子 | `src/jeecs_core_particle_system.{hpp,cpp}` |
| 瓦片地图 | `src/jeecs_core_tilemap_system.{hpp,cpp}` |
| 音频 | `src/jeecs_core_audio_system.{hpp,cpp}` |
| 虚拟手柄输入 | `src/jeecs_core_input_system.{hpp,cpp}` |
| 图形管线公共基类与绘制辅助 | `include/jeecs/graphic.hpp`（`BasePipelineInterface`）、`src/jeecs_core_graphic_system.{hpp,cpp}` |
| UI / Unlit / DeferLight2D 渲染系统 | `src/jeecs_core_graphic_ui_system.cpp`、`src/jeecs_core_graphic_unlit_system.cpp`、`src/jeecs_core_graphic_defer_light2d_system.cpp` |

相关文档：[系统](system.md)、[世界](world.md)、[切片](slice.md)、[变换](transform.md)、[物理](physics.md)、[动画](animation.md)、[粒子](particle.md)、[瓦片地图](tilemap.md)、[音频](audio.md)、[输入](input.md)、[渲染](render.md)、[摄像机](camera.md)、[UI](ui.md)、[光照](light.md)。
