#include "IsfShader.h"

namespace
{
    std::array<float, 4> numbers (const juce::var& v, std::array<float, 4> fallback)
    {
        if (const auto* array = v.getArray())
        {
            for (int i = 0; i < juce::jmin (4, array->size()); ++i)
                fallback[(size_t) i] = (float) (double) (*array)[i];
        }
        else if (v.isBool())
        {
            fallback[0] = (bool) v ? 1.0f : 0.0f;
        }
        else if (v.isDouble() || v.isInt() || v.isInt64())
        {
            fallback[0] = (float) (double) v;
        }
        else if (v.isString() && v.toString().trim().isNotEmpty())
        {
            fallback[0] = v.toString().getFloatValue();
        }
        return fallback;
    }

    bool truthy (const juce::var& v)
    {
        if (v.isString())
            return v.toString().trim().equalsIgnoreCase ("true") || v.toString().getIntValue() != 0;
        return (bool) v;
    }

    bool isIdentifier (const juce::String& name)
    {
        if (name.isEmpty() || ! (juce::CharacterFunctions::isLetter (name[0]) || name[0] == '_'))
            return false;
        for (auto c : name)
            if (! (juce::CharacterFunctions::isLetterOrDigit (c) || c == '_'))
                return false;
        return true;
    }

    std::optional<IsfShader::Type> typeNamed (const juce::String& name)
    {
        using T = IsfShader::Type;
        static const std::map<juce::String, T> types { { "event", T::event }, { "bool", T::boolean }, { "long", T::longInt },
                                                       { "float", T::floatValue }, { "point2D", T::point2D }, { "color", T::colour },
                                                       { "image", T::image }, { "audio", T::audio }, { "audioFFT", T::audioFFT } };
        if (const auto found = types.find (name); found != types.end())
            return found->second;
        return std::nullopt;
    }

    bool isImageType (IsfShader::Type type)
    {
        return type == IsfShader::Type::image || type == IsfShader::Type::audio || type == IsfShader::Type::audioFFT;
    }

    // ISF's built-ins and Lumen's own, shared by both stages.
    const char* commonHeader = R"(
uniform int PASSINDEX;
uniform vec2 RENDERSIZE;
uniform float TIME;
uniform float TIMEDELTA;
uniform vec4 DATE;
uniform int FRAMEINDEX;
uniform float LUMEN_LOW;
uniform float LUMEN_MID;
uniform float LUMEN_HIGH;
uniform float LUMEN_LEVEL;
uniform float LUMEN_ONSET;
uniform float LUMEN_BEAT;
uniform float LUMEN_QUALITY;
uniform vec3 LUMEN_STOPS[6];
)";

    const char* paletteFunction = R"(
vec3 lumen_palette (float t)
{
    t = fract (t) * 6.0;
    int i = int (t);
    int j = i < 5 ? i + 1 : 0;
    return mix (LUMEN_STOPS[i], LUMEN_STOPS[j], fract (t));
}
)";

    //==============================================================================
    // A small recursive-descent reader for pass sizes.
    struct Expression
    {
        juce::String text;
        int pos = 0;
        double width, height;
        const std::map<juce::String, double>& inputs;
        bool failed = false;

        juce::juce_wchar peek()
        {
            while (pos < text.length() && juce::CharacterFunctions::isWhitespace (text[pos]))
                ++pos;
            return pos < text.length() ? text[pos] : 0;
        }

        bool take (juce::juce_wchar c)
        {
            if (peek() != c)
                return false;
            ++pos;
            return true;
        }

        juce::String word()
        {
            peek();
            const auto start = pos;
            while (pos < text.length() && (juce::CharacterFunctions::isLetterOrDigit (text[pos]) || text[pos] == '_' || text[pos] == '$'))
                ++pos;
            return text.substring (start, pos);
        }

        double sum()
        {
            auto value = product();
            for (;;)
            {
                if (take ('+'))      value += product();
                else if (take ('-')) value -= product();
                else return value;
            }
        }

        double product()
        {
            auto value = unary();
            for (;;)
            {
                if (take ('*'))
                {
                    value *= unary();
                }
                else if (take ('/'))
                {
                    const auto d = unary();
                    value = std::abs (d) > 1.0e-12 ? value / d : 0.0;
                }
                else
                {
                    return value;
                }
            }
        }

        double unary()
        {
            if (take ('-')) return -unary();
            if (take ('+')) return unary();
            return primary();
        }

        double primary()
        {
            if (take ('('))
            {
                const auto value = sum();
                if (! take (')')) failed = true;
                return value;
            }

            const auto c = peek();
            if (juce::CharacterFunctions::isDigit (c) || c == '.')
            {
                const auto start = pos;
                while (pos < text.length() && (juce::CharacterFunctions::isDigit (text[pos]) || text[pos] == '.'
                                               || ((text[pos] == 'e' || text[pos] == 'E') && pos > start)))
                    ++pos;
                return text.substring (start, pos).getDoubleValue();
            }

            const auto name = word();
            if (name.isEmpty())
            {
                failed = true;
                return 0.0;
            }

            if (name == "$WIDTH")  return width;
            if (name == "$HEIGHT") return height;
            if (name.startsWithChar ('$'))
            {
                const auto found = inputs.find (name.substring (1));
                return found != inputs.end() ? found->second : 0.0;
            }

            // A function
            if (! take ('('))
            {
                failed = true;
                return 0.0;
            }

            std::vector<double> args { sum() };
            while (take (','))
                args.push_back (sum());
            if (! take (')'))
                failed = true;

            const auto a = args[0], b = args.size() > 1 ? args[1] : 0.0;
            if (name == "floor") return std::floor (a);
            if (name == "ceil")  return std::ceil (a);
            if (name == "round") return std::round (a);
            if (name == "abs")   return std::abs (a);
            if (name == "sqrt")  return std::sqrt (juce::jmax (0.0, a));
            if (name == "min")   return juce::jmin (a, b);
            if (name == "max")   return juce::jmax (a, b);
            if (name == "pow")   return std::pow (a, b);
            failed = true;
            return 0.0;
        }
    };

    //==============================================================================
    // Comments are copied as they are, so a word in a comment is never rewritten.
    int skipComment (const juce::String& code, int i, juce::String& out)
    {
        if (code[i] == '/' && code[i + 1] == '/')
        {
            const auto end = code.indexOfChar (i, '\n');
            const auto stop = end < 0 ? code.length() : end;
            out << code.substring (i, stop);
            return stop;
        }
        if (code[i] == '/' && code[i + 1] == '*')
        {
            const auto end = code.indexOf (i + 2, "*/");
            const auto stop = end < 0 ? code.length() : end + 2;
            out << code.substring (i, stop);
            return stop;
        }
        return i;
    }
}

//==============================================================================
juce::String IsfShader::expandImageFunctions (const juce::String& code)
{
    static const juce::StringArray functions { "IMG_PIXEL", "IMG_NORM_PIXEL", "IMG_THIS_PIXEL", "IMG_THIS_NORM_PIXEL", "IMG_SIZE" };
    juce::String out;
    out.preallocateBytes ((size_t) code.getNumBytesAsUTF8() + 256);

    for (int i = 0; i < code.length();)
    {
        if (const auto after = skipComment (code, i, out); after != i)
        {
            i = after;
            continue;
        }

        const auto c = code[i];
        const auto startsWord = (juce::CharacterFunctions::isLetter (c) || c == '_')
                             && (i == 0 || ! (juce::CharacterFunctions::isLetterOrDigit (code[i - 1]) || code[i - 1] == '_'));
        if (! startsWord)
        {
            out << juce::String::charToString (c);
            ++i;
            continue;
        }

        auto end = i;
        while (end < code.length() && (juce::CharacterFunctions::isLetterOrDigit (code[end]) || code[end] == '_'))
            ++end;
        const auto word = code.substring (i, end);

        auto open = end;
        while (open < code.length() && juce::CharacterFunctions::isWhitespace (code[open]))
            ++open;

        if (! functions.contains (word) || code[open] != '(')
        {
            out << word;
            i = end;
            continue;
        }

        // The arguments, split at top-level commas
        juce::StringArray args;
        auto depth = 0, argStart = open + 1, close = -1;
        for (int k = open + 1; k < code.length(); ++k)
        {
            const auto ch = code[k];
            if (ch == '(' || ch == '[') ++depth;
            else if ((ch == ')' || ch == ']') && depth > 0) --depth;
            else if (ch == ')' && depth == 0) { args.add (code.substring (argStart, k).trim()); close = k; break; }
            else if (ch == ',' && depth == 0) { args.add (code.substring (argStart, k).trim()); argStart = k + 1; }
        }

        if (close < 0 || args.isEmpty())
        {
            out << word;
            i = end;
            continue;
        }

        for (auto& arg : args)
            arg = expandImageFunctions (arg);

        const auto image = args[0];
        if (word == "IMG_SIZE")
            out << "_" << image << "_imgSize";
        else if (word == "IMG_THIS_PIXEL" || word == "IMG_THIS_NORM_PIXEL")
            out << "texture2D (" << image << ", isf_FragNormCoord)";
        else if (word == "IMG_NORM_PIXEL" && args.size() >= 2)
            out << "texture2D (" << image << ", " << args[1] << ")";
        else if (word == "IMG_PIXEL" && args.size() >= 2)
            out << "texture2D (" << image << ", (" << args[1] << ") / _" << image << "_imgSize)";
        else
            out << code.substring (i, close + 1);

        i = close + 1;
    }

    return out;
}

//==============================================================================
IsfShader IsfShader::parse (const juce::String& fragmentSource, const juce::String& vertexSource)
{
    IsfShader shader;

    // The JSON header: the first comment in the file.
    const auto open = fragmentSource.indexOf ("/*");
    const auto close = open >= 0 ? fragmentSource.indexOf (open + 2, "*/") : -1;
    if (open < 0 || close < 0)
    {
        shader.error = "Not an ISF shader: there's no description (a /*{ ... }*/ block) at the top";
        return shader;
    }

    const auto json = juce::JSON::parse (fragmentSource.substring (open + 2, close));
    if (! json.isObject())
    {
        shader.error = "The description at the top isn't valid JSON";
        return shader;
    }

    shader.description = json["DESCRIPTION"].toString();
    shader.credit = json["CREDIT"].toString();
    if (const auto* categories = json["CATEGORIES"].getArray())
        for (const auto& category : *categories)
            shader.categories.add (category.toString());

    if (const auto* inputs = json["INPUTS"].getArray())
    {
        for (const auto& entry : *inputs)
        {
            Input input;
            input.name = entry["NAME"].toString().trim();
            input.label = entry["LABEL"].toString().trim();
            const auto type = typeNamed (entry["TYPE"].toString().trim());

            if (! isIdentifier (input.name) || ! type.has_value())
                continue;   // not one we can give a value to

            input.type = *type;
            if (input.label.isEmpty())
                input.label = input.name;

            switch (input.type)
            {
                case Type::floatValue:
                    input.minimum = numbers (entry["MIN"], { 0.0f });
                    input.maximum = numbers (entry["MAX"], { 1.0f });
                    input.defaults = numbers (entry["DEFAULT"], { input.minimum[0] + (input.maximum[0] - input.minimum[0]) * 0.5f });
                    break;
                case Type::colour:
                    input.defaults = numbers (entry["DEFAULT"], { 1.0f, 1.0f, 1.0f, 1.0f });
                    break;
                case Type::point2D:
                    input.minimum = numbers (entry["MIN"], { 0.0f, 0.0f });
                    input.maximum = numbers (entry["MAX"], { 1.0f, 1.0f });
                    input.defaults = numbers (entry["DEFAULT"], { 0.0f, 0.0f });
                    break;
                case Type::longInt:
                    if (const auto* values = entry["VALUES"].getArray())
                        for (const auto& v : *values)
                            input.values.add ((int) v);
                    if (const auto* labels = entry["LABELS"].getArray())
                        for (const auto& l : *labels)
                            input.labels.add (l.toString());
                    if (input.values.isEmpty())   // no VALUES: MIN to MAX
                        for (int v = (int) numbers (entry["MIN"], {})[0]; v <= juce::jmin (64, (int) numbers (entry["MAX"], { 1.0f })[0]); ++v)
                            input.values.add (v);
                    while (input.labels.size() < input.values.size())
                        input.labels.add (juce::String (input.values[input.labels.size()]));
                    input.defaults = numbers (entry["DEFAULT"], { (float) input.values[0] });
                    break;
                case Type::boolean:
                case Type::event:
                    input.defaults = { entry.hasProperty ("DEFAULT") && truthy (entry["DEFAULT"]) ? 1.0f : 0.0f };
                    break;
                case Type::image:
                case Type::audio:
                case Type::audioFFT:
                    break;
            }

            shader.isFilter = shader.isFilter || (input.type == Type::image && input.name == "inputImage");
            shader.inputs.push_back (input);
        }
    }

    if (const auto* passes = json["PASSES"].getArray())
    {
        for (const auto& entry : *passes)
        {
            Pass pass;
            pass.target = entry["TARGET"].toString().trim();
            pass.persistent = entry.hasProperty ("PERSISTENT") && truthy (entry["PERSISTENT"]);
            pass.floatBuffer = entry.hasProperty ("FLOAT") && truthy (entry["FLOAT"]);
            pass.width = entry["WIDTH"].toString().trim();
            pass.height = entry["HEIGHT"].toString().trim();
            if (pass.target.isNotEmpty() && ! isIdentifier (pass.target))
            {
                shader.error = "A pass has a target name that isn't a valid GLSL name: " + pass.target;
                return shader;
            }
            shader.passes.push_back (pass);
        }
    }
    if (shader.passes.empty())
        shader.passes.push_back ({});

    // Declarations for the inputs and the passes' buffers
    juce::String declarations;
    juce::StringArray images;
    for (const auto& input : shader.inputs)
    {
        switch (input.type)
        {
            case Type::floatValue: declarations << "uniform float " << input.name << ";\n"; break;
            case Type::boolean:
            case Type::event:      declarations << "uniform bool " << input.name << ";\n"; break;
            case Type::longInt:    declarations << "uniform int " << input.name << ";\n"; break;
            case Type::point2D:    declarations << "uniform vec2 " << input.name << ";\n"; break;
            case Type::colour:     declarations << "uniform vec4 " << input.name << ";\n"; break;
            case Type::image:
            case Type::audio:
            case Type::audioFFT:   images.addIfNotAlreadyThere (input.name); break;
        }
    }
    for (const auto& pass : shader.passes)
        if (pass.target.isNotEmpty())
            images.addIfNotAlreadyThere (pass.target);

    for (const auto& image : images)
        declarations << "uniform sampler2D " << image << ";\n"
                     << "uniform vec2 _" << image << "_imgSize;\n"
                     << "uniform vec4 _" << image << "_imgRect;\n"
                     << "uniform bool _" << image << "_flip;\n";

    // The shader's own code: the header comment and any #version line taken out
    auto body = fragmentSource.substring (0, open) + fragmentSource.substring (close + 2);
    juce::StringArray lines;
    lines.addLines (body);
    for (auto& line : lines)
        if (line.trimStart().startsWith ("#version"))
            line = "// " + line;
    body = expandImageFunctions (lines.joinIntoString ("\n"));

    shader.fragment = juce::String (commonHeader)
                    + "varying vec2 isf_FragNormCoord;\n"
                      "#define vv_FragNormCoord isf_FragNormCoord\n"
                    + declarations + paletteFunction
                    + "#line 1\n" + body;

    // The vertex stage: ISF's default, or the shader's own (which calls isf_vertShaderInit)
    juce::String vertexBody;
    if (vertexSource.trim().isNotEmpty())
    {
        juce::StringArray vertexLines;
        vertexLines.addLines (vertexSource);
        for (auto& line : vertexLines)
            if (line.trimStart().startsWith ("#version"))
                line = "// " + line;
        vertexBody = expandImageFunctions (vertexLines.joinIntoString ("\n"));
    }
    else
    {
        vertexBody = "void main()\n{\n    isf_vertShaderInit();\n}\n";
    }

    shader.vertex = "attribute vec2 position;\n"
                  + juce::String (commonHeader)
                  + "varying vec2 isf_FragNormCoord;\n"
                    "#define vv_FragNormCoord isf_FragNormCoord\n"
                  + declarations
                  + "void isf_vertShaderInit()\n{\n    gl_Position = vec4 (position, 0.0, 1.0);\n    isf_FragNormCoord = position * 0.5 + 0.5;\n}\n"
                  + "#define vv_vertShaderInit isf_vertShaderInit\n"
                  + "#line 1\n" + vertexBody;

    return shader;
}

double IsfShader::evaluate (const juce::String& expression, double width, double height,
                            const std::map<juce::String, double>& inputValues)
{
    Expression e { expression, 0, width, height, inputValues };
    const auto value = e.sum();
    if (e.failed || e.peek() != 0 || ! std::isfinite (value))
        return -1.0;   // couldn't read it: the caller uses the full size
    return value;
}

std::vector<int> IsfShader::sliderInputs (int count) const
{
    std::vector<int> found;
    for (int i = 0; i < (int) inputs.size() && (int) found.size() < count; ++i)
        if (inputs[(size_t) i].type == Type::floatValue)
            found.push_back (i);
    return found;
}
