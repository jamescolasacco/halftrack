#include "UtilityProcessor.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace halftrack
{
namespace
{
float finiteRange (float value, float low, float high, float fallback) noexcept
{ return std::isfinite (value) ? std::clamp (value, low, high) : fallback; }
// The two balance coefficients use opposite positions of this quarter wave.
float balanceGain (float position) noexcept
{
    constexpr float quarterPi = 0x1.921fb6p-1f;
    constexpr float centreGain = 0x1.6a0a0ap-1f;
    const float angle = position * quarterPi;
    const float squared = angle * angle;
    const float fifth = std::fma (-0x1.7f7486p-13f, squared, 0x1.1021ecp-7f);
    const float third = std::fma (fifth, squared, -0x1.554c54p-3f);
    const float first = std::fma (third, squared, 0x1.ffffc8p-1f);
    return (angle * first) / centreGain;
}
Session::UtilitySettings sanitise (Session::UtilitySettings s) noexcept
{
    s.gainDb = finiteRange (s.gainDb, -100, 35, 0);
    s.balance = finiteRange (s.balance, -1, 1, 0);
    s.width = finiteRange (s.width, 0, 4, 1);
    s.midSide = finiteRange (s.midSide, -1, 1, 0);
    s.bassFrequency = finiteRange (s.bassFrequency, 50, 500, 120);
    s.channel = static_cast<Session::UtilitySettings::Channel> (std::clamp (static_cast<int> (s.channel), 0, 3));
    return s;
}
}

void UtilityDSP::prepare (double sampleRate) noexcept
{
    rate = std::isfinite (sampleRate) ? std::clamp (sampleRate, 8000.0, 768000.0) : 48000.0;
    dcBlocker.prepare (static_cast<float> (rate));
    reset();
    configure (settings);
}
void UtilityDSP::reset() noexcept
{
    crossover.reset();
    dcBlocker.reset();
    processed = false; remaining = 0; current = target; step = {};
}
void UtilityDSP::configure (const Session::UtilitySettings& next) noexcept
{
    const auto previous = settings;
    settings = sanitise (next);
    if (settings.dcFilter && ! previous.dcFilter) dcBlocker.reset();
    const bool enteredBassMono = settings.bassMono && ! previous.bassMono && ! previous.bassAudition;
    const bool auditionChanged = settings.bassAudition != previous.bassAudition && (settings.bassMono || settings.bassAudition);
    if (enteredBassMono || auditionChanged) crossover.reset();
    const double gain = settings.gainDb <= -100 ? 0.0 : std::pow (10.0, settings.gainDb / 20.0);
    double mid = 1, side = settings.width;
    if (settings.midSideMode)
    {
        mid = settings.midSide > 0 ? 1.0 - settings.midSide : 1.0;
        side = settings.midSide < 0 ? 1.0 + settings.midSide : 1.0;
    }
    if (settings.channel == Session::UtilitySettings::Channel::left || settings.channel == Session::UtilitySettings::Channel::right)
        mid = side = 1;
    if (settings.mono) side = 0;
    const auto leftBalance = balanceGain (1.0f - settings.balance);
    const auto rightBalance = balanceGain (1.0f + settings.balance);
    target = { gain * leftBalance, gain * rightBalance, mid, side, settings.mute ? 0.0 : 1.0 };
    if (! processed) { current = target; remaining = 0; step = {}; }
    else
    {
        remaining = std::max (1, static_cast<int> (std::lround (rate * 0.005)));
        for (size_t i = 0; i < step.size(); ++i) step[i] = (target[i] - current[i]) / remaining;
    }
    crossover.configure (settings.bassFrequency, static_cast<float> (rate));
}
void UtilityDSP::processSamples (float* left, float* right, int samples) noexcept
{
    if (left == nullptr || samples <= 0) return;
    processed = true;
    for (int i = 0; i < samples; ++i)
    {
        if (remaining > 0)
        {
            for (size_t index = 0; index < current.size(); ++index) current[index] += step[index];
            if (--remaining == 0) current = target;
        }
        double l = std::isfinite (left[i]) ? left[i] : 0;
        double r = right ? (std::isfinite (right[i]) ? right[i] : 0) : l;
        if (settings.invertLeft) l = -l;
        if (settings.invertRight) r = -r;
        switch (settings.channel)
        {
            case Session::UtilitySettings::Channel::left: r = l; break;
            case Session::UtilitySettings::Channel::right: l = r; break;
            case Session::UtilitySettings::Channel::swap: std::swap (l, r); break;
            default: break;
        }
        const auto rawMid = 0.5 * (l + r), rawSide = 0.5 * (l - r);
        auto mid = rawMid, side = rawSide;
        const bool stereoInput = settings.channel == Session::UtilitySettings::Channel::stereo
                              || settings.channel == Session::UtilitySettings::Channel::swap;
        if (stereoInput && settings.bassAudition)
        {
            const auto low = crossover.audition (static_cast<float> (mid), static_cast<float> (side));
            mid = low.mid;
            side = settings.bassMono ? 0.0 : low.side;
        }
        else if (stereoInput && settings.bassMono)
            side = crossover.highSide (static_cast<float> (side));

        mid *= current[2];
        side *= current[3];
        l = mid + side;
        r = mid - side;
        const double inputs[] { l * current[0], r * current[1] };
        double outputs[2] {};
        for (int channel = 0; channel < 2; ++channel)
        {
            const auto signal = settings.dcFilter ? dcBlocker.process (static_cast<size_t> (channel), static_cast<float> (inputs[channel])) : inputs[channel];
            outputs[channel] = signal * current[4];
        }
        constexpr auto limit = static_cast<double> (std::numeric_limits<float>::max());
        left[i] = static_cast<float> (std::clamp (outputs[0], -limit, limit));
        if (right) right[i] = static_cast<float> (std::clamp (outputs[1], -limit, limit));
    }
}
bool UtilityParameterQueue::push (const Session::UtilitySettings& packet) noexcept
{
    const auto write = writeIndex.load (std::memory_order_relaxed), next = (write + 1) % capacity;
    if (next == readIndex.load (std::memory_order_acquire)) return false;
    packets[write] = packet;
    writeIndex.store (next, std::memory_order_release);
    return true;
}
bool UtilityParameterQueue::pop (Session::UtilitySettings& packet) noexcept
{
    const auto read = readIndex.load (std::memory_order_relaxed);
    if (read == writeIndex.load (std::memory_order_acquire)) return false;
    packet = packets[read];
    readIndex.store ((read + 1) % capacity, std::memory_order_release);
    return true;
}
void UtilityParameterQueue::resetWhileStopped() noexcept
{ readIndex.store (0, std::memory_order_relaxed); writeIndex.store (0, std::memory_order_relaxed); }

UtilityPlugin::UtilityPlugin (tracktion::PluginCreationInfo info) : Plugin (info)
{ publish(); startTimerHz (30); }
UtilityPlugin::~UtilityPlugin() { stopTimer(); }
bool UtilityPlugin::validSettings (const Session::UtilitySettings& s) noexcept
{
    return std::isfinite (s.gainDb) && s.gainDb >= -100 && s.gainDb <= 35
        && std::isfinite (s.balance) && s.balance >= -1 && s.balance <= 1
        && std::isfinite (s.width) && s.width >= 0 && s.width <= 4
        && std::isfinite (s.midSide) && s.midSide >= -1 && s.midSide <= 1
        && std::isfinite (s.bassFrequency) && s.bassFrequency >= 50 && s.bassFrequency <= 500
        && static_cast<int> (s.channel) >= 0 && static_cast<int> (s.channel) <= 3;
}
juce::Result UtilityPlugin::validateState (const juce::ValueTree& tree)
{
    if (tree.hasType (tracktion::IDs::PLUGIN) && tree[tracktion::IDs::type].toString() == xmlTypeName)
    {
        struct Field { const char* name; double low, high; bool integral; };
        constexpr Field fields[] { { "gainDb", -100, 35, false }, { "balance", -1, 1, false }, { "width", 0, 4, false },
            { "midSide", -1, 1, false }, { "bassFrequency", 50, 500, false }, { "channel", 0, 3, true },
            { "midSideMode", 0, 1, true }, { "invertLeft", 0, 1, true }, { "invertRight", 0, 1, true }, { "mono", 0, 1, true },
            { "bassMono", 0, 1, true }, { "bassAudition", 0, 1, true }, { "mute", 0, 1, true }, { "dcFilter", 0, 1, true } };
        for (const auto& field : fields)
            if (tree.hasProperty (field.name))
            {
                const auto text = tree[field.name].toString().trim().toStdString();
                char* end = nullptr;
                const auto value = std::strtod (text.c_str(), &end);
                if (text.empty() || end != text.c_str() + text.size() || ! std::isfinite (value)
                    || value < field.low || value > field.high || (field.integral && std::floor (value) != value))
                    return juce::Result::fail ("The project contains invalid channel utility settings.");
            }
    }
    for (const auto& child : tree)
        if (auto result = validateState (child); result.failed()) return result;
    return juce::Result::ok();
}
Session::UtilitySettings UtilityPlugin::readSettings() const
{
    Session::UtilitySettings s;
    s.gainDb = state.getProperty ("gainDb", 0.0f); s.balance = state.getProperty ("balance", 0.0f);
    s.width = state.getProperty ("width", 1.0f); s.midSide = state.getProperty ("midSide", 0.0f);
    s.bassFrequency = state.getProperty ("bassFrequency", 120.0f);
    s.channel = static_cast<Session::UtilitySettings::Channel> (static_cast<int> (state.getProperty ("channel", 0)));
    s.midSideMode = state.getProperty ("midSideMode", false);
    s.invertLeft = state.getProperty ("invertLeft", false); s.invertRight = state.getProperty ("invertRight", false);
    s.mono = state.getProperty ("mono", false); s.bassMono = state.getProperty ("bassMono", false);
    s.bassAudition = state.getProperty ("bassAudition", false); s.mute = state.getProperty ("mute", false);
    s.dcFilter = state.getProperty ("dcFilter", false);
    return sanitise (s);
}
void UtilityPlugin::writeSettings (const Session::UtilitySettings& s)
{
    writing = true;
    auto* undo = getUndoManager();
    state.setProperty ("gainDb", s.gainDb, undo); state.setProperty ("balance", s.balance, undo);
    state.setProperty ("width", s.width, undo); state.setProperty ("midSide", s.midSide, undo);
    state.setProperty ("bassFrequency", s.bassFrequency, undo); state.setProperty ("channel", static_cast<int> (s.channel), undo);
    state.setProperty ("midSideMode", s.midSideMode, undo); state.setProperty ("invertLeft", s.invertLeft, undo);
    state.setProperty ("invertRight", s.invertRight, undo); state.setProperty ("mono", s.mono, undo);
    state.setProperty ("bassMono", s.bassMono, undo); state.setProperty ("bassAudition", s.bassAudition, undo);
    state.setProperty ("mute", s.mute, undo); state.setProperty ("dcFilter", s.dcFilter, undo);
    writing = false;
    publish();
}
void UtilityPlugin::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    Plugin::valueTreePropertyChanged (tree, property);
    if (tree == state && ! writing) publish();
}
void UtilityPlugin::publish()
{ pendingSettings = readSettings(); pending = ! parameters.push (pendingSettings); }
void UtilityPlugin::timerCallback()
{ if (pending) pending = ! parameters.push (pendingSettings); }
void UtilityPlugin::prepareForOfflineRender()
{
    JUCE_ASSERT_MESSAGE_THREAD
    parameters.resetWhileStopped(); publish();
}
void UtilityPlugin::initialise (const tracktion::PluginInitialisationInfo& info)
{ sampleRate = info.sampleRate; processor.prepare (sampleRate); }
void UtilityPlugin::reset() { processor.reset(); }
void UtilityPlugin::applyToBuffer (const tracktion::PluginRenderContext& context)
{
    const juce::ScopedNoDenormals noDenormals;
    Session::UtilitySettings next;
    bool changed = false;
    for (int count = 0; count < 64 && parameters.pop (next); ++count) changed = true;
    if (changed) processor.configure (next);
    if (context.destBuffer == nullptr || context.bufferNumSamples <= 0 || context.destBuffer->getNumChannels() == 0) return;
    auto* left = context.destBuffer->getWritePointer (0, context.bufferStartSample);
    auto* right = context.destBuffer->getNumChannels() > 1 ? context.destBuffer->getWritePointer (1, context.bufferStartSample) : nullptr;
    processor.processSamples (left, right, context.bufferNumSamples);
}
}
