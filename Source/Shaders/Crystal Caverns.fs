/*{
    "DESCRIPTION": "A flight through glowing crystal caves, raymarched in 3D. Heavy: on Low and Medium quality it takes fewer steps, on Ultra it adds soft shadows.",
    "CREDIT": "Lumen",
    "ISFVSN": "2",
    "CATEGORIES": ["Generator", "3D", "Lumen"],
    "INPUTS": [
        { "NAME": "speed", "LABEL": "Speed", "TYPE": "float", "MIN": 0.0, "MAX": 2.0, "DEFAULT": 0.6 },
        { "NAME": "density", "LABEL": "Density", "TYPE": "float", "MIN": 0.5, "MAX": 3.0, "DEFAULT": 1.4 },
        { "NAME": "glowAmount", "LABEL": "Glow", "TYPE": "float", "MIN": 0.0, "MAX": 2.0, "DEFAULT": 0.8 },
        { "NAME": "twist", "LABEL": "Twist", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.3 }
    ]
}*/

float scene (vec3 p)
{
    float a = p.z * twist * 0.25;
    p.xy = mat2 (cos (a), -sin (a), sin (a), cos (a)) * p.xy;
    vec3 q = p * density;
    float walls = abs (dot (sin (q), cos (q.yzx))) / (density * 1.7) - 0.05 - LUMEN_LOW * 0.03;   // a gyroid: endless winding caves
    float tunnel = 0.75 - length (p.xy);   // the camera's path is kept clear
    return max (walls, tunnel);
}

vec3 normalAt (vec3 p)
{
    vec2 e = vec2 (0.002, 0.0);
    return normalize (vec3 (scene (p + e.xyy) - scene (p - e.xyy),
                            scene (p + e.yxy) - scene (p - e.yxy),
                            scene (p + e.yyx) - scene (p - e.yyx)));
}

float shadow (vec3 p, vec3 dir)
{
    float lit = 1.0, t = 0.05;
    for (int i = 0; i < 24; ++i)
    {
        float d = scene (p + dir * t);
        lit = min (lit, 8.0 * d / t);
        t += clamp (d, 0.02, 0.3);
        if (lit < 0.01 || t > 4.0) break;
    }
    return clamp (lit, 0.0, 1.0);
}

void main()
{
    vec2 uv = (isf_FragNormCoord - 0.5) * vec2 (RENDERSIZE.x / RENDERSIZE.y, 1.0);
    float z = TIME * speed * 1.5;
    vec3 origin = vec3 (0.2 * sin (z * 0.3), 0.2 * cos (z * 0.23), z);
    vec3 dir = normalize (vec3 (uv, 1.1));

    int steps = LUMEN_QUALITY < 0.5 ? 40 : (LUMEN_QUALITY < 1.5 ? 64 : (LUMEN_QUALITY < 2.5 ? 96 : 160));
    float t = 0.0, glow = 0.0;
    bool hit = false;
    for (int i = 0; i < 160; ++i)
    {
        if (i >= steps) break;
        float d = scene (origin + dir * t);
        glow += 0.02 / (0.05 + abs (d) * 8.0);
        if (d < 0.001) { hit = true; break; }
        t += d * 0.9;
        if (t > 14.0) break;
    }

    vec3 col = vec3 (0.0);
    if (hit)
    {
        vec3 p = origin + dir * t;
        vec3 n = normalAt (p);
        vec3 light = normalize (vec3 (0.4, 0.7, -0.5));
        float diffuse = max (dot (n, light), 0.0);
        if (LUMEN_QUALITY > 2.5) diffuse *= 0.35 + 0.65 * shadow (p + n * 0.01, light);
        vec3 tint = lumen_palette (p.z * 0.04 + 0.15 * sin (p.x * 2.0));
        float rim = pow (1.0 - abs (dot (n, -dir)), 3.0);   // crystal edges catch the light
        vec3 edgeTint = lumen_palette (p.z * 0.04 + 0.5);
        col = tint * (0.3 + 0.9 * diffuse)
            + edgeTint * rim * (0.8 + 1.2 * LUMEN_HIGH)
            + pow (max (dot (reflect (dir, n), light), 0.0), 24.0) * 0.5;
    }

    if (! hit)
        col = lumen_palette (TIME * 0.02 + 0.3) * 0.12;   // the far end of the tunnel, not black
    col += lumen_palette (t * 0.03 + TIME * 0.02) * glow * glowAmount * 0.04 * (0.6 + LUMEN_LEVEL);
    col *= exp (-t * 0.07);   // fog
    gl_FragColor = vec4 (col, 1.0);
}
