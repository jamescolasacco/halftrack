#pragma once

#include "SustainSegment.h"

namespace halftrack::instruments::amplifier
{
struct EnvelopeSettings
{
    float attack = .005f, decay = .005f, sustain = 1.0f, sustainTime = 1000.0f, release = .005f;
    bool exponential = true, timed = true;
};

class VoiceEnvelope
{
public:
    void configure (const EnvelopeSettings& next, float sampleRate) noexcept
    {
        rate = sampleRate;
        parameters = next;
        switch (stage)
        {
            case Stage::attack: segment.retime (next.attack, rate); break;
            case Stage::decay:
                segment.retime (next.decay, rate);
                segment.retarget (next.sustain, rate);
                break;
            case Stage::sustain:
                if (next.timed) segment.retime (next.sustainTime, rate);
                break;
            case Stage::release: segment.retime (next.release, rate); break;
            default: break;
        }
    }

    void trigger() noexcept
    {
        if (static_cast<double> (segment.value()) > .0001)
            begin (Stage::retrigger, 0.0f, .001f, segment.curved());
        else
        {
            segment = {};
            begin (Stage::attack, 1.0f, parameters.attack, parameters.exponential);
        }
    }

    void release() noexcept
    {
        if (stage != Stage::idle && stage != Stage::release)
            begin (Stage::release, 0.0f, parameters.release, parameters.exponential);
    }

    float next() noexcept
    {
        if (stage == Stage::idle) return 0;
        if (stage == Stage::sustain && ! parameters.timed) return segment.value();
        const bool done = segment.remainingFrames() == 0;
        const float result = segment.next();
        if (done)
        {
            switch (stage)
            {
                case Stage::retrigger: begin (Stage::attack, 1.0f, parameters.attack, parameters.exponential); break;
                case Stage::attack: begin (Stage::decay, parameters.sustain, parameters.decay, parameters.exponential); break;
                case Stage::decay: begin (Stage::sustain, 0.0f, parameters.sustainTime, parameters.exponential); break;
                case Stage::release: stage = Stage::idle; break;
                default: break;
            }
        }
        return result;
    }

    void adopt (float level, bool gated) noexcept
    {
        segment.start (level, level, 0, rate, parameters.exponential);
        if (gated) begin (Stage::decay, parameters.sustain, parameters.decay, parameters.exponential);
        else begin (Stage::release, 0, parameters.release, parameters.exponential);
    }

    float value() const noexcept { return segment.value(); }
    bool active() const noexcept { return stage != Stage::idle; }
    void reset() noexcept { segment = {}; stage = Stage::idle; }

private:
    enum class Stage { idle, retrigger, attack, decay, sustain, release };
    void begin (Stage next, float level, float seconds, bool curved) noexcept
    {
        stage = next;
        segment.start (segment.value(), level, seconds, rate, curved);
    }

    AmplifierSegment segment;
    EnvelopeSettings parameters;
    float rate = 48000;
    Stage stage = Stage::idle;
};
}
