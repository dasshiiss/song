#pragma once
#include "PluginProcessor.h"

class MonkTuneEditor : public juce::AudioProcessorEditor
{
public:
    explicit MonkTuneEditor (MonkTuneProcessor&);
    ~MonkTuneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Ui;                      // the whole interface lives in PluginEditor.cpp
    std::unique_ptr<Ui> ui;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonkTuneEditor)
};
