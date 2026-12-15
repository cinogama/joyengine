// UIText.shader
import pkg::std;

import je::shader;
import pkg::woshader;

using woshader;
using je::shader;

SHARED  (true);
ZTEST   (LESS);
ZWRITE  (DISABLE);
BLEND   (ADD, SRC_ALPHA, ONE_MINUS_SRC_ALPHA);
CULL    (NONE);

WOSHADER_VERTEX_IN!
    pub type vin: struct {
        vertex  : float3,
        uv      : float2,
        color   : float4,
    };

WOSHADER_VERTEX_TO_FRAGMENT!
    pub type v2f: struct {
        pos     : float4,
        uv      : float2,
        color   : float4,
    };

WOSHADER_FRAGMENT_OUT!
    pub type fout: struct {
        color   : float4,
    };

pub func vert(v: vin)
{
    return v2f{
        pos = JE_MVP * vec4!(v.vertex, 1.),
        uv = v.uv,
        color = v.color,
    };
}

let linear_clamp = Sampler2D::create(LINEAR, LINEAR, LINEAR, CLAMP, CLAMP);
WOSHADER_UNIFORM!
    let Main = texture2d::uniform(0, linear_clamp);

pub func frag(vf: v2f)
{
    return fout{
        color = vf.color * tex2d(Main, vf.uv),
    };
}
