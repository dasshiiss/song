#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout MonkTuneProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "key", 1 }, "Key",
        StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));

    StringArray scaleNames;
    for (const auto& s : monktune::kScales)
        scaleNames.add (s.name);

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "scale", 1 }, "Scale", scaleNames, 0));   // 0 = Chromatic (snap to nearest semitone)

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "retune", 1 }, "Retune Speed",
        NormalisableRange<float> (0.0f, 400.0f, 0.1f, 0.4f), 20.0f,
        AudioParameterFloatAttributes().withLabel ("ms")));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "humanize", 1 }, "Humanize",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("%")));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "amount", 1 }, "Amount",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
        AudioParameterFloatAttributes().withLabel ("%")));

    // One on/off switch per note (C ... B). Used when Scale is set to "Custom".
    static const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int i = 0; i < 12; ++i)
        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { "note" + String (i), 1 }, String ("Note ") + noteNames[i], true));

    return layout;
}

MonkTuneProcessor::MonkTuneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    keyParam    = apvts.getRawParameterValue ("key");
    scaleParam  = apvts.getRawParameterValue ("scale");
    retuneParam = apvts.getRawParameterValue ("retune");
    amountParam = apvts.getRawParameterValue ("amount");
    humanizeParam = apvts.getRawParameterValue ("humanize");
    for (int i = 0; i < 12; ++i)
        noteParams[(size_t) i] = apvts.getRawParameterValue ("note" + juce::String (i));
}

uint16_t MonkTuneProcessor::getAllowedMask() const
{
    const int scaleIdx = juce::jlimit (0, (int) monktune::kScales.size() - 1, (int) scaleParam->load());

    if (scaleIdx == monktune::kCustomScale)
    {
        uint16_t mask = 0;
        for (int i = 0; i < 12; ++i)
            if (noteParams[(size_t) i]->load() > 0.5f)
                mask = (uint16_t) (mask | (1u << i));
        return mask;
    }

    const int root = juce::jlimit (0, 11, (int) keyParam->load());
    return monktune::absoluteMask (monktune::kScales[(size_t) scaleIdx].mask, root);
}

void MonkTuneProcessor::prepareToPlay (double sampleRate, int)
{
    corrector.prepare (sampleRate, juce::jmax (1, getTotalNumInputChannels()));
    setLatencySamples (corrector.getLatencySamples());
}

bool MonkTuneProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == layouts.getMainInputChannelSet();
}

void MonkTuneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    monktune::PitchCorrector::Params p;
    p.root      = 0;                       // the mask is already in absolute pitch classes
    p.scaleMask = getAllowedMask();
    p.retuneMs  = retuneParam->load();
    p.humanize  = humanizeParam->load() * 0.01f;
    p.amount    = amountParam->load() * 0.01f;
    corrector.setParams (p);

    corrector.process (buffer.getArrayOfWritePointers(), juce::jmin (numIn, 2), buffer.getNumSamples());

    detectedMidi.store (corrector.getDetectedMidi());
    targetMidi.store   (corrector.getTargetMidi());
}

juce::AudioProcessorEditor* MonkTuneProcessor::createEditor()
{
    return new MonkTuneEditor (*this);
}

void MonkTuneProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void MonkTuneProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

// This creates the plugin instance (required by JUCE).
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MonkTuneProcessor();
}
