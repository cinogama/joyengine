# je_graphic_texture_array_load

## 函数签名

```c
JE_API je_gl_texture_array_t* je_graphic_texture_array_load(
    je_gl_context_t* context,
    const char* path);
```

## 描述

从指定路径加载一个纹理数组资源：按图片属性文件 `<path>.je4texture` 中的 `[texture_array]` 切片配置把图片切成若干同尺寸图层。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `je_gl_context_t*` | 图形上下文指针；可为 `nullptr`（不参与按路径共享） |
| `path` | `const char*` | 图片文件路径，路径规则与 `je_file_open` 相同 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_texture_array_t*` | 纹理数组资源指针；缓存不可用、切片配置缺失或配置非法时返回 `nullptr` |

## 用法

`<path>.je4texture`（TOML）须提供：

```toml
[texture_array]
columns = 3
rows = 4
```

`columns` / `rows` 必须为正整数，且图片宽度能被 `columns` 整除、高度能被 `rows` 整除。每格成为一层，层号从左上角起按行优先（`layer = row * columns + column`）；每层尺寸为 `图片宽 / columns × 图片高 / rows`。

### 示例

```cpp
je_gl_texture_array_t* texture = je_graphic_texture_array_load(ctx, "@/textures/hero.png");

if (texture != nullptr) {
    // 着色器使用 texture2darray::uniform 声明采样器，tex2darray(tex, float3(u, v, layer)) 采样
    je_graphic_texture_array_close(texture);
}
```

## 注意事项

- 切片配置与颜色空间、像素一起写入图片纹理缓存 `<path>.je4cache`；缓存缺失或失效时按图片与 `<path>.je4texture` 重建（导出的运行时只携带缓存）
- 没有 `[texture_array]`、`columns`/`rows` 缺失或不是整数、非正数或不能整除图片尺寸时视为配置无效，返回 `nullptr` 并记录错误日志；不影响 `je_graphic_texture_2d_load`
- 同一路径可同时作为 2D 纹理与纹理数组加载，共享资源缓存按「路径 + 资源类别」区分
- 图形资源创建时自动获取一个引用计数；使用 `jegl_share_resource` 可增加引用计数
- 使用 `je_graphic_texture_array_close` 减少引用计数

## 相关接口

- [je_graphic_texture_array_create](je_graphic_texture_array_create.md) - 程序化创建纹理数组
- [je_graphic_texture_2d_load](je_graphic_texture_2d_load.md) - 加载 2D 纹理
- [je_graphic_texture_array_close](je_graphic_texture_2d_close.md) - 关闭纹理
- [je_file_open](../file/je_file_open.md) - 打开文件
