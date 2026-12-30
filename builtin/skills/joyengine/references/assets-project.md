# 项目、资源、模块与编辑器

## 1. 项目目录

编辑器打开一个项目目录后，把该目录设为工作目录与运行时路径：`@/` 指向项目根，`!/` 指向编辑器可执行文件所在的宿主目录（引擎内置内容在 `!/builtin/`）。

| 路径 | 内容 |
| --- | --- |
| `project.je4project` | 项目文件（TOML），记录原生模块表（模块名 → 路径）；空表也是合法项目 |
| `resource/shader/` | 项目着色器：新建项目时从 `!/builtin/shader` 拷贝全部公开着色器（不含 `internal/`） |
| `resource/font/` | 项目字体：从 `!/builtin/font` 拷贝 |
| `resource/editor/types.wo` | 类型序列化扩展脚本（新建项目从 `!/builtin/script/types.wo` 拷贝） |
| `resource/editor/editor.wo` | 类型检视面板编辑控件扩展脚本（从 `!/builtin/script/editor.wo` 拷贝） |
| `*.je4world` | 世界文件（TOML，由编辑器保存） |
| `*.je4component.wo` / `*.je4system.wo` | ToWoo 组件/系统脚本（文件名即类型名） |
| `*.je4entity` | 预设体（实体模板/差异数据） |
| `*.je4animation`、`*.je4tileset`、`*.je4tilemap` | 动画、瓦片图集、瓦片地图源文件（TOML） |
| `*.je4physics.wo` | 物理场景配置脚本 |
| `*.je4workflow` / `*.je4workflows/` | Workflow 集与图文件 |
| `<名字>.je4module/` | 项目原生的 C++ 模块目录（可多个） |
| `.gitignore` | 新建项目模板：忽略 `/.temp/`、`/.vscode/`、`/.export/` 与 `*.je4cache` |
| `.temp/` | 编辑器临时/会话数据：`vfs/`、`screenshots/`、`audio_bus_settings.toml`、`export_settings.toml` 等；打开项目后按需创建，与游戏逻辑无关（导出不打包） |
| `.export/` | 导出产物目录（每次导出前删除重建） |
| `.vscode/settings.json` | 打开项目时编辑器写入/合并的 Wooly（Woolang 插件）配置，使项目脚本能解析 `import je;` / `import pkg::std;`；与项目逻辑无关（导出不打包） |

新建项目的流程（编辑器界面“项目”窗口）：创建项目目录 → 建 `resource/`（从 `!/builtin/shader` 拷贝全部公开着色器到 `resource/shader/`、从 `!/builtin/font` 拷贝字体到 `resource/font/`）→ 建 `resource/editor/` 从 `!/builtin/script/` 拷贝 `editor.wo` 与 `types.wo` → 写 `.gitignore` 模板 → 写空的 `project.je4project` → 直接打开。新建时**不创建**默认世界、`.vscode/` 或 `.temp/`：首次打开项目时编辑器写入 `.vscode/settings.json`，`.temp/` 由编辑器运行期按需创建。项目目录里的 `.gitignore` 模板忽略 `/.temp/`、`/.vscode/`、`/.export/` 与 `*.je4cache`。仓库本身不随附示例游戏项目。

### 项目文件摆放约定（推荐）

编辑器和引擎对项目内资产路径没有硬性要求（唯一固定路径是 `resource/editor/editor.wo` 与 `types.wo`），但推荐按下列约定组织，避免脚本、场景和素材散落：

1. **始终把文件放在项目目录内**，用 `@/` 相对路径引用。
2. **按世界类别建目录**（一般直接建在项目根下，如 `@/MainWorld/`、`@/UIWorld/`）；同一类的多个世界实例文件直接平铺在该目录内。
3. **世界专属资源放该世界目录下**的 `script/`、`prefab/`、`font/`、`texture/`、`shader/`、`audio/` 子目录（例如只被 UI 世界使用的脚本、纹理、音频就放在 UI 世界目录下）。
4. **跨世界/多类世界共享的资源放 `@/resource/`**：`resource/script/`、`resource/prefab/`、`resource/font/`、`resource/texture/`、`resource/shader/`、`resource/audio/`（新建项目的默认字体与公开着色器已在 `@/resource/font/` 与 `@/resource/shader/`）。
5. 不要把文件放进 `.` 开头的目录（`.temp/`、`.vscode/`、`.export/` 等，导出会跳过），也不要把资源放到项目目录外。

打开项目时编辑器：切换工作目录、把运行时路径设为项目目录、扫描并注册全部 ToWoo 脚本、编译并装载全部 C++ 模块、装载类型扩展脚本；**只有全部模块都编译装载成功才会恢复上次打开的世界**（世界恢复依赖模块注册的类型）。因此模块构建失败时，打开项目后世界列表可能是空的。

MCP **不提供**新建/切换项目的工具；项目目录与打开操作由用户在编辑器界面完成。`editor_project_get` 可查看当前项目路径映射、模块表与已注册 ToWoo 类型。

## 2. 资源与缓存

### 缓存（`.je4cache`）

缓存是资源的预处理产物，命名 `<原始路径>.je4cache`，与源文件同目录。加载接口与直接读源文件无区别：首次加载生成缓存，之后读缓存；源文件内容或缓存格式版本变化时自动失效重建（日志出现 `Reloading ..., cache file outdated (...)`）。**原始资源不存在时缓存不做校验直接使用**（导出后的游戏只有缓存）。`editor_resource_list` 默认隐藏缓存与伴生文件，并在源条目上给出 `satellites`。

| 源资源 | 缓存内容 | 校验依据 |
| --- | --- | --- |
| 图片（png/jpg/bmp/tga 等） | 颜色空间 + 解码后的 RGBA8 像素 | 图片与可选的 `<图片>.je4texture` |
| `.je4animation` | 动作/轨道/关键帧的二进制文档 | 源文件 |
| `.je4tileset` / `.je4tilemap` | 图集/地图二进制文档 | 源文件 |
| `.shader` | 各图形后端着色器代码（HLSL/GLSL/GLSL ES/MSL/SPIR-V）与配置/反射信息 | 源文件 |
| `.wav` 音频 | 编码载荷（PCM/ADPCM/Ogg Vorbis）+ 解码信息与配置 | 源文件与可选 `<音频>.je4audio` |
| 内置生成脚本、编辑器主脚本 | 编译后的 Woolang 二进制 | 启动流程 |

- **不要手改 `.je4cache`**；生成失败不会留下有效缓存（残留的半成品永远无法通过校验，修好源文件后自动重建）。
- 导出项目时编辑器会先在编辑器进程内为全部图片、动画、瓦片集、瓦片地图、着色器与音频预生成缓存，再只把缓存打进资源镜像；导出后的游戏没有缓存生成脚本，缓存缺失/失效会导致资源加载失败。
- 日常加载会自动处理缓存，无需手动生成。REPL 里可用的预生成入口：`je::cache::generate_texture_cache / generate_animation_cache / generate_tileset_cache / generate_map_cache / generate_audio_cache`。

### 各类资源文件

- **世界 `.je4world`**：TOML，记录实体（组件序列化值、名称、父子关系、预设体关联等）与系统两组键（`systems` = 常驻系统 always、`running_systems` = 启动系统 play，文件格式键名为兼容保留）。编辑器保存/加载的世界带编辑器侧数据（如 `Editor::EntityId` 这些 `Editor::*` 组件不参与游戏运行）；加载世界用 `builtin::gaming::Loading::World::load(u, path)`（`u` 为已开启图形管线的宇宙），保存用 `Saving::World::save(w)` / `restore(u, toml)`。世界资产通过 `editor_world_*` 工具修改，不要手改 TOML。
- **预设体 `.je4entity`**：实体保存为模板；可以是完整数据，也可以是相对父预设体的差异（变体，带 `prefab` 键）。编辑器中的实体通过 `Editor::Prefab` 记录关联路径；运行时 `JEGaming::Loading::Entity::loadPrefab(w, path)` 会沿 `prefab` 键展开变体链后还原为真正的预制体实体（`world::add_prefab` 的持久模板），`load(w, path)` 同样展开变体链并直接创建普通实体。详见 `editor_prefab_*` 与 [engine-core.md](engine-core.md#预制体-prefab)。
- **动画 `.je4animation`**：TOML v2（`version = 2`；不兼容也不迁移旧版本），由 `editor_animation_*` 工具/动画编辑器写出。模型：动作（名称、`loop`=`none`/`loop`/`pingpong`、时长）→ 轨道（组件成员或着色器 uniform，`absolute`/`additive`）→ 关键帧（时刻、值、插值 `constant`/`linear`/`hermite`、`tangent`）与事件点。值类型 `int`/`float`/`vec2`/`vec3`/`vec4`/`quat4`（源文件以欧拉角度数书写）。运行时读取 `.je4cache`（自动生成）。
- **瓦片图集 `.je4tileset` / 瓦片地图 `.je4tilemap`**：TOML，编辑器工具写出。图集包含源纹理、每格瓦片 id（从 1 起、跨保存稳定不复用）、瓦片元数据（名称/通行性/自动拼接 `kind`/法线/音频遮挡/行/默认属性）、属性 schema 与附加层级；地图包含尺寸/`tile_px`/图集引用表/图层/逐格覆盖。支持自动拼接类型：`plain`、`rpgmaker_xp`、`rpgmaker_vx`、`blob47`。属性解析链：逐格覆盖 → 瓦片默认 → 图集 schema 默认；类型不符不隐式转换。
- **着色器 `.shader`**：Woolang 脚本（不是 GLSL/HLSL），用 `pkg::woshader` 的 DSL 编写（`SHARED`/`ZTEST`/`ZWRITE`/`BLEND`/`CULL` 状态、`WOSHADER_VERTEX_IN!` 等结构宏、`WOSHADER_UNIFORM!`、顶点/片元函数）；同一份源码编译到 DX11/OpenGL/GLES/WebGL/Vulkan/Metal。加载时生成各后端代码并缓存。自定义/修改后调用 `editor_shader_update`。详见 [engine-render.md](engine-render.md#着色器-shader)。
- **图片纹理**：解码为 RGBA8；默认按 sRGB 颜色贴图，法线/遮罩等非颜色数据用 `editor_texture_properties_set(path, color_space="linear")` 写 `<图片>.je4texture`。`texture2d::load(univ, path)` 首次生成/读取缓存；传入宇宙时按路径共享同一实例。
- **WAV 音频**：支持 8/16 位整数 PCM 与 32 位浮点、单/双声道。`<音频>.je4audio`（TOML）配置 `streaming`（流式播放）、`format`（PCM 档：`i8` 缺省 / `i16` / `f32`，以及 `adpcm` / `vorbis` 的有损压缩编码）与 `quality`（vorbis 0~1 缺省 0.5）；用 `editor_audio_properties_get/set` 或音频属性窗口修改。相同路径重复加载共享同一缓冲区（引用计数）；流式缓冲区共享缓存文件句柄。
- **物理配置 `.je4physics.wo`**：`import je::physics2d::config;` 后用 `PHYSICS2D_LAYER! <层号> { gravity: (x,y); substeps: ...; sleep: ...; continuous: ...; }`、`PHYSICS2D_GROUP! <组名> { 组件名; except 组件名; }`、`PHYSICS2D_COLLISIONS! { 组A, 组B; }` 声明物理层、碰撞组与碰撞关系。每个世界需要恰好一个挂 `Physics2D::Scene` 的实体其 `physics_config` 指向配置；最多 16 个碰撞组；组必须在碰撞关系中被配对才能碰撞。默认模板：层 0、空“默认组”（匹配所有实体）、`默认组, 默认组;`。
- **Workflow 集 `*.je4workflows/`**：目录含 `.gitattributes`、`editor.wo`（节点注册）、`runtime.wo`、`nodes.wo`（导入清单）、`nodes/`、`nodes/types/`；`editor_resource_create_workflow` 生成骨架，`editor_workflow_*` 操作 `.je4workflow` 原始图数据（`graph`/`extra`）。
- **原生模块 `.je4module/`**：见下节。

### 外部素材（图片、模型、音频、字体）

- **MCP 没有素材上传/导入工具**：`editor_resource_create` 只生成着色器/动画/瓦片地图/图集/物理配置/ToWoo 脚本/Workflow 等文本资产，不能创建图片、模型、音频或字体。只拿到 MCP 工具时，应让用户自行把素材文件放进项目目录（按上文摆放约定选路径）；REPL 配合 `pkg::fsys` + `pkg::filestream` 虽能写任意文件，但只用于脚本/文本，**不要用它导入二进制素材**。
- 支持的素材文件类型：
  - **图片**：`.png` / `.jpg` / `.jpeg` / `.bmp` / `.tga`（`editor_resource_open` 可打开图片属性窗口；`texture2d::load` 首次解码写入 `<图片>.je4cache`）。默认按 sRGB 颜色贴图；法线/遮罩等非颜色数据用 `editor_texture_properties_set(path, color_space="linear")` 写 `<图片>.je4texture`。行走图/精灵表可在属性窗口勾选「按纹理数组切片配置」并填 `columns`/`rows`（或 `editor_texture_properties_set(path, array_columns=..., array_rows=...)`）写入 `[texture_array]`；图片即可用 `texture_array::load(univ, path)` 加载为每格一层的 `texture_array`（缺配置或不能整除时加载失败）。
  - **模型**：通过 Assimp 导入常见模型格式（如 `.fbx`、`.obj`，以及其支持的 `.gltf`/`.glb` 等；`vertex::load`），合并全部子网格为一个 `TRIANGLES` 网格（位置/UV/法线/切线/骨骼索引与权重，76 字节顶点）；**不支持模型材质文件**，材质由实体的 `Renderer::Shaders` / `Renderer::Textures2D` / `Renderer::Color` 配置。骨骼/蒙皮数据会被读取保留，但目前没有骨骼蒙皮/骨骼动画的端到端支持（见 [engine-render.md](engine-render.md)）。
  - **音频**：仅支持 `.wav`（8/16 位整数 PCM 或 32 位浮点，单/双声道；`.je4audio` 配置 `streaming`/`format`/`quality`，见上文）。
  - **字体**：`.ttf`，UI 文本用 `UserInterface::Text.font` 指向（项目默认字体在 `@/resource/font/`）。

## 3. 原生模块

模块是以 C++ 编写的可选原生扩展，目录名 `<名字>.je4module`。项目模块放在项目目录中，由编辑器调用 CMake 构建为动态库；编辑器打开项目时装载，导出后由游戏入口装载。与引擎核心之间只通过 C API 及 C++ 封装交互。

目录约定：

```text
<名字>.je4module/
 ├─ CMakeLists.txt    构建脚本，目标名必须是 <名字>
 ├─ main.cpp          入口：导出 jeecs_module_entry / jeecs_module_leave
 ├─ loader.hpp        类型注册表：注册 components/ 与 systems/ 中的全部类型（编辑器生成）
 ├─ components/       组件，一个类型一个 <类型名>.hpp
 ├─ systems/          系统，<类型名>.hpp + <类型名>.cpp
 └─ sources/          其他源码
```

- 入口（编辑器模板生成，**不要改导出函数名**）：

```cpp
#define WOODYN_IMPL
#include "jeecs/typing.hpp"
#include "jeecs/entry.hpp"
#include "loader.hpp"

static jeecs::typing::type_unregister_guard* _module_guard;

extern "C" {
    JE_EXPORT void jeecs_module_entry(woort_Dylib* lib_instance)
    {
        _module_guard = new jeecs::typing::type_unregister_guard();
        jemodule::register_types(_module_guard);   // loader.hpp 注册本模块组件/系统
        jeecs::entry::module_entry(_module_guard); // 登记内置类型并刷新 towoo 声明
    }
    JE_EXPORT void jeecs_module_leave()
    {
        jeecs::entry::module_leave(_module_guard);
        delete _module_guard;
    }
}
```

- 类型注册名规则：`<模块名>::<类型名>`（`editor_module_type_create` 生成的 `loader.hpp` 按此注册）。组件是可拷贝、可移动构造的结构体，在静态函数 `JERefRegsiter`（源码里的拼写）中 `typing::register_member(guard, &T::field, "field")` 登记成员；系统继承 `jeecs::game_system`，按固定名字/无参 `void` 签名实现生命周期（`OnEnable`/`OnDisable`）与八个更新阶段（`PreUpdate`/`StateUpdate`/`Update`/`TransformUpdate`/`PhysicsUpdate`/`LateUpdate`/`CommitUpdate`/`GraphicUpdate`）——名字或签名写错会被静默忽略。模块类型注册后其组件会出现在 `je::towoo::components`，系统可被 `typeinfo::load("<模块名>::<系统名>")` 取得并加入世界。
- **向 Woolang 暴露自定义函数与虚拟脚本（woort C-API）**：除注册组件/系统外，在模块入口/离开函数中用 woort C API 扩展 Woolang（`#include <woort.h>`）：
  - **extern function list**：构造以 `WOORT_EXTERN_LIB_FUNC_END` 结尾的 `woort_ExternLibFunc` 数组，在 `jeecs_module_entry` 中调用 `woort_dylib_fake("<模块前缀库名>", funcs, nullptr)` 注册（库名全进程唯一、建议加模块前缀）；Woolang 脚本用 `extern("<模块前缀库名>", "函数名")` 引用。函数采用 woort 原生 ABI：参数用 `woort_int(0)` / `woort_string(0)` / `woort_gcpointer(n)` 等按槽位读取，返回值用 `woort_ret_int/real/bool/string/void/...` 写回（与引擎的 `wojeapi_*` 绑定同款，结构体/容器用 `woort_set_*` 构造并配 GC 回调）。保存返回的 fake lib 句柄，在 `jeecs_module_leave` 中 `woort_dylib_unload(handle, WOORT_DYLIB_UNREF_AND_BURY)` 清理。
  - **Woolang VFS**：`woort_vfs_create("mymodule/api.wo", source, length, true)` 把 `.wo` 文本注册进虚拟文件系统（内容会被拷贝；`enable_modify=true` 才允许重载覆盖并在离开时移除），Woolang 脚本的 import 搜索顺序最后一站会命中它；在 `jeecs_module_leave` 中 `woort_vfs_remove("mymodule/api.wo")` 清理。适合随模块提供 Woolang 封装/声明。
  - 入口导出的 `lib_instance` 是模块自身句柄，不要改名/卸载；`jeecs_module_entry` / `jeecs_module_leave` 名字与签名不要改。热重载卸载模块时，虚拟文件和 fake lib 必须在离开函数中清理，避免库名/路径残留冲突。

```cpp
#include <woort.h>

// 例如注册给 Woolang 的 add(a, b)；参数槽位 0/1，返回用 woort_ret_* 写回
static woort_api mymodule_add(void)
{
    return woort_ret_int(woort_int(0) + woort_int(1));
}
static woort_ExternLibFunc s_funcs[] = {
    woort_ExternLibFunc{"add", (void*)&mymodule_add},
    WOORT_EXTERN_LIB_FUNC_END,
};
static woort_Dylib* s_fake_lib = nullptr;
// jeecs_module_entry 内：
//   s_fake_lib = woort_dylib_fake("mymodule", s_funcs, nullptr);
//   woort_vfs_create("mymodule/api.wo", kScript, sizeof(kScript) - 1, true);
// jeecs_module_leave 内：
//   woort_vfs_remove("mymodule/api.wo");
//   if (s_fake_lib) woort_dylib_unload(s_fake_lib, WOORT_DYLIB_UNREF_AND_BURY);
```
- 编辑器工具流程：`editor_module_create` → `editor_module_type_create`（component/system）→ 改模板源码（用文件工具）→ `editor_module_build(module, config="debug")`。构建在隐藏的 `ModulePrepare` 后台线程执行 CMake，不阻塞编辑器 UI、不弹窗；debug 成功后冻结世界 → 装载新动态库 → 解冻恢复世界（**未保存世界的会话句柄会变化**）；release 仅编译（供导出）。失败返回含最近日志的错误。
- 构建环境：需要 CMake（优先环境变量 `CMAKE`，否则 `PATH`）；完整编辑器功能目前仅 Windows 提供。模块构建依赖编辑器安装的引擎头文件与 `libjoyecs`；不要在项目里假设引擎源码目录固定。
- 在脚本中使用项目模块：编辑器进程里模块装载即可用；手写入口脚本需 `je::load_module("模块名", "路径/动态库")` 并保持返回的句柄到退出（`defer` 卸载）。静态链接进引擎的模块同样要用模块名调用 `je::load_module` 才生效（路径参数不被使用）。
- 模块重载/卸载要求世界先冻结并关闭旧世界（编辑器自动做）；手动在脚本里卸载模块前也必须保证没有世界/实体依赖它注册的类型。

## 4. 编辑器行为

### 两组系统

编辑器与 `editor_world_get` 把世界系统分为两类：

- **常驻系统**（`always_systems`，世界文件键 `systems`）：编辑器中未开始调试运行也立即加入世界并持续运行；开始调试运行/导出时继续工作。渲染管线、`Translation`、`Particle`、`Tilemap` 等编辑时就要看到效果的基础系统放这里（否则编辑态或调试时没有渲染/变换结果）。
- **启动系统**（`play_systems`，世界文件键 `running_systems`）：编辑器编辑态不加入世界，仅点击开始调试运行时装载（导出后的游戏启动时也会加入）。`Animation::AnimatorSystem`、`Audio::AudioUpdatingSystem` 与只在运行时执行的玩法逻辑放这里。

`editor_world_system_add/remove/move` 的 `group` 参数对应这两组（`always` / `play`）。编辑器新建的世界默认：常驻系统 `Graphic::UnlitGraphicPipelineSystem`、`Translation::TranslationUpdatingSystem`、`Particle::ParticleSystem`；启动系统 `Animation::AnimatorSystem`、`Audio::AudioUpdatingSystem`。

### 调试运行（Play in Editor）

`editor_debug_run_start` 快照所有打开的宇宙世界、`set_enable(false)` 暂停、趁暂停把各世界启动系统（`running_systems` / `play_systems`）加入世界、关闭世界视口并进入沉浸模式，延迟几帧再恢复运行（先装系统、再启用）。运行期间：

- 默认进入沉浸模式，只保留停止条；`editor_debug_run_set_ui_visible(visible)` 切换编辑器常规 UI（等价 `Shift+F6`）。停止条同时提供暂停/继续与下一帧按钮（暂停/逐帧语义与 `editor_debug_run_set_paused` / `editor_debug_run_step` 相同）。
- 运行中可用 `editor_debug_run_set_paused(true)` 暂停游戏逻辑（只停七个逻辑阶段、保留 `GraphicUpdate` 渲染阶段，画面继续刷新，编辑器与截图可用），`editor_debug_run_set_paused(false)` 恢复；暂停态下 `editor_debug_run_step(frames?)` 推进若干完整逻辑帧（缺省 1 帧）后重新暂停。暂停前世界掩码会被记录并在恢复时还原；暂停期间新建/冻结重建的世界沿用暂停掩码。状态见 `editor_debug_run_status` 的 `paused` / `stepping`。
- 运行中可能有临时的运行期编辑视口（`runtime_editing=true`），全部运行期世界一律使用唯一 `session:<n>` 句柄（同一路径可同时存在多个实例）；拥有独立编辑历史，停止时一并回收。
- 调试运行中可直接用编辑工具修改运行期临时世界，也可用 `editor_world_create/open` 新建/打开更多运行期临时世界；运行期临时视口不支持保存/另存/重命名，`editor_world_save_all` 在调试运行中拒绝。停止调试运行后运行期改动全部丢弃，要保留的修改必须开始前于编辑态完成并保存。
- 写工具仅在冻结/恢复过渡与调试运行停止过渡期间被忙碌守卫拒绝；运行期正常（running）可编辑。
- 调试运行中可用 `editor_game_input_key` / `editor_game_input_mouse` / `editor_game_input_gamepad` 直接向引擎部署键鼠/手柄输入驱动游戏测试（`editor_game_input_get` 查窗口尺寸与当前输入状态、`editor_game_input_reset` 清理，见 [tools.md](tools.md#游戏输入交互调试运行)）；不走 OS 输入模拟，不触发编辑器快捷键。
- `editor_debug_run_stop` 关闭运行期间所有世界/临时视口，用开始前的快照重建世界与视口并恢复编辑 UI。**运行期对世界/实体的所有改动全部丢弃**（除导出/文件类操作），编辑态恢复为开始运行前的快照。

### 冻结世界（重载类型/脚本/模块）

`editor_types_reload`、`editor_towoo_recompile` 与 debug 成功的 `editor_module_build` 会：冻结全部世界（期间不能创建视口/写操作）→ 后台任务重载/编译 → 关闭旧世界、让出一帧后按快照重建世界与视口。已保存世界保持原 `@/` 句柄，**未保存世界的 `session:<n>` 句柄会变化**。快照只包含可存档数据（带 `Editor::Invisible` 的实体不进快照；调试摄像机由视口重建后补建）。

### 撤销与重做（Practice）

每个世界视口有独立编辑历史：对实体的修改封装为可撤销*动作*（Action），连续同类改动（一次拖拽）合并为一步。动作在视口逐帧更新中落实；执行失败的动作会推迟一帧重试（结构变更下一帧生效），再次失败才报错。`editor_world_history_get` 可查看历史。资源文件读写、属性写盘、编译/重载、预制体文件本体写盘、动画动作级操作、瓦片地图结构性/逐格属性/图集编辑等不进入撤销栈（工具描述为准）。检查 `editor_world_list` 的 `dirty` 标记；关闭前保存或显式 `discard=true`。

### 热更新

- **ToWoo 脚本**：编辑器打开项目时扫描并注册全部 `.je4component.wo` / `.je4system.wo`；之后每隔数秒检查**已注册**脚本的修改时间，冻结世界后只重编译变化的脚本（组件 → 刷新声明 → 系统）；组件结构变化后请用 `editor_towoo_recompile` 强制全重编译（只重编译已注册脚本，不发现新文件）。**文件工具直接新建的 ToWoo 脚本不会被自动发现**：用 `editor_towoo_register(path)` 注册单个文件或 `editor_towoo_rescan()` 扫描注册项目内全部未注册脚本（不修改文件内容；`editor_resource_create(kind=towoo_component|towoo_system, register_only=true)` 也可仅注册已有文件；`overwrite=true` 会把已有文件清空为空白模板）。`editor_towoo_list` 返回每项的 `kind`、`status`（`ok`/`failed`/`stale`/`pending`）与 `last_compile_time_ms`。
- **C++ 模块**：`editor_module_build`（或资源管理器右键“重新构建并载入”）编译后冻结、替换动态库、恢复世界。
- **类型扩展脚本**：`editor_types_reload`（菜单“编辑 → 更新类型 & 编辑器”）。
- **着色器**：`editor_shader_update`（菜单“工具 → 更新全部着色器”）；修改 `.shader` 后调用，刷新世界与瓦片地图中的同路径实例（保留用户 uniform 值）。

### 编辑器界面与快捷键（供理解状态/窗口）

- 主要面板：世界编辑视口（每世界一个窗口：游走摄像机、实体拾取、变换游标及碰撞体/2D 光源/粒子/音频/UI 手柄）、实体列表、检视面板、材质编辑器、系统列表、项目资源管理器、日志浏览器、Woolang REPL 面板、动画编辑器、瓦片地图编辑器、图集编辑器、项目导出窗口。
- 沉浸模式/调试运行会隐藏常规 ImGui 窗口（`editor_window_list` 的 `rendered=false`）；窗口几何工具无法设置未渲染窗口。
- 资源管理器默认隐藏以 `.` 开头的条目与 `.je4cache`/`.je4texture`/`.je4audio`/`.je4project`；资源列表工具遵循同样规则（`include_hidden=true` 可列出）。
- `.temp/`、`.export/` 等隐藏目录不打包进资源镜像。

## 5. 导出与资源镜像（fimg）

导出由开发者在编辑器“文件 → 导出项目...”向导手动完成——**MCP 不提供导出工具，也没有无 UI 导出入口**。向导可勾选一个或多个启动世界（也可不选；未勾选的世界仍会打包，只是不会自动加载）、分辨率与镜像分片大小（分片大小/压缩设置保存在 `.temp/export_settings.toml`）后，在后台以发布配置（CMake `RelWithDebInfo`）构建全部 C++ 模块、把脚本预编译为二进制、预生成缓存、把资源与缓存打包进资源镜像，并生成游戏入口 `@/builtin/main.wo`；最后复制引擎可执行文件（以项目名命名）、运行库与许可证到 `.export/`。

```text
.export/
 ├── fimg.je4index + fimg.<N>.je4image   资源镜像（项目文件、缓存、启动脚本）
 ├── modules/lib<模块名>.dll              RELEASE 编译的原生模块（真实文件）
 ├── <项目名>.exe + 引擎运行库
 └── licenses/
```

- 镜像键：项目文件为 `@/<相对路径>`，引擎内部着色器为 `!/builtin/shader/internal/<文件名>`。
- **打包内容**：`.wo` 预编译为二进制（失败则原文打包）；着色器、图片（含 `.je4texture` 属性）、动画、瓦片集、瓦片地图只打包预生成的 `<源>.je4cache`，不打包源文件；**其它项目文件（自定义 `.toml`/`.json`/`.csv`/文本等非缓存数据文件）会被原样打包进镜像**；启动脚本 `@/builtin/main.wo` 由向导生成；隐藏文件/目录（`.` 开头，`.export`/`.temp`/`.git`）、`.je4project`、`.dmp`、`.je4module` 源码不打包；动态库（`.dll`/`.so`/`.dylib`）以真实文件复制而非进镜像。
- **读取项目数据文件**：使用引擎文件读取接口（如 `je::file::readall`）并传 `@/` 路径；编辑器中与导出后行为一致（导出后从资源镜像读取），这是推荐统一用 `@/` 的原因。
- **启动初始化**：不要在项目里写 `@/builtin/main.wo`（导出入口由向导生成，手写属于边界行为，不是预期用法）。需要启动逻辑时，创建专用 entry 世界并挂系统（建议放启动系统 `play` 组），在系统里完成初始化（初始化 singleton、读取设置/存档、加载常驻 UI/Loading 世界等）后卸载系统实例（`w->remove_system(...)`）或关闭世界（`w->close()`）；导出向导把该世界勾选为启动世界之一。
- 镜像分片：`fimg.je4index` 清单 + 若干 `fimg.<N>.je4image`；默认启用 deflate 压缩（等级 6、最小压缩 1 KB、跳过 PNG/JPEG/ZIP/MP3/MP4 等已压缩扩展名列表、分片 128 MB）；压缩设置可在导出向导“镜像分片大小”页调整。
- 查找顺序：`@/`、`!/` 路径先把前缀替换为根目录尝试真实文件；不存在时再以**原始路径字符串**为键查默认镜像。真实文件优先于镜像。镜像只读；写操作总写磁盘。镜像查找不做路径规范化（用干净的 `/` 分隔）。
- 运行时入口：可执行文件旁有 `builtin/main.wo`（或镜像里的 `@/builtin/main.wo`）就启动游戏，否则启动内置编辑器（`builtin/editor/main.wo`）。导出入口模板 `runtime_main.wo.template` 依次做：注册 panic 窗口回调 → 装载原生模块（句柄保持到退出）→ `towoo::update_api()` → 注册 ToWoo 组件/系统 → 安装类型序列化扩展 → 设置窗口尺寸/标题 → `universe::create()` + `unsafe::init_graphic_pipeline_for_editor(u)` → 逐个加载所选启动世界并 `set_enable(true)` → `u->wait()`。多个启动世界同时启用、并行运行；跨世界画面叠放由摄像机 `Renderer::Rendqueue` 决定，覆盖层摄像机不要挂 `Camera::Clear`。

## 6. MCP 服务边界与已知限制

- **安全模型**：MCP 服务只绑定 `127.0.0.1:23365`，拒绝带 `Origin` 请求；没有鉴权、没有请求体速率限制。`woolang_repl_eval` 在编辑器主线程以编辑器全部权限运行任意代码，任何本机进程都能读写项目文件。在开放更多高风险工具前应加令牌与用户确认机制（目前尚未实现）。
- **不支持的能力**：SSE 应答（没有进度通知、服务端交互、订阅）；协议级会话（`Mcp-Session-Id` 被忽略，`GET`/`DELETE /mcp` 405）；取消（客户端断开不会中止已入队的求值与工具调用）；批量 JSON-RPC 请求；`Mcp-Name` 的 Base64 哨兵编码。
- **工具限制**：
  - 客户端超时/无进度：工具调用没有超时，但应答只有最后一次性返回；长耗时操作（模块构建、ToWoo 重编译、冻结恢复）期间客户端要等待。
  - `editor_viewport_screenshot` 只捕获世界视口调试图相机 framebuffer（场景、世界网格、视口 gizmo；不含 ImGui 工具栏/面板、调试运行画面）；输出 RGBA8→PNG；图片块大小受客户端/模型限制，可用 `include_image=false` 只看路径元数据。调试运行的游戏画面与游戏 UI、编辑器界面本身用 `editor_screen_screenshot`（截取窗口呈递的完整画面，默认存 `.temp/screenshots/screen.png`）。
  - `editor_window_set_geometry` 只支持浮动、已渲染、非模态、允许移动/缩放的窗口；docked/模态/`AutoSize`/`NO_RESIZE`/`NO_MOVE`/未渲染（沉浸模式）窗口会报错；同模板标题的多实例窗口可能歧义需用完整标题；不移动 OS 主窗口；只影响当前会话 ImGui 布局（用户数据目录 `imgui.ini`）。
  - 瓦片地图编辑器的纯 UI 交互状态（活动图层/工具/画笔/缩放等，画笔缩放、选区高亮等）未工具化；Workflow 编辑器不支持按节点类型新增节点（可克隆/写完整图）；导出、项目切换、外部程序打开不提供工具；REPL 的 `println` 输出不回传。
  - 资源写工具只允许项目目录内路径；仓库根目录的 `workpath()` 受工作目录保护；`.je4module` 目录删除需显式 `force=true`。
  - 不提供图片/模型/音频/字体素材的创建、上传或导入工具（`editor_resource_create` 仅支持文本/模板资产）；这类文件需用户自行放进项目目录。
- **Windows 限定**：编辑器完整功能（包括 C++ 模块构建）目前只在 Windows 提供；CMake 需可用（`CMAKE` 环境变量或 `PATH`）。引擎本体多平台构建与导出不在 MCP 范围。

## 7. 测试与验证建议（开发编辑器工具时）

- 编辑 `.wo` 后运行 `baozi check builtin/editor/main.wo`（编译检查，不执行脚本）。
- 实机验证可用隔离的 `out/run_root`：从构建目录取 `jedriver.exe` 与运行库、`builtin/`、`je/`、`pkg/`（或 junction），设置独立 `APPDATA`，复制完整 `NewProject`（含 `resource/editor/types.wo` 与 `editor.wo`，否则成员序列化会失败），按需在副本的 `main.wo` 里跳过项目选择窗口并 `setworkpath`/`set_runtime_path`，删除 `*.je4cache` 后用 HTTP 调 `/mcp` 与 `/repl`。不要修改用户正在使用的 `build/` 工作目录。
- 修改工具/脚本后若编辑器仍像旧逻辑，删除副本的 `builtin/editor/main.wo.je4cache` 再启动（主脚本缓存包含全部 import 模块）；新增 `.wo` 模块需要重新配置/拷贝到宿主 `builtin/`。
