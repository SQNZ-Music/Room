#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <limits>
#include "RoomReverb.h"

inline juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }

struct Preset
{
    const char* name;
    // Reihenfolge wie in kPresetIds
    float v[12];
};

inline constexpr const char* kPresetIds[12] = { "volume", "decay", "predelay", "low", "high", "diffusion",
                                                "firstdelay", "firstlevel", "late", "lowcut", "highcut", "width" };
extern const std::vector<Preset> kPresets;

class SteckiProcessor : public juce::AudioProcessor
{
public:
    SteckiProcessor();

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { reverb.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass; }

    // Presets liegen bewusst nur in der Oberflaeche: manche Hosts wuerden sonst beim
    // Laden eines Projekts die gespeicherten Werte mit "Programm 1" ueberschreiben.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void applyPreset (int index);

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    float value (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    stecki::Params readParams() const;

    stecki::RoomReverb reverb;
    juce::AudioParameterBool* bypass = nullptr;
    std::array<std::atomic<float>*, 12> raw {};
    std::atomic<float>* rawMix = nullptr;
    std::atomic<float>* rawFreeze = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SteckiProcessor)
};
