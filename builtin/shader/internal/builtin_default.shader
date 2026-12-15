// Default shader
import pkg::std;

import je::shader;
import pkg::woshader;

using woshader;
using je::shader;

WOSHADER_VERTEX_IN!
    pub type vin: struct {
        vertex : float3,
    };
    
WOSHADER_VERTEX_TO_FRAGMENT!
    pub type v2f: struct {
        pos : float4,
    };
    
WOSHADER_FRAGMENT_OUT!
    pub type fout: struct {
        color : float4,
    };
    
pub let vert =
    \v: vin = v2f{ pos = JE_MVP * vertex_pos }
        where vertex_pos = vec4!(v.vertex, 1.)
        ;
    ;
    
pub let frag =
    \_: v2f = fout{ color = vec4!(t, 0., t, 1.) }
        where t = JE_TIME->y
        ;
    ;
