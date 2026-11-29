#pragma once
#include <array>
#include <cstdint>

namespace halftrack::testdata
{
struct Filter24Reference
{
    float sampleRate, cutoff, q;
    std::array<std::uint32_t, 5> coefficients;
};

constexpr Filter24Reference filter24References[] {
    { 8000.0f, 22000.0f, 120.0f, { 0xbf7e0878u, 0x3d803a14u, 0xbf7f7f0cu, 0x3f7f043cu, 0x3d003a14u } },
    { 32000.0f, 30.0f, 0.1f, { 0x3f7ffedfu, 0x3bbf3cbbu, 0x3f7b4562u, 0x3710309du, 0x3b3f3cbbu } },
    { 44100.0f, 4192.75f, 2.7f, { 0x3f5a251fu, 0x3ef5e594u, 0x3f0f522cu, 0x3d976b8du, 0x3e75e594u } },
    { 48000.0f, 30.0f, 0.1f, { 0x3f7fff81u, 0x3b7fc542u, 0x3f7cd6afu, 0x36809081u, 0x3affc542u } },
    { 48000.0f, 1000.0f, 120.0f, { 0x3f7dd2a7u, 0x3e04de04u, 0x3f7aca65u, 0x3b8b5658u, 0x3d84de04u } },
    { 48000.0f, 20000.0f, 1.0f, { 0xbefc52fau, 0x3eccccc9u, 0xbf648fe1u, 0x3f3f14bfu, 0x3e4cccc9u } },
    { 48000.0f, 22000.0f, 0.1f, { 0xbeca4245u, 0x3e3c115eu, 0xbf79cf63u, 0x3f329091u, 0x3dbc115eu } },
    { 96000.0f, 22000.0f, 0.70710677f, { 0x3ee7eef0u, 0x3f1fad6au, 0xbe93d87eu, 0x3e8c0889u, 0x3e9fad6au } },
    { 192000.0f, 200.0f, 19.5f, { 0x3f7ffe98u, 0x3bd64e42u, 0x3f7f9d87u, 0x37338976u, 0x3b564e42u } },
};
}
