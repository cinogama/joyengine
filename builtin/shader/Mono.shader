// Mono.shader
import pkg::std;

import je::shader;
import pkg::woshader;

using woshader;
using je::shader;

SHARED  (true);
ZTEST   (LESS);
ZWRITE  (ENABLE);
CULL    (NONE);

WOSHADER_VERTEX_IN!
    pub type vin: struct {
        vertex  : float3,
    };
    
WOSHADER_VERTEX_TO_FRAGMENT!
    pub type v2f: struct {
        pos     : float4,
    };
    
WOSHADER_FRAGMENT_OUT!
    pub type fout: struct {
        color   : float4,
    };
    
pub func vert(v: vin)
{
    return v2f{
        pos = JE_MVP * vec4!(v.vertex, 1.),
    };
}

pub func frag(_: v2f)
{
    return fout{
        color = JE_COLOR,
    };
}
