# je_srp_camera_frustum_test_aabb

## 函数签名

```c
JE_API bool je_srp_camera_frustum_test_aabb(
    const je_srp_camera_data_t* camera,
    const float min[3],
    const float max[3]);
```

## 描述

轴对齐包围盒与相机视锥相交（或位于其内）时返回 `true`。视锥平面取自相机数据的 `frustum_plane_normals / distances`，在相机矩阵更新后由 `view_projection` 提取，是 **GPU 实际裁剪**的 6 个平面，顺序为左、右、下、上、近、远，法向指向视锥内部。近平面是裁剪空间 z = 0 的那个面（引擎的 NDC z ∈ [0, 1]，所有后端一致）：透视相机落在视图空间 z = znear；正交相机落在 z = 0——`ortho_projection` 本身不在 znear 处裁剪，相机原点前方的物体都不会被近平面剔除。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `camera` | `const je_srp_camera_data_t*` | 相机数据 |
| `min` | `const float[3]` | 包围盒最小角，世界坐标 |
| `max` | `const float[3]` | 包围盒最大角，世界坐标 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | 相交或在内为 `true`，即不应被剔除 |

## 注意事项

- 判定取每个平面的正向顶点，包围盒完全在任一平面负侧时为 `false`
- C++ 侧有接受 `math::vec3` 的重载 `jeecs::graphic::srp::frustum_test_aabb`

## 相关接口

- [je_srp_camera_frustum_test_sphere](je_srp_camera_frustum_test_sphere.md) - 包围球版本
