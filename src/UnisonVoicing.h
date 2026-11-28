#pragma once
#include <algorithm>
#include <array>

namespace halftrack::instruments
{
struct UnisonVoicing
{
    int noteGroups;
    int layers;
    constexpr bool operator== (const UnisonVoicing&) const = default;
};

// Analog's 32-voice allocator shares its polyphonic budget between layers.
// Mono keeps all requested layers on one key.
constexpr UnisonVoicing planUnisonVoicing (float polyphony, float requestedLayers) noexcept
{
    const auto voiceCount = [] (float count)
    {
        return static_cast<int> (std::min (32.0f, std::max (1.0f, count)));
    };
    const int budget = voiceCount (polyphony);
    const int layers = voiceCount (requestedLayers);
    if (budget == 1) return { 1, layers };
    return { std::max (1, budget / layers), std::min (budget, layers) };
}

// The one-, two- and four-layer settings use successive entries in this order.
constexpr int unisonPitchFactor (int layer) noexcept
{
    constexpr std::array factors { 0, 1, -1, 2 };
    return factors[static_cast<std::size_t> (layer)];
}
}
