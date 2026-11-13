/*{
    "DESCRIPTION": "Looks at the picture through flowing, rippled glass. Ripples swell with the bass.",
    "CREDIT": "Lumen",
    "ISFVSN": "2",
    "CATEGORIES": ["Distortion", "Lumen"],
    "INPUTS": [
        { "NAME": "inputImage", "TYPE": "image" },
        { "NAME": "strength", "LABEL": "Strength", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.45 },
        { "NAME": "scale", "LABEL": "Scale", "TYPE": "float", "MIN": 0.5, "MAX": 8.0, "DEFAULT": 3.0 },
        { "NAME": "speed", "LABEL": "Speed", "TYPE": "float", "MIN": 0.0, "MAX": 2.0, "DEFAULT": 0.5 },
        { "NAME": "shine", "LABEL": "Shine", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.35 }
    ]
}*/

// Detail grows with Lumen's shader quality: more layers of ripples.

float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }

float noise (vec2 p)
{
    vec2 i = floor (p), f = fract (p);
    f = f * f * (3.0 - 2.0 * f);
    return mix (mix (hash (i), hash (i + vec2 (1.0, 0.0)), f.x),
                mix (hash (i + vec2 (0.0, 1.0)), hash (i + vec2 (1.0, 1.0)), f.x), f.y);
}

float field (vec2 p)
{
    int octaves = 2 + int (LUMEN_QUALITY);
    float total = 0.0, amp = 0.5;
    for (int i = 0; i < 5; ++i)
    {
        if (i >= octaves) break;
        total += noise (p) * amp;
        p = p * 2.03 + vec2 (1.7, -0.6);
        amp *= 0.5;
    }
    return total;
}

void main()
{
    vec2 uv = isf_FragNormCoord;
    vec2 aspect = vec2 (RENDERSIZE.x / RENDERSIZE.y, 1.0);
    float t = TIME * speed;
    vec2 p = uv * aspect * scale + vec2 (t * 0.3, -t * 0.2);

    float e = 0.01;
    float h  = field (p + vec2 (0.0, t * 0.5));
    float hx = field (p + vec2 (e, t * 0.5));
    float hy = field (p + vec2 (0.0, e + t * 0.5));
    vec2 normal = vec2 (hx - h, hy - h) / e;

    float amount = strength * (0.035 + 0.035 * LUMEN_LOW);
    vec4 col = IMG_NORM_PIXEL (inputImage, clamp (uv + normal * amount, 0.0, 1.0));

    float light = pow (max (0.0, dot (normalize (vec3 (normal, 1.0)), normalize (vec3 (-0.4, 0.6, 0.7)))), 24.0);
    col.rgb += light * shine * (0.6 + 0.4 * LUMEN_HIGH);
    gl_FragColor = vec4 (col.rgb, 1.0);
}
