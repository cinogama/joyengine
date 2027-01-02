# je_graphic_shader_source_load

## 函数签名

```c
JE_API je_gl_shader_t* je_graphic_shader_source_load(
    je_gl_context_t* context,
    const char* path,
    const char* src,
    bool is_virtual_file);
```

## 描述

从源码加载一个着色器实例，可创建或使用缓存文件以加速着色器的加载。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `je_gl_context_t*` | 图形上下文指针 |
| `path` | `const char*` | 着色器路径（用于缓存和标识） |
| `src` | `const char*` | 着色器源代码 |
| `is_virtual_file` | `bool` | `src` 是否为虚拟文件：`path` 上并不存在与 `src` 对应的源码文件。决定缓存用什么校验，见注意事项 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_shader_t*` | 着色器资源指针；若加载失败返回 `nullptr` |

## 用法

此函数用于从内存中的源代码字符串加载着色器。

### 示例

```cpp
const char* shader_src = R"(
// JoyEngine Shader Source
import je/shader;

ZTEST   (LESS);
ZWRITE  (ENABLE);
BLEND   (SRC_ALPHA, ONE_MINUS_SRC_ALPHA);
CULL    (BACK);

shader main
{
    // vertex shader
    // fragment shader
}
)";

je_gl_shader_t* shader = je_graphic_shader_source_load(
    ctx,
    "@/shaders/custom.shader",
    shader_src,
    true    // 虚拟文件：源码在内存里，缓存以 src 的 crc64 校验
);

if (shader != nullptr) {
    // 使用着色器...
    je_graphic_shader_close(shader);
}
```

## 注意事项

- 图形资源创建时自动获取一个引用计数
- 使用 `jegl_share_resource` 可增加引用计数
- 使用 `je_graphic_shader_close` 可减少引用计数
- 当引用计数变为 0 时，资源将被释放
- `is_virtual_file` **不决定是否创建缓存**——两种取值都会创建 / 使用缓存（写在 `path` 旁的 `.je4cache`），它只决定缓存用什么校验：
  - `true`：缓存以 `src` 本身的 crc64 校验，`path` 只是缓存的名字。源码在内存里（`path` 上没有对应文件）时必须用这个值，例如 `graphic::shader::create`
  - `false`：缓存以 `path` 上源码文件的 crc64 校验（`je_graphic_shader_load` 读出文件内容后就是这样转调的）。`path` 上没有该文件时缓存创建失败并告警一次，着色器仍能正常加载

## 相关接口

- [je_graphic_shader_load](je_graphic_shader_load.md) - 从文件加载着色器
- [je_graphic_shader_close](je_graphic_shader_close.md) - 关闭着色器
- [je_graphic_resource_handle_share](je_graphic_resource_handle_share.md) - 增加资源引用计数
