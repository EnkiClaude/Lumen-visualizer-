#include "Macros.h"

Macros::Macros (juce::AudioProcessorValueTreeState& state)
{
    for (int m = 0; m < numMacros; ++m)
    {
        values[(size_t) m] = state.getRawParameterValue (Params::macroId (m));
        names.add ({});
    }

    for (int s = 0; s < maxAssignments; ++s)
    {
        macros[(size_t) s].store (-1);
        destinations[(size_t) s].store (0);
        froms[(size_t) s].store (0.0f);
        tos[(size_t) s].store (1.0f);
    }
}

Macros::Assignment Macros::get (int slot) const noexcept
{
    return { macros[(size_t) slot].load(), destinations[(size_t) slot].load(),
             froms[(size_t) slot].load(), tos[(size_t) slot].load() };
}

int Macros::add (int macro, int destination, float from, float to)
{
    if (! juce::isPositiveAndBelow (macro, numMacros) || destination <= 0)
        return -1;

    auto slot = -1;
    for (int s = 0; s < maxAssignments && slot < 0; ++s)
        if (macros[(size_t) s].load() >= 0 && destinations[(size_t) s].load() == destination)
            slot = s;   // already assigned: it moves to this macro
    for (int s = 0; s < maxAssignments && slot < 0; ++s)
        if (macros[(size_t) s].load() < 0)
            slot = s;

    if (slot >= 0)
        set (slot, { macro, destination, from, to });
    return slot;
}

void Macros::set (int slot, const Assignment& a)
{
    if (! juce::isPositiveAndBelow (slot, maxAssignments))
        return;

    // The macro last, so a reader never sees a half-written assignment as in use.
    macros[(size_t) slot].store (-1);
    destinations[(size_t) slot].store (a.destination);
    froms[(size_t) slot].store (juce::jlimit (0.0f, 1.0f, a.from));
    tos[(size_t) slot].store (juce::jlimit (0.0f, 1.0f, a.to));
    macros[(size_t) slot].store (juce::isPositiveAndBelow (a.macro, numMacros) && a.destination > 0 ? a.macro : -1);
}

void Macros::remove (int slot)
{
    if (juce::isPositiveAndBelow (slot, maxAssignments))
        macros[(size_t) slot].store (-1);
}

void Macros::clear (int macro)
{
    for (auto& m : macros)
        if (m.load() == macro)
            m.store (-1);
}

std::vector<std::pair<int, Macros::Assignment>> Macros::list() const
{
    std::vector<std::pair<int, Assignment>> used;
    for (int s = 0; s < maxAssignments; ++s)
        if (const auto a = get (s); a.macro >= 0)
            used.emplace_back (s, a);
    return used;
}

juce::String Macros::getName (int macro) const
{
    const auto name = names[macro].trim();
    return name.isNotEmpty() ? name : "Macro " + juce::String (macro + 1);
}

void Macros::setName (int macro, const juce::String& name)
{
    if (juce::isPositiveAndBelow (macro, numMacros))
        names.set (macro, name.trim().substring (0, 24));
}

float Macros::getValue (int macro) const noexcept
{
    return juce::isPositiveAndBelow (macro, numMacros) ? juce::jlimit (0.0f, 1.0f, values[(size_t) macro]->load()) : 0.0f;
}

void Macros::apply (std::array<float, Params::numVisuals>& visuals) const noexcept
{
    for (int s = 0; s < maxAssignments; ++s)
    {
        const auto macro = macros[(size_t) s].load();
        if (macro < 0)
            continue;

        const auto visual = Params::visualForDestination (destinations[(size_t) s].load());
        if (visual >= 0)
        {
            const auto from = froms[(size_t) s].load();
            visuals[(size_t) visual] = from + (tos[(size_t) s].load() - from) * getValue (macro);
        }
    }
}

float Macros::applyToLayer (int layer, float amount) const noexcept
{
    const auto destination = Params::destinationForLayer (layer);
    for (int s = 0; s < maxAssignments; ++s)
    {
        const auto macro = macros[(size_t) s].load();
        if (macro >= 0 && destinations[(size_t) s].load() == destination)
        {
            const auto from = froms[(size_t) s].load();
            return from + (tos[(size_t) s].load() - from) * getValue (macro);
        }
    }
    return amount;
}

int Macros::macroFor (int destination) const noexcept
{
    for (int s = 0; s < maxAssignments; ++s)
        if (const auto macro = macros[(size_t) s].load(); macro >= 0 && destinations[(size_t) s].load() == destination)
            return macro;
    return -1;
}

juce::ValueTree Macros::toValueTree() const
{
    juce::ValueTree tree (treeType);
    for (int m = 0; m < numMacros; ++m)
        tree.setProperty ("name" + juce::String (m + 1), names[m], nullptr);

    for (const auto& [slot, a] : list())
        tree.appendChild (juce::ValueTree ("Assign", { { "macro", a.macro }, { "destination", a.destination },
                                                       { "from", a.from }, { "to", a.to } }), nullptr);
    return tree;
}

void Macros::fromValueTree (const juce::ValueTree& tree)
{
    for (int m = 0; m < numMacros; ++m)
        names.set (m, tree.getProperty ("name" + juce::String (m + 1)).toString());

    for (int s = 0; s < maxAssignments; ++s)
        macros[(size_t) s].store (-1);

    auto slot = 0;
    for (const auto& child : tree)
    {
        if (! child.hasType ("Assign") || slot >= maxAssignments)
            continue;

        const auto destination = (int) child.getProperty ("destination", 0);
        if (destination <= 0 || destination >= Params::destinationNames().size())
            continue;

        set (slot++, { (int) child.getProperty ("macro", -1), destination,
                       (float) child.getProperty ("from", 0.0f), (float) child.getProperty ("to", 1.0f) });
    }
}
