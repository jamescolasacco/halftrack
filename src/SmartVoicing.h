#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

namespace halftrack::instruments
{
// MIDI ownership persists after an envelope falls silent. Channel 1 is the
// first MIDI channel, including for the initial, zero-pitch slot identity.
struct SmartVoiceSlot
{
    int note = 0, channel = 1;
    std::uint32_t serial = 0;
    bool held = false, sustained = false;
};

// Select within the current polyphonic note budget. An occupied slot still
// belongs to its note while release is deferred. Equal serials keep the lower slot.
template<class Slot, std::size_t Extent>
constexpr int selectSmartVoice (std::span<Slot, Extent> slots, int channel, int note) noexcept
{
    if (slots.empty()) return -1;
    std::size_t best = 0;
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        const auto& slot = slots[i];
        if (slot.channel == channel && slot.note == note) return static_cast<int> (i);

        const bool occupied = slot.held || slot.sustained;
        const bool bestOccupied = slots[best].held || slots[best].sustained;
        if (occupied != bestOccupied ? ! occupied : slot.serial < slots[best].serial)
            best = i;
    }
    return static_cast<int> (best);
}
}
