#pragma once

#include <algorithm>
#include <array>

namespace halftrack::instruments
{
class MonoKeyPriority
{
public:
    enum class Mode { high, low, last };
    struct Key
    {
        int channel = 0, note = 0;
        constexpr bool operator== (const Key&) const = default;
        explicit constexpr operator bool() const noexcept { return channel != 0; }
    };
    struct Change
    {
        Key stopped, started;
        float velocity = 0;
    };

    void reset() noexcept { *this = {}; }

    Change press (Mode mode, Key key, float velocity) noexcept
    {
        lastVelocity = velocity;
        if (mode == Mode::last)
        {
            const Key before = keys[current];
            current = (current + 1) % capacity;
            keys[current] = key;
            return { before, key, velocity };
        }
        const Key before = selected (mode);
        insertRanked (mode, key);
        const Key after = selected (mode);
        return before == after ? Change {} : Change { before, after, velocity };
    }

    Change lift (Mode mode, Key key) noexcept
    {
        if (mode == Mode::last)
        {
            if (keys[current] != key)
            {
                for (auto& held : keys) if (held == key) held = {};
                return {};
            }
            keys[current] = {};
            for (int offset = 1; offset < capacity; ++offset)
            {
                const int index = (current + capacity - offset) % capacity;
                if (keys[index])
                {
                    current = index;
                    return { key, keys[index], lastVelocity };
                }
            }
            return { key, {}, 0 };
        }
        const Key before = selected (mode);
        // The ranked list reads forward by the number of matches seen so far.
        // With stacked copies of one identity this differs from erase/remove.
        int matches = 0;
        for (int i = 0; i < count; ++i)
        {
            if (keys[i] == key) ++matches;
            if (i + matches < capacity) keys[i] = keys[i + matches];
        }
        count -= matches;
        if (before != key) return {};
        const Key next = selected (mode);
        return { key, next, next ? lastVelocity : 0.0f };
    }

    // Channel panic is handled by Halftrack before subsequent notes arrive.
    Change clearChannel (Mode mode, int channel) noexcept
    {
        if (mode == Mode::last)
        {
            const auto before = keys[current];
            for (int i = 0; i < capacity; ++i)
                if (i != current && keys[i].channel == channel) keys[i] = {};
            return before.channel == channel ? lift (mode, before) : Change {};
        }
        const auto before = selected (mode);
        const auto end = std::remove_if (keys.begin(), keys.begin() + count,
                                         [channel] (Key held) { return held.channel == channel; });
        count = static_cast<int> (end - keys.begin());
        const auto next = selected (mode);
        return before == next ? Change {} : Change { before, next, next ? lastVelocity : 0.0f };
    }

private:
    static constexpr int capacity = 16;
    std::array<Key, capacity> keys {};
    int count = 0, current = 0;
    float lastVelocity = 0;

    Key selected (Mode mode) const noexcept
    {
        return count == 0 ? Key {} : keys[mode == Mode::high ? count - 1 : 0];
    }

    void insertRanked (Mode mode, Key key) noexcept
    {
        if (count < capacity)
            keys[count++] = key;
        else
        {
            // At capacity, a repeat of a pitch updates the first stored channel.
            for (auto& held : keys)
                if (held.note == key.note) { held = key; return; }
            const int lowestPriority = mode == Mode::high ? 0 : capacity - 1;
            if (mode == Mode::high ? key.note < keys[lowestPriority].note
                                   : key.note > keys[lowestPriority].note) return;
            keys[lowestPriority] = key;
        }
        // Rank equal pitches by channel, giving the incoming identity priority.
        std::sort (keys.begin(), keys.begin() + count, [=] (Key a, Key b)
        {
            if (a.note != b.note) return a.note < b.note;
            if ((a == key) != (b == key)) return mode == Mode::low ? a == key : b == key;
            return a.channel < b.channel;
        });
    }
};
}
