# 渲染（Renderer）

本文档是[术语表](README.md)中「渲染」一词的详细说明，内容分为两个层级：

* **第一部分·功能说明**——面向使用引擎开发游戏的开发者，描述实体如何参与渲染、渲染顺序与渲染管线的选择；
* **第二部分·底层实现**——面向引擎维护者，描述渲染系统的工作流、绘制命令的录制与提交时序，以及图形 API 抽象层与各后端。

开发者只需阅读第一部分；想深入理解行为背后的机制时，再下潜到第二部分。

---

## 第一部分 · 功能说明

### 渲染是什么

渲染（Renderer）是把世界中满足特定切片要求的组件集合，呈递为人眼可见画面的过程。执行渲染的系统称为*渲染系统*，也称*渲染管线*——在本文档中，这两个词**仅特指**引擎内负责渲染的系统，而不是 GPU 层面“可编程渲染管线”的含义。

渲染系统就是普通的[系统](system.md)：它被注册进[世界](world.md)，每帧通过[切片](slice.md)收集本世界的[摄像机](camera.md)与待渲染实体，然后**为每个摄像机渲染一次全部待渲染实体**。由此可知：

* 世界里没有装入渲染系统，这个世界的内容就不会出现在画面上；
* 世界被停用时，渲染系统随其他系统一起停止，并释放它占用的渲染分支——该世界的内容随之从画面上消失。

### 屏幕缓冲区与尺寸

渲染相关的尺寸分成两套，避免高 DPI 下窗口坐标与像素混淆：

* **窗口尺寸**（`je_io_window_size_load` / `input::windowsize`）：OS 窗口客户区，窗口坐标单位（macOS Retina 上是点，Windows 上是物理像素）；
* **画面逻辑尺寸**（`je_io_screen_size_load` / `input::screensize`）：UI/布局的逻辑空间。跟随窗口模式下等于窗口尺寸；固定分辨率模式下等于固定分辨率；
* **帧缓冲尺寸**（`je_io_framebuffer_size_load` / `input::framebuffer_size`）：屏幕缓冲区的像素尺寸，屏幕 pass 的 viewport、清屏、投影宽高比与屏幕回读都以此为准。

`je_gl_interface_config_t` 的两个字段 `m_framebuffer_width` / `m_framebuffer_height` 决定屏幕缓冲区策略：

* 两者均为 0（默认）：**跟随窗口模式**。窗口与帧缓冲按平台原生像素比联动（窗口坐标 → backing 像素；macOS Retina 为 2 倍，无缩放语义的平台为 1:1），`je_io_framebuffer_size_update_request` 会按平台像素比换算并调整窗口，设置窗口尺寸也会同步改变帧缓冲尺寸；
* 两者均大于 0：**固定分辨率模式**。屏幕缓冲区固定为该像素尺寸，不随窗口尺寸或 DPI 改变；整个画面（世界、UI、ImGui）渲染到内部固定尺寸屏幕目标后，以后端线性采样拉伸铺满窗口呈递；窗口缩放只重建呈递表面。`je_io_framebuffer_size_update_request` 将更新固定分辨率并按像素比调整窗口；`je_io_window_size_update_request` 只改窗口尺寸；
* 仅其中一个为 0 为非法配置，图形线程启动时 `logfatal`。

### 内置的三条渲染管线

引擎内置三个渲染系统，以类型名注册，像其他系统一样添加到世界中即可工作：

| 系统类型名 | 职责 |
| --- | --- |
| `Graphic::UnlitGraphicPipelineSystem` | 无光照的前向渲染，绘制世界空间中的实体；编辑器新建世界时默认装入 |
| `Graphic::DeferLight2DGraphicPipelineSystem` | 2D 延迟光照：在相同的实体集合上增加 2D 光源、阴影与摄像机后处理合成（见[光照](light.md)） |
| `Graphic::UserInterfaceGraphicPipelineSystem` | 绘制 UI 元素（四边形背景与逐字文本，见 [UI](ui.md)） |

Unlit 与 DeferLight2D 用完全相同的切片收集世界空间实体，**一个世界通常只装其中之一**，否则同一批实体会被绘制两次；UI 管线只处理带 UI 元素组件的实体，与前两者负责的实体互不重叠。

### 实体参与渲染需要哪些组件

世界空间管线（Unlit / DeferLight2D）按下表收集待渲染实体：

| 组件 | 要求 | 作用 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 实体的世界变换，提供模型矩阵（见[变换](transform.md)） |
| `Renderer::Shape` | 必须 | 网格（见[网格](mesh.md)）；未指定网格时使用引擎内置的单位四边形 |
| `Renderer::Shaders` | 必须 | 着色器列表（见[着色器](shader.md)）；列表为空时使用引擎默认着色器 |
| `Renderer::Textures2D` | 可选 | 按纹理通道绑定的 2D 纹理（见[纹理](texture.md)） |
| `Renderer::Textures2DArray` | 可选 | 按纹理通道绑定的纹理数组；`layer` 成员作为 `JE_ARRAY_LAYER` 传给着色器（缺省 0），精灵/行走图可用配置了 `[texture_array]` 切片参数的图片，[瓦片地图](tilemap.md)分片用它绑定图集 |
| `Renderer::UVTransform` | 可选 | UV 平铺 `tiling` / 偏移 `offset`（作为 `JE_UV_TILING` / `JE_UV_OFFSET` 传给着色器；缺省不平铺不偏移，见[纹理](texture.md)） |
| `Renderer::Rendqueue` | 可选 | 渲染队列 `rend_queue`，决定绘制顺序；缺省视为 0 |
| `Renderer::Color` | 可选 | 颜色 `color`，作为着色器中的 `JE_COLOR`；缺省为不透明白色 |

带光源组件（`Light2D::Point` / `Parallel` / `Range`）或 UI 元素组件（`UserInterface::Element`）的实体会被**排除**：光源由 2D 光照管线的光照 pass 处理，UI 元素由 UI 管线处理。

也就是说，实体只要同时具备 `Translation`、`Shape`、`Shaders` 就会被收集并渲染，即使 `Shape` 与 `Shaders` 的内容是空的。两种常见的“兜底”画面：

* **在黑色与品红之间快速往复变化的色块**——着色器列表为空，使用了引擎默认着色器；
* **品红与深灰相间的 2×2 棋盘格**——着色器采样纹理通道 0，但实体没有在通道 0 绑定纹理，采样到了引擎的兜底纹理。

### 着色器、纹理通道与颜色

* `Shaders` 是一个列表：实体的网格会按列表顺序，用每个着色器**各绘制一次**（多遍绘制）。
* 纹理按*纹理通道*（pass id）绑定，通道号对应着色器中声明的纹理槽位——例如内置 `Unlit.shader` 把主纹理 `Main` 声明在通道 0。绘制前引擎先在通道 0 绑定兜底纹理，再绑定实体自己的纹理，实体绑在通道 0 的纹理会覆盖兜底纹理；`Textures2DArray` 在 `Textures2D` 之后绑定，同一通道上后者覆盖前者。
* `UVTransform` 的 `tiling` / `offset` 作为 `JE_UV_TILING` / `JE_UV_OFFSET` 传给着色器（独立于纹理通道组件，同时作用于 2D 纹理与纹理数组）；`Textures2DArray` 的 `layer` 作为 `JE_ARRAY_LAYER` 传入（缺省 0）；`Color` 转换到线性空间后作为 `JE_COLOR` 传入。内置 `Unlit.shader` 输出 `JE_COLOR × 纹理颜色`，因此 `Color` 可以直接给实体染色。
* 引擎**没有独立的材质概念**：深度测试、深度写入、混合方式、面剔除等状态都由着色器声明。例如内置 `UnlitBlend.shader` 声明 `BLEND (ADD, SRC_ALPHA, ONE_MINUS_SRC_ALPHA)` 并关闭深度写入，用于半透明物体。

⚠️ 注意 `Shaders::set_uniform` 修改的是**着色器资源本身**的 uniform 值，不是实体私有的副本。多个实体引用同一个着色器实例时——把同一个已加载的着色器放进多个实体的列表，或声明了 `SHARED (true)` 的着色器在加载时带上宇宙（Woolang）/ 图形上下文（C++）而按路径复用同一实例——修改对它们全部生效。

### 渲染顺序：Rendqueue

渲染顺序由 `Renderer::Rendqueue` 的 `rend_queue` 决定，分两个层面：

* **同一摄像机内**：待渲染实体按 `rend_queue` 升序排序后依次绘制。排序是稳定的，队列值相同的实体之间保持切片的收集顺序——它取决于实体在内部存储中的排列，**不应依赖**；
* **摄像机之间**：摄像机实体自身的 `Rendqueue` 决定该摄像机画面的绘制先后，同样是升序（见[摄像机](camera.md)）。

引擎**不会**按实体与摄像机的距离排序。半透明物体通常使用关闭深度写入的混合着色器，需要画在不透明物体之后时，应显式给它更大的 `rend_queue`。

### 渲染发生在一帧的什么时候

渲染系统的更新函数是 `GraphicUpdate`，它在系统更新的**最后一个阶段**执行（见[世界·系统更新的八个阶段](world.md#系统更新的八个阶段)），此时本帧的脚本逻辑、变换结算、物理模拟都已完成：颜色、纹理、渲染队列等渲染组件在任何脚本阶段的修改，都会体现在当帧画面中。

⚠️ 注意 变换结算在 UPDATE 之后、LATE_UPDATE 之前：在 LATE_UPDATE 中修改 `LocalPosition` 等局部变换组件，要到下一帧才会结算进 `Translation` 并反映到画面上（见[变换](transform.md)）。

渲染系统在这一阶段只是*录制*绘制命令；命令在[帧](frame.md)的提交任务阶段交给图形线程执行，宇宙会等这一帧的绘制完成后才进入下一帧。

### 自定义绘制

内置管线之外，也可以直接录制绘制命令：从图形宿主申请*渲染分支*，每帧以一个优先级开始新的一帧，再从分支申请指向屏幕或[帧缓冲](framebuffer.md)的*命令缓冲*，在其中绑定着色器、纹理并绘制。编辑器的 Gizmo 就是这样绘制的（使用 1000000 的优先级，保证总在最后绘制）。Woolang 侧对应 `je::graphic` 中的 `graphic_uhost` / `render_branch` / `command_buffer`；C++ 侧可以继承 `jeecs::graphic::BasePipelineInterface` 编写自己的渲染系统。

### API 速览

#### Woolang（`je::graphic` / `je::ecs` / `je::towoo`）

| 接口 | 说明 |
| --- | --- |
| `graphic::shader::load(univ, path)` / `graphic::texture2d::load(univ, path)` | 加载着色器 / 2D 纹理，返回 `option` |
| `graphic::vertex::load(univ, path)` / `graphic::vertex::create(...)` | 加载或程序化创建网格 |
| `entity->set_shaders(shaders)` / `get_shaders()` | 设置 / 读取实体的着色器列表 |
| `entity->bind_texture(pass, tex)` / `get_textures()` | 绑定纹理到通道（`tex` 为 `none` 时解除）/ 读取“通道→纹理”映射 |
| `entity->set_shape(vertex)` / `get_shape()` | 设置网格（`none` 时回退默认四边形）/ 读取网格 |
| `Renderer::Shaders::set_shaders / get_shaders / set_uniform` | towoo 组件实例上的着色器操作 |
| `Renderer::Textures2D::bind_texture / get_texture`、`Renderer::Shape::set_vertex / get_vertex` | towoo 组件实例上的纹理与网格操作 |
| `rend_queue`、`color`、`tiling`、`offset` | `Rendqueue` / `Color` / `UVTransform` 的反射成员，经 `->get` / `->set` 读写 |

⚠️ 注意 实体级接口（`entity->set_shaders` 等）作用于实体上**已生效**的组件：实体没有对应组件时调用被静默忽略，同一帧刚添加、尚未生效的组件也一样。需要在添加组件的当帧设置内容时，应改用 `entity->towoo::add_component:<T>()` 返回的组件实例上的接口（编辑器切换 2D 光照模式时即如此处理）。

在 towoo 系统中修改渲染相关组件：

```woolang
UPDATE!
{
    // 带 Shaders 与 UVTransform 的实体；Color 可有可无（类型后缀 ?）
    system! retint(
        shaders: Renderer::Shaders,
        uv: Renderer::UVTransform,
        tint: Renderer::Color?,
    )
    {
        shaders->set_uniform("u_strength", 0.5);    // 写入该实体的每个着色器
        uv.tiling->set((2., 2.) as vec2);            // UV 平铺两次
        match (tint)
        {
            value(c)? c.color->set((1., 0.5, 0.5, 1.) as color);
            none?;
        }
    }
}
```

#### C++（`jeecs::Renderer`，头文件 `jeecs/components.hpp`；资源封装见 `jeecs/graphic.hpp`）

| 成员 / 方法 | 说明 |
| --- | --- |
| `Shape::vertex` | `optional<resource<graphic::vertex>>`，`reset()` 后回退默认四边形 |
| `Shaders::shaders` / `Shaders::set_uniform(name, val)` | 着色器列表 / 向列表中每个着色器写入 uniform |
| `Textures2D::bind_texture(pass, tex)` / `remove_texture(pass)` / `get_texture(pass)` | 纹理通道的绑定、解除与查询 |
| `UVTransform::tiling` / `offset`、`Rendqueue::rend_queue`、`Color::color` | UV 平铺与偏移、渲染队列、颜色 |
| `graphic::shader::load(context, path)` / `graphic::texture2d::load(context, path)` | 加载资源，返回 `std::optional<basic::resource<...>>`；`context` 可为 `nullptr` |

```cpp
using namespace jeecs;
using namespace jeecs::slice_requirement;

struct BlendSystem : public game_system
{
    basic::resource<graphic::shader> m_blend =
        graphic::shader::load(nullptr, "!/builtin/shader/UnlitBlend.shader").value();

    BlendSystem(game_world w) : game_system(w) {}

    void Update()
    {
        for (auto&& [shaders, uv, rendqueue] : query<view typesof(
            Renderer::Shaders&, Renderer::UVTransform&, Renderer::Rendqueue*)>())
        {
            if (shaders.shaders.empty())
                shaders.shaders.push_back(m_blend);   // 半透明混合着色器
            uv.tiling = math::vec2(2.f, 2.f);
            if (rendqueue != nullptr)
                rendqueue->rend_queue = 100;          // 画在不透明物体之后
        }
    }
};
```

### 相关术语

参见[术语表](README.md)：

* [摄像机](camera.md)——渲染系统为每个摄像机渲染一次全部待渲染实体；
* [帧缓冲](framebuffer.md)——摄像机除屏幕外的另一种渲染目标；
* [着色器](shader.md)、[纹理](texture.md)、[网格](mesh.md)——待渲染实体引用的图形资源；
* [系统](system.md)、[切片](slice.md)——渲染系统的本质与它定位实体的方式；
* [帧](frame.md)、[世界](world.md)——渲染在一帧中的执行时机；
* [UI](ui.md)、[光照](light.md)——另外两条内置管线负责的内容。

---

## 第二部分 · 底层实现

> 本部分面向引擎维护者。帧结构与渲染管线的接入框架是 SRP（脚本化渲染管线）：系统本体在 `src/jeecs_core_graphic_srp_system.{hpp,cpp}`，注册表、瞬态目标池与绘制支撑在 `src/jeecs_srp_{registry,resource,draw}.cpp`，接口在 `include/jeecs/srp.hpp`（逐项说明见 `doc/capi/srp/`）。三条内置管线（Unlit / DeferLight2D / UI）已随 `3dac6d96` 移除，将基于 SRP 重写；下文对它们的描述保留作重写时的参考。图形宿主与渲染分支见 `src/jeecs_graphic_host.cpp`，命令缓冲见 `src/jeecs_graphic_cmd.cpp`，图形线程与资源生命周期见 `src/jeecs_graphic_api_basic.cpp`，后端虚表、C API 与 C++ 封装见 `include/jeecs/graphic.hpp`。

### 分层：管线、渲染 API、中间层与图形实现

渲染相关的代码按职责分层，目的是最大程度地把**平台相关的部分**、**通用的部分**与**留给开发人员自定义的部分**拆开：

```
渲染管线（GraphicSystem）              游戏绘制的编排（开发人员可替换、可追加）
  │  经渲染 API（v2）录制               各管线并行工作
  ▼
绘制命令列表 je_gl_command_buffer_t    可并行录制，只写 CPU 内存；在图形线程按分支优先级提交
  │  提交时逐条分发给虚表
  ▼
图形中间层                             图形实现的代理：驱动帧流程、管理资源生命周期
  │  je_gl_graphic_api_t               把不同图形库封装为统一的绘制接口
  ▼
图形实现（后端）                        平台相关：DX11 / OpenGL / Vulkan / Metal / none / 自定义
```

| 层 | 代码位置 | 负责 |
| --- | --- | --- |
| 渲染管线（GraphicSystem） | SRP：`src/jeecs_core_graphic_srp_system.*`、`src/jeecs_srp_*.cpp`（`je_srp_*`）；渲染管线经"管线 + pass"接入；自定义绘制：Woolang 的 `render_branch` / `command_buffer`、C++ 的 `BasePipelineInterface` | 绘制编排：SRP 决定帧的结构、相机与目标，各管线以切片决定画什么、画到哪里 |
| 渲染 API（Render API v2） | `src/jeecs_graphic_cmd.cpp`、`src/jeecs_graphic_host.cpp`，即 `je_graphic_cmd_*` / `je_graphic_branch_*` / `je_graphic_uhost_*` | 绘制命令列表的录制与提交接口 |
| 图形中间层 | `src/jeecs_graphic_api_basic.cpp` | 图形线程与帧流程（`je_graphic_sync_update`）、资源生命周期；经虚表驱动图形实现 |
| 图形实现（后端） | `src/jeecs_graphic_api_impl_*.cpp` 与对应的 ImGui 后端；自定义后端经 `je_graphic_host_api_set` 接入 | 填写 `je_gl_graphic_api_t`，把统一的绘制接口落到具体图形库 |

渲染 API 与中间层是通用部分，不含任何图形库代码：其中的平台条件编译只用于在已编译的后端之间做选择。各层**只经接口、只向下调用**——管线只经渲染 API，中间层只经虚表，虚表只在命令提交与帧流程两处被调用。图形库实现不染指任何更上层的机制：一旦实现层开始调用流程代码，虚表的封装就失去了意义。界限分明是整个渲染设计的保证。

### 层间边界规则

新增渲染相关功能时，先判断它属于**流程**还是**实现**：流程决定一件事何时做、按什么顺序做；实现决定具体怎么做。

1. **流程归中间层，实现归图形实现。** 一项机制要么整体是流程——写在中间层，由中间层的帧流程调用，图形实现至多在虚表上提供一个原语；要么整体是实现——完全写在图形实现里。不允许写在中间层、却由图形实现负责调用。
2. **流程缺少时序点时，调整虚表边界。** 若某项机制必须落在图形实现某个钩子的中间（例如本帧绘制收尾之后、呈递之前），应把该钩子拆成两个，由中间层在两者之间执行这项机制。判断依据：图形实现在其中只贡献一个时间点，这个时间点就应当成为钩子的边界。
3. **图形实现向上调用，仅限虚表契约中写明的服务。** 现有两类，都写在 `je_gl_graphic_api_t` 的钩子注释里：资源准备函数（`prepare_*_resource`，供 `framebuffer_init` 等钩子落实资源的惰性初始化），以及 GUI 两阶段协议的 `je_gui_backend_logic_update` / `je_gui_backend_render_update`（它们需要图形实现内部才有的平台 NewFrame 与绘制回调，Debug 构建会校验调用阶段，见 [GUI](gui.md)）。

⚠️ 注意 反面形态：某项机制需要一个落在钩子内部的时序点，却没有调整虚表，而是让每个图形实现在钩子里回调中间层的函数。这等于把流程的时序点交给实现层保管——机制能否发生取决于各个后端是否记得回调，漏掉时不会报错，只是静默不生效；实现层与代理层也随之混在一起。

### 管线系统的结构

```
game_system
 └─ graphic::BasePipelineInterface            持有图形宿主（uhost），管理本系统的渲染分支
     └─ Graphic::ScriptableRenderPipelineSystem   SRP：帧结构、相机处理、瞬态目标池、绘制支撑
         └─ 注册的渲染管线（数据，不是类）          一个相机切片 + 一组 pass（按事件注入）
```

SRP 在 `src/jeecs_core_systems_and_components.cpp` 中以 `Graphic::ScriptableRenderPipelineSystem` 类型名注册，只实现 `GraphicUpdate`，因此只在 `m_graphic_update` 阶段工作。每个世界至多一个实例；`BasePipelineInterface::OnDisable` 释放本系统持有的全部渲染分支，这就是世界停用后其画面消失的原因。渲染管线不再以系统类的形式存在，而是经 `je_srp_pipeline_register` 注册到 SRP：管线声明自己的相机切片，pass 按 `je_srp_pass_event_t` 注入帧结构（见 [doc/capi/srp](../capi/srp/)）。

### 一帧的工作流（SRP）

`ScriptableRenderPipelineSystem::GraphicUpdate` 依次执行：

1. 落地注册表变更：其他线程的注册 / 解除 / 开关在此生效，`on_release` 在锁外调用；
2. `branch_allocate_begin()` 重置分支分配计数，读取屏幕画面逻辑尺寸与屏幕缓冲区像素尺寸，生成帧事实（`je_srp_frame_data_t`）；
3. `FRAME_PRE`：对各管线按注册顺序执行——相机矩阵更新之前，改组件、准备帧级资源；
4. `collect_cameras()`：一次切片迭代更新全部摄像机的视图 / 投影矩阵与视锥平面，解析目标，按 `rend_queue` 稳定排序（见[摄像机](camera.md)）；
5. 各管线按注册顺序处理自己的相机：迭代管线的相机切片确定归属，对每个相机依次 `CAMERA_SETUP`（渲染设置，无命令缓冲；`skip` 可跳过）→ 首次渲染时上传相机 UBO 并 `allocate_branch(rend_queue)` → `CAMERA_CULL` → `CAMERA_PRE_RENDER` → `CAMERA_RENDER` → `CAMERA_POST_RENDER` → `CAMERA_AFTER_RENDER`；
6. `FRAME_POST`：全部相机之后的帧级绘制（动态顶点封口、屏幕空间叠加），落在单独的帧分支上；
7. `branch_allocate_end()` 回收本帧未用到的分支，归还瞬态目标租约并回收闲置目标，再次落地回调内发起的变更。

管线只做“画什么”：pass 迭代自己的切片、用自己的组件集合构建绘制列表，经 `je_srp_camera_pass_begin` / `je_srp_frame_pass_begin` 取命令缓冲，用 `je_srp_mesh_draw` / `je_srp_fullscreen_draw` 等与组件无关的封装录制绘制。

### 旧 Unlit 管线的工作流（已移除，供重写参考）

`UnlitGraphicPipelineSystem::GraphicUpdate` 依次执行：

1. `begin_frame()`：读取屏幕画面逻辑尺寸与屏幕缓冲区像素尺寸，`branch_allocate_begin()` 重置分支分配计数，并由 `update_camera_matrices()` 更新全部摄像机的视图 / 投影矩阵与视锥平面（现由 SRP 的 `collect_cameras` 承担）；
2. `collect_cameras()`：查询所有带 `Camera::Projection` 的实体，每个摄像机 `allocate_branch(rend_queue)` 取得一个渲染分支（优先级即摄像机的 `rend_queue`），再按 `rend_queue` 稳定排序；
3. 按第一部分的切片收集待渲染实体（`world_renderer_arch`，可选组件为空指针），`sort_by_rend_queue` 稳定排序；
4. `end_frame()`：`branch_allocate_end()` 回收本帧未用到的分支；
5. `DrawFrame()`：逐摄像机解析目标（`RendToFramebuffer` 存在但未设置帧缓冲时**本帧跳过该摄像机**；屏幕目标携带目标像素尺寸、画面逻辑尺寸与像素比，现为 SRP 的相机事实）、把 V / P / VP 与着色器时间作为本帧完整 UBO 内容录制进更新命令缓冲，然后开启摄像机 pass（现为 `je_srp_camera_pass_begin`）——申请命令缓冲（视口 = `Viewport` 归一化矩形 × 目标像素尺寸）、有 `Clear` 时清颜色附件 0、把深度清为 1.0、绑定摄像机的 uniform 缓冲——最后 `draw_world_renderers`。

`draw_world_renderers` 对每个实体：摄像机带 `FrustumCulling` 时先做包围球剔除；计算 `MV = V × M`、`MVP = VP × M`（M 取 `Translation::object2world`）；`bind_entity_textures` 按“通道 0 兜底纹理 → `Textures2D` → `Textures2DArray`”的顺序绑定，`pass_uniforms_t` 的 `tiling` / `offset` 取自实体的 `UVTransform` 组件（缺省 `(1,1)` / `(0,0)`），`array_layer` 取自实体的 `Textures2DArray` 组件（缺省 0）；`draw_shader_passes` 遍历着色器列表（空列表换成默认着色器列表），为每个着色器绑定 pipeline 与顶点，只为着色器**实际声明**的内置 uniform 赋值（`JE_CHECK_NEED_AND_SET_UNIFORM`），然后 `draw_indexed`。

pipeline 按 **(着色器, 拓扑)** 缓存：固定功能状态取自着色器（`je_graphic_pipeline_state_from_shader`），拓扑取自网格类型（线带 / 三角形 / 三角形带）；SRP 提供同一套缓存（`je_srp_gl_pipeline_get`，SRP 析构时统一关闭），旧实现缓存在 `m_pipeline_cache`。

### DeferLight2D 与 UI 的差异（已移除，供重写参考）

* **DeferLight2D**：摄像机查询额外要求 `Translation`，并读取 `Light2D::CameraPostPass`、`Shaders`、`Textures2D`、`UVTransform` 与 `Color`。带 `CameraPostPass` 的摄像机走延迟路径（合成 pass 直接使用摄像机的 `Shaders`，因此这类摄像机必须同时挂 `Renderer::Shaders`）：尺寸变化时重建 G-buffer（漫反射、自发光、视空间坐标、视空间法线四个颜色附件 + 深度）与按 `light_rend_ratio` 缩放的光照缓冲；每帧先把各光源的阴影画进其 `ShadowBuffer`，再把场景画进 G-buffer、把光照画进光照缓冲，最后用摄像机自身的 `Shaders` 以全屏四边形合成到摄像机的渲染目标。不带 `CameraPostPass` 的摄像机与 Unlit 一样直接绘制。
* **UI**：收集带 `UserInterface::Element`、`WorldLayout`、`Shaders` 且带 `Shape` 或 `Text` 的实体；不做视锥剔除；元素按画面的逻辑尺寸布局后乘以目标像素比（`pixel_scale = 帧缓冲像素尺寸 / 画面逻辑尺寸`）得到渲染像素矩形，投影为单位矩阵、视图矩阵把目标像素坐标映射到 NDC；逐摄像机更新 `MouseOn` 命中状态；文本按参考像素密度（屏幕当前像素比）光栅化，并按（字形图集页, 着色器）合批写入动态顶点缓冲。

### 录制与提交：图形宿主、渲染分支、命令缓冲

* **图形宿主**（`je_graphic_uhost_t`）：每个宇宙至多一个，在首次经 `je_graphic_uhost_get_or_create_for_universe` 请求时惰性创建（管线系统在 `BasePipelineInterface` 构造时请求）。它启动图形线程（后端的 `interface_startup` 负责创建窗口；未提供配置时为 640×480 窗口、可缩放、垂直同步、MSAA×4、跟随窗口模式的屏幕缓冲区），并在宇宙上注册一个提交任务（after call-once job）；宇宙退出时经退出回调释放。
* **渲染分支**（`je_render_branch_t`）：一组命令缓冲 + 一个优先级。`new_frame(priority)` 清空本帧计数并设置优先级；申请绘制命令缓冲时复用池中实例，`reset` 后立即以目标（空指针 = 屏幕）和视口 `begin_pass`；申请更新命令缓冲（`je_graphic_branch_new_update_command`）时只 `reset`、不开启 pass。`BRANCH_CHAIN_POOL_SIZE = 2`：双缓冲——下一帧逻辑录制写入链时，图形线程仍在提交上一帧的读取链；链缓冲的翻转由 `je_graphic_update` 在上一帧渲染完毕、发出本帧请求前调用回调完成。
* **命令缓冲**（`je_gl_command_buffer_t`）：录制可在任意线程进行，只写 CPU 内存（命令流 + uniform 区 + 资源更新数据区），并**持有所有被引用资源的引用**直到 `reset` / `close`；提交只在图形线程进行，按需初始化资源、落实资源更新，再把命令流分发给后端虚表。

```
常规任务（第 2 步）  各管线的 GraphicUpdate：收集、排序、录制命令缓冲
提交任务（第 3 步）  uhost 的提交任务调用 je_graphic_update(JE_GL_WAIT_LAST_FRAME_AND_GUI_LOGIC_END)，
                     等待上一帧结束、翻转链缓冲、请求本帧，阻塞到本帧 GUI 逻辑阶段完成
图形线程（逻辑阶段）  frame_logic：轮询事件 + 后端 ImGui NewFrame + je_gui_backend_logic_update
                     （构建 GUI 绘制数据，可返回 SKIP / STOP）→ 释放 GUI 逻辑门
图形线程（渲染阶段）  frame_render_begin（获取后备缓冲/交换链、开始命令录制）
                     → 帧任务 _frame_rend_impl（提交命令缓冲）
                     → frame_render_end（绘制 GUI，完成本帧绘制，可返回 STOP）
                     → 屏幕回读（有待处理的屏幕回读时，经 framebuffer_readback_begin 截取）
                     → frame_present（呈递本帧，可返回 STOP）
```

逻辑帧此后立即进入下一帧世界逻辑，与图形线程的渲染阶段（含 Present/swap 等待）并行；GUI 逻辑阶段与世界逻辑严格串行。

`_frame_rend_impl` 在正常帧先按帧缓冲像素尺寸把屏幕目标清为 (0,0,0,0)、深度清为 1.0（固定分辨率模式下该屏幕目标是后端内部的固定尺寸离屏目标，呈递时缩放铺满窗口），再把宇宙内**所有**分支（跨世界、跨管线）按优先级升序稳定排序，依次提交各分支的命令缓冲。资源更新链以最低优先级（`INT32_MIN`）申请，因此先于所有绘制链提交。后端请求跳过本帧（如窗口最小化）时默认跳过全部绘制，但**更新命令缓冲仍会被提交**（资源更新不丢失）；`je_graphic_uhost_set_skip_behavior(host, false)` 可改为只跳过以屏幕为目标的命令缓冲。

渲染阶段与下一帧世界更新并行，资源的有效期不依赖呈现时序，而由引用计数保证（命令缓冲持有被引用资源的引用，引用计数归零后排队、由图形线程关闭），见[世界](world.md#宇宙主循环中的一帧)。在 jedriver 中，图形线程就是主线程（`game_engine_context::loop()` → `graphic_syncer_host::loop()`），宇宙循环运行在自己的线程上。

⚠️ 注意 同优先级分支的先后不作保证：全局分支表的初始顺序是分配顺序，而同一阶段的多个管线系统并行执行，分配顺序本身就不确定。每条管线都会遍历本世界的**全部**摄像机、各自按 `Clear` 清色，同一摄像机被多条管线使用时，这些分支的优先级相同，彼此先后同样不确定。

### 图形 API 抽象层与后端

渲染系统与命令缓冲都不直接调用具体图形 API，而是经由后端虚表 `je_gl_graphic_api_t`：

| 分组 | 成员 |
| --- | --- |
| 生命周期 | `interface_startup` / `interface_shutdown_before_resource_release` / `interface_shutdown` |
| 帧 | `frame_logic` / `frame_render_begin` / `frame_render_end` / `frame_present` |
| 资源 | 着色器 / 纹理 / 顶点的 `*_create_blob` / `*_close_blob`；各类资源（含帧缓冲、uniform 缓冲）的 `*_init` / `*_close`；纹理区段上传 `texture_*_upload`；顶点/UBO 的本帧内容 `vertex_update` / `ubuffer_update` |
| 渲染 | `pipeline_*`、`sampler_*`、`begin_pass` / `clear_color` / `clear_depth` / `end_pass`、`bind_*`、`draw` / `draw_indexed`、`commit_begin` / `commit_end` |

`frame_render_end` 与 `frame_present` 之间的时隙属于中间层：后备缓冲区只在本帧绘制完毕、呈递之前有效，屏幕回读（`je_graphic_screen_readback_request`）就在这里由中间层经 `framebuffer_readback_begin` 截取，图形实现不掌握它的时机。这是[层间边界规则](#层间边界规则)中“调整虚表边界”的一个实例。

资源在首次被使用时由图形线程惰性初始化（从创建期快照上传），引用计数归零后排队，由图形线程在适当时机关闭。创建之后的修改不再走 CPU 缓冲 + 懒上传：顶点/UBO 的更新随命令缓冲按帧落实，纹理区段上传是稀有的持久操作。图形线程上下文 `je_gl_context_t` 持有配置、虚表指针与后端实现上下文；窗口由 `jeecs_graphic_api_interface.hpp` 中的 `basic_interface` 抽象，桌面平台用 GLFW、Android 用 EGL 实现。

| 后端 | 实现文件（`src/`） | ImGui 后端（`src/`） |
| --- | --- | --- |
| 无图形输出 | `jeecs_graphic_api_impl_none.cpp` | `jeecs_graphic_imgui_backend_none.cpp` |
| OpenGL 3.3 / OpenGLES 3.0 / WebGL 2.0 | `jeecs_graphic_api_impl_opengl3.cpp`（三者共用） | `jeecs_graphic_imgui_backend_opengl3.cpp` |
| DirectX 11 | `jeecs_graphic_api_impl_dx11.cpp` | `jeecs_graphic_imgui_backend_dx11.cpp` |
| Vulkan 1.2 | `jeecs_graphic_api_impl_vk120.cpp` | `jeecs_graphic_imgui_backend_vk120.cpp` |
| Metal | `jeecs_graphic_api_impl_metal.cpp` | `jeecs_graphic_imgui_backend_metal.cpp` |

* **编译期**：CMake 选项 `JE4_ENABLE_{DX11,OPENGL330,OPENGLES300,WEBGL20,VULKAN120,METAL}_GAPI`。OpenGL 3.3、OpenGLES 3.0、WebGL 2.0 三者互斥（ImGui 无法同时链接两套 GL 后端，CMake 配置阶段直接报错）；DX11、Vulkan、Metal 可与它们自由组合。
* **运行期**：命令行参数 `-gapi dx11|gl3|vk120|metal|none` 选择已编译的后端；未指定时按 DX11 → Metal → Vulkan → OpenGL 系 → none 的顺序取第一个已启用者。
* **新增后端** = 一个填写 `je_gl_graphic_api_t` 的 `jeecs_graphic_api_impl_*.cpp` + 一个对应的 ImGui 后端文件。

### 关键源码位置

| 内容 | 位置 |
| --- | --- |
| Renderer 组件定义 | `include/jeecs/components.hpp`（`Renderer` 命名空间） |
| SRP：帧结构、相机、瞬态目标池、绘制支撑 | `src/jeecs_core_graphic_srp_system.{hpp,cpp}`、`src/jeecs_srp_{registry,resource,draw}.cpp`；接口 `include/jeecs/srp.hpp`（逐项说明见 `doc/capi/srp/`） |
| Unlit / DeferLight2D / UI 管线 | 已随 `3dac6d96` 移除（`src/jeecs_core_graphic_{unlit,defer_light2d,ui}_system.cpp`），待基于 SRP 重写 |
| 管线系统注册 | `src/jeecs_core_systems_and_components.cpp` |
| 图形宿主、渲染分支 | `src/jeecs_graphic_host.cpp` |
| 命令缓冲录制与提交 | `src/jeecs_graphic_cmd.cpp`（设计说明见 [render_api_v2.md](../capi/graphic/render_api_v2.md)） |
| 图形线程、资源生命周期、后端选择 | `src/jeecs_graphic_api_basic.cpp` |
| 后端虚表、C API、C++ 封装 | `include/jeecs/graphic.hpp`（逐项函数说明见 `doc/capi/graphic/`） |
| Woolang 封装 | `je/graphic.wo`、`je/ecs.wo`（实体级接口）、`je/towoo/towoo.wo`（组件实例接口） |
| 内置着色器与兜底着色器 | `builtin/shader/`、`builtin/shader/internal/builtin_default.shader` |
| 自定义绘制的实践参考 | `builtin/editor/Editor/WorldEditorViewport/GizmoDrawing.wo` |
