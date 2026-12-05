#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PitchCorrector.h"

class MonkTuneProcessor : public juce::AudioProcessor
{
public:
    MonkTuneProcessor();
    ~MonkTuneProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MonkTune"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // Notes currently allowed, as a bit mask over pitch classes (bit 0 = C ... bit 11 = B).
    // Comes from the per-note keys when Scale is "Custom", otherwise from Key + Scale.
    uint16_t getAllowedMask() const;

    // read by the editor's meter (written from the audio thread)
    std::atomic<float> detectedMidi { -1.0f };
    std::atomic<float> targetMidi   { -1.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    monktune::PitchCorrector corrector;

    std::atomic<float>* keyParam    = nullptr;
    std::atomic<float>* scaleParam  = nullptr;
    std::atomic<float>* retuneParam = nullptr;
    std::atomic<float>* amountParam = nullptr;
    std::atomic<float>* humanizeParam = nullptr;
    std::array<std::atomic<float>*, 12> noteParams {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonkTuneProcessor)
};
