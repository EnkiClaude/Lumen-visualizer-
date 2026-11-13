/*{
    "DESCRIPTION": "A soft glow around the bright parts, with coloured fringes. Glows harder on hits.",
    "CREDIT": "Lumen",
    "ISFVSN": "2",
    "CATEGORIES": ["Glow", "Lumen"],
    "INPUTS": [
        { "NAME": "inputImage", "TYPE": "image" },
        { "NAME": "amount", "LABEL": "Glow", "TYPE": "float", "MIN": 0.0, "MAX": 2.0, "DEFAULT": 0.8 },
        { "NAME": "radius", "LABEL": "Radius", "TYPE": "float", "MIN": 0.002, "MAX": 0.06, "DEFAULT": 0.02 },
        { "NAME": "threshold", "LABEL": "Threshold", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.45 },
        { "NAME": "fringe", "LABEL": "Fringe", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.4 }
    ]
}*/

// Samples on a spiral: 10 at Low, up to 48 at Ultra. The heaviest built-in filter.

vec3 bright (vec2 uv)
{
    vec3 c = IMG_NORM_PIXEL (inputImage, uv).rgb;
    float l = max (c.r, max (c.g, c.b));
    return c * smoothstep (threshold, threshold + 0.25, l);
}

void main()
{
    vec2 uv = isf_FragNormCoord;
    vec4 base = IMG_NORM_PIXEL (inputImage, uv);
    int taps = LUMEN_QUALITY < 0.5 ? 10 : (LUMEN_QUALITY < 1.5 ? 18 : (LUMEN_QUALITY < 2.5 ? 28 : 48));
    vec2 aspect = vec2 (RENDERSIZE.y / RENDERSIZE.x, 1.0);
    float r = radius * (1.0 + LUMEN_ONSET * 0.8);

    vec3 glow = vec3 (0.0);
    float weight = 0.0;
    for (int i = 0; i < 48; ++i)
    {
        if (i >= taps) break;
        float f = (float (i) + 0.5) / float (taps);
        float angle = float (i) * 2.39996;
        vec2 offset = vec2 (cos (angle), sin (angle)) * aspect * sqrt (f) * r;
        float w = 1.0 - f;
        vec2 split = offset * fringe * 0.35;
        glow.r += bright (uv + offset + split).r * w;
        glow.g += bright (uv + offset).g * w;
        glow.b += bright (uv + offset - split).b * w;
        weight += w;
    }

    glow /= max (weight, 0.001);
    gl_FragColor = vec4 (base.rgb + glow * amount * 1.6, 1.0);
}
