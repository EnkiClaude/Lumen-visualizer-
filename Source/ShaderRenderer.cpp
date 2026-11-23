#include "ShaderRenderer.h"

using namespace juce::gl;

namespace
{
    const char* quadVertexShader = R"(
        attribute vec2 position;
        void main()
        {
            gl_Position = vec4 (position, 0.0, 1.0);
        }
    )";

    // A slot's picture over the one below it, with its blend mode and mix.
    const char* blendFragmentShader = R"(
        uniform sampler2D uBase;
        uniform sampler2D uLayer;
        uniform vec2  uResolution;
        uniform float uMix;
        uniform float uBlend;   // Params::mediaBlendNames: Screen, Add, Normal, Multiply, Difference, Lighten

        void main()
        {
            vec2 st = gl_FragCoord.xy / uResolution;
            vec3 s = texture2D (uBase, st).rgb;
            vec3 c = texture2D (uLayer, st).rgb;
            vec3 b;
            if (uBlend < 0.5)      b = 1.0 - (1.0 - clamp (s, 0.0, 1.0)) * (1.0 - clamp (c, 0.0, 1.0));
            else if (uBlend < 1.5) b = s + c;
            else if (uBlend < 2.5) b = c;
            else if (uBlend < 3.5) b = s * c;
            else if (uBlend < 4.5) b = abs (s - c);
            else                   b = max (s, c);
            gl_FragColor = vec4 (mix (s, b, uMix), 1.0);
        }
    )";

    constexpr int normalBlend = 2;

    std::unique_ptr<juce::OpenGLShaderProgram> compile (juce::OpenGLContext& context, const juce::String& vertex,
                                                        const juce::String& fragment, juce::String& error)
    {
        auto program = std::make_unique<juce::OpenGLShaderProgram> (context);

        // On 3.2 core contexts texture2D is gone in the vertex stage too (JUCE only renames it
        // in fragment shaders).
        auto v = juce::OpenGLHelpers::translateVertexShaderToV3 (vertex);
        if (v.startsWith ("#version"))
            v = v.replace ("texture2D", "texture");

        if (! program->addVertexShader (v) || ! program->addFragmentShader (juce::OpenGLHelpers::translateFragmentShaderToV3 (fragment)))
        {
            error = program->getLastError().trim();
            return {};
        }

        glBindAttribLocation (program->getProgramID(), 0, "position");
        if (! program->link())
        {
            error = program->getLastError().trim();
            return {};
        }
        return program;
    }

    void drawQuad (juce::uint32 vao)
    {
        glBindVertexArray (vao);
        glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray (0);
    }
}

ShaderRenderer::~ShaderRenderer()
{
    // release() must have been called on the GL thread; nothing to do without a context.
}

//==============================================================================
void ShaderRenderer::ensure (Buffer& buffer, int width, int height)
{
    width = juce::jlimit (1, 8192, width);
    height = juce::jlimit (1, 8192, height);
    if (buffer.framebuffer != 0 && buffer.width == width && buffer.height == height)
        return;

    releaseBuffer (buffer);
    glGenTextures (1, &buffer.texture);
    glBindTexture (GL_TEXTURE_2D, buffer.texture);
    glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenFramebuffers (1, &buffer.framebuffer);
    glBindFramebuffer (GL_FRAMEBUFFER, buffer.framebuffer);
    glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, buffer.texture, 0);
    glClearColor (0.0f, 0.0f, 0.0f, 1.0f);
    glClear (GL_COLOR_BUFFER_BIT);
    glBindTexture (GL_TEXTURE_2D, 0);
    buffer.width = width;
    buffer.height = height;
}

void ShaderRenderer::releaseBuffer (Buffer& buffer)
{
    if (buffer.framebuffer != 0) glDeleteFramebuffers (1, &buffer.framebuffer);
    if (buffer.texture != 0)     glDeleteTextures (1, &buffer.texture);
    buffer = {};
}

void ShaderRenderer::releaseSlot (SlotState& st)
{
    st.program.reset();
    for (auto& target : st.targets)
        for (auto& buffer : target.buffers)
            releaseBuffer (buffer);
    st.targets.clear();
    releaseBuffer (st.output);
    releaseBuffer (st.blended);
}

void ShaderRenderer::release()
{
    for (auto& st : slots)
    {
        releaseSlot (st);
        st = {};
    }
    blendProgram.reset();

    for (auto* texture : { &waveformTexture, &spectrumTexture })
    {
        if (*texture != 0)
            glDeleteTextures (1, texture);
        *texture = 0;
    }

    if (queries[0][0] != 0)
        for (auto& set : queries)
            glDeleteQueries ((GLsizei) set.size(), set.data());
    queries = {};
    queryPending = {};
}

//==============================================================================
void ShaderRenderer::prepare (juce::OpenGLContext& context, SlotState& st, const CustomShaders::Slot& info)
{
    releaseSlot (st);
    st.version = info.version;
    st.retries = info.retries;
    st.shader = info.shader;
    st.error.clear();
    st.time = 0.0f;
    st.frameIndex = 0;
    st.gpuMs = 0.0f;
    st.heavyFrames = 0;
    st.tooHeavy = false;

    if (st.shader == nullptr)
        return;

    st.program = compile (context, st.shader->vertex, st.shader->fragment, st.error);

    for (const auto& pass : st.shader->passes)
    {
        if (pass.target.isEmpty())
            continue;

        auto existing = std::find_if (st.targets.begin(), st.targets.end(), [&] (const PassTarget& t) { return t.name == pass.target; });
        if (existing == st.targets.end())
        {
            PassTarget target;
            target.name = pass.target;
            target.persistent = pass.persistent;
            st.targets.push_back (std::move (target));
        }
        else
        {
            existing->persistent = existing->persistent || pass.persistent;
        }
    }
}

void ShaderRenderer::updateAudioTextures (const Frame& frame)
{
    auto upload = [] (juce::uint32& texture, const float* data, int size, bool centred)
    {
        if (data == nullptr || size <= 0)
            return;

        std::vector<float> values ((size_t) size);
        for (int i = 0; i < size; ++i)
            values[(size_t) i] = centred ? data[i] * 0.5f + 0.5f : data[i];   // ISF audio sits around 0.5

        if (texture == 0)
        {
            glGenTextures (1, &texture);
            glBindTexture (GL_TEXTURE_2D, texture);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D (GL_TEXTURE_2D, 0, GL_R32F, size, 1, 0, GL_RED, GL_FLOAT, values.data());
        }
        else
        {
            glBindTexture (GL_TEXTURE_2D, texture);
            glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, size, 1, GL_RED, GL_FLOAT, values.data());
        }
        glBindTexture (GL_TEXTURE_2D, 0);
    };

    upload (waveformTexture, frame.waveform, frame.waveformSize, true);
    upload (spectrumTexture, frame.spectrum, frame.spectrumSize, false);
}

//==============================================================================
void ShaderRenderer::drawSlot (SlotState& st, const CustomShaders::Slot& info, const Frame& frame, int slot, int tier,
                               int width, int height)
{
    const auto& shader = *st.shader;
    auto& program = *st.program;
    const auto scale = CustomShaders::tierScales[juce::jlimit (0, 3, tier)];
    const auto renderWidth = juce::jmax (16, juce::roundToInt ((float) width * scale));
    const auto renderHeight = juce::jmax (16, juce::roundToInt ((float) height * scale));

    st.time = (float) juce::jmax (0.0, (juce::Time::getMillisecondCounterHiRes() - info.loadedMs) * 0.001);   // the same in both views
    const auto sliders = shader.sliderInputs();

    // Each input's value: A to D for the first float inputs, otherwise as set in the sidebar,
    // otherwise the shader's default.
    auto valueOf = [&] (int index) -> std::array<float, 4>
    {
        const auto& input = shader.inputs[(size_t) index];
        if (const auto k = std::find (sliders.begin(), sliders.end(), index); k != sliders.end())
        {
            const auto t = frame.sliders[(size_t) slot][(size_t) (k - sliders.begin())];
            return { input.minimum[0] + (input.maximum[0] - input.minimum[0]) * t };
        }
        if (const auto set = info.values.find (input.name); set != info.values.end())
            return set->second;
        return input.defaults;
    };

    std::map<juce::String, double> expressionInputs;
    for (int i = 0; i < (int) shader.inputs.size(); ++i)
        if (shader.inputs[(size_t) i].type != IsfShader::Type::image)
            expressionInputs[shader.inputs[(size_t) i].name] = valueOf (i)[0];

    const auto now = juce::Time::getCurrentTime();
    const auto secondsToday = (float) (now.getHours() * 3600 + now.getMinutes() * 60 + now.getSeconds()) + (float) now.getMilliseconds() * 0.001f;

    Buffer* last = &st.output;
    for (int p = 0; p < (int) shader.passes.size(); ++p)
    {
        const auto& pass = shader.passes[(size_t) p];

        // Where this pass draws: its named buffer, or the slot's output
        PassTarget* target = nullptr;
        Buffer* dest = &st.output;
        auto passWidth = renderWidth, passHeight = renderHeight;
        if (pass.width.isNotEmpty())
            if (const auto w = IsfShader::evaluate (pass.width, renderWidth, renderHeight, expressionInputs); w > 0.0)
                passWidth = juce::jmax (1, (int) std::floor (w));
        if (pass.height.isNotEmpty())
            if (const auto h = IsfShader::evaluate (pass.height, renderWidth, renderHeight, expressionInputs); h > 0.0)
                passHeight = juce::jmax (1, (int) std::floor (h));

        if (pass.target.isNotEmpty())
        {
            for (auto& t : st.targets)
                if (t.name == pass.target)
                    target = &t;
            if (target == nullptr)
                continue;

            const auto write = target->persistent ? 1 - target->readable : target->readable;
            ensure (target->buffers[(size_t) write], passWidth, passHeight);
            if (target->persistent)
                ensure (target->buffers[(size_t) (1 - write)], passWidth, passHeight);   // same size, so the last frame reads right
            dest = &target->buffers[(size_t) write];
        }
        else
        {
            ensure (st.output, renderWidth, renderHeight);
        }

        glBindFramebuffer (GL_FRAMEBUFFER, dest->framebuffer);
        glViewport (0, 0, dest->width, dest->height);
        program.use();

        program.setUniform ("PASSINDEX", (GLint) p);
        program.setUniform ("RENDERSIZE", (GLfloat) dest->width, (GLfloat) dest->height);
        program.setUniform ("TIME", st.time);
        program.setUniform ("TIMEDELTA", frame.dt);
        program.setUniform ("FRAMEINDEX", (GLint) st.frameIndex);
        program.setUniform ("DATE", (GLfloat) now.getYear(), (GLfloat) (now.getMonth() + 1), (GLfloat) now.getDayOfMonth(), secondsToday);
        program.setUniform ("LUMEN_LOW", frame.low);
        program.setUniform ("LUMEN_MID", frame.mid);
        program.setUniform ("LUMEN_HIGH", frame.high);
        program.setUniform ("LUMEN_LEVEL", frame.level);
        program.setUniform ("LUMEN_ONSET", frame.onset);
        program.setUniform ("LUMEN_BEAT", frame.beat);
        program.setUniform ("LUMEN_QUALITY", (GLfloat) tier);
        if (frame.paletteStops != nullptr)
            if (const auto location = glGetUniformLocation (program.getProgramID(), "LUMEN_STOPS"); location >= 0)
                glUniform3fv (location, 6, frame.paletteStops);

        // Textures: the picture for image inputs, the audio, and the passes' buffers
        auto unit = 0;
        auto bindImage = [&] (const juce::String& name, juce::uint32 texture, int w, int h)
        {
            glActiveTexture ((GLenum) (GL_TEXTURE0 + unit));
            glBindTexture (GL_TEXTURE_2D, texture);
            program.setUniform (name.toRawUTF8(), (GLint) unit);
            program.setUniform (("_" + name + "_imgSize").toRawUTF8(), (GLfloat) w, (GLfloat) h);
            program.setUniform (("_" + name + "_imgRect").toRawUTF8(), 0.0f, 0.0f, (GLfloat) w, (GLfloat) h);
            program.setUniform (("_" + name + "_flip").toRawUTF8(), (GLint) 0);
            ++unit;
        };

        for (int i = 0; i < (int) shader.inputs.size(); ++i)
        {
            const auto& input = shader.inputs[(size_t) i];
            const auto name = input.name.toRawUTF8();
            const auto v = valueOf (i);

            switch (input.type)
            {
                case IsfShader::Type::floatValue: program.setUniform (name, v[0]); break;
                case IsfShader::Type::boolean:
                case IsfShader::Type::event:      program.setUniform (name, (GLint) (v[0] > 0.5f ? 1 : 0)); break;
                case IsfShader::Type::longInt:    program.setUniform (name, (GLint) juce::roundToInt (v[0])); break;
                case IsfShader::Type::point2D:    program.setUniform (name, v[0], v[1]); break;
                case IsfShader::Type::colour:     program.setUniform (name, v[0], v[1], v[2], v[3]); break;
                case IsfShader::Type::image:      bindImage (input.name, frame.picture, width, height); break;
                case IsfShader::Type::audio:      bindImage (input.name, waveformTexture, frame.waveformSize, 1); break;
                case IsfShader::Type::audioFFT:   bindImage (input.name, spectrumTexture, frame.spectrumSize, 1); break;
            }
        }

        for (auto& t : st.targets)
        {
            auto& readable = t.buffers[(size_t) t.readable];
            if (readable.texture == 0)
                ensure (readable, passWidth, passHeight);   // read before it's ever drawn: black
            bindImage (t.name, readable.texture, readable.width, readable.height);
        }

        drawQuad (frame.quadVao);

        for (int u = unit - 1; u >= 0; --u)
        {
            glActiveTexture ((GLenum) (GL_TEXTURE0 + u));
            glBindTexture (GL_TEXTURE_2D, 0);
        }

        if (target != nullptr)
        {
            if (target->persistent)
                target->readable = 1 - target->readable;
            last = &target->buffers[(size_t) target->readable];
        }
        else
        {
            last = &st.output;
        }
    }

    // Some shaders draw their last pass into a named buffer: that's the result.
    if (last != &st.output)
    {
        ensure (st.output, last->width, last->height);
        glBindFramebuffer (GL_READ_FRAMEBUFFER, last->framebuffer);
        glBindFramebuffer (GL_DRAW_FRAMEBUFFER, st.output.framebuffer);
        glBlitFramebuffer (0, 0, last->width, last->height, 0, 0, st.output.width, st.output.height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }

    ++st.frameIndex;
}

//==============================================================================
ShaderRenderer::Result ShaderRenderer::render (juce::OpenGLContext& context, CustomShaders& shaders, const Frame& frame)
{
    Result current { frame.picture, 0 };
    const auto quality = shaders.quality.load();
    followingSharedTier = frame.followSharedTier;
    if (followingSharedTier)
        autoTier = juce::jlimit (0, 2, shaders.autoTier.load());
    const auto tier = quality == 0 ? autoTier : juce::jlimit (0, 3, quality - 1);

    // Anything to draw? (A slot at Mix 0, empty, broken or switched off costs nothing.)
    std::array<CustomShaders::Slot, Params::numShaderSlots> infos;
    auto any = false;
    for (int s = 0; s < Params::numShaderSlots; ++s)
    {
        infos[(size_t) s] = shaders.getSlot (s);
        auto& st = slots[(size_t) s];
        if (infos[(size_t) s].version != st.version)
        {
            prepare (context, st, infos[(size_t) s]);
            shaders.report (s, { 0.0f, false, st.error, st.version });
        }
        if (infos[(size_t) s].retries != st.retries)
        {
            st.retries = infos[(size_t) s].retries;
            st.tooHeavy = false;
            st.heavyFrames = 0;
            st.gpuMs = 0.0f;
        }
        any = any || (st.program != nullptr && ! st.tooHeavy && frame.mix[(size_t) s] > 0.001f);
    }

    if (! any)
    {
        collectTimings (shaders, frame.targetFps);
        return current;
    }

    if (blendProgram == nullptr)
    {
        juce::String error;
        blendProgram = compile (context, quadVertexShader, blendFragmentShader, error);
        if (blendProgram == nullptr)
            return current;
    }

    updateAudioTextures (frame);

    // Timestamps around each slot (timer queries; read a couple of frames later)
    auto& set = queries[(size_t) queryFrame];
    if (timingWorks && set[0] == 0)
    {
        if (glQueryCounter == nullptr || glGetQueryObjectui64v == nullptr)
            timingWorks = false;
        else
            for (auto& q : queries)
                glGenQueries ((GLsizei) q.size(), q.data());
    }
    const auto timing = timingWorks && set[0] != 0 && ! queryPending[(size_t) queryFrame];
    if (timing)
        glQueryCounter (set[0], GL_TIMESTAMP);

    for (int s = 0; s < Params::numShaderSlots; ++s)
    {
        auto& st = slots[(size_t) s];
        const auto mix = frame.mix[(size_t) s];
        const auto draw = st.program != nullptr && ! st.tooHeavy && mix > 0.001f;
        queryDrew[(size_t) queryFrame][(size_t) s] = draw;

        if (draw)
        {
            Frame input = frame;
            input.picture = current.texture;
            drawSlot (st, infos[(size_t) s], input, s, tier, frame.width, frame.height);

            const auto blend = frame.blend[(size_t) s];
            if (blend == normalBlend && mix >= 0.999f && st.output.width == frame.width && st.output.height == frame.height)
            {
                current = { st.output.texture, st.output.framebuffer };
            }
            else
            {
                ensure (st.blended, frame.width, frame.height);
                glBindFramebuffer (GL_FRAMEBUFFER, st.blended.framebuffer);
                glViewport (0, 0, frame.width, frame.height);
                glActiveTexture (GL_TEXTURE1);
                glBindTexture (GL_TEXTURE_2D, st.output.texture);
                glActiveTexture (GL_TEXTURE0);
                glBindTexture (GL_TEXTURE_2D, current.texture);
                blendProgram->use();
                blendProgram->setUniform ("uBase", 0);
                blendProgram->setUniform ("uLayer", 1);
                blendProgram->setUniform ("uResolution", (GLfloat) frame.width, (GLfloat) frame.height);
                blendProgram->setUniform ("uMix", juce::jlimit (0.0f, 1.0f, mix));
                blendProgram->setUniform ("uBlend", (GLfloat) blend);
                drawQuad (frame.quadVao);
                glActiveTexture (GL_TEXTURE1);
                glBindTexture (GL_TEXTURE_2D, 0);
                glActiveTexture (GL_TEXTURE0);
                current = { st.blended.texture, st.blended.framebuffer };
            }
        }

        if (timing)
            glQueryCounter (set[(size_t) s + 1], GL_TIMESTAMP);
    }

    if (timing)
    {
        queryPending[(size_t) queryFrame] = true;
        queryFrame = (queryFrame + 1) % numTimingFrames;
    }

    glBindTexture (GL_TEXTURE_2D, 0);
    collectTimings (shaders, frame.targetFps);
    return current;
}

//==============================================================================
// The oldest timestamps (two frames back) are read if they're in. Each slot's time feeds the
// safety cut, and their total Auto quality: down a tier when the shaders take over 45% of a
// frame, up one when they take under 15% for a while.
void ShaderRenderer::collectTimings (CustomShaders& shaders, double targetFps)
{
    if (! timingWorks)
        return;

    const auto read = queryFrame;   // the oldest set
    if (! queryPending[(size_t) read])
        return;

    auto& set = queries[(size_t) read];
    GLint available = 0;
    glGetQueryObjectiv (set.back(), GL_QUERY_RESULT_AVAILABLE, &available);
    if (available == 0)
        return;

    std::array<GLuint64, Params::numShaderSlots + 1> stamps {};
    for (size_t i = 0; i < stamps.size(); ++i)
        glGetQueryObjectui64v (set[i], GL_QUERY_RESULT, &stamps[i]);
    queryPending[(size_t) read] = false;

    const auto budget = (float) (1000.0 / juce::jmax (10.0, targetFps));
    const auto quality = shaders.quality.load();
    auto total = 0.0f;

    for (int s = 0; s < Params::numShaderSlots; ++s)
    {
        auto& st = slots[(size_t) s];
        if (! queryDrew[(size_t) read][(size_t) s] || st.program == nullptr)
            continue;

        const auto ms = (float) ((double) (stamps[(size_t) s + 1] - stamps[(size_t) s]) * 1.0e-6);
        st.gpuMs = st.gpuMs <= 0.0f ? ms : st.gpuMs + (ms - st.gpuMs) * 0.1f;
        total += st.gpuMs;

        // The safety cut: far over a frame's time, for most of a second, at the lowest tier
        // Auto can go to (or at the tier chosen by hand)
        const auto limit = quality == 0 ? (autoTier == 0 ? 1.2f : 1.0e9f) : 2.0f;
        st.heavyFrames = st.gpuMs > budget * limit ? st.heavyFrames + 1 : juce::jmax (0, st.heavyFrames - 2);
        if (st.heavyFrames > 45 && ! st.tooHeavy)
            st.tooHeavy = true;

        shaders.report (s, { st.gpuMs, st.tooHeavy, st.error, st.version });
    }

    if (quality != 0 || followingSharedTier)
        return;

    const auto now = juce::Time::getMillisecondCounterHiRes();
    loadAverage = total / budget;
    if (loadAverage > 0.45f && autoTier > 0 && now - lastTierChange > 800.0)
    {
        --autoTier;
        lastTierChange = now;
    }
    else if (loadAverage < 0.15f && autoTier < 2 && now - lastTierChange > 3000.0)
    {
        ++autoTier;
        lastTierChange = now;
    }
    shaders.autoTier.store (autoTier);
}
