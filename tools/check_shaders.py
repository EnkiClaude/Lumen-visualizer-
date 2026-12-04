#!/usr/bin/env python3
"""Checks Lumen's GLSL shaders against the GLSL 1.50 spec with glslangValidator.

Graphics drivers differ in how strictly they read shaders: one may accept code that
another (macOS's, for example) rejects, leaving the visuals blank. This compiles each
shader the way Lumen does on macOS (JUCE translates legacy GLSL to version 150) and
reports any errors.

    python3 tools/check_shaders.py        (needs glslangValidator: brew/apt install glslang)
"""
import pathlib, re, subprocess, sys, tempfile

SOURCES = ["Source/VisualizerComponent.cpp", "Source/ParticleSystem.cpp", "Source/ShaderRenderer.cpp", "Source/CymaticsRenderer.cpp", "Source/CellCulture.cpp"]
root = pathlib.Path(__file__).resolve().parent.parent
failed = False

with tempfile.TemporaryDirectory() as folder:
    for source in SOURCES:
        text = (root / source).read_text()
        shaders = re.findall(r'const char\* (\w+) = R"\((.*?)\)";', text, re.S)
        # The scene source also builds the media pass, with MEDIA_PASS defined.
        shaders += [(name + "_MediaPass", "#define MEDIA_PASS 1\n" + code) for name, code in shaders if name == "sceneFragmentShader"]

        for name, code in shaders:
            if "Vertex" in name or name == "vertexShader":
                # JUCE's vertex translation: attribute -> in, varying -> out
                code = "#version 150\n" + code.replace("attribute", "in").replace("varying", "out")
                path = pathlib.Path(folder, name + ".vert")
            else:
                # Fragment translation: varying -> in, texture2D -> texture, gl_FragColor -> fragColor
                code = ("#version 150\nout vec4 fragColor;\n"
                        + code.replace("varying", "in").replace("texture2D", "texture").replace("gl_FragColor", "fragColor"))
                path = pathlib.Path(folder, name + ".frag")

            path.write_text(code)
            result = subprocess.run(["glslangValidator", str(path)], capture_output=True, text=True)
            ok = result.returncode == 0
            failed |= not ok
            print(f"{'ok    ' if ok else 'FAILED'} {source}: {name}")
            if not ok:
                print("\n".join("    " + line for line in result.stdout.splitlines() if "ERROR" in line))

sys.exit(1 if failed else 0)
