# 纹理（Texture）

本文档是[术语表](README.md)中「纹理」一词的详细说明，内容分为两个层级：

* **第一部分·功能说明**——面向使用引擎开发游戏的开发者，描述纹理的种类、加载与创建、像素读写以及如何绑定到实体；
* **第二部分·底层实现**——面向引擎维护者，描述上述行为在引擎内部是如何实现的。

开发者只需阅读第一部分；想深入理解行为背后的机制时，再下潜到第二部分。

---

## 第一部分 · 功能说明

### 纹理是什么

纹理（Texture）是承载像素数据的图像*资源*。渲染时，[着色器](shader.md)按纹理坐标（UV）从纹理中*采样*颜色，把它贴到[网格](mesh.md)表面。纹理本身只是数据：它以什么过滤、寻址方式被采样，由着色器声明的采样器决定；它贴在哪个实体上，由实体的 `Renderer::Textures2D` 组件决定。

纹理是**引用计数的共享资源**：脚本中的纹理句柄、组件里的纹理引用各持有一份引用，最后一份引用释放时纹理才被销毁，对应的显存由图形线程在适当时机回收。

### 纹理的种类

| 种类 | Woolang 类型 | C++ 类型 | 说明 |
| --- | --- | --- | --- |
| 2D 纹理 | `texture2d` | `graphic::texture2d` | 最常用的贴图；从图片文件按原样加载 |
| 纹理数组 | `texture_array` | `graphic::texture_array` | 多张同尺寸 2D 图层打包为一个资源，按层号采样；可把配置了切片参数的图片加载为数组，也用于瓦片地图图集 |
| 3D 纹理 | `texture3d` | `graphic::texture3d` | 宽 × 高 × 深的体积纹素数据 |
| 立方体贴图 | `texture_cube` | `graphic::texture_cube` | 固定 6 个同尺寸的正方形面 |
| MSAA 纹理 | `texture_msaa` | `graphic::texture_msaa` | 多重采样纹理，只存在于 GPU 侧，不持有 CPU 像素 |

2D 纹理与纹理数组都可以从图片文件加载；3D、立方体与 MSAA 纹理只能程序化创建。Woolang 创建的各类纹理一律为 RGBA 格式。

### 加载与创建

#### 从图片文件加载

`texture2d::load(universe, path)` 从图片文件加载 2D 纹理，失败（文件不存在、无法解码、也没有可用缓存）时返回 `none`。路径遵循引擎的文件规则：`@/` 指向运行时目录（项目资源），`!/` 指向引擎可执行文件所在目录（内置资源位于 `!/builtin/`）。

* **图片会被预处理**：首次加载时图片被解码并写入*缓存* `<图片路径>.je4cache`，之后直接读取缓存；图片或其属性文件变化后缓存自动重建（见[缓存](cache.md)）。解码后的像素一律是 8 位 RGBA。
* **颜色空间**：图片默认按 sRGB 颜色贴图处理，采样时由硬件转换为线性值；法线图、遮罩等非颜色数据应在属性文件 `<图片路径>.je4texture`（TOML）中写 `color_space = "linear"`。
* **按路径共享**：传入宇宙（`option::value(universe)`）时，同一宇宙中**同一路径只会得到同一份纹理**——修改它的像素会影响所有使用者；传入 `option::none` 则每次得到独立的新实例。

#### 从图片文件加载纹理数组

图片的属性文件 `<图片路径>.je4texture` 除颜色空间外，还可以提供 **2D 数组切片配置**：

```toml
color_space = "srgb"

[texture_array]
columns = 3
rows = 4
```

`texture_array::load(universe, path)` 按这份配置把图片切片成纹理数组：

* **切片规则**：`columns` 与 `rows` 是正整数，分别表示列数与行数；图片宽度必须能被 `columns` 整除、高度必须能被 `rows` 整除，每格成为一层，层尺寸为 `宽度 / columns × 高度 / rows`。层号从**左上角**起按行优先（`layer = row * columns + column`）。不支持边距或非均匀网格。
* **失败条件**：属性文件无法解析、没有 `[texture_array]` 表、`columns`/`rows` 缺失或不是整数、非正数、不能整除图片尺寸时，`texture_array::load` 返回 `none`（并记录错误日志）。普通 `texture2d::load` 不受数组配置影响。
* **缓存与运行时**：切片配置随颜色空间与像素一起写入 `<图片路径>.je4cache`；导出的运行时只依赖缓存，不需要 `.je4texture`。修改属性文件后缓存与共享资源缓存都会失效，下次加载重新切片。
* **共享**：与 `texture2d::load` 一样，传入宇宙时同一路径按路径共享同一实例（同一路径的 2D 纹理与纹理数组分别缓存，互不影响）；传 `none` 每次得到新实例。
* **颜色与像素**：图层像素保持图片的 sRGB/线性颜色空间；数组纹理的 `m_width` / `m_height` 是**单格**尺寸，`m_layers` 是层数。

#### 程序化创建

`texture2d::create(w, h)` 创建一张 RGBA 纹理，内容未初始化；`texture2d::create_with_pixels(w, h, pixels)` 在创建时给定完整的 RGBA 像素（自底向上行序）。C++ 侧可以指定像素格式，例如单通道的 `JE_GL_TEXTURE_FORMAT_MONO`；带有 `FLOAT16`、`DEPTH`、`FRAMEBUF` 标志的格式不保留 CPU 像素（帧缓冲附件即属此类）。

程序化创建的纹理没有资源路径，`path()` 返回 `none`。

纹理内容分两类：

* **创建期内容**——创建时给定的像素快照，创建后**只读**；后端首次使用纹理时上传。图形线程重启（reboot）后按这份快照重建。
* **运行时修改**——只能通过命令缓冲的**持久区段上传**（`je_graphic_cmd_upload_texture_2d`）录制，提交后对后续帧持续可见。这是稀有路径（字形图集增页等）。

### 绑定到实体：纹理通道

实体通过 `Renderer::Textures2D` 组件持有纹理：组件内是若干 *纹理通道*（通道号 → 2D 纹理）。通道号与着色器中 `texture2d::uniform(通道号, 采样器)` 声明的通道一一对应。UV 平铺与偏移由独立的 `Renderer::UVTransform` 组件提供（见下文「UV 变换」）。

* Woolang：`entity::bind_texture(e, 通道, option::value(tex))` 绑定或替换，传 `option::none` 解绑；`entity::get_textures(e)` 取出已绑定的通道表。**这些接口只在实体已挂有 `Renderer::Textures2D` 时生效**，否则静默无效果；
* 渲染时，引擎先在通道 0 绑定一张**紫灰相间的 2×2 棋盘格默认纹理**，再按组件内容覆盖——着色器采样通道 0 却看到棋盘格，说明没有绑定纹理；
* 实体的所有着色器 pass 共用同一组纹理绑定（见[着色器](shader.md)与[渲染](render.md)）。

**名称提示**：组件与接口中的 “pass”（如 `m_pass_id`）指的是**纹理通道**，与着色器列表中的“绘制 pass”不是一回事；编辑器的材质面板统一称之为“纹理通道”。

纹理数组通过平行的 `Renderer::Textures2DArray` 组件绑定：组件内同样是若干「纹理通道 → `texture_array`」的列表。着色器侧用 `texture2darray::uniform(通道号, 采样器)` 声明采样器，再用 `tex2darray(tex, vec3(u, v, layer))` 采样指定层；同一通道上数组纹理在 `Textures2D` 之后绑定，会覆盖 2D 纹理。

* Woolang：`entity::bind_texture_array(e, 通道, option::value(tex))` / `entity::get_texture_arrays(e)`，以及 towoo 组件方法 `Textures2DArray::bind_texture` / `get_texture`；只在实体已挂 `Renderer::Textures2DArray` 时生效。
* 编辑器：材质面板的「纹理数组」分区按着色器声明的 `texture2darray` 通道列出可绑定项，拖入配置了 `[texture_array]` 的图片即可绑定；场景/预设体保存时记录在 `texture_arrays` 表（通道 → 路径）。组件成员 `layer` 可在检视面板的 `Renderer::Textures2DArray` 组件中编辑，随组件成员数据保存。
* 层号由 `Renderer::Textures2DArray` 的反射成员 `layer`（int，缺省 0）提供，渲染时作为内置 uniform `JE_ARRAY_LAYER` 传给着色器；同一组件上的所有数组通道共用这个层号（`Forward2DArray` / `Forward2DNormalArray` 的反照率与法线数组按同一层采样）。内置的数组精灵预制着色器 `UnlitArray`、`UnlitBlendArray`、`Forward2DArray`、`Forward2DNormalArray` 都用 `tex2darray(..., vec3!(uv, JE_ARRAY_LAYER))` 采样，切换帧只需设置 `layer`（可由脚本或动画的组件成员轨道驱动）。自定义 `texture2darray` 着色器同样可以引用 `JE_ARRAY_LAYER`，也可以把层号编码为顶点属性（如瓦片地图分片使用 `uv.z`，不读 `layer`）。

### UV 变换：`Renderer::UVTransform`

`Renderer::UVTransform` 组件提供 `tiling`（默认 `(1, 1)`）与 `offset`（默认 `(0, 0)`）两个反射成员，渲染时作为 `JE_UV_TILING` / `JE_UV_OFFSET` 传给着色器（内置着色器通常用 `uvtrans(uv, JE_UV_TILING, JE_UV_OFFSET)`，即 `(uv + offset) * tiling`）。它与纹理通道组件无关，同时作用于 `Renderer::Textures2D` 与 `Renderer::Textures2DArray`；实体未挂该组件时按缺省值（不平铺、不偏移）处理。

* 编辑器材质面板的「纹理 → UV 变换」分区可编辑这两个成员；实体没有该组件时会提供添加按钮。它是可动画的普通反射组件，精灵表动画即驱动它的 `offset` 与 `tiling`（实体需挂有 `Renderer::UVTransform`，动画轨道才会生效）。
* 独立成组件后，仅绑定纹理、不需要平铺/偏移的实体可以不挂载它。

### 路径与场景保存

场景保存时，实体的纹理与纹理数组按路径分别记录在 `textures` / `texture_arrays` 表中，**没有路径的纹理不会被保存**；恢复时按路径重新加载（加载失败的通道保持原状，纹理数组需要图片仍有有效的 `[texture_array]` 切片配置）。

`texture2d::bind_path(tex, path)` 只改写纹理记录的路径：它不读写文件、不改动像素、也不登记进按路径共享的缓存。程序化生成的纹理绑定路径后即可被场景保存引用，但该路径必须指向真实存在的图片，否则重新加载场景时取不回这张纹理。

### API 速览

#### Woolang（`je::graphic`）

| 函数 | 说明 |
| --- | --- |
| `texture2d::load(universe, path)` | 从图片加载，失败返回 `none`；传入宇宙时按路径共享 |
| `texture2d::create(w, h)` | 创建 RGBA 纹理（内容未初始化） |
| `texture2d::create_with_pixels(w, h, pixels)` | 创建并给定 RGBA 像素（自底向上行序） |
| `texture2d::size(tex)` / `texture2d::path(tex)` | 宽高；资源路径（可能为 `none`） |
| `texture2d::bind_path(tex, path)` | 改写纹理记录的路径 |
| `command_buffer::upload_texture_2d(cmd, tex, x, y, w, h, pixels)` | 持久区段上传 |
| `texture3d::create` / `texture_cube::create` / `texture_msaa::create` | 创建其它种类纹理 |
| `texture_array::load(universe, path)` | 按 `<path>.je4texture` 的 `[texture_array]` 切片配置从图片加载纹理数组，失败返回 `none`；传入宇宙时按路径共享 |
| `texture_array::create(w, h, layers)` | 创建 RGBA 纹理数组（未初始化）；另有 `layers` / `size` / `path` |
| `entity::bind_texture(e, 通道, tex)` / `entity::get_textures(e)` | 实体 2D 纹理通道的绑定与查询 |
| `entity::bind_texture_array(e, 通道, tex)` / `entity::get_texture_arrays(e)` | 实体纹理数组通道的绑定与查询 |
| `Renderer::Textures2DArray` 的 `layer` | 纹理数组层号的反射成员（int，缺省 0），作为 `JE_ARRAY_LAYER` 传给着色器，经 `->get` / `->set` 读写 |
| `Renderer::UVTransform` 的 `tiling` / `offset` | UV 平铺与偏移的反射成员，经 `->get` / `->set` 读写 |

```woolang
import pkg::std;
import je;
import je::ecs;
import je::graphic;

using je;
using je::graphic;

func setup_texture(e: entity, univ: universe)
{
    match (texture2d::load(option::value(univ), "@/texture/player.png"))
    {
        value(tex)?
            e->bind_texture(0, option::value(tex)); // 实体须已挂 Renderer::Textures2D
        none?
            je::logerr("纹理加载失败");
    }
}
```

#### C++（`jeecs::graphic`，头文件 `jeecs/graphic.hpp`）

| 方法 | 说明 |
| --- | --- |
| `texture2d::load(context, path)` | 返回 `std::optional`；context 为 nullptr 时不参与按路径共享 |
| `texture2d::create(w, h, format)` | 指定像素格式创建 |
| `texture2d::create(w, h, format, pixels)` | 创建并给定初始像素（可传 `nullptr` 表示不创建快照） |
| `tex->upload(cmd, x, y, w, h, pixels)` | 持久区段上传 |
| `texture_array::load(context, path)` | 按属性文件切片配置从图片加载纹理数组，返回 `std::optional` |
| `texture3d` / `texture_array` / `texture_cube` / `texture_msaa` 的 `create(...)` | 其它种类，需显式给出格式 |
| `Renderer::Textures2D::bind_texture` / `remove_texture` / `get_texture` | 实体 2D 纹理通道（头文件 `jeecs/components.hpp`） |
| `Renderer::Textures2DArray::bind_texture` / `remove_texture` / `get_texture` | 实体纹理数组通道（头文件 `jeecs/components.hpp`） |
| `Renderer::UVTransform::tiling` / `offset` | UV 平铺与偏移 |

```cpp
using namespace jeecs;

auto tex = graphic::texture2d::load(nullptr, "@/texture/player.png");

basic::resource<graphic::texture2d> checker =
    graphic::texture2d::create(2, 2, JE_GL_TEXTURE_FORMAT_RGBA, checker_pixels);

if (auto* textures = entity.get_component<Renderer::Textures2D>())
    textures->bind_texture(0, checker);
```

### 相关术语

参见[术语表](README.md)：

* [着色器](shader.md)——声明纹理通道与采样器，决定纹理如何被采样；
* [网格](mesh.md)——提供纹理坐标（UV）；
* [渲染](render.md)——渲染系统为每个实体绑定纹理并绘制；
* [帧缓冲](framebuffer.md)——渲染目标的附件本身就是 2D 纹理；
* [缓存](cache.md)——图片纹理缓存 `.je4cache` 的生成与失效；
* [瓦片地图](tilemap.md)——纹理数组的主要使用者。

---

## 第二部分 · 底层实现

> 本部分面向引擎维护者。纹理数据结构与 C ABI 定义在 `include/jeecs/graphic.hpp`，创建与加载实现位于 `src/jeecs_graphic_api_basic.cpp`，Woolang 绑定见 `je/graphic.wo` 与 `src/jeecs_graphic_woolang_api.cpp`，图片缓存生成器为 `builtin/script/internal/cache/texture.wo`。

### 纹理数据结构与像素格式

五种纹理都继承公共前缀 `je_gl_texture_common_t`：资源句柄 `m_handle`（`static_assert` 保证位于偏移 0，以复用统一的资源生命周期管理）、类别标签 `m_kind`（`je_gl_texture_kind_t`，供 Woolang 包装层等类型被擦除的边界区分类别）、`m_initial_pixels`（创建期像素快照，只读）、`m_width` / `m_height`、`m_format`。派生类型各自追加 `m_depth`（3D）、`m_layers`（数组）、`m_samples`（MSAA）；立方体贴图按 6 × 宽 × 高排布，面序与图形 API 的 +X..−Z 一致。

`je_gl_texture_format_t` 的低 4 位是通道数，恰好等于每像素字节数（`MONO = 1`、`RGBA = 4`，掩码 `COLOR_DEPTH_MASK`）；其余位是标志：`FLOAT16`、`DEPTH`、`FRAMEBUF`、`SRGB`（采样时硬件解码 sRGB，存储不变，alpha 恒为线性）。前三者合称 `NON_PIXEL_FORMAT_MASK`，带有其一的纹理不持有 CPU 像素（`m_initial_pixels == nullptr`）；MSAA 纹理在创建时被强制加上 `FRAMEBUF`。各 `create` 接口把为 0 的尺寸按 1 处理，并只拷贝调用方给出的初始像素（不传时为 `nullptr`，GPU 侧未初始化）。

### 图片纹理的加载链路

`je_graphic_texture_2d_load(context, path)`：

1. context 非空时先查共享资源缓存（`_jegl_try_load_shared_resource`），命中则增加引用计数并返回同一实例；
2. 打开图片缓存：图片文件存在时调用 `graphic::open_or_create_image_texture_cache`——校验码是图片与 `.je4texture` 内容连续计算的 CRC64，缺失或失效时运行生成器脚本重建；图片不存在时直接读取现有缓存（导出的运行时只携带缓存，也避免 `@/icon.png` 这类可选探测刷出生成失败日志）；
3. 解析缓存文档的 `width` / `height` / `color_space` / `pixels`（RGBA8，自底向上，宽 × 高 × 4 字节）；缓存存在却无法解析视为损坏并记录错误，单纯缺失只记录 info；
4. 以 `RGBA` 格式建立纹理，颜色空间为 sRGB 时追加 `SRGB` 标志，最后经 `_jegl_try_update_shared_resource` 登记进共享缓存（若同一瞬间已有同路径资源登记，丢弃新建的实例，返回已缓存的那份）。

生成器 `texture.wo` 用 `pkg::image` 解码图片、用 `pkg::toml` 读取颜色空间与 `[texture_array]` 切片配置（存在 `array_columns` / `array_rows` 两个可选 INT32 字段），按 `je_cache_binary_*` 文档格式写出。编辑器的热重载走 `graphic::mark_shared_resources_outdated`：把该路径的各类资源（2D 与数组分别缓存）移出共享缓存并标记其 GPU blob 过时，之后的加载会重新读取，已加载的实例不受影响。

`je_graphic_texture_array_load(context, path)` 复用同一份图片缓存与共享资源缓存（缓存键按「路径 + 资源类别」区分，同一图片可同时作为 2D 纹理与纹理数组加载）：读取 `array_columns` / `array_rows`，校验两者为正整数且能整除图片宽高后，按左上角起的行优先格序在 CPU 侧把像素重排成 `层数 × 格宽 × 格高`（层内仍自底向上），再以 RGBA（按颜色空间追加 `SRGB`）格式建立 `TEXTURE_ARRAY` 纹理。缺少切片配置或配置非法时返回空并记录原因。

### 上传：创建期快照与持久区段上传

图形线程使用资源前检查其状态（`_jegl_check_resource_state`）：首次在该图形线程（或线程重启后的新版本）中使用为 NEED_INIT，调用后端的 `texture_*_create_blob` + `texture_*_init`，由后端把 `m_initial_pixels` 上传进 GPU（为 `nullptr` 时只做布局初始化）。资源与首个使用它的图形线程绑定，跨图形线程使用会报错。

创建之后的修改不再经过 `m_modified` 懒上传：`je_graphic_cmd_upload_texture_*` 把区段数据拷贝进命令缓冲，提交命令时调用后端的 `texture_*_upload` 钩子写入纹理自身的存储。后端负责与仍在执行的帧同步（Vulkan/Metal 会等待在飞帧，OpenGL/DX11 由驱动保证）——因此这是稀有路径。图形线程重启后，纹理按创建期快照重建；创建后增量上传的内容（如字形图集）由属主在检测到图形线程版本变化时重新录制。

### 资源与组件槽位

Woolang 的 `texture2d` 是包装 `basic::resource<graphic::texture2d>` 的 gchandle，后者是指向 RAII 包装 `resource_basic` 的共享指针，析构时调用 `je_graphic_texture_2d_close` 减少引用计数。所有 `resource<textureN>` 的布局一致，`woje_texture_kind_of` 借此按 2D 视图读出 `m_kind`：实体绑定（`woje_bind_texture_to_component`）据此拒绝非 2D 纹理，命令缓冲的 `bind_texture` 据此分派到 2D / 3D / 数组 / 立方体的绑定接口（MSAA 不受支持，会报错）。

`Renderer::Textures2D::textures` 是 `texture_with_passid` 的列表，每项持有一份纹理引用；`bind_texture` 替换同通道的项或追加新项。`Textures2D` 没有反射成员，纹理列表不走通用的成员编辑，编辑器材质面板因此经实体接口就地修改。UV 平铺/偏移位于独立的 `Renderer::UVTransform` 组件（反射成员 `tiling` / `offset`）。渲染时 `GraphicPipelineBase::bind_entity_textures` 依次绑定默认纹理（通道 0）、`Textures2D` 各项、`Textures2DArray` 各项；`tiling` / `offset` 由 `UVTransform` 组件读出（缺省 `(1,1)` / `(0,0)`），供 `JE_UV_TILING` / `JE_UV_OFFSET` 使用。`Renderer::Textures2DArray` 同理持有通道列表与反射成员 `layer`（缺省 0）：`draw_world_renderers` 把 `layer` 写入 `pass_uniforms_t::array_layer`，经 `JE_CHECK_NEED_AND_SET_UNIFORM` 作为 `JE_ARRAY_LAYER` 传给着色器。默认纹理由 `DefaultResources` 用初始像素创建：(0,0)、(1,1) 为 (1, 0.25, 1)，(0,1)、(1,0) 为 (0.25, 0.25, 0.25)。

### 关键源码位置

| 内容 | 位置 |
| --- | --- |
| 纹理结构、像素格式、C ABI 与行为注释 | `include/jeecs/graphic.hpp` |
| C++ 包装（`texture2d` / `texture3d` / `texture_array` / `texture_cube`） | 同上（`jeecs::graphic` 命名空间） |
| 创建、图片加载、共享缓存与资源状态机 | `src/jeecs_graphic_api_basic.cpp` |
| 更新/上传命令与提交期落实 | `src/jeecs_graphic_cmd.cpp` |
| 图片纹理缓存生成器 | `builtin/script/internal/cache/texture.wo` |
| Woolang 绑定 | `je/graphic.wo`、`je/ecs.wo`、`src/jeecs_graphic_woolang_api.cpp` |
| `Renderer::Textures2D` / `Textures2DArray` / `UVTransform` 组件 | `include/jeecs/components.hpp` |
| 实体纹理绑定 | 由各渲染管线在 SRP pass 中自行绑定（`je_graphic_cmd_bind_texture_*`）；旧实现的 `DefaultResources`、`bind_entity_textures` 随内置管线移除 |
| 后端实现参考 | `src/jeecs_graphic_api_impl_opengl3.cpp`、`src/jeecs_graphic_api_impl_vk120.cpp` |
