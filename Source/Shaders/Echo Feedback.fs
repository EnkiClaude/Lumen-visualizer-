/*{
    "DESCRIPTION": "The picture leaves trails that zoom, turn and change colour as they fade.",
    "CREDIT": "Lumen",
    "ISFVSN": "2",
    "CATEGORIES": ["Feedback", "Lumen"],
    "INPUTS": [
        { "NAME": "inputImage", "TYPE": "image" },
        { "NAME": "feedback", "LABEL": "Trails", "TYPE": "float", "MIN": 0.0, "MAX": 0.98, "DEFAULT": 0.85 },
        { "NAME": "zoom", "LABEL": "Zoom", "TYPE": "float", "MIN": -0.05, "MAX": 0.05, "DEFAULT": 0.012 },
        { "NAME": "turn", "LABEL": "Turn", "TYPE": "float", "MIN": -0.05, "MAX": 0.05, "DEFAULT": 0.006 },
        { "NAME": "hueDrift", "LABEL": "Colour drift", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.3 }
    ],
    "PASSES": [
        { "TARGET": "trails", "PERSISTENT": true, "FLOAT": true },
        {}
    ]
}*/

vec3 hueTurn (vec3 c, float a)
{
    const vec3 k = vec3 (0.57735);
    float cs = cos (a);
    return c * cs + cross (k, c) * sin (a) + k * dot (k, c) * (1.0 - cs);
}

void main()
{
    vec2 uv = isf_FragNormCoord;
    vec4 live = IMG_NORM_PIXEL (inputImage, uv);

    if (PASSINDEX == 0)
    {
        // The last frame's trails, pushed in (or out) and turned a little
        vec2 p = uv - 0.5;
        p.x *= RENDERSIZE.x / RENDERSIZE.y;
        float a = turn * (1.0 + LUMEN_MID);
        p = mat2 (cos (a), -sin (a), sin (a), cos (a)) * p / (1.0 + zoom * (1.0 + LUMEN_LOW));
        p.x /= RENDERSIZE.x / RENDERSIZE.y;
        vec3 old = IMG_NORM_PIXEL (trails, p + 0.5).rgb;
        old = hueTurn (old, hueDrift * 0.08);
        gl_FragColor = vec4 (max (live.rgb, old * feedback), 1.0);
    }
    else
    {
        gl_FragColor = vec4 (IMG_THIS_NORM_PIXEL (trails).rgb, 1.0);
    }
}
