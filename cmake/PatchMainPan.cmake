# The pinned native Main processor sits after the master effects in playback and export.
function(halftrack_patch_main_pan source_dir)
    set(source "${source_dir}/modules/tracktion_engine/plugins/internal/tracktion_VolumeAndPan.cpp")
    file(SHA256 "${source}" current)
    set(patched "9101a4628f73e3f61cdce9183352f1b3e72fb8f6ceb1b38c146055cefcf35a89")
    if(current STREQUAL patched)
        return()
    endif()
    if(NOT current STREQUAL "447d2fe4a02d3663bb068a1f13b5a375df856f4f5a95422174f52afdb9751844")
        message(FATAL_ERROR "Halftrack Main pan requires the pinned native volume processor; unexpected SHA256 ${current}.")
    endif()
    file(READ "${source}" content)
    string(REPLACE [=[    auto sliderPos = getSliderPos() + getVCAPosDelta (time);

    float gainL, gainR;
    getGainsFromVolumeFaderPositionAndPan (sliderPos, getPan(), getPanLaw(), gainL, gainR);]=] [=[    // The final stereo output is a balance with unity at centre. It has no parent VCA.
    const float sliderPos = isMasterVolume ? getSliderPos() : getSliderPos() + getVCAPosDelta (time);
    float gainL, gainR;
    if (isMasterVolume)
    {
        const double angle = (1.0 + getPan()) * juce::MathConstants<double>::pi / 4.0;
        const float volumeGain = volumeFaderPositionToGain (sliderPos);
        const double sideGain = juce::MathConstants<double>::sqrt2;
        gainL = volumeGain * std::max (1.0e-5f, static_cast<float> (sideGain * std::cos (angle)));
        gainR = volumeGain * std::max (1.0e-5f, static_cast<float> (sideGain * std::sin (angle)));
    }
    else
    {
        getGainsFromVolumeFaderPositionAndPan (sliderPos, getPan(), getPanLaw(), gainL, gainR);
    }]=] content "${content}")
    string(SHA256 result "${content}")
    if(NOT result STREQUAL patched)
        message(FATAL_ERROR "Halftrack Main pan patch did not match the expected native processor.")
    endif()
    file(WRITE "${source}" "${content}")
endfunction()
