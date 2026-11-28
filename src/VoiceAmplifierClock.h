#pragma once

#include "VoiceAmplifier.h"
#include <limits>

namespace halftrack::instruments::amplifier
{
// A running amplifier moves its physical level and pan over forty control
// ticks, then interpolates the resulting channel gains at the audio rate.
class ControlClock
{
public:
    void startSettled (double sampleRate, float physicalLevel, float physicalPan) noexcept
    {
        constexpr auto scale = std::bit_cast<float> (std::uint32_t { 0x3b149b93 });
        const float frames = static_cast<float> (sampleRate) * scale;
        interval = frames >= static_cast<float> (std::numeric_limits<int>::max())
                   ? std::numeric_limits<int>::max() : static_cast<int> (std::fmax (0.0f, frames));
        countdown = 0;
        level.settle (physicalLevel);
        pan.settle (physicalPan);
        const auto initial = panGains (physicalLevel, physicalPan);
        left.settle (initial.left);
        right.settle (initial.right);
    }

    Stereo advance (float physicalLevel, float physicalPan) noexcept
    {
        if (level.target != physicalLevel) level.moveTo (physicalLevel, 40);
        if (pan.target != physicalPan) pan.moveTo (physicalPan, 40);
        if (countdown == 0)
        {
            countdown = interval;
            if (level.remaining != 0 || pan.remaining != 0)
            {
                level.advance();
                pan.advance();
                const auto next = panGains (level.current, pan.current);
                left.moveTo (next.left, interval);
                right.moveTo (next.right, interval);
            }
        }
        else --countdown;

        const Stereo output { left.current, right.current };
        left.advance();
        right.advance();
        return output;
    }

private:
    struct Ramp
    {
        float current = 0.0f, target = 0.0f, step = 0.0f;
        int remaining = 0;

        void settle (float value) noexcept
        {
            current = target = value;
            remaining = 0;
        }
        void moveTo (float value, int frames) noexcept
        {
            if (value == current || frames == 0) { settle (value); return; }
            target = value;
            remaining = frames;
            step = (target - current) / static_cast<float> (frames);
        }
        void advance() noexcept
        {
            if (remaining > 0) current = --remaining == 0 ? target : current + step;
        }
    };

    int interval = 0, countdown = 0;
    Ramp level, pan, left, right;
};
}
