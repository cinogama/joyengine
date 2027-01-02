# je_srp_camera_frustum_test_sphere

## 函数签名

```c
JE_API bool je_srp_camera_frustum_test_sphere(
    const je_srp_camera_data_t* camera,
    const float center[3],
    float radius);
```

## 描述

包围球与相机视锥相交（或位于其内）时返回 `true`。视锥平面取自相机数据的 `frustum_plane_normals / distances`，在相机矩阵更新后由 `view_projection` 提取。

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
