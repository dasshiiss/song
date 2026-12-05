#pragma once

#include "PluginProcessor.h"

class PianoKeys;   // defined in PluginEditor.cpp

class MonkTuneEditor : public juce::AudioProcessorEditor,
                       private juce::Timer
{
public:
    explicit MonkTuneEditor (MonkTuneProcessor&);
    ~MonkTuneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void toggleNote (int pitchClass);
    static juce::String noteName (float midi);
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& text);
    void setupCombo (juce::ComboBox&, juce::Label&, const juce::String& text, const juce::String& paramId);

    MonkTuneProcessor& proc;

    juce::ComboBox keyBox, scaleBox;
    juce::Slider retuneSlider, humanizeSlider, amountSlider;
    juce::Label keyLabel, scaleLabel, retuneLabel, humanizeLabel, amountLabel, keysLabel;
    std::unique_ptr<PianoKeys> keys;

    // attachments must be declared after the components they control
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   retuneAtt, humanizeAtt, amountAtt;

    float shownDetected = -1.0f, shownTarget = -1.0f;
    uint16_t shownMask = 0xFFFF;
    juce::Rectangle<int> meterArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonkTuneEditor)
};
