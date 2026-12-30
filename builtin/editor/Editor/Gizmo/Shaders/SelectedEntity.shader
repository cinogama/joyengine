// SelectedEntity.shader
// 选中实体高亮：沿精灵 alpha 轮廓外侧绘制一圈屏幕像素厚度恒定的橙色描边。
// 绘制几何为实体四边形四周各外扩若干像素后的四边形（GizmoDrawing.wo 按
// 摄像机投影换算外扩量），片元先用 JE_OUTLINE_PAD 把几何 UV 映射回实体
// 原始 UV，再在 8 邻域内采样实体纹理 alpha：
//   - 轮廓内像素（实体自身会渲染的像素）输出全透明，不覆盖实体颜色；
//   - 轮廓外但在描边宽度内的像素输出描边色。
// 因此高亮不会改变实体本身的渲染颜色。
import pkg::std;

import je::shader;
import pkg::woshader;

using woshader;
using je::shader;

SHARED  (true);
ZTEST   (ALWAYS);
ZWRITE  (DISABLE);
BLEND   (ADD, SRC_ALPHA, ONE_MINUS_SRC_ALPHA);
CULL    (NONE);

WOSHADER_VERTEX_IN!
    pub type vin: struct {
        vertex  : float3,
        uv      : float2,
    };

WOSHADER_VERTEX_TO_FRAGMENT!
    pub type v2f: struct {
        pos     : float4,
        uv      : float2,
    };

WOSHADER_FRAGMENT_OUT!
    pub type fout: struct {
        color   : float4,
    };

// 外扩边占外扩后四边形 UV 的比例（x/y 分量分别为两轴），
// 用于把几何 UV 还原为实体原始 UV
WOSHADER_UNIFORM!
    pub let JE_OUTLINE_PAD = vec2!(0., 0.);
// 描边厚度（屏幕像素）
WOSHADER_UNIFORM!
    pub let JE_OUTLINE_WIDTH = vec1!(2.5);

let NearestSampler = Sampler2D::create(NEAREST, NEAREST, NEAREST, CLAMP, CLAMP);
WOSHADER_UNIFORM!
    let Main = texture2d::uniform(0, NearestSampler);

pub func vert(v: vin)
{
    return v2f{
        pos = JE_MVP * vec4!(v.vertex, 1.),
        uv = v.uv,
    };
}

// 实体原始 UV 处的轮廓覆盖：实体四边形内且纹理 alpha 大于 0 记为 1，
// 否则为 0。四边形外（外扩几何边带）按透明处理，避免 clamp 采样把
// 纹理边缘像素误当成轮廓。
WOSHADER_FUNCTION!
    func silhouette(
        uv : float2)
    {
        let in_x = step(uv->x, 0.) * step(1., uv->x);
        let in_y = step(uv->y, 0.) * step(1., uv->y);
        let alpha = tex2d(Main, uvtrans(uv, JE_UV_TILING, JE_UV_OFFSET))->w;
        return step(alpha, 0.001) * in_x * in_y;
    }

// 8 邻域轮廓覆盖：以 uv 为中心、半径 radius（屏幕像素）的 8 个采样点中
// 任意一点落在轮廓内即返回 1。du/dv 为每屏幕像素在原始 UV 空间的步进
// （ddx/ddy），据此抵消实体缩放与旋转，让描边厚度以屏幕像素计。
WOSHADER_FUNCTION!
    func outline_coverage(
        uv      : float2,
        du      : float2,
        dv      : float2,
        radius  : float)
    {
        let diag = radius * 0.70710678;
        let n0 = max(
            silhouette(uv + du * radius),
            silhouette(uv - du * radius));
        let n1 = max(
            silhouette(uv + dv * radius),
            silhouette(uv - dv * radius));
        let n2 = max(
            silhouette(uv + du * diag + dv * diag),
            silhouette(uv - du * diag - dv * diag));
        let n3 = max(
            silhouette(uv + du * diag - dv * diag),
            silhouette(uv - du * diag + dv * diag));
        return max(max(n0, n1), max(n2, n3));
    }

pub func frag(vf: v2f)
{
    // 把外扩四边形的几何 UV 映射回实体原始 UV（[0,1] 覆盖实体四边形）
    let src_uv = (vf.uv - JE_OUTLINE_PAD) / (vec2!(1., 1.) - JE_OUTLINE_PAD * 2.);
    // 轮廓内不绘制；轮廓外仅在描边宽度内绘制。颜色为 sRGB 设计色
    // (1, 0.5, 0) 预转换到线性的值，最终由 sRGB 交换链编码。
    let inside = silhouette(src_uv);
    let ring = outline_coverage(
        src_uv, ddx(src_uv), ddy(src_uv), JE_OUTLINE_WIDTH) * (1. - inside);
    return fout{
        color = ring * vec4!(1., 0.214041, 0., 0.9),
    };
}
