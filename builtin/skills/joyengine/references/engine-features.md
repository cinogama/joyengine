# 功能语义（物理、音频、动画、瓦片地图、输入）与内置系统速查

## 1. 2D 物理（Physics2D）

引擎通过 Box2D 3.x 模拟 **2D** 物理；系统 `Physics::Physics2DUpdatingSystem` 每帧读取物理组件、推进模拟、把结果写回实体的变换。物理系统须加入世界才会工作（`editor_world_system_add`；`group="play"` 启动系统只在调试运行/导出时模拟，`group="always"` 常驻系统在编辑器内也立即模拟）。

### 场景与配置脚本

- 每个世界需要**恰好一个**挂 `Physics2D::Scene` 组件的实体，成员 `physics_config` 指向一份物理配置脚本（`.je4physics.wo`，模板可用 `editor_resource_create(kind="physics_config")` 生成；再用 `editor_component_set_member(..., "Physics2D::Scene", "physics_config", "@/physics/main.je4physics.wo")` 绑定路径）。它是物理设置的唯一来源；没有 Scene 实体时拆除全部物理模拟；多个时只用第一个并报错；运行期只有 `physics_config` 路径变化才重新加载。
- 配置脚本（`import je::physics2d::config;`）用三个宏：
  - `PHYSICS2D_LAYER! <层号> { gravity: (0.0, -9.8); substeps: 4; sleep: true; continuous: false; }` —— 每层一个独立物理世界，字段可省略（缺省即括号内值）；刚体的 `Rigidbody::layerid` 对应层号，**不同层不碰撞**。
  - `PHYSICS2D_GROUP! <组名> { 组件名; except 组件名; }` —— 碰撞组，空列表匹配所有实体；默认“必须包含”，`except` 前缀为“必须不含”；一个实体可属于多个组；**最多声明 16 个组**，所有层共用同一组表。
  - `PHYSICS2D_COLLISIONS! { 组A, 组B; }` —— 每行列出的组两两可碰撞（组与自身碰撞需同列写两次）；**不属于任何组的刚体不会与任何物体碰撞**；只声明组未配对也不碰撞。
- 默认模板：层 0（gravity (0,-9.8)、substeps 4、sleep true、continuous false）、空“默认组”（匹配所有实体）、`默认组, 默认组;`。

### 刚体组件集

实体参与物理至少需要：`Transform::Translation` + `Transform::LocalPosition` + `Transform::LocalRotation`（写回目标；缺 LocalPosition/LocalRotation 的实体不会进入回写切片）、`Physics2D::Rigidbody`（`layerid` 指定层）、**恰好一种**碰撞体 `Collider::Box` / `Circle` / `Capsule` / `Mesh`，或特殊的查询型碰撞体 `Collider::Ray`（同时挂多个时按 Box → Circle → Capsule → Mesh → Ray 的优先级取第一个；没有实体碰撞体的 Rigidbody 不创建/保留 Box2D 刚体）。`Collider::Ray` 不创建刚体/夹具、不参与模拟与写回，只需要 `Translation` + `Rigidbody` 即可工作。

刚体类型与角色控制方式（Dynamic 改 `LinearVelocity`、Kinematic、或直接改 `LocalPosition`）以及着地判定属于游戏业务，引擎不规定写法。

- 刚体类型由标记组件决定（至多一个）：无 → 静态；`DynamicBody` → 动态（受重力/碰撞）；`KinematicBody` → 运动学（不受力，按速度运动）。同时挂两者按动态处理并报错移除 `KinematicBody`。`Bullet` 标记高速物体单体 CCD 防穿透。
- 碰撞体（尺寸以**世界单位**解释，**物理系统不读实体缩放**）：`Collider::Box::size`（默认 1,1，全宽高）、`Collider::Circle::radius`（0.5）、`Collider::Capsule::radius`（0.25）+ `height`（1，总高；总高≤直径退化为圆）、`Collider::Mesh::vertices`（单位正方形；任意简单多边形、凹凸、绕序任意，自动分解凸块/耳切）、`Collider::Ray::direction`（碰撞体局部空间方向，默认 (1,0)，系统归一化后叠加实体旋转与 `Offset::Rotation`）+ `length`（默认 1）。
- 偏移：`Offset::Position` / `Offset::Rotation`（度）为刚体相对实体的局部偏移（输入阶段加到世界位姿，回写阶段扣除）。
- 材质：`Density`（默认 1）、`Friction`（默认 0.2）、`Restitution`（默认 0）。**括号中是“组件被添加时”的默认值；实体没有该组件时按 0 处理**——没有 `Density` 的动态刚体质量为零，Box2D 不会对其施加重力；“动力学刚体”预设自带 `Density` 与 `Friction`。
- `IsTrigger` 使碰撞体成为传感器（不产生碰撞响应）；触发器与普通刚体、触发器与触发器之间的重叠会**对称**写入双方的 `TriggerResult`（每个重叠对方一条 `Overlap`，只含 `other_body_id`）。
- 速度与其它：`LinearVelocity`（vec2）/ `AngularVelocity`（弧度/秒）是**双向**（物理每帧写回；脚本写入后下次物理更新设置给刚体）；`LinearDamping`、`AngularDamping`、`GravityScale`（默认 1）是单向（组件→刚体）；`LockRotation` 禁止旋转；`LockTranslationX/Y` 使对应轴不被写回且速度读数为 0。
- 物理与变换（阶段 5 物理，晚于阶段 4 变换结算、早于阶段 6 `LATE_UPDATE!`）：
  1. 读入：实体世界位姿（叠加偏移）与刚体当前位姿不一致时刚体被**瞬移**到实体位置（在 `UPDATE!` 中直接改 `LocalPosition` 就是瞬移）；
  2. 推进模拟（按层的子步数与 deltatime）；
  3. 写回：刚体位置（x、y）与绕 Z 旋转写回 `Translation` 并反算 `LocalPosition`/`LocalRotation`；z 坐标保持；速度写回。
  - 所以 `LATE_UPDATE!` 读到本帧模拟结果，`PRE_UPDATE`/`UPDATE` 读到上一帧的；刚体实体的子实体本帧按物理前父变换结算（比父刚体滞后一帧）。
- 实心碰撞结果：实体需**自行添加** `Physics2D::CollisionResult`，物理系统每帧清空并重填当前实心接触：每个对方 body 一条 `Contact`（双方对称），字段 `other_body_id`（对方 `Rigidbody::body_id`）、`points`（接触点数组，每点含 `point` 世界接触点、`normal` 自身指向对方、`normal_impulse`/`tangent_impulse`；`IsTrigger` 传感器不产生实心接触）。`Rigidbody::body_id` 由物理系统写入（未创建刚体为 0，可跨帧比较且原型迁移后不变、复制实体不继承的数值）；Woolang：`Rigidbody::get_id(rb)`、`CollisionResult::all(cr)`（以对方 id 为键的字典，每个对方一条，值为 `array<solid_result>`，每个接触点一项，含 `position` 与 `normal` 自身指向对方的法线）、`CollisionResult::check(cr, another)`（与 all 同口径，`option<array<solid_result>>`）；C++：`CollisionResult::find(rigidbody)`。只提供当前帧状态，不提供进入/离开事件（需要时自行比较前后帧）。
- 触发器重叠结果：实体需**自行添加** `Physics2D::TriggerResult`；与普通刚体、其它触发器的重叠对称写入双方，每个对方一条 `Overlap`（仅 `other_body_id`）。Woolang：`TriggerResult::all(tr)`（`array<Rigidbody::Id>`）、`TriggerResult::check(tr, another)`（`bool`）；C++：`TriggerResult::contains(rigidbody)`。
- 射线检测：实体需**自行添加** `Physics2D::RayResult`，并挂 `Collider::Ray`（+ `Rigidbody` + `Translation`）。物理阶段末尾（步进并写回后）沿每条射线投射，遵守碰撞组过滤；命中写入该实体的 `RayResult::hits`（每个对方一条 `RayHit`，含 `other_body_id`、`point` 命中点 / `normal` 表面法线 / `distance` 距原点距离），按 `distance` 从近到远排序；忽略初始重叠（起点在形状内不命中），传感器也会命中。Woolang：`RayResult::all(rr)`（`dict<Rigidbody::Id, ray_hit>`，`ray_hit` 含 `position` / `normal` / `distance`；取最近命中按 `distance` 最小者）、`RayResult::check(rr, another)`（`option<ray_hit>`）；C++：`RayResult::hits` / `find`。同一刚体多个形状只保留 `distance` 最近一条；射线不会对称写入被命中方的任何结果组件；无有效射线时 `hits` 为空。
- 瓦片地图 `Tilemap::Wall` 会把不可通行格贪心合并成静态 `Collider::Box` 子实体（见下文瓦片地图）。

## 2. 音频（Audio）

后端 OpenAL（openal-soft），系统 `Audio::AudioUpdatingSystem` 驱动实体音频组件（新世界默认把它放在启动系统 `play` 组，仅点击开始调试运行/导出游戏启动时装载；编辑态不常驻播放）。

- 三个概念：**音频缓冲**（buffer，解码数据，可多声源共享）；**声源**（source，播放实例：位置/速度/音量/音调/循环/距离衰减等）；**听者**（listener，全局唯一——多个 Listener 会依次写入同一全局听者相互覆盖，只保留一个，通常挂摄像机实体）。
- 加载：仅 WAV 文件（8/16 位整数 PCM / 32 位浮点，单/双声道），`je::audio::buffer::load("@/x.wav")->unwrap`；走缓存 `<音频>.je4cache`（缺失/失效时经 pkg::audio 解码生成；可选 `.je4audio` 配置 `streaming`、`format`、`quality`，用 `editor_audio_properties_get/set`）。相同路径重复加载共享同一缓冲区（引用计数）；流式缓冲区共享缓存文件句柄，用毕 `je_audio_buffer_close`（Woolang `buffer::close`）释放。
- `Audio::Source` 持久音源（一个实体一个持久声部）：`buffer`（音频资源路径，空时停止）、`volume`(1)、`pitch`(1)、`play`(true)、`loop`(true)、`bus`（默认 `SE`；`BGM`/`BGS`/`ME`/`SE`/`VOICE`/`CUSTOM_0..3`/`NONE`）。
  - **`play` 是播放/暂停开关**：置 false 暂停，再 true 从暂停处继续；非循环播放结束后 `play` 自动置回 false（再播一次置 true）；更换 `buffer` 先停止当前播放，若 `play` 为 true 则从头播放新音频；`buffer` 为空停止。
  - `play` 与 `loop` 默认都是 true：新设置的 Source 会立即循环播放；一次性音效请 `loop=false` 或改用一次性播放接口。
- 空间化：`Audio::Source` + `Audio::Spatial` 才是**空间化音源**（受听者位置、距离衰减、遮挡/混响影响），且需要 `Transform::Translation`（缺任一按相对听者播放，不做衰减/声像——适合 UI 音效）。`Spatial` 持有空间参数：`reference_distance`(1)、`max_distance`(32)、`rolloff`(1)、`min_gain`(0)、`max_gain`(1)、`direction`(0,0,1)、`cone_inner_angle`(360)、`cone_outer_angle`(360)、`cone_outer_gain`(0)、`air_absorption`(0=关闭，需 EFX)。默认内外角 360° 即无方向性；2D 场景使用锥形把 `direction` 设为 XY 平面方向。空间化的运行时状态（位置缓存、遮挡平滑、闷音滤波、混响槽）挂在 `Spatial` 上，不反射不存档；移除 `Spatial` 丢弃参数与状态。
- `Audio::Listener`：`volume`(1)、`use_2d`(true)、`distance_model`（默认 `linear_clamped`；另有 `none`/`inverse`/`inverse_clamped`/`linear`/`exponent`/`exponent_clamped`）、`doppler_factor`(1)、`face`(0,0,1)、`up`(0,1,0)。`use_2d=true` 时听者与所有空间化声源的 z 一律按 0 提交（横板/俯视角；摄像机绕 Z 旋转时音场随视角旋转）；`false` 使用完整 3D。
- 一个实体多种声音：
  - 事件音（脚步、金币…）：一次性播放接口 `je::audio::play_once_at(buf, x, y)`（2D）/ `play_once_at_3d(buf, x, y, z)`（3D），不创建实体、不需要声源句柄；引擎分配临时声部，播完自动回收，同时最多 32 个，超出回收最早创建的；可自动挂低通（`lowpass_hf < 1`）。**全局一次性播放不享受遮挡与混响**。
  - 持久/循环音（BGM、机器嗡鸣、环境声）：每个实体一个 `Audio::Source`；需要多个同时循环用子实体；或 `src->play_oneshot(spatial_option, buf)` 复用 Source/Spatial 的参数与遮挡增益/闷音发起一次性播放。
- 音量总线：`bus` 分组共享增益（启动全部 1.0）。最终增益 = 声源增益（volume × 遮挡增益） × 总线增益 × 听者增益（volume × global_gain）。Woolang：`je::audio::bus::SE->set_gain(0.8)`、`->gain()`；`listener::update` 可设 `global_gain`。MCP：`editor_audio_buses_get/set/reset`。**编辑器的总线增益设置（`.temp/audio_bus_settings.toml`、`editor_audio_buses_*`）仅用于编辑器内开发调试，不随项目导出，也不是游戏设置**；导出游戏内的音量设置/持久化属于游戏业务（同存档，自行用 `je::audio::bus::*` 控制并保存）。
- 遮挡：`Audio::Occluder`（盒形遮挡体，`size`(1,1,1) 局部全尺寸×比例尺、`occlusion`(0.6)、`muffle`(0.4)，0..1，每命中一次增益 ×=(1-值)、高频 ×=(1-值)）。系统对每个空间化声源做“听者→声源”线段测试：2D 用 XY 旋转矩形，3D 用完整 OBB；多个遮挡体相乘；线段起点在盒内不算命中；只影响实体 `Audio::Source`，不影响全局一次性播放。遮挡增益/闷音按指数平滑（进入约 0.08s、离开约 0.25s、残差 0.002 内对齐；首帧/重新进入直接对齐）。瓦片地图也有遮挡：瓦片元数据 `occlusion`/`muffle`（默认 0 = 不遮挡）；线段转到地图局部网格 DDA 遍历，同格所有图层取最大值后累乘，空格不遮挡。
- 混响房间 `Audio::ReverbZone`：表示声学空间（房间/洞穴/走廊/室外）。`size`(8,8,8)、`fade`(1，外侧发送权重衰减距离；0 硬边界)、`send_gain`(1)、`preset`（默认 `custom`；EAX 预设：`generic`、`padded_cell`、`room`、`bathroom`、`living_room`、`stone_room`、`auditorium`、`concert_hall`、`cave`、`arena`、`hangar`、`carpeted_hallway`、`hallway`、`stone_corridor`、`alley`、`forest`、`city`、`mountains`、`quarry`、`plain`、`parking_lot`、`sewer_pipe`、`underwater`、`drugged`、`dizzy`、`psychotic`）、`custom` 时用 `decay_time`(1.49)、`gain`(0.32)、`gain_hf`(0.89)、`diffusion`(1.0)。
  - **按声源所在区域**选择混响（不是听者所在区域）：声源到各区域有符号距离，区域内权重 1、向外 `fade` 内降到 0，最多取权重最高的两个区域同时发送（重叠自然交叉淡化；权重并列时小房间优先）。权重即发送增益（用低通滤波器 gain 表示）；声源不在听者区域时额外把一小部分（上限 0.25×听者区域权重）送进听者区域混响槽模拟隔墙激发；湿声与直达声共享同一遮挡高频系数。只有被使用的区域才创建 EFX 效果槽。2D 模式忽略 z；设备不支持 EFX 时静默降级无混响；全局一次性播放不享受混响。
- 门洞 `Audio::Portal`：房间之间的开口。`size`(2,2,0.25)（x/y 开口，z 厚度用于两侧采样）、`normal`(0,0,1) 局部穿透方向、`transmission`(1)、`muffle`(0)、`enabled`(true)。系统沿世界法线在中心两侧采样，用房间 OBB 权重解析两侧房间（同房间/同为室外则忽略）。**Portal 是混响图的边，不是直达声遮挡**：直达声遮挡仍由 Occluder/瓦片决定；关门 = `enabled=false` 或 `transmission=0`（两侧房间按墙体泄漏 0.2 透射 + 0.7 闷音处理）+ 开口放一个 `Audio::Occluder`（默认 0.6/0.4）。开门缝用 `0<transmission≤1` 加较高 `muffle`。
- 音频环境图（始终由组件实时构建，无缓存）：节点=房间+室外；边=门洞（transmission/muffle）；预计算所有房间对路径（transmission 沿途乘积、muffle = 1-Π(1-muffle)）。无路径连通的门洞 → 墙体泄漏（0.2 透射 + 0.7 闷音）。
- 效果器与滤波器（EFX）：声源可经辅助发送（send）送效果槽；context 请求 4 路发送（系统混响占 0..2 路，脚本可用其余；设备实际启用可能更少）。效果器：`reverb`、`eaxreverb`、`echo`、`chorus`、`flanger`、`ring_modulator`、`autowah`、`pitch_shifter`、`frequency_shifter`、`vocal_morpher`、`distortion`、`equalizer`、`compressor`；滤波器低通/高通/带通（`gain`/`gain_lf`/`gain_hf`）可挂直达声或某路发送。修改效果器参数后需**重新绑定到效果槽**才生效。
- 编辑器预设（`editor_entity_create_preset` 的 `menu_label`）：“音源”（`Audio::Source`+`Audio::Spatial`）、“音频监听器”、“声音遮挡”、“混响房间”、“音频门洞”，以及常用组件组合 `editor_component_add_preset` 里的同名项。视口有对应音频 gizmo 与编辑层 `audio`（快捷键 5）。旧版本 `Audio::Playing` 已移除；旧世界需把音源配置到 `Audio::Source` 上。

## 3. 动画（Animation）

动画随时间改变实体组件成员数据或着色器 uniform。v2 模型：`动画集 .je4animation` → 动作 action（名字、循环 `none`/`loop`/`pingpong`、时长）→ 轨道 track（目标为组件成员或着色器 uniform；`absolute` 或 `additive`）→ 关键帧 key（时刻、值、到下一关键帧的插值 `constant`/`linear`/`hermite`）+ 事件点 event（时刻、名字）。

- **当前不支持骨骼/蒙皮动画**：模型导入会保留骨骼索引、权重与骨骼表数据，但没有蒙皮/骨骼动画的端到端管线（引擎目前主要面向 2D 场景，后续再补）；Animation 系统只驱动组件成员与着色器 uniform。

- 动作/轨道共享时间轴；时长省略时取全部关键帧与事件时刻最大值。轨道值类型 `int`/`float`/`vec2`/`vec3`/`vec4`/`quat4`（组件成员轨道值类型必须与成员类型严格一致，`vec4` 也可作用于颜色成员；不匹配轨道加载时丢弃并记错误；`quat4` 在源文件中以欧拉角度数书写；uniform 轨道不支持 quat4）。插值：`constant` 保持；`linear` 默认（quat4 球面插值、int 线性取整）；`hermite` 用切线（`tangent`=`auto` 默认 Catmull-Rom 端点/极值/平台取 0 避免过冲、`linear` 相邻连线斜率、`free` 用 `tangent_in/out`）只对 float/vec* 开放。首帧之前/末帧之后取端点值。
- 实体组件 `Animation::Animator`：成员 `animation`（动画绑定：动画集路径 + 可选 autoplay 动作；脚本类型名 `Animation::Animator::animation_binding`，字段/序列化形式 `m_path`、`m_action`，在 `types.wo` 中序列化为字符串二元组 `[path, action]`，action 空串表示 none）、`speed`（默认 1）；运行时状态封装在不透明句柄 `m_state`（当前动作、时间、过渡、本帧事件等），不参与序列化。
  - 绑定路径变化时系统重新加载动画集、停止当前播放并重置 autoplay 记录；路径为空表示未绑定动画，加载失败时动画集保持未加载（不回退为空动画占位，组件仍可用）。autoplay 动作在每个取值上只触发一次（换源后可再次触发）；清空 autoplay 只重置记录不打断当前播放。
  - 世界中必须有 `Animation::AnimatorSystem`（编辑器新世界默认登记在启动系统 `play` 组，只在开始调试运行/导出时装载；编辑状态下不播放）。
- 播放控制是 `Animation::Animator` 组件自身的方法（Woolang 定义于 `je::towoo`；C++ 为组件成员方法，转发 `je_animation_animator_*` C API）：`animator->play(name)` 立即从头播放并清过渡；`animator->crossfade(name, seconds)` 在给定时长从当前动作混合到目标（权重 w 从 0→1；无当前动作/已结束/时长≤0/目标即当前动作时等价 play；重复过渡到同一目标忽略；时长按 `speed` 缩放后计算）；`animator->stop()` 清动作与进度（保持最后写入值不复原）；`animator->pause()`/`animator->resume()`；`animator->is_playing()`（已指定动作、未暂停且未结束；非循环播到结尾即结束）；`animator->current_action()`（`option<string>`，未播放 none）；`animator->duration()`/`animator->progress()`（未播放 0）；`animator->events()` 返回本帧触发事件名数组（Woolang；C++ 用 `events_get` 读取事件名缓冲；C API 为 `je_animation_animator_events_get`）。需要通过系统参数直接取得组件，不通过实体查找组件。
- 事件：播放越过事件点触发；`loop` 回绕时越过的事件也触发；过渡期间两个动作事件都触发；每帧状态更新阶段清空重生成——`UPDATE!`/`LATE_UPDATE!` 读到本帧事件，`PRE_UPDATE!` 读到上一帧；读取不消费（同帧多个系统可读相同结果）；每实体每帧最多 32 个事件，超出丢弃并告警。**事件只携带事件名（`string`）与触发时刻，没有参数负载**（底层 `je_animation_event_t` 仅有 `m_time` / `m_name`，`events()` 也只返回名字数组）；若业务需要参数，可在事件名中编码（如 `sfx:3`）、按动作/实体/时间查业务表，或改用组件状态/其他系统机制。
- 文件与缓存：`.je4animation` TOML v2（`version = 2`，**不兼容也不迁移旧版本**）；动画编辑器的 `editor_animation_*` 工具/窗口负责编辑；运行时读 `<路径>.je4cache`（自动生成/失效）。导出预生成缓存。
- 脚本例子：

```woolang
UPDATE!
{
    system! hero_anim(animator: Animation::Animator)
    {
        if (!animator->is_playing())
            animator->crossfade("idle", 0.2);
        for (let ev : animator->events())
            if (ev == "footstep")
                je::log("脚步声");
    }
}
```

- 编辑器创建动画资源的工具流程见 [workflow.md](workflow.md#e-动画资源与播放)。

## 4. 瓦片地图（TileMap）

瓦片地图把场景分成等大格子，每格引用一块预先切好的瓦片；引擎把整张地图合批渲染，并可自动生成 2D 物理墙体碰撞体。挂地图的实体由 `Tilemap::TilemapSystem` 实例化（与其它系统一样需注册进世界）。

### 图集（`.je4tileset`）与地图（`.je4tilemap`）

- **图集**：若干源纹理按瓦片边长切成网格，每个格子就是一块瓦片；记录瓦片名称、通行性、自动拼接类型、法线、音频遮挡/闷音系数与属性默认值；属性 schema。瓦片 id 从 1 起分配，**跨保存稳定**（源纹理扩大时新格子获得新 id，删除的 id 不复用）。瓦片默认可通行；“地形”即自动拼接类型不为普通（`kind`: `plain`/`rpgmaker_xp`/`rpgmaker_vx`/`blob47`）的瓦片。源纹理可带按通道绑定的附加纹理（如法线图集，共用同一网格）。
- **地图**：宽×高格子网格、`tile_px`（图集采样像素）、图集引用列表、若干图层、逐格属性覆盖。
- 格子值：整数**瓦片值**——0 空格；正值按原样绘制某瓦片；负值按该瓦片自动拼接类型绘制（引擎按相邻格自动选变体）。Woolang：`tile_value` / `auto_value` / `decode_value`；C++：`tilemap::decode_cell`。
- 属性：类型化数据（bool/string/int/float/vec2/vec3/vec4），读取沿取值链**逐格覆盖 → 瓦片默认 → 图集 schema 默认**，类型不符读取失败不隐式转换。逐格属性修改不入撤销栈。
- 图层：`rend_queue`（升序，后绘制盖住先绘制；新图层默认 10000+层下标，与场景实体小队列错开）、`z`（相对根实体的世界 z，只与写深度的场景物体参与遮挡）、`visible`、`locked`；图层样式 = 一个着色器实例 + 若干附加纹理（**图层样式是图层唯一着色器来源**，无样式不会回落默认着色器；新建默认图层指定 `TilemapUnlitBlend`）；自阴影/遮挡阴影（off/on/auto）与 factor。渲染分片/墙体由系统自动创建为隐藏子实体（不显示、不保存，加载后重建）。

### 地图实例：`Tilemap::Map`

- 根实体挂 `Tilemap::Map`，成员 `map_path` 是地图文件运行时路径（`@/` 或 `!/`）。`TilemapSystem` 自动创建/回收渲染分片与（有 `Tilemap::Wall` 时）墙体子实体。
- 坐标：**1 格 = 1 单位长度**；根实体原点位于格 (0,0) 左上角，地图向 +x 与 −y 方向展开；移动/旋转根实体带动整图，`LocalScale` 即整图比例尺。
- 编辑器内置地图编辑：修改未保存也实时同步到所有世界的地图实例，保存时写文件；编辑器工具 `editor_tilemap_*` 直接操作文档并支持 undo/redo（仅绘制笔划）。

### 墙体：`Tilemap::Wall`

挂在根实体上（与 `Map` 同实体）时，系统把地图中**不可通行**格子（任一图层不可通行即视为墙）贪心合并为矩形，为每个矩形生成静态 `Physics2D::Collider::Box` 子实体：`layerid`(0) 写入墙体 `Rigidbody::layerid`；`block_empty`(false) 严格模式：无图块空格与地图外缘一圈也视为墙；`restitution`(0)/`friction`(0.2) 运行时改即时生效。通行性改变才重建墙体（纯外观变化不触发）。墙体只是普通静态刚体：世界同样需要物理系统、`Physics2D::Scene` 配置与参与碰撞的组。

### 运行时查询（Woolang `import je::tilemap;`）

```woolang
let map = je::tilemap::Tilemap::open("@/maps/level1.je4tilemap")->unwrap;
let (cx, cy) = map->tile_at_world(local_x, local_y);   // 角色所在格（tile_center 反过来求格中心）
if (!map->walkable(cx, cy))
    std::println("被墙挡住了");
match (map->property_int(0, cx, cy, "damage"))
{
    value(d)? std::println(F"受到 {d} 点伤害");
    none?;
}
for (let (x, y) : map->collect_cells(-1, "spawn", true))   // 全部图层(-1)中标记 spawn=true 的格子
    std::println(F"出生点: ({x}, {y})");
```

`je::tilemap` 还提供完整的文档编辑接口（图层、瓦片、图集、属性），编辑器基于它实现；`Tilemap`/`Tileset` 值持有文档引用，被回收自动释放。C++ `jeecs::tilemap` 是只读查询接口（`map_document::open(path)`、`size()`、`walkable(x,y)`、`get_property<T>(layer,x,y,name)`、`find_cells<T>(layer,name,value)`、`tile(layer,x,y)`）。

## 5. 输入（Input）

- 键盘用 `keycode` 枚举：可打印字符枚举值即 ASCII（`keycode::A`、`keycode::_` 是空格、`keycode::_1` 等）；修饰键 `L_SHIFT`/`R_SHIFT`/`L_CTRL`/`R_CTRL`/`L_ALT`/`R_ALT`；`TAB`/`ENTER`/`ESC`/`BACKSPACE`；小键盘 `NP_*`；方向键 `UP`/`DOWN`/`LEFT`/`RIGHT`；`F1`~`F16`；`CUSTOM_0..8`。
- 查询返回**按住状态**；引擎不提供事件式“本帧刚按下/松开”，需要边沿检测时把上一帧状态存入系统 Context（Woolang 脚本）或组件字段；C++ 可用 `jeecs::input::is_up(state)`、`first_down(state)`、`double_click(state, interval)` 辅助宏（`jeecs/io.hpp`，按调用点缓存上一帧状态）。Woolang：`input::keydown(kcode)`。
- 鼠标按组（0~15，桌面只用 0，触摸屏每指一组）：`input::mousedown(group, mousecode::LEFT/MID/RIGHT/CUSTOM_n)`、`input::mousepos(group)`（窗口坐标，高 DPI 下不等于物理像素）、`input::mouseviewpos(group)`（−1~1，y 向上，常用于射线拾取）、`input::wheel(group)`（滚轮计数不自动清零，随事件累积，负值反向）；`input::set_lock_mouse(true)` 锁定鼠标（隐藏并禁用）。
- 窗口信息：`input::windowsize()`（窗口坐标）、`input::windowpos()`、`input::screensize()`（画面逻辑尺寸：跟随窗口模式=窗口尺寸，固定分辨率模式=固定分辨率）、`input::framebuffer_size()`（屏幕缓冲区像素尺寸：跟随窗口模式为窗口尺寸×平台像素比，固定分辨率模式=固定分辨率）。
- 运行时窗口控制：`input::set_window_size(w, h)`（窗口坐标）、`input::set_framebuffer_size(w, h)`（帧缓冲像素分辨率，按平台像素比换算窗口尺寸并调整窗口；跟随窗口模式下与窗口双向联动）、`input::set_window_state(state)`（`windowstate::WINDOWED` / `MAXIMIZED` / `MINIMIZED` / `FULLSCREEN` / `FULLSCREEN_NATIVE`）、`input::set_window_title(text)`。切换后引擎自动适配 UI 布局、输入坐标与相机像素尺寸，无需脚本换算；C++ 对应窗口请求与图形线程重启等 C-API（`je_graphic_thread_reboot`、`je_io_window_state_update_request`）。
- 手柄统一为虚拟手柄抽象（包含物理手柄）：`gamepadcode`（`UP/DOWN/LEFT/RIGHT`、`A/B/X/Y`、`LB/RB/LS/RS`、`SELECT/START/GUIDE`）、`joystickcode`（左/右摇杆 `L`/`R` 返回模长≤1 的 (x,y)，y 向上 x 向右；扳机 `LT`/`RT` 用 x 值表示按压深度 0~1，y 恒 0）。API：`input::gamepad::get_all()`、`input::gamepad::last()`（最近操作过的手柄，`actived` 查时间戳）、`input::gamepad::create(name)` / `pad->close()`（创建/关闭独立虚拟手柄）、`pad->button(code)`、`pad->axis(code)`。
- `Input::VirtualGamepad` 组件把键盘映射为一个手柄：构造时创建虚拟手柄，每帧由 `Input::VirtualGamepadInputSystem`（阶段 2 StateUpdate）写入映射按键状态。默认映射：方向键→方向键；ENTER→START；ESC→SELECT；W/A/S/D→左摇杆（上/左/下/右，合成归一化对角）。组件成员 `keymap`/`left_stick_up_left_down_right[4]` 无反射成员，只能 C++ 改写。
- 读取时机：键盘/鼠标状态由窗口事件即时维护，游戏逻辑随时可查（读到当前最新按住状态）；虚拟手柄合成在 `StateUpdate`（早于脚本 `UPDATE!`），UPDATE 阶段读到本帧合成结果。

## 6. 内置系统与组件速查表

完整工作组件集合见 `doc/concept/system-components.md`（源码文档）。这里给出最常用的系统与工作组件要点。

| 系统类型名 | 阶段 | 必须组件（要点） | 关键可选组件 |
| --- | --- | --- | --- |
| `Animation::AnimatorSystem` | 2 StateUpdate | `Animation::Animator` | `Renderer::Shaders`（uniform 轨道） |
| `Input::VirtualGamepadInputSystem` | 2 StateUpdate | `Input::VirtualGamepad` | — |
| `Tilemap::TilemapSystem` | 2 StateUpdate | 根：`Tilemap::Map`；分片/墙体：`Tilemap::RenderPart` / `WallPart` | `Tilemap::Wall`、根 `Transform::LocalScale` |
| `Translation::TranslationUpdatingSystem` | 4 TransformUpdate + 7 CommitUpdate | 变换：`Translation` + `LocalToWorld` 或 `LocalToParent`；UI：`Element` + `WorldLayout`；矩阵提交：`Translation` | `Anchor`、`LocalPosition`、`LocalRotation`、`LocalScale`、`Rotation` |
| `Physics::Physics2DUpdatingSystem` | 5 PhysicsUpdate | 输入：`Translation`+`Rigidbody`+任一 `Collider::*`；回写：`Translation`+`LocalPosition`+`LocalRotation`+`Rigidbody`；另有 `Physics2D::Scene`、`CollisionResult` / `TriggerResult` / `RayResult` | 刚体类型/速度/阻尼/材质/偏移/锁轴、射线投射等 |
| `Particle::ParticleSystem` | 7 CommitUpdate | `Particle::Emitter`+`Renderer::Shape` | `Transform::Translation` |
| `Audio::AudioUpdatingSystem` | 7 CommitUpdate | 各音频组件+`Transform::Translation`；`Audio::Source` 单独查询 | `Audio::Spatial`、`Translation`（对 Source 可选） |
| `Graphic::UserInterfaceGraphicPipelineSystem` | 8 GraphicUpdate | UI 实体：`Element`+`WorldLayout`+`Shaders`+（`Shape` 或 `Text`）；相机：`Projection` | `Rotation`、`Textures2D`、`UVTransform`、`Rendqueue`、`Color`、`MouseOn` |
| `Graphic::UnlitGraphicPipelineSystem` | 8 GraphicUpdate | 渲染体：`Translation`+`Shaders`+`Shape`；相机：`Projection`（还需投影方式与 `Translation` 更新矩阵） | `Textures2D`、`Textures2DArray`、`UVTransform`、`Rendqueue`、`Color`、`Viewport`、`RendToFramebuffer`、`FrustumCulling`、`Clear` |
| `Graphic::DeferLight2DGraphicPipelineSystem` | 8 GraphicUpdate | 相机：`Translation`+`Projection`；渲染体同 Unlit；光源：`Translation`+`Shape`+`Shaders`+任一 `Point`/`Parallel`/`Range`；遮挡物：`Translation`+`Shape`+任一阴影组件 | `CameraPostPass`、`TopDown`、`ShadowBuffer`、`ShadowOffset`、`Gain`、`Textures2DArray`、`UVTransform`、`PerBlockSelfShadow` 等 |

常见组件搭配：

- 普通渲染实体（编辑器预设“基本渲染实体”）：`Transform::LocalPosition/LocalRotation/LocalScale/LocalToWorld/Translation` + `Renderer::Shape/Shaders/Textures2D/UVTransform`（可加 `Color`/`Rendqueue`）。
- 2D 阴影物体预设：基础渲染 + `Light2D::ShapeShadow/BlockShadow/SelfShadow/WallShadow`。
- 摄像机（透视）：基础变换 + `Camera::Projection/PerspectiveProjection/Viewport/FrustumCulling`；摄像机（平行）：正交版；仅 UI 投影：只 `Camera::Projection`；光照后处理：`Light2D::CameraPostPass` + `Renderer::Shaders`。
- 2D 光源：基础变换 + 渲染组件 + `Renderer::Color` + `Light2D::Point/Gain/ShadowBuffer`（范围/平行对应 `Range`/`Parallel`），默认着色器 `Light2DPoint.shader`（范围/平行对应文件）。
- 2D 物理：静态刚体 = `Physics2D::Rigidbody + Collider::Box`；动力学刚体 = 再加 `DynamicBody` + `Density` + `Friction`；高速动力学加 `Bullet`；运动学 = `KinematicBody`；触发器 = `IsTrigger`（结果组件 `TriggerResult`）；射线 = `Collider::Ray`（结果组件 `RayResult`）；静态网格刚体 = `Rigidbody + Collider::Mesh`；物理场景 = `Physics2D::Scene`。
- UI：“基本UI”= `Transform::LocalToWorld` + `Renderer::Shape/Shaders/Textures2D/UVTransform` + `UserInterface::Element/WorldLayout/Rotation?` + `Transform::Translation`；“基本UI文本”= `Transform::LocalToWorld` + `UserInterface::Element/WorldLayout/Rotation?/Text` + `Renderer::Shaders`（默认 `@/resource/shader/UIText.shader`）+ `Transform::Translation`。
- 粒子发射器 = 基础变换 + `Renderer::Shape/Shaders/Textures2D/UVTransform/Rendqueue` + `Particle::Emitter`（默认 `ParticleBlend.shader`）。
- 动画播放器 = 组件组合“动画播放器”（`Animation::Animator`）。

> 所有预设/组合的实时清单以 `editor_entity_presets_list` 为准；是否存在、失效与默认值都以编辑器返回为准。
