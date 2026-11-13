/*{
    "DESCRIPTION": "A ring of bars from the music's spectrum, in the palette's colours.",
    "CREDIT": "Lumen",
    "ISFVSN": "2",
    "CATEGORIES": ["Generator", "Audio", "Lumen"],
    "INPUTS": [
        { "NAME": "spectrum", "TYPE": "audioFFT" },
        { "NAME": "size", "LABEL": "Size", "TYPE": "float", "MIN": 0.1, "MAX": 0.45, "DEFAULT": 0.22 },
        { "NAME": "height", "LABEL": "Bar height", "TYPE": "float", "MIN": 0.0, "MAX": 0.5, "DEFAULT": 0.22 },
        { "NAME": "spin", "LABEL": "Spin", "TYPE": "float", "MIN": -1.0, "MAX": 1.0, "DEFAULT": 0.1 },
        { "NAME": "glow", "LABEL": "Glow", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.5 }
    ]
}*/

void main()
{
    vec2 p = isf_FragNormCoord - 0.5;
    p.x *= RENDERSIZE.x / RENDERSIZE.y;
    float r = length (p);
    float a = atan (p.y, p.x) / 6.2831853 + 0.5 + TIME * spin * 0.05;

    // Mirrored, so the lows meet at the top and the ring is seamless
    float bands = 64.0;
    float f = abs (fract (a) * 2.0 - 1.0);
    float band = floor (f * bands);
    float level = IMG_NORM_PIXEL (spectrum, vec2 ((band + 0.5) / bands, 0.5)).r;

    float inner = size * (1.0 + LUMEN_LOW * 0.15);
    float outer = inner + 0.01 + level * height;
    float gap = abs (fract (f * bands) - 0.5) * 2.0;
    float bar = step (inner, r) * step (r, outer) * step (gap, 0.75);

    vec3 col = lumen_palette (band / bands * 0.8 + TIME * 0.02);
    float halo = glow * 0.012 / (abs (r - inner) + 0.01) * (0.4 + LUMEN_LEVEL);
    gl_FragColor = vec4 (col * (bar + halo), 1.0);
}
