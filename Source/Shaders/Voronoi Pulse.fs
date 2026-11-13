/*{
    "DESCRIPTION": "Living cells in the palette's colours, pulsing with the bass and flashing on hits.",
    "CREDIT": "Lumen",
    "ISFVSN": "2",
    "CATEGORIES": ["Generator", "Lumen"],
    "INPUTS": [
        { "NAME": "cells", "LABEL": "Cells", "TYPE": "float", "MIN": 2.0, "MAX": 20.0, "DEFAULT": 7.0 },
        { "NAME": "speed", "LABEL": "Speed", "TYPE": "float", "MIN": 0.0, "MAX": 2.0, "DEFAULT": 0.5 },
        { "NAME": "edges", "LABEL": "Edges", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.6 },
        { "NAME": "pulse", "LABEL": "Pulse", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.6 }
    ]
}*/

vec2 hash2 (vec2 p)
{
    p = vec2 (dot (p, vec2 (127.1, 311.7)), dot (p, vec2 (269.5, 183.3)));
    return fract (sin (p) * 43758.5453);
}

void main()
{
    vec2 p = isf_FragNormCoord * vec2 (RENDERSIZE.x / RENDERSIZE.y, 1.0) * cells;
    vec2 cell = floor (p), f = fract (p);
    float nearest = 8.0, second = 8.0;
    vec2 id = vec2 (0.0);

    for (int y = -1; y <= 1; ++y)
    for (int x = -1; x <= 1; ++x)
    {
        vec2 g = vec2 (float (x), float (y));
        vec2 o = hash2 (cell + g);
        o = 0.5 + 0.45 * sin (TIME * speed + 6.2831 * o);
        float d = length (g + o - f);
        if (d < nearest) { second = nearest; nearest = d; id = cell + g; }
        else if (d < second) { second = d; }
    }

    float seed = hash2 (id).x;
    vec3 col = lumen_palette (seed + TIME * 0.03);
    float beat = 1.0 - LUMEN_BEAT;
    col *= 0.35 + 0.65 * smoothstep (0.0, 0.8, 1.0 - nearest) * (1.0 + pulse * LUMEN_LOW * 1.5);
    float border = 1.0 - smoothstep (0.0, 0.06 + 0.05 * LUMEN_ONSET, second - nearest);
    col = mix (col, vec3 (1.0), border * edges * (0.5 + 0.5 * beat));
    gl_FragColor = vec4 (col, 1.0);
}
