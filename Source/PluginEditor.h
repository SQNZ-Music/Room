#pragma once
#include "PluginProcessor.h"

class SteckiLook : public juce::LookAndFeel_V4
{
public:
    SteckiLook();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

// Zeigt, wie Bass, Mitten und Hoehen im eingestellten Raum ausklingen
class DecayView : public juce::Component, private juce::Timer
{
public:
    explicit DecayView (SteckiProcessor&);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    SteckiProcessor& proc;
    std::array<float, 9> shown {};
};

class SteckiEditor : public juce::AudioProcessorEditor
{
public:
    explicit SteckiEditor (SteckiProcessor&);
    ~SteckiEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label  label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    void layoutRow (int first, int count, juce::Rectangle<int>);

    SteckiProcessor& proc;
    SteckiLook look;
    DecayView view;
    juce::ComboBox presets;
    juce::TextButton freeze { "Freeze" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> freezeAttachment;
    std::array<Knob, 13> knobs;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> groups;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SteckiEditor)
};
