# je_srp_camera_frustum_test_sphere

## 函数签名

```c
JE_API bool je_srp_camera_frustum_test_sphere(
    const je_srp_camera_data_t* camera,
    const float center[3],
    float radius);
```

## 描述

包围球与相机视锥相交（或位于其内）时返回 `true`。视锥平面取自相机数据的 `frustum_plane_normals / distances`，在相机矩阵更新后由 `view_projection` 提取，是 **GPU 实际裁剪**的 6 个平面，顺序为左、右、下、上、近、远，法向指向视锥内部。近平面是裁剪空间 z = 0 的那个面（引擎的 NDC z ∈ [0, 1]，所有后端一致）：透视相机落在视图空间 z = znear；正交相机落在 z = 0——`ortho_projection` 本身不在 znear 处裁剪，相机原点前方的物体都不会被近平面剔除。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `camera` | `const je_srp_camera_data_t*` | 相机数据 |
| `center` | `const float[3]` | 包围球心，世界坐标 |
| `radius` | `float` | 包围球半径 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | 相交或在内为 `true`，即不应被剔除 |

## 注意事项

- 剔除是管线自己的 pass 的事：在切片迭代中对每一行取边界、调用本函数；SRP 不替管线筛选
- C++ 侧有接受 `math::vec3` 的重载 `jeecs::graphic::srp::frustum_test_sphere`

## 相关接口

- [je_srp_camera_frustum_test_aabb](je_srp_camera_frustum_test_aabb.md) - 轴对齐包围盒版本
