#pragma once
#include "PluginProcessor.h"
#include "MonkLookAndFeel.h"
#include "Components.h"

class MonkTuneEditor : public juce::AudioProcessorEditor
{
public:
    explicit MonkTuneEditor (MonkTuneProcessor&);
    ~MonkTuneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void setupKnob (juce::Slider&, const juce::String& name, double defaultValue,
                    std::function<juce::String (double)> format);
    void applyScalePreset();

    MonkTuneProcessor& proc;
    MonkLookAndFeel laf;                      // must outlive the components below

    PitchOrb orb;
    NoteKeyboard keyboard;
    juce::Slider speed, tolerance, amount, transpose, reference;
    juce::TextButton lowLatency { "Low Latency" }, bypass { "Bypass" };
    juce::ComboBox keyBox, scaleBox;
    juce::Rectangle<int> knobPanel;

    std::unique_ptr<SliderAtt> speedAtt, tolAtt, amountAtt, transposeAtt, refAtt;
    std::unique_ptr<ButtonAtt> lowLatAtt, bypassAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonkTuneEditor)
};
