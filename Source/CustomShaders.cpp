#include "CustomShaders.h"
#include "LumenShaders.h"

CustomShaders::CustomShaders (juce::AudioProcessorValueTreeState& s)
    : state (s)
{
    rescan();
}

juce::File CustomShaders::getFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
       #if JUCE_MAC
        .getChildFile ("Application Support")
       #endif
        .getChildFile ("Lumen").getChildFile ("Shaders");
}

juce::String CustomShaders::builtInSource (const juce::String& name)
{
    for (int i = 0; i < LumenShaders::namedResourceListSize; ++i)
    {
        if (juce::String (LumenShaders::originalFilenames[i]).upToLastOccurrenceOf (".", false, false) == name)
        {
            int size = 0;
            if (const auto* data = LumenShaders::getNamedResource (LumenShaders::namedResourceList[i], size))
                return juce::String::fromUTF8 (data, size);
        }
    }
    return {};
}

void CustomShaders::rescan()
{
    entries.clear();

    auto add = [this] (const juce::String& id, const juce::String& name, bool builtIn, const juce::String& source)
    {
        // Only the header is needed for the list: what it is and whether it's a filter.
        const auto shader = IsfShader::parse (source);
        if (shader.error.isEmpty())
            entries.push_back ({ id, name, builtIn, shader.isFilter, shader.description });
    };

    juce::StringArray builtIns;
    for (int i = 0; i < LumenShaders::namedResourceListSize; ++i)
        builtIns.add (juce::String (LumenShaders::originalFilenames[i]).upToLastOccurrenceOf (".", false, false));
    builtIns.sort (true);
    for (const auto& name : builtIns)
        add ("builtin:" + name, name, true, builtInSource (name));

    auto files = getFolder().findChildFiles (juce::File::findFiles, true, "*.fs;*.frag;*.glsl");
    files.sort();
    for (const auto& file : files)
        if (file.getSize() < 512 * 1024)
            add (file.getFullPathName(), file.getFileNameWithoutExtension(), false, file.loadFileAsString());
}

bool CustomShaders::readSource (const juce::String& id, juce::String& fragment, juce::String& vertex, juce::String& error) const
{
    if (id.startsWith ("builtin:"))
    {
        fragment = builtInSource (id.fromFirstOccurrenceOf ("builtin:", false, false));
        if (fragment.isEmpty())
            error = "That built-in shader isn't in this version of Lumen";
        return fragment.isNotEmpty();
    }

    const juce::File file (id);
    if (! file.existsAsFile())
    {
        error = file.getFileName() + ": file not found";
        return false;
    }
    if (file.getSize() > 512 * 1024)
    {
        error = file.getFileName() + ": too big to be a shader";
        return false;
    }

    fragment = file.loadFileAsString();
    if (const auto vs = file.withFileExtension ("vs"); vs.existsAsFile())   // ISF's own vertex stage, next to it
        vertex = vs.loadFileAsString();
    return true;
}

bool CustomShaders::load (int slot, const juce::String& id, juce::String& error)
{
    if (! juce::isPositiveAndBelow (slot, numSlots))
        return false;

    juce::String fragment, vertex;
    if (! readSource (id, fragment, vertex, error))
        return false;

    auto shader = std::make_shared<IsfShader> (IsfShader::parse (fragment, vertex));
    if (shader->error.isNotEmpty())
    {
        error = shader->error;
        return false;
    }

    // A to D start at the shader's own defaults.
    const auto sliders = shader->sliderInputs();
    for (int k = 0; k < 4; ++k)
    {
        auto* param = state.getParameter (Params::visualIds[Params::shaderInput (slot, k)]);
        if (param == nullptr)
            continue;

        auto value = 0.5f;
        if (k < (int) sliders.size())
        {
            const auto& input = shader->inputs[(size_t) sliders[(size_t) k]];
            const auto range = input.maximum[0] - input.minimum[0];
            value = std::abs (range) > 1.0e-6f ? (input.defaults[0] - input.minimum[0]) / range : 0.5f;
        }
        param->beginChangeGesture();
        param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, value));
        param->endChangeGesture();
    }

    // A filter replaces the picture (Normal); a generator's own picture goes over it (Screen).
    if (auto* blend = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (Params::shaderBlend (slot))))
    {
        blend->beginChangeGesture();
        *blend = shader->isFilter ? 2 : 0;
        blend->endChangeGesture();
    }

    const auto name = id.startsWith ("builtin:") ? id.fromFirstOccurrenceOf ("builtin:", false, false)
                                                 : juce::File (id).getFileNameWithoutExtension();
    const juce::SpinLock::ScopedLockType sl (lock);
    unloaded[(size_t) slot] = {};
    slots[(size_t) slot] = { id, name, shader, {}, nextVersion++, 0, juce::Time::getMillisecondCounterHiRes() };
    statuses[(size_t) slot] = {};
    return true;
}

void CustomShaders::clear (int slot)
{
    if (! juce::isPositiveAndBelow (slot, numSlots))
        return;

    const juce::SpinLock::ScopedLockType sl (lock);
    unloaded[(size_t) slot] = {};
    slots[(size_t) slot] = {};
    slots[(size_t) slot].version = nextVersion++;
    statuses[(size_t) slot] = {};
}

void CustomShaders::retry (int slot)
{
    if (! juce::isPositiveAndBelow (slot, numSlots))
        return;

    const juce::SpinLock::ScopedLockType sl (lock);
    ++slots[(size_t) slot].retries;
    statuses[(size_t) slot].tooHeavy = false;
    statuses[(size_t) slot].error.clear();
}

juce::String CustomShaders::getMissingName (int slot) const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    const auto id = unloaded[(size_t) slot].isValid() ? unloaded[(size_t) slot].getProperty ("id").toString() : juce::String();
    return id.startsWith ("builtin:") ? id.fromFirstOccurrenceOf (":", false, false) : id.isEmpty() ? id : juce::File (id).getFileName();
}

void CustomShaders::setInput (int slot, const juce::String& name, std::array<float, 4> value)
{
    if (! juce::isPositiveAndBelow (slot, numSlots))
        return;

    const juce::SpinLock::ScopedLockType sl (lock);
    slots[(size_t) slot].values[name] = value;
}

CustomShaders::Slot CustomShaders::getSlot (int slot) const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return slots[(size_t) slot];
}

void CustomShaders::report (int slot, const Status& status)
{
    if (! juce::isPositiveAndBelow (slot, numSlots))
        return;

    const juce::SpinLock::ScopedLockType sl (lock);
    if (status.version != slots[(size_t) slot].version)
        return;   // about a shader that's since been replaced
    statuses[(size_t) slot] = status;
}

CustomShaders::Status CustomShaders::getStatus (int slot) const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return statuses[(size_t) slot];
}

juce::ValueTree CustomShaders::toValueTree() const
{
    juce::ValueTree tree (treeType);
    tree.setProperty ("quality", quality.load(), nullptr);

    const juce::SpinLock::ScopedLockType sl (lock);
    for (int i = 0; i < numSlots; ++i)
    {
        const auto& slot = slots[(size_t) i];
        if (slot.id.isEmpty() && unloaded[(size_t) i].isValid())
        {
            tree.appendChild (unloaded[(size_t) i].createCopy(), nullptr);
            continue;
        }

        juce::ValueTree child ("Slot");
        child.setProperty ("index", i, nullptr);
        child.setProperty ("id", slot.id, nullptr);
        for (const auto& [name, value] : slot.values)
            child.appendChild (juce::ValueTree ("Input", { { "name", name },
                                                           { "value", juce::String (value[0]) + " " + juce::String (value[1]) + " "
                                                                    + juce::String (value[2]) + " " + juce::String (value[3]) } }), nullptr);
        tree.appendChild (child, nullptr);
    }
    return tree;
}

void CustomShaders::fromValueTree (const juce::ValueTree& tree)
{
    quality.store (juce::jlimit (0, qualityNames.size() - 1, (int) tree.getProperty ("quality", 0)));

    for (int i = 0; i < numSlots; ++i)
        clear (i);

    for (const auto& child : tree)
    {
        const auto index = (int) child.getProperty ("index", -1);
        const auto id = child.getProperty ("id").toString();
        if (! juce::isPositiveAndBelow (index, numSlots) || id.isEmpty())
            continue;

        // The project's own A to D and blend stand: load the shader, then put them back.
        std::array<float, 4> sliders {};
        for (int k = 0; k < 4; ++k)
            sliders[(size_t) k] = state.getParameter (Params::visualIds[Params::shaderInput (index, k)])->getValue();
        const auto blend = state.getParameter (Params::shaderBlend (index))->getValue();

        juce::String error;
        if (! load (index, id, error))
        {
            const juce::SpinLock::ScopedLockType sl (lock);   // gone since: the slot stays empty
            unloaded[(size_t) index] = child.createCopy();
            continue;
        }

        for (int k = 0; k < 4; ++k)
            state.getParameter (Params::visualIds[Params::shaderInput (index, k)])->setValueNotifyingHost (sliders[(size_t) k]);
        state.getParameter (Params::shaderBlend (index))->setValueNotifyingHost (blend);

        for (const auto& input : child)
        {
            const auto parts = juce::StringArray::fromTokens (input.getProperty ("value").toString(), " ", "");
            std::array<float, 4> value {};
            for (int k = 0; k < juce::jmin (4, parts.size()); ++k)
                value[(size_t) k] = parts[k].getFloatValue();
            setInput (index, input.getProperty ("name").toString(), value);
        }
    }
}
