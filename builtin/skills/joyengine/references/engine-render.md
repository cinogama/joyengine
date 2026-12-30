# 渲染与图形（渲染、相机、着色器、纹理、网格、光照、UI、粒子、帧缓冲、射线）

## 1. 渲染系统与三条内置管线

渲染系统就是普通的[系统](engine-core.md#2-世界与生命周期)：加入世界后每帧通过切片收集本世界的摄像机与待渲染实体，**为每个摄像机渲染一次全部待渲染实体**。世界没装渲染系统就不会出画面；世界停用时渲染系统停止并释放渲染分支。

| 系统类型名 | 职责 |
| --- | --- |
| `Graphic::UnlitGraphicPipelineSystem` | 无光照前向渲染，绘制世界空间实体（编辑器新建世界默认装入） |
| `Graphic::DeferLight2DGraphicPipelineSystem` | 2D 延迟光照：相同实体集合上增加 2D 光源、阴影与摄像机后处理合成 |
| `Graphic::UserInterfaceGraphicPipelineSystem` | 绘制 UI 元素（四边形背景与逐字文本） |

- Unlit 与 DeferLight2D 用完全相同的切片收集世界空间实体，**一个世界通常只装其中之一**，否则同一批实体被画两次。UI 管线只处理带 UI 元素组件的实体，与前两者不重叠。
- 渲染系统的更新函数是 `GraphicUpdate`（阶段 8，最后阶段，此时逻辑/变换/物理都完成）；脚本在 `LATE_UPDATE` 及之前改颜色/纹理/渲染队列等，当帧画面都能体现（但 `LATE_UPDATE` 改局部变换要下一帧才结算进 `Translation`）。
- 渲染系统阶段只*录制*绘制命令；帧的提交任务阶段交给图形线程执行，宇宙等本帧绘制完成才进下一帧。
- 自定义绘制：从图形宿主申请渲染分支，每帧以优先级开新帧，再申请指向屏幕/帧缓冲的命令缓冲，绑定着色器/纹理并绘制（编辑器 gizmo 就以此为优先级 1000000 保证最后绘制）。Woolang 侧 `je::graphic` 的 `graphic_uhost` / `render_branch` / `command_buffer`；C++ 继承 `jeecs::graphic::BasePipelineInterface`。

### 世界空间渲染体需要哪些组件

| 组件 | 要求 | 作用 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 世界变换提供模型矩阵 `object2world` |
| `Renderer::Shape` | 必须 | 网格（`vertex`）；未指定网格时用内置单位四边形（XY 平面、中心原点、边长 1、`TRIANGLESTRIP`，带 UV/法线/切线） |
| `Renderer::Shaders` | 必须 | 着色器列表；列表为空用默认着色器（黑/品红闪烁，提示未设置着色器） |
| `Renderer::Textures2D` | 可选 | 2D 纹理通道绑定 |
| `Renderer::Textures2DArray` | 可选 | 纹理数组通道（瓦片地图分片绑定图集）；`layer` 成员作为 `JE_ARRAY_LAYER`（缺省 0） |
| `Renderer::UVTransform` | 可选 | UV 平铺 `tiling` / 偏移 `offset`（`JE_UV_TILING`/`JE_UV_OFFSET`；缺省不平铺不偏移，同时作用于 2D 纹理与纹理数组） |
| `Renderer::Rendqueue` | 可选 | 渲染队列 `rend_queue`（缺省 0，升序绘制） |
| `Renderer::Color` | 可选 | 颜色 `color`，线性空间，作为 `JE_COLOR`（缺省不透明白色） |

- 带 `Light2D::Point/Parallel/Range` 或 `UserInterface::Element` 的实体会被**排除**出世界空间渲染体切片（分别由光照 pass 与 UI 管线处理）。
- 实体只要同时有 `Translation`、`Shape`、`Shaders` 就会被收集绘制（即使内容为空）：空着色器列表 → 黑/品红闪烁；通道 0 未绑纹理却采样 → 品红/深灰棋盘格兜底纹理。
- **多 pass**：`Shaders` 是列表，网格按列表顺序用每个着色器各绘制一次（各自渲染状态）；所有 pass 共用同一网格与同一组纹理绑定，纹理通道（pass id）与着色器绘制 pass 不是一一对应。
- 材质：引擎**没有独立材质资源**——“材质”= `Renderer::Shaders` + `Renderer::Textures2D` + `Renderer::Color` 等的组合（+ `Shape` 模型）；深度测试/深度写入/混合/面剔除都由着色器声明。
- 渲染顺序：同一摄像机内按 `rend_queue` 升序**稳定排序**（相同值保持切片收集顺序，不应依赖）；摄像机之间按摄像机实体自身的 `Rendqueue` 升序。引擎不按距离排序；半透明物体用关闭深度写入的混合着色器并显式给更大的 `rend_queue`（画在不透明之后）。
- 实体级便捷接口（`e->set_shaders` / `get_shaders` / `bind_texture` / `set_shape` 等）只作用于实体上**已生效**的组件；刚添加尚未生效或不存在的组件调用会被静默忽略。当帧设置刚添加的组件内容时用 `e->towoo::add_component:<T>()` 返回的实例上的方法/成员。

## 2. 摄像机（Camera）

摄像机是带特定组件的普通实体；渲染系统每帧为本世界所有摄像机各渲染一次全部待渲染实体。可以多个摄像机（分屏用 `Viewport`，离屏用 `RendToFramebuffer`）。

| 组件 | 要求 | 说明 |
| --- | --- | --- |
| `Transform::Translation` | 必须 | 世界位置与朝向，决定视图矩阵 |
| `Camera::Projection` | 必须 | `znear`（默认 0.3）、`zfar`（默认 1000）；持有矩阵缓存与默认 uniform 缓冲 |
| `Camera::OrthoProjection` / `Camera::PerspectiveProjection` | **恰好一个** | 二选一（见下） |
| `Camera::Viewport` | 可选 | 归一化 `(x,y,w,h)`，原点左下、缺省 `(0,0,1,1)` |
| `Camera::Clear` | 可选 | 摄像机渲染前清除颜色附件 0 的颜色（RGBA 0~1） |
| `Camera::FrustumCulling` | 可选 | 开启视锥剔除（包围球测试） |
| `Renderer::Rendqueue` | 可选 | 摄像机画面绘制先后 |
| `Camera::RendToFramebuffer` | 可选 | 渲染目标改为指定帧缓冲；未设置帧缓冲时跳过该摄像机 |

- 投影方式：
  - `OrthoProjection::scale`（默认 1）：正交，可视高度 = `10 / scale` 世界单位，可视宽度 = 高度 × 宽高比；scale 越大视野越小；适合 2D。
  - `PerspectiveProjection::angle`（默认 75，**垂直**视场角度数）：透视；适合 3D。
  - 两种投影共用 `znear/zfar`。宽高比取自摄像机实际像素区域（`Viewport` × 目标尺寸），窗口缩放/换目标时垂直范围不变、水平随宽高比伸缩。正交与透视可在运行时增删组件切换（编辑器的 2D/3D 模式即如此，下一帧生效）。
  - 一个都没有时摄像机仍收集并按 `Clear` 清屏但矩阵不计算；两个都挂时渲染与编辑器统一按**正交**处理。不要同时挂。
- `Viewport` 为归一化值（0~1），原点左下；画面完整映射进该矩形不拉伸（左右分屏用两个摄像机 `(0,0,0.5,1)` 与 `(0.5,0,0.5,1)`）。
- `Clear`：清除整个颜色附件 0（**不受 Viewport 限制**）；深度缓冲无论是否挂 Clear 每次渲染前清为 1.0。不挂 Clear 时渲染到屏幕每帧提交前已清黑，渲染到帧缓冲则保留上一帧。分屏时只给最先绘制（rend_queue 最小）的摄像机挂 Clear，否则后画的会清掉先画的；多世界同屏叠加同理——只让最底层摄像机清屏，上层覆盖摄像机（含 UI 摄像机）不要挂 `Clear`，跨世界叠放顺序由摄像机 `Renderer::Rendqueue` 升序控制。
- `FrustumCulling`：从该摄像机 VP 矩阵解算 6 个视锥平面，绘制前对实体做包围球测试（球心世界位置，半径按缩放后的网格包围盒估算）。
- 渲染目标：不挂 `RendToFramebuffer` 渲染到屏幕；挂上并设置帧缓冲则写入它（可当纹理继续使用）。`RendToFramebuffer::get`/`set`（Woolang，`option<framebuffer>`），设 `none` 清除并跳过该摄像机。
- 矩阵：`Camera::Projection` 的 `view`/`projection`/`view_projection`/`inv_projection`（Woolang `get_view_mat`/`get_proj_mat`/`get_view_proj_mat`/`get_inv_proj_mat`）由渲染管线每帧覆写；逆投影矩阵在图形更新阶段计算（逻辑更新中使用最近一次图形更新结果；尚未被渲染管线处理的摄像机逆投影为全 0）。
- 自定义绘制绑定 `Projection::get_default_uniform_buffer` 可让着色器读到摄像机矩阵（该缓冲每相机写入视图/投影/VP/时间）。
- **摄像机逻辑属游戏业务**：引擎不内置跟随/过场等逻辑，自行写系统（如 `LATE_UPDATE!` 中读目标实体 `Transform::Translation::get_global_pos` 再改摄像机实体位置或 `set_global_pos`）。`OrthoProjection::scale` 默认 1（可视高度 = 10/scale 世界单位），没有固定推荐值，按实际画面调整。
- **编辑器调试摄像机 ≠ 游戏摄像机**：编辑器的世界视口有一个带 `Editor::Invisible` 与 `Camera::RendToFramebuffer`（未绑定帧缓冲，渲染时跳过）的调试摄像机，只在编辑态供视口漫游观察；它不存档、不导出，也不参与调试运行/游戏画面渲染。调试运行（沉浸模式）与导出的游戏只使用世界里**自己创建的真实摄像机实体**；世界里没有真实摄像机就没有渲染动作，所有运行世界都没有摄像机时什么都不绘制。

## 3. 着色器（Shader）

`.shader` 是 Woolang 脚本（不是 GLSL/HLSL），用 `pkg::woshader` 的着色器 DSL 编写；加载时翻译为所有后端着色语言（DX11/OpenGL/GLES/WebGL/Vulkan/Metal），同一份源码通用。必须 `import je::shader;`（渲染状态常量、内置 uniform、`uvtrans` 等）与 `import pkg::woshader;`。

```woolang
import pkg::std;
import je::shader;
import pkg::woshader;
using woshader;
using je::shader;

SHARED(true); ZTEST(LESS); ZWRITE(ENABLE); CULL(NONE);

WOSHADER_VERTEX_IN!
    pub type vin: struct { vertex : float3, uv : float2, };
WOSHADER_VERTEX_TO_FRAGMENT!
    pub type v2f: struct { pos : float4, uv : float2, };
WOSHADER_FRAGMENT_OUT!
    pub type fout: struct { color : float4, };

pub func vert(v: vin)
{
    return v2f{
        pos = JE_MVP * vec4!(v.vertex, 1.),
        uv = uvtrans(v.uv, JE_UV_TILING, JE_UV_OFFSET),
    };
}
let NearestSampler = Sampler2D::create(NEAREST, NEAREST, NEAREST, CLAMP, CLAMP);
WOSHADER_UNIFORM!
    let Main = texture2d::uniform(0, NearestSampler);
pub func frag(vf: v2f)
{
    return fout{ color = alphatest(JE_COLOR * tex2d(Main, vf.uv)), };
}
```

- 状态声明：`SHARED(bool)`（是否按路径共享）、`ZTEST`（深度测试函数）、`ZWRITE`（`ENABLE`/`DISABLE`）、`BLEND(方程, 源因子, 目标因子)`、`CULL`（面剔除）。
- 结构宏：`WOSHADER_VERTEX_IN!` 顶点输入（字段按顺序对应网格属性；网格可提供更多属性但前缀顺序须匹配）；`WOSHADER_VERTEX_TO_FRAGMENT!` 插值结构（**第一个字段是裁剪空间位置**）；`WOSHADER_FRAGMENT_OUT!` 片元输出（字段对应渲染目标附件；2D 光照前向着色器输出 4 个）；`vert`/`frag` 是顶点/片元着色函数；`WOSHADER_UNIFORM!` 宣读 uniform 及默认值；`WOSHADER_FUNCTION!` 声明可复用着色函数。
- uniform 构造：`vec1!(1.)`、`color::uniform(r,g,b,a)`（按 sRGB 填写、声明时转线性）、`texture2d::uniform(通道号, 采样器)`（另有 `texture2darray`/`texture3d`/`texturecube`/`texture2dms`）；`vec2!/vec3!/vec4!`。
- 颜色字面量：引擎内部统一线性空间，`vec3!/vec4!` 的分量是线性值；按 sRGB 分量（0~1）书写颜色用 `color(r, g, b)`（生成时转线性 `float3`，与 `color::uniform` 同一转换），带 alpha 写 `vec4!(color(r, g, b), a)`。
- 采样器：`Sampler2D::create(缩小, 放大, mip, U寻址, V寻址)`，过滤 `NEAREST`/`LINEAR`，寻址 `CLAMP`/`REPEAT`。
- 内置 uniform：`JE_M`/`JE_MV`/`JE_MVP`（模型、模型-视图、模型-视图-投影矩阵）、`JE_LOCAL_SCALE`、`JE_UV_TILING`、`JE_UV_OFFSET`、`JE_COLOR`（线性；无 `Renderer::Color` 为白）、`JE_ARRAY_LAYER`（`Renderer::Textures2DArray.layer`，纹理数组层号；无该组件为 0）、`JE_V`/`JE_P`/`JE_VP`、`JE_TIME`（x 为时间，y/z/w 为 0.5/1/2 秒周期三角波）、`JE_LIGHT2D_*`/`JE_SHADOW_*`（2D 光照专用）。渲染系统每次绘制前写入；只有着色器实际用到的 uniform 会保留在生成代码中。**`JE_` 前缀保留给引擎**：编辑器材质面板不展示、场景保存不记录、材质 uniform 工具禁止写入。
- 加载与共享：`shader::load(universe_opt, path)` 失败（文件不存在/编译或生成失败）返回 `none`；`shader::create(universe_opt, vpath, src)` 从源码字符串创建（`vpath` 为共享与缓存键）。**`SHARED(true)` 在传入宇宙加载时按路径共享**（同一路径同一实例，改 uniform 影响所有使用者）；`SHARED(false)` 每次加载独立实例。`SHARED` 缺省 false。
- uniform 读写：`shader::set_uniform(shad, name, val)`（int/real 及 2~4 元组）、`shader::set_uniform_color(shad, name, rgba)`（线性）、`shader::get_uniforms(shad)`（`map<string, uniform_variable>`：integer/float 系列/color/texture(通道号)/others）。名字不存在静默无效；类型不符记错误不写。写入的是着色器资源上的值（之后每次使用该资源绘制的初始值）；逐次绘制变化的值（含矩阵）只能在自定义绘制中用 `bound_shader` 设置。实体的 `Renderer::Shaders::set_uniform(name, val)` 写入该实体列表中的每个着色器（注意共享实例）。
- 内置着色器位于 `!/builtin/shader/`（项目新建时拷贝公开的到 `@/resource/shader/`），按用途分组：
  - `Camera*`：2D 延迟光照管线的摄像机后处理合成（`CameraDefer2DPass`、`CameraDefer2DBloomPass`、`CameraDefer2DFogPass`）；
  - `Forward2D*`：2D 延迟光照管线场景物体的前向 G-buffer（`Forward2D`、`Forward2DNormal`、`Forward2DMono`、`Forward2DAura`、`Forward2DParticle` 及 `*SelfGlowing` 变体）；
  - `Light2D*`：2D 延迟光照管线的光源（`Light2DPoint`、`Light2DParallel`、`Light2DRange`）；
  - `Particle*`：粒子发射器（`ParticleAdd`、`ParticleBlend`）；
  - `Tilemap*`：瓦片地图（`TilemapForward2D`、`TilemapForward2DNormal`、`TilemapUnlitBlend`，含不同管线版本）；
  - `UIText`：UI 管线文本；`Unlit*`：无光管线与 UI 管线（`Unlit`、`UnlitBlend`、`Mono`）；
  - `*Array`：Texture2DArray 精灵预制（`UnlitArray`、`UnlitBlendArray`、`Forward2DArray`、`Forward2DNormalArray`），通道 0/1 绑定 `Renderer::Textures2DArray`，用内置 uniform `JE_ARRAY_LAYER`（来自 `Renderer::Textures2DArray.layer`，int，缺省 0）选数组层；`SHARED(true)`，层号逐实体独立；
  - `internal/`：引擎内部着色器（默认着色器、2D 阴影、ImGui、sRGB 编码等）。
- **PNG 精灵用哪个着色器**：只有全透明/不透明像素（二值 alpha，像素画常见）：用非 Blend 的 `Unlit.shader`（`alphatest(...)` 丢弃透明像素、写深度）；含半透明像素：用 `UnlitBlend.shader`（alpha 混合、不写深度），并给实体设置 `Renderer::Rendqueue.rend_queue`（半透明物体推荐 3000 以上，排在不透明物体之后）。用配置了 `[texture_array]` 的行走图/精灵表时对应换用 `UnlitArray.shader` / `UnlitBlendArray.shader`（2D 光照管线用 `Forward2DArray.shader` / `Forward2DNormalArray.shader`），绑定 `Renderer::Textures2DArray`，设置组件成员 `layer` 切帧（见 `Renderer::Textures2DArray` 的 `layer` 字段，可由动画成员轨道驱动）。
- **遮挡与排序**：非 UI 物体的前后遮挡用 **z 深度**（世界 z 参与深度测试，2D 光照管线同理）；UI 用 `Renderer::Rendqueue`（UI 相机也设 `Rendqueue`，「基本UI摄像机」默认 100）。
- 修改/新增 `.shader` 后：`editor_shader_update(path?)` 失效共享缓存并重新加载，刷新世界实体与瓦片地图图层的同路径实例（保留用户 uniform）。源码不变时后续直接读 `.je4cache`。

## 4. 纹理（Texture）

- 种类（Woolang / C++）：`texture2d`（从图片原样加载）、`texture_array`（纹理数组；可从配置了 `[texture_array]` 切片参数的图片加载，也可程序化创建；瓦片图集用）、`texture3d`、`texture_cube`、`texture_msaa`（仅 GPU 侧；后三者程序化创建）；Woolang 创建的各类纹理一律 RGBA 格式（除 `texture_create` 可指定格式的 C++ API）。纹理是引用计数共享资源。
- 从图片加载：`texture2d::load(universe_opt, path)`，失败返回 `none`；首次加载解码像素写入 `<图片>.je4cache`（颜色空间 + RGBA8），之后读缓存。支持 `.png`/`.jpg`/`.jpeg`/`.bmp`/`.tga`。默认按 sRGB 颜色贴图处理（普通 PNG 精灵保持默认即可）；非颜色数据（法线/遮罩等）在 `<图片>.je4texture` 写 `color_space = "linear"`（用 `editor_texture_properties_set`）。`texture2d::load` 忽略 `[texture_array]` 配置。传入宇宙时同一宇宙同路径共享一份（改像素影响所有使用者）；传 `none` 每次新实例。
- 程序化创建：`texture2d::create(w,h)`（RGBA，内容未初始化）、`texture2d::create_with_pixels(w,h,pixels)`（RGBA 像素，**自底向上行序**）；C++ 可指定格式（`JE_GL_TEXTURE_FORMAT_MONO` 等；带 FLOAT16/DEPTH/FRAMEBUF 标志的不保留 CPU 像素）。程序化纹理无路径（`path()` 返回 none），创建期内容只读；运行时修改只能经命令缓冲持久区段上传（`command_buffer::upload_texture_2d`，稀有路径）。
- 绑定：实体通过 `Renderer::Textures2D` 的**纹理通道**（通道号 → 2D 纹理）绑定，通道号与着色器 `texture2d::uniform(通道号, 采样器)` 对应。UV `tiling`/`offset` 是独立的 `Renderer::UVTransform` 组件（反射成员，缺省 `(1,1)`/`(0,0)`），作为 `JE_UV_TILING`/`JE_UV_OFFSET` 传给着色器，同时作用于 `Textures2D` 与 `Textures2DArray`；编辑器材质面板「纹理 → UV 变换」可编辑，未挂组件会提供添加按钮。Woolang 实体接口 `e->bind_texture(pass, option::value(tex))`（`none` 解绑）、`e->get_textures()`——只在实体已挂 `Renderer::Textures2D` 时生效（否则静默无效）；当帧刚添加时用 `add_component` 返回实例上的 `bind_texture`。通道 0 绘制前先绑兜底棋盘格，再被实体纹理覆盖。
- 场景保存按**路径**记录纹理，没有路径的纹理不保存；恢复按路径重新加载（失败保持原状）。`texture2d::bind_path(tex, path)` 只改写记录的路径，不读写文件；程序化纹理绑定路径后要被场景保存引用，该路径必须指向真实图片否则重载取不回。
- 纹理数组：`texture_array::load(universe_opt, path)` 要求 `<图片>.je4texture` 配置 `[texture_array]` 的 `columns`/`rows`（正整数且分别整除图片宽高，否则加载失败返回 `none`；`texture2d::load` 不受影响）。每格一层，层号从左上角起按行优先（`layer = row * columns + column`），层尺寸 = 图片尺寸 / 列行数；`layers()` / `size()` / `path()` 可查询。传入宇宙时按路径共享（2D 与数组分别缓存）。场景/预设体以 `texture_arrays = { 通道 = 路径 }` 保存。
- 纹理数组通过平行的 `Renderer::Textures2DArray` 绑定（实体接口 `e->bind_texture_array(pass, option::value(tex))` / `e->get_texture_arrays()`，towoo `Textures2DArray::bind_texture` / `get_texture`；瓦片地图分片把图集绑在通道 0）；同一通道上数组纹理后绑定、覆盖 2D 纹理。组件有反射成员 `layer`（int，缺省 0，所有数组通道共用），渲染时作为内置 uniform `JE_ARRAY_LAYER` 传给着色器；可用脚本/towoo `layer->set(...)`、检视面板组件成员或动画的组件成员轨道修改。着色器用 `texture2darray::uniform(通道, 采样器)` 声明采样器、`tex2darray(tex, vec3!(u, v, JE_ARRAY_LAYER))` 采样；也可以自定义 `texture2darray` 着色器把层号编码为顶点属性（瓦片地图分片用 `uv.z`，不读 `layer`）。编辑器材质面板有「纹理数组」分区按 `texture2darray` 通道绑定，组件 `layer` 在检视面板的 `Renderer::Textures2DArray` 组件里编辑。

## 5. 网格（Mesh）

资源叫 `vertex`（Woolang `je::graphic::vertex` / C++ `jeecs::graphic::vertex`），引用计数共享资源。

- 图元类型 `vertex::vertex_type`：`LINESTRIP`、`TRIANGLES`、`TRIANGLESTRIP`。
- 从模型文件加载：`vertex::load(universe_opt, path)`（Assimp 解析常见模型扩展名）。结果始终是 `TRIANGLES`（多边形三角化、缺失法线自动生成）、文件内子网格合并为一个、顶点格式固定：位置3 + UV2 + 法线3 + 切线3 + 骨骼索引4 + 骨骼权重4（76 字节）；每个顶点最多保留权重最大的 4 个骨骼。同一路径同宇宙共享。模型导入会保留骨骼索引/权重与骨骼表，但引擎**当前没有打通骨骼蒙皮/骨骼动画管线**（目前主要面向 2D 场景，后续再补）；动画系统只能驱动组件成员与着色器 uniform。
- 程序化创建：`vertex::create(type, vertices, indices, formats)`：
  - `vertices` 是所有顶点属性**交错排列**的一维 real 数组；`indices` 索引数组；`formats` 是各属性分量个数（如 `[3, 2]` = 位置3 + UV2），不能为空；Woolang 创建的属性一律 32 位浮点。
  - **第一个属性应是 3 分量位置**（用于计算包围盒），否则包围盒全 0 并警告；不含完整顶点的数据返回 `none`。
  - 无资源路径；场景保存只记录有路径的网格。
- 动态更新：`vertex::update(v, vertices, active_index_count)` 整体改写顶点数据，只让前 `active_index_count` 个索引参与绘制（逐帧变化网格用）；数据不能超过创建时大小（按最大容量创建）；索引缓冲不变；包围盒不重算（视锥剔除依赖它时初始数据应覆盖完整范围）。
- 挂到实体：`Renderer::Shape` 引用网格（`entity::set_shape(e, option::value(v))` / `none` 清除；`entity::get_shape(e)`），只在实体有 `Renderer::Shape` 时生效；空则用默认四边形。`vertex::aabb(v)` 返回 `(min_x,min_y,min_z,max_x,max_y,max_z)`，用于视锥剔除、射线拾取与光照“脚底”估算。
- 顶点属性顺序对应着色器 `WOSHADER_VERTEX_IN!` 字段顺序；网格可以多给属性但前缀顺序必须一致。
- 引擎自身程序化生成的网格：粒子系统（写 `Renderer::Shape`）、UI 文本、瓦片地图分片（按容量创建逐帧改写）。

## 6. 2D 光照（Light2D）

内置光照是 **2D 延迟光照**：场景物体先把颜色/自发光/视空间位置/法线写入摄像机 G-buffer，每个光源在光照缓冲叠加，最后由摄像机合成 pass 合成。由渲染系统 `Graphic::DeferLight2DGraphicPipelineSystem` 执行。光源也是实体：`Renderer::Shape` 决定光照覆盖区域，`Renderer::Shaders` 决定光照着色方式，光照组件决定类型/参数。

组件族：

| 分组 | 组件 | 挂在 | 说明 |
| --- | --- | --- | --- |
| 光源类型（至少一个） | `Light2D::Point` | 光源 | `decay`（中心到边缘衰减指数） |
| | `Light2D::Parallel` | 光源 | 平行光，覆盖全屏，方向为实体局部 -Y |
| | `Light2D::Range` | 光源 | `decay` + `shape`（自定义多边形分层光照形状） |
| 光源修饰 | `Light2D::Gain` | 光源 | `gain` 强度增益 |
| | `Light2D::TopDown` | 光源 | 俯视角光源：改变阴影高度判定与前后排序 |
| | `Light2D::ShadowOffset` | 光源 | `offset` 阴影计算点偏移（光照仍从原位置渲染） |
| | `Light2D::ShadowBuffer` | 光源 | **挂上才投射阴影**：`resolution_ratio`、`block_shadow_length` |
| 阴影 | `Light2D::BlockShadow` | 遮挡物 | 多边形轮廓沿背光方向挤出硬阴影 |
| | `Light2D::ShapeShadow` | 遮挡物 | 以自身贴图不透明轮廓投下的影子 |
| | `Light2D::SpriteShadow` | 遮挡物 | 脚下椭圆 + 背光尾迹的接触阴影 |
| | `Light2D::WallShadow` | 遮挡物 | 精灵背光边沿挤出的条带（墙体/箱柜） |
| | `Light2D::SelfShadow` | 遮挡物 | 把自身覆盖为阴影色（受光时写 0 清除其后方阴影） |
| | `Light2D::PerBlockSelfShadow` | 遮挡物 | 与 SelfShadow 同挂，供瓦片地图分块大网格逐块判定 |
| 输出 | `Light2D::CameraPostPass` | 摄像机 | 开启该摄像机的延迟光照；`light_rend_ratio`（默认 0.5 光照缓冲比例） |

- 光的颜色来自光源 `Renderer::Color`，最终强度 = Color.rgb × Color.a × `Gain::gain`；点光与范围光贡献除以 (d+1)（d 为表面与光源网格的视空间距离）；三种光源都按表面法线与光线方向夹角调制。
- 合成公式：`CameraDefer2DPass` 输出 `albedo × (selfLuminescence + light + 0.03)` 再做 `x/(x+1)` 压缩；点光源实际乘 `fade = (1-|uv-0.5|×2)^decay`（`decay` = `Point.decay`）× `normal·normalize(light_pos - surface_pos)` × `1/(fgdistance+1)`（正交下 `fgdistance = |光源 z − 表面 z|`）。颜色都按线性值填。
- 调参经验（默认值几乎全黑）：预设 + `gain = 1` + 暗色 `Renderer::Color` 只能看到 0.03 环境光。可行起点：光源 `Light2D::Gain.gain` ≈ 10~12、颜色偏亮偏暖（如 `[1.0, 0.62, 0.3, 1.0]`）；光源 `LocalScale` 决定覆盖 quad 尺寸（预设默认 1×1，光斑只覆盖 1×1 世界单位，需放大到如 `[17, 17, 1]` 覆盖全屏）；光源放在物体前方（z 比物体更小、约差 1~3）——z 只影响 `1/(fgdistance+1)` 与法线项（正交下），不参与遮挡/深度（`Light2DPoint` ZTEST ALWAYS）；贴太近（Δz→0）法线项随屏幕距离迅速变暗，太远则 `1/(Δz+1)` 整体变暗。远离光源的物体用 `Forward2DMonoSelfGlowing.shader`（`self_luminescence = JE_COLOR.rgb × self_glowing`，仍乘 albedo）。
- 阴影组件都有 `factor`（强度）：BlockShadow/ShapeShadow/SpriteShadow/WallShadow 在 `factor ≤ 0` 时不绘制；SelfShadow 总作为接收面参与（受光时写 0 清除其后方的阴影）。
- 高度判定：BlockShadow/ShapeShadow/SelfShadow 的 `auto_disable`（默认开）按实体与光源高度关系自动开关——普通光源比较实体与光源的世界 Z：`实体 z ≥ 光源 z`（光在物体前方、更靠相机）时 ShapeShadow 生效、BlockShadow 关闭、SelfShadow 作为受光面写 0 清除其后阴影；`实体 z < 光源 z` 时 BlockShadow/SelfShadow 生效、ShapeShadow 关闭；TopDown 光源改为比较实体包围盒底边 Y 与光源 Y。关闭 `auto_disable` 无条件生效。`BlockShadow` 还需 `Light2D::BlockShadow::shape` 的 `block_mesh` 有值（预设不设置），普通 quad 遮挡物用“带2D阴影的基本渲染实体”预设 + 每帧 `Forward2DMono.shader` 时实际投影的是 ShapeShadow/WallShadow。`ShadowBuffer::resolution_ratio` 默认 0.5；`block_shadow_length` 默认 2000。
- 最小配置：
  1. 世界注册 `Translation::TranslationUpdatingSystem` 与 `Graphic::DeferLight2DGraphicPipelineSystem`（替代 Unlit）；
  2. 摄像机挂 `Light2D::CameraPostPass` 与 `Renderer::Shaders`（合成着色器 `CameraDefer2DPass.shader`，另有 Bloom/Fog 变体）；**只挂 CameraPostPass 没有 Shaders 时场景会写进 G-buffer 但屏幕上看不到内容**；
  3. 场景物体使用 `Forward2D*.shader` 系列（写出 G-buffer 四通道）；
  4. 光源：变换 + Shape/Shaders/Textures2D/UVTransform + `Renderer::Color` + `Point`/`Parallel`/`Range` + `Gain` + `ShadowBuffer`，着色器 `Light2DPoint.shader`/`Light2DRange`/`Light2DParallel`（编辑器“2D光源”预设即此组合）；
  5. 遮挡物挂所需阴影组件（编辑器“带2D阴影的基本渲染实体”预设带 ShapeShadow/BlockShadow/SelfShadow/WallShadow）。
- 摄像机没有 `CameraPostPass` 时直接绘制场景、不做光照。渲染到帧缓冲的摄像机合成后附件 0 为最终画面。
- 脚本用法：`system! fade_out(gain: Light2D::Gain) contains Light2D::Point; { ... }`；C++ 读取 `Light2D::Gain&`/`Point&` 等。
- 阴影组件渲染到光源的 `ShadowBuffer`，遮挡物不需要 `Renderer::Shaders`；遮挡物若同时满足普通渲染体切片仍会被正常绘制。

## 7. UI（UserInterface）与 GUI（ImGui）

### UI（游戏内界面）

UI 元素用**屏幕空间**定位（相对于摄像机渲染目标：窗口或帧缓冲），不使用世界坐标；走独立的 `Graphic::UserInterfaceGraphicPipelineSystem` 管线，普通渲染管线排除带 `UserInterface::Element` 的实体。

| 组件 | 写入方 | 职责 |
| --- | --- | --- |
| `UserInterface::Element` | 用户 | 布局输入：`anchor`、`pivot`、`offset`/`size`（绝对像素）、`offset_ratio`/`size_ratio`（相对）、`unit_kind`（`HEIGHT_UNIT` 默认 / `WIDTH_UNIT` / `PER_AXIS`）、`alignment` |
| `UserInterface::WorldLayout` | 系统（只读） | 布局解析结果，每帧由布局阶段重建；**未挂此组件的元素不参与布局与渲染** |
| `UserInterface::Rotation` | 用户 | 旋转角度数（绕枢轴），带动整个 UI 子树 |
| `UserInterface::Text` | 用户 | `content`（UTF-8，含内联标记 `{scale:f}`/`{color:RRGGBBAA}`/`{offset:(x,y)}`，`\` 转义）、`font`、`alignment`、`wrap`（`WORD` 默认/CJK 可断行，`NONE` 不折行） |
| `UserInterface::MouseOn` | 系统写入（只读） | 本帧鼠标是否位于元素上（`is_mouse_on`）；每帧先清零再逐摄像机累计 |

- 需要底板/图标再带 `Renderer::Shape` / `Renderer::Shaders` / `Renderer::Textures2D`（可选 `Renderer::UVTransform`、`Renderer::Color` 与 `Renderer::Rendqueue`）。**`Renderer::Shaders` 是必需的**——缺少 Shaders 的元素（包括文本实体）不会被绘制。文本用 `UIText.shader` 作为第一个着色器；**文本字号 = 元素解析后的高度**（`WIDTH_UNIT` 时取解析后的宽度，取整为像素字号），不是“多行文本框高度”：把 `size.y` 设大只是为多行预留高度，但同时会把整段文字字号放大；需要小字多行时保持 `size.y` 为单行字号高度（如 36~64），文本按 `wrap = WORD` 在 `size.x` 内折行。
- 布局：最终偏移/尺寸 = 绝对通道 + 相对通道；相对通道的单位一由 `unit_kind` 决定，且**同时作用于 `offset_ratio` 与 `size_ratio`**：`HEIGHT_UNIT`（默认）两轴按参考矩形高、`WIDTH_UNIT` 两轴按参考矩形宽、`PER_AXIS` x 按参考宽 / y 按参考高（参考矩形：根元素为整个显示区，子元素为父 UI 元素矩形）。`anchor`/`pivot` 是 `UserInterface::Element::alignment` 位掩码：`CENTER=0`、`LEFT=1`、`RIGHT=2`、`TOP=4`、`BOTTOM=8`（可组合，如 `LEFT|TOP`）；MCP 工具输入/输出支持可读名 `CENTER`、`LEFT_TOP`、`RIGHT_BOTTOM` 等（也接受整数位掩码）。
  - **偏移方向**：显示空间原点在左下角、x 向右为正、y 向上为正。`anchor` 是偏移起点（参照矩形对应边/角），`pivot` 是元素盒上对齐到该起点的点（决定盒子占位）。因此 `anchor` 为 `TOP` 时，向屏幕下方移动要用**负** `offset.y`（如 `[0,-24]`）；`anchor` 为 `BOTTOM` 时，向上进入画面要用**正** `offset.y`（如 `[0,36]`）；`LEFT` 锚点向右为正 x，`RIGHT` 锚点向左为负 x。
  - 子元素复用 `Transform::Anchor` + `Transform::LocalToParent` 表达父子（父偏移按像素量继承），`Rotation` 角度沿祖先累加。
  - `editor_entity_get` 对 `UserInterface::Element` 实体返回 `ui_layout`：可读枚举名、`offset_sign_hint`/`unit_kind_hint`、`resolved`（按显示区像素解析的 `center`/`size`/`pivot_offset`/`rotation_deg`/`anchor_display`/`unit_px`/`rect_unrotated`，`display_size` 缺省取视口 framebuffer 尺寸，也可传 `display_size=[w,h]`）、`offset_ratio_px`/`size_ratio_px`、`text.font_px`/`text.font_axis`/`text.wrap` 与 `warnings`；文本摘要也会显示解析矩形与字号，减少盲调。
- `UserInterface::Text.wrap` 支持序列化编辑：`NONE`（不自动换行）或 `WORD`（按元素宽度折行，CJK 可断行；默认 `WORD`，`size.x` 不足时自动折行并按最长文案留足 `size.x`）。MCP 可直接传可读名（`editor_component_set_member(euid, "UserInterface::Text", "wrap", "WORD")`、`component_values` 中写 `"wrap": "NONE"` 或整数 `0/1`）。旧项目的 `resource/editor/types.wo` 若缺少 `wrap_mode` 序列化器，编辑器加载时会自动在末尾补齐并记一条日志。
- 鼠标命中：只对渲染到**窗口**的摄像机测试（帧缓冲离屏不参与），鼠标须落在摄像机 `Viewport` 内；不参与渲染的元素只要有 `Element + WorldLayout + MouseOn` 仍可当不可见热区；多个摄像机命中保持 true。`MouseOn` 在每帧最后图形阶段写入，所以脚本 `UPDATE!` 读到的是上一帧结果。`Element::get_layout` / `mouse_on` / `get_display_layout` 可用于自定义计算。
- **UI 按钮点击（没有内置 Button/事件系统）**：ToWoo 脚本用 `UserInterface::MouseOn.is_mouse_on` 加上自己维护的上一帧 `input::mousedown(0, mousecode::LEFT)` 状态做边沿检测；建议先用一个 `work!` 每帧计算一次“本帧左键刚按下”，再在 `system!` 里按 `MouseOn` 分发（不要在遍历元素的 `system!` 里更新全局的“上一帧”状态）。注意 `MouseOn` 是**上一帧**的命中结果、鼠标按键状态是本帧即时值：

```woolang
// Context 字段：m_prev_left_down: mut bool, m_left_clicked: mut bool
UPDATE!
{
    work! update_mouse_click()
    {
        let down = je::input::mousedown(0, je::mousecode::LEFT);
        context.m_left_clicked = down && !context.m_prev_left_down;
        context.m_prev_left_down = down;
    }
    system! ui_button(mouse: UserInterface::MouseOn)
        contains UserInterface::Element;
    {
        if (context.m_left_clicked && mouse.is_mouse_on->get)
        {
            // 点击了该元素
        }
    }
}
```

C++ 模块侧可直接用 `jeecs::input::first_down` / `is_up` / `double_click` 辅助宏（按调用点缓存上一帧状态）。命中测试已按窗口像素、`Camera::Viewport` 与元素旋转处理，脚本无需自行换算鼠标坐标；自定义热区可用 `Element::mouse_on` / `get_layout`。
- **UI 不支持文本输入**：`UserInterface::Text` 只负责显示，没有焦点/输入框/IME。当前引擎没有正式的游戏内文本输入支持；确实必须输入（角色名、聊天等）时只能临时用 `je::gui` 弹出 ImGui 窗口兜底（`import je::gui;` 允许，必须自行 `je::gui::launch_coroutine` 驱动窗口；`Begin` + `InputText` + 按钮，注意模态/暂停游戏逻辑）。**不推荐在游戏项目中常规使用 `je::gui`**（ImGui 与游戏 UI 风格不一致，只是当前兜底方案），后续会提供正式的引擎内输入支持。
- 显示 UI：世界注册 `Graphic::UserInterfaceGraphicPipelineSystem` 与 `Translation::TranslationUpdatingSystem`（均建议放 `group="always"` 常驻系统，编辑态即可预览）；至少一个带 `Camera::Projection` 的 **非内部** 摄像机（位置/朝向/投影方式不影响 UI）。**建议把 UI 放在单独世界**；UI 管线为所在世界的每个摄像机绘制全部 UI 元素，跨相机/跨世界共用窗口时按相机 `Renderer::Rendqueue.rend_queue` 升序绘制——UI 相机缺 `Renderer::Rendqueue`（队列 0）可能先于其他相机清屏绘制而被覆盖/黑屏，**请用「基本UI摄像机」预设**（含正交投影 + `Renderer::Rendqueue`，并把 `rend_queue` 默认设为 100；需要覆盖前景时可调大，如 1000）。`editor_entity_presets_list` 的 `default_members` 会列出预设默认写入的成员。编辑器“基本UI / 基本UI文本”预设为常用组合（文本预设默认字体 `@/resource/font/HarmonyOS_Sans_SC_Regular.ttf`，可按需修改 `UserInterface::Text.font`）。
- 配置诊断：`editor_world_get(world, include_ui=true)` 返回的 `ui` 对象与 `editor_entity_get` 的 `ui_layout.warnings` 会提示缺少 UI 管线/`Translation::TranslationUpdatingSystem`/非内部 UI 摄像机/相机缺 `Renderer::Rendqueue`/`Renderer::Shaders`/`WorldLayout`/文本字体等；通过 `editor_entity_create*` 或添加 UI 组件创建 UI 元素时，警告会写入结构化 `warning`（文本追加“注意：…”）并 `logwarn` 到编辑器日志。
- 分辨率与缩放：文本布局/字号按 **OS 窗口分辨率**量化（`PrepareTextLayouts` 用 `window_size`），绘制到相机目标（窗口或帧缓冲）时按目标基准轴等比缩放；像素单位的 `offset`/`size` 在高分辨率窗口里很小（如 56px 文本），在编辑器的小视口 framebuffer 里会被再缩放。编辑器中验证 UI 外观（尤其文本）用调试运行后的 `editor_screen_screenshot`（截取窗口实际画面）；`editor_viewport_screenshot` 只截视口 framebuffer 且不含调试运行画面。

### GUI（ImGui）

- GUI 是引擎对接的即时模式界面库 Dear ImGui（docking 分支）及 Woolang 接口 `je::gui`；编辑器全部窗口/面板都由它绘制。GUI **不是组件、不属于任何世界**；界面代码在 GUI 协程中每帧执行，绘制叠在所有世界画面上。
- GUI 协程：`je::gui::launch_coroutine(f)`，引擎每帧恢复一次，协程画完本帧界面后 `yield()`，函数返回结束；新协程下一帧开始执行。`Begin(...)` 返回窗口可见性，**`End()` 必须无条件配对**（用 `defer End();`）；窗口标题同时是 ImGui ID。
- 可直接显示引擎纹理（`Image`/`ImageSize`/`ImageUV`/`ImageButton` 接受 `je::graphic::texture2d`，内部翻转 V 轴）。常用：`Begin/End`、`Text/TextColored`、`Button`、`InputText`、`GetWindowDrawList()+AddLine/AddRect/AddText`、`node_editor::*`、`CodeEditorContext`、`input::keystate(key)`、`register_exit_callback(cb)`（窗口关闭询问，返回 false 拒绝）、`set_font`（仅 GUI 后端初始化前有效）。
- 游戏项目可以 `import je::gui`，但**一般不建议**把游戏 UI/常规逻辑写在这里（主要原因见上文“UI 不支持文本输入”）；用的话必须由 `je::gui::launch_coroutine` 自行启动协程，每帧 `yield()` 维持。
- 编辑器自身在 `je::gui` 上搭了窗口框架（`JEEditor::GUI::Windows` + `IWindows` 接口）；C++ 侧只有把 ImGui 接入图形后端的胶水（`jeecs/gui.hpp`），界面本身请在 Woolang 侧写。

## 8. 粒子（Particle）

发射器实体挂 `Particle::Emitter` 描述如何发射/运动/变化；系统 `Particle::ParticleSystem` 在 CPU 上逐帧模拟，把存活粒子构建成始终面向摄像机的公告板网格写进发射器自己的 `Renderer::Shape`，再由常规渲染管线绘制。**没有单独的粒子渲染管线**。

- 发射器需要：变换组件（含 `Translation`）、`Particle::Emitter`、`Renderer::Shape`（**缺少它不会被模拟**；系统也不自动补）、`Renderer::Shaders`（`ParticleBlend.shader` alpha 混合 / `ParticleAdd.shader` 加色 / `Forward2DParticle.shader` / `Forward2DParticleSelfGlowing.shader`）、`Renderer::Textures2D`（粒子纹理绑 pass 0；预设另带 `Renderer::UVTransform`）、`Renderer::Rendqueue`（**必须显式设置**，见下）。
- **渲染队列与深度**：粒子是半透明混合体，必须排在本场景所有不透明物体之后——`Renderer::Rendqueue.rend_queue` 要大于不透明物体的值。瓦片地图图层默认 `rend_queue = 10000 + 层下标`，所以带瓦片地图的世界里粒子用 10100 之类的值；写成 1000 会让粒子先于瓦片写入 G-buffer，被后画的瓦片/墙体覆盖（只在角色等低队列物体上看到粒子）。粒子的世界 z 与不透明物体一起参与深度测试（`ZTEST LESS`、`ZWRITE DISABLE`）：放在地板前、角色/道具后即可正确被角色遮挡（例如地板 z=0.5、角色 z=0 时粒子 z=0.3；不要放在比角色更小的 z，否则会盖在角色身上）。
- 参数（区间在 [min,max] 均匀随机，角度单位度）：发射形状 `shape`（`POINT`/`SPHERE`/`CIRCLE`/`BOX`）与 `shape_radius`/`shape_size`；`spawn_rate`、`burst_count`/`burst_interval`；`lifetime_min/max`、`speed_min/max`、`direction`、`spread_angle`、`gravity`、`drag`；初始 `size_min/max`、`color_min/max`、`rotation_min/max`、`angular_min/max`；生命周期调制 `color_over_lifetime`（关键帧时间/颜色）、`size_over_lifetime`（时间/标量）；`max_particles`（默认 512，最多 65536）、`simulation_space`（`WORLD`/`LOCAL`）、`playing`、`clear_particles`。
- 生命周期调制以归一化年龄 t=存活/寿命（0~1）采样并**乘**到初始值；关键帧线性插值，超出取首末。`WORLD` 粒子留在世界坐标（拖尾/烟迹），`LOCAL` 随发射器移动/旋转/缩放（光环）；`playing=false` 冻结整个模拟；`clear_particles=true` 下次模拟清空并复位；改 `max_particles` 重建粒子池清空已有粒子。编辑器新建世界默认注册粒子系统，可在编辑态实时预览。
- 粒子烘焙器（`je/editor/particalbaker.wo`）是无关的另一套逐像素烘焙机制，当前无仓库入口。

## 9. 帧缓冲（Framebuffer）

帧缓冲是渲染目标：一组同尺寸纹理附件，绘制写进去而不是屏幕。

- 创建：`framebuffer::create(w, h, formats: array<int>, contain_depth: bool)`（Woolang；C++ `graphic::framebuffer::create(w,h,formats,contain_depth)`）。宽高创建后不可改（变化需重建），为 0 失败；颜色附件格式 `color_format::RGBA` 或 `MONO`，`FLOAT16` 标志需与布局组合（如 `RGBA + FLOAT16`，半精度浮点）；`formats` 为空失败；`contain_depth=true` 额外建深度附件（编号紧跟颜色附件）。作为摄像机目标通常要深度；只做全屏合成可不带。失败返回 `none` 并记日志。
- 让摄像机渲染进帧缓冲：挂 `Camera::RendToFramebuffer` 并 `set(fb)`；未设置时跳过该摄像机。投影宽高比、Viewport 像素矩形、UI 布局尺寸都以帧缓冲尺寸为准；渲染到帧缓冲的摄像机不参与 UI 鼠标命中。组件持有帧缓冲引用。
- 清除：引擎每帧只自动清屏幕，不清帧缓冲；摄像机 `Camera::Clear` 也只清颜色附件 0（深度每次清 1.0）；多附件时附件 1+ 不被摄像机清除（2D 光照管线自行清 G-buffer）。不挂 Clear 渲染到帧缓冲会保留上一帧。
- 附件当纹理：`fb->attachment(i)` 返回 `option<texture2d>`（C++ `get_attachment(i)`）——可绑到实体纹理通道、交给 GUI 图片控件（编辑器场景视口即此）、或在着色器采样普通纹理。附件纹理没有 CPU 像素数据，不能用 `pix` 读写。
- 同帧显示最新画面：渲染进帧缓冲的摄像机 `rend_queue` 应小于显示它的摄像机（相等顺序不定；较大显示上一帧）。**同一世界中的每个摄像机都渲染全部待渲染实体**：显示帧缓冲画面的实体如果也被渲染该帧缓冲的摄像机绘制，会在同次绘制中采样正在写入的纹理，结果由图形 API 决定（引擎不检查）——把显示实体放到另一个世界。
- 尺寸变化重建：编辑器视口做法是尺寸连续稳定 30 帧后才重建，避免拖拽缩放时每帧分配 GPU 资源。

## 10. 射线（Ray）

射线是纯数学工具（不是组件）：起点 `orgin`（源码拼写）与方向 `direction`。最常见用途是拾取：屏幕点击 → 世界射线 → 找最先碰到的实体（编辑器点选即如此）。

- 从摄像机构造：`towoo::ray::from(trans, proj, ndc, ortho)`（Woolang `import je::towoo;`）/ C++ `ray(camera_trans, camera_proj, ndc, ortho)`。需要摄像机 `Transform::Translation`、`Camera::Projection`、NDC 坐标（x/y −1~1，原点视口中心，y 向上）与是否正交标志（编辑器判定“没有 `PerspectiveProjection` 即正交”，必须与摄像机实际投影一致）。透视：起点为摄像机世界位置，方向指向远裁剪面光标点（单位向量）；正交：起点为摄像机平面上光标点，方向固定世界 **+Z**。逆投影矩阵由图形更新阶段每帧计算，尚未被渲染管线处理过的摄像机逆投影为全 0。
- 屏幕像素 → NDC（ImGui 坐标 y 向下需翻转）：`ndc.x = (mouse.x - rect_min.x)/rect_width * 2 - 1`；`ndc.y = -((mouse.y - rect_min.y)/rect_height * 2 - 1)`。
- 相交测试：C++ `ray` 有 `intersect_triangle`、`intersect_rectangle`、`intersect_box(offset,size,rotation)`、`intersect_mesh(mesh, offset, rotation, scale)`（仅 TRIANGLES/TRIANGLESTRIP）、`intersect_entity(translation, shape, consider_mesh)`；返回 `intersect_result{intersected, place, distance}`（起点背后的交点不算命中）。`intersect_entity` 的包围盒：有网格取网格局部包围盒×缩放并旋转放置；有 `Renderer::Shape` 但无网格按 1×1×0 默认四边形；`shape` 为空按 1×1×1 立方体；`consider_mesh=true` 且包围盒命中后再做逐三角形测试。没有平面/球体等其它形状求交。
- Woolang `towoo::ray::intersect(ray, trans, shape, consider_mesh)` 返回命中点 `option<vec3>`（距离自行用 `(hit - ray->origin)->length` 算）；`towoo::ray::create(origin, direction)` 直接构造（不归一化）；`origin(ray)`/`direction(ray)` 读取。
