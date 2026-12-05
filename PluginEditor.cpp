#include "PluginEditor.h"

MonkTuneEditor::MonkTuneEditor (MonkTuneProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p), orb (p), keyboard (p)
{
    setLookAndFeel (&laf);

    setupCombo (keyBox,   "key");
    setupCombo (scaleBox, "scale");
    setupKnob (retuneSlider,   "Retune Speed");
    setupKnob (humanizeSlider, "Humanize");
    setupKnob (amountSlider,   "Amount");

    retuneAtt   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "retune",   retuneSlider);
    humanizeAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "humanize", humanizeSlider);
    amountAtt   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "amount",   amountSlider);

    // set after the attachments, because attachments install their own text formatting
    retuneSlider.textFromValueFunction   = [] (double v) { return juce::String (juce::roundToInt (v)) + " ms"; };
    humanizeSlider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; };
    amountSlider.textFromValueFunction   = [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; };
    retuneSlider.updateText();
    humanizeSlider.updateText();
    amountSlider.updateText();

    keyboard.onToggle = [this] (int pc) { toggleNote (pc); };

    addAndMakeVisible (orb);
    addAndMakeVisible (keyboard);

    setSize (820, 620);
}

MonkTuneEditor::~MonkTuneEditor() { setLookAndFeel (nullptr); }

void MonkTuneEditor::toggleNote (int pitchClass)
{
    // Editing a note always works on a "Custom" note set, seeded from whatever is showing now.
    uint16_t mask = proc.getAllowedMask();
    mask = (uint16_t) (mask ^ (1u << pitchClass));

    for (int i = 0; i < 12; ++i)
        if (auto* prm = proc.apvts.getParameter ("note" + juce::String (i)))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (((mask >> i) & 1u) ? 1.0f : 0.0f);
            prm->endChangeGesture();
        }

    if (auto* scale = proc.apvts.getParameter ("scale"))
    {
        scale->beginChangeGesture();
        scale->setValueNotifyingHost (scale->convertTo0to1 ((float) monktune::kCustomScale));
        scale->endChangeGesture();
    }
}

void MonkTuneEditor::setupCombo (juce::ComboBox& box, const juce::String& paramId)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (paramId)))
        box.addItemList (choice->choices, 1);

    addAndMakeVisible (box);

    auto att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, paramId, box);
    if (paramId == "key") keyAtt = std::move (att); else scaleAtt = std::move (att);
}

void MonkTuneEditor::setupKnob (juce::Slider& s, const juce::String& name)
{
    s.setName (name);
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    s.setMouseDragSensitivity (320);                 // long drag throw = fine control
    addAndMakeVisible (s);
}

void MonkTuneEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (monkui::bgTop, 0.0f, 0.0f, monkui::bgBottom, 0.0f, (float) getHeight(), false));
    g.fillAll();

    g.setColour (juce::Colours::white);
    g.setFont (monkui::makeFont (28.0f, true));
    g.drawText ("MonkTune", 26, 14, 300, 36, juce::Justification::centredLeft);

    g.setColour (juce::Colour (0x0fffffff));
    g.fillRoundedRectangle (knobPanel.toFloat(), 18.0f);
    g.setColour (juce::Colour (0x1affffff));
    g.drawRoundedRectangle (knobPanel.toFloat().reduced (0.5f), 18.0f, 1.0f);

    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.setFont (monkui::makeFont (13.0f));
    g.drawText ("Key",   keyLabelArea,   juce::Justification::centredRight);
    g.drawText ("Scale", scaleLabelArea, juce::Justification::centredRight);
    g.setColour (juce::Colours::white.withAlpha (0.4f));
    g.drawText ("Click a key to allow or mute that note", hintArea, juce::Justification::centredRight);
}

void MonkTuneEditor::resized()
{
    auto area = getLocalBounds().reduced (24);
    area.removeFromTop (46);                                  // title
    keyboard.setBounds (area.removeFromBottom (140));
    area.removeFromBottom (10);

    auto strip = area.removeFromBottom (34);
    area.removeFromBottom (10);
    keyLabelArea = strip.removeFromLeft (36);
    strip.removeFromLeft (6);
    keyBox.setBounds (strip.removeFromLeft (84).reduced (0, 3));
    strip.removeFromLeft (18);
    scaleLabelArea = strip.removeFromLeft (46);
    strip.removeFromLeft (6);
    scaleBox.setBounds (strip.removeFromLeft (170).reduced (0, 3));
    hintArea = strip;

    orb.setBounds (area.removeFromLeft (area.getHeight()));   // square
    area.removeFromLeft (16);
    knobPanel = area;

    auto k = area.reduced (14);
    const int x = k.getX(), y = k.getY();
    retuneSlider.setBounds   (x,       y,       220, k.getHeight());
    humanizeSlider.setBounds (x + 240, y + 10,  140, 130);
    amountSlider.setBounds   (x + 232, y + 142, 160, 162);
}
