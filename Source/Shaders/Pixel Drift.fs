/*{
    "DESCRIPTION": "Blocks of the picture slip and smear on each hit, like a corrupted video file.",
    "CREDIT": "Lumen",
    "ISFVSN": "2",
    "CATEGORIES": ["Glitch", "Lumen"],
    "INPUTS": [
        { "NAME": "inputImage", "TYPE": "image" },
        { "NAME": "amount", "LABEL": "Amount", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.5 },
        { "NAME": "blockSize", "LABEL": "Block size", "TYPE": "float", "MIN": 4.0, "MAX": 64.0, "DEFAULT": 24.0 },
        { "NAME": "smear", "LABEL": "Smear", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.5 },
        { "NAME": "colourSplit", "LABEL": "Colour split", "TYPE": "float", "MIN": 0.0, "MAX": 1.0, "DEFAULT": 0.3 }
    ]
}*/

float hash (vec2 p) { return fract (sin (dot (p, vec2 (12.9898, 78.233))) * 43758.5453); }

void main()
{
    vec2 uv = isf_FragNormCoord;
    vec2 block = floor (gl_FragCoord.xy / blockSize);
    float tick = floor (TIME * 12.0);
    float hit = clamp (LUMEN_ONSET * 1.5, 0.0, 1.0) * amount;

    float r = hash (block + tick);
    float moved = step (1.0 - hit * 0.6, r);
    vec2 shift = (vec2 (hash (block + tick + 3.1), hash (block + tick + 7.7)) - 0.5) * 0.2 * moved;
    shift.y *= 0.2;
    shift.x += moved * smear * 0.1 * sin (uv.y * 40.0 + TIME * 3.0);

    float split = colourSplit * 0.01 * (moved + hit);
    vec2 p = uv + shift;
    vec3 col = vec3 (IMG_NORM_PIXEL (inputImage, p + vec2 (split, 0.0)).r,
                     IMG_NORM_PIXEL (inputImage, p).g,
                     IMG_NORM_PIXEL (inputImage, p - vec2 (split, 0.0)).b);
    gl_FragColor = vec4 (col, 1.0);
}
