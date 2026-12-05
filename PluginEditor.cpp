#include "PluginEditor.h"

MonkTuneEditor::MonkTuneEditor (MonkTuneProcessor& p)
    : AudioProcessorEditor (&p), proc (p), orb (p), keyboard (p)
{
    setLookAndFeel (&laf);
    setSize (800, 640);

    setupKnob (speed,     "Speed",     60.0,  [] (double v) { return juce::String (juce::roundToInt (v)); });
    setupKnob (tolerance, "Tolerance", 10.0,  [] (double v) { return juce::String (juce::roundToInt (v)) + " ct"; });
    setupKnob (amount,    "Amount",    100.0, [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; });
    setupKnob (transpose, "Transpose", 0.0,   [] (double v) { return (v > 0.005 ? "+" : "") + juce::String (v, 1) + " st"; });
    setupKnob (reference, "Reference", 440.0, [] (double v) { return juce::String (v, 1) + " Hz"; });

    auto& a = proc.apvts;
    speedAtt     = std::make_unique<SliderAtt> (a, "speed", speed);
    tolAtt       = std::make_unique<SliderAtt> (a, "tolerance", tolerance);
    amountAtt    = std::make_unique<SliderAtt> (a, "amount", amount);
    transposeAtt = std::make_unique<SliderAtt> (a, "transpose", transpose);
    refAtt       = std::make_unique<SliderAtt> (a, "reference", reference);

    for (auto* b : { &lowLatency, &bypass }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); }
    lowLatAtt = std::make_unique<ButtonAtt> (a, "lowlatency", lowLatency);
    bypassAtt = std::make_unique<ButtonAtt> (a, "bypass", bypass);

    keyBox.addItemList ({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
    scaleBox.addItemList ({ "Chromatic", "Major", "Minor", "Major Pentatonic", "Minor Pentatonic" }, 1);
    keyBox.setSelectedItemIndex (0, juce::dontSendNotification);
    scaleBox.setSelectedItemIndex (0, juce::dontSendNotification);
    keyBox.onChange = scaleBox.onChange = [this] { applyScalePreset(); };
    addAndMakeVisible (keyBox);
    addAndMakeVisible (scaleBox);

    addAndMakeVisible (orb);
    addAndMakeVisible (keyboard);
}

MonkTuneEditor::~MonkTuneEditor() { setLookAndFeel (nullptr); }

void MonkTuneEditor::setupKnob (juce::Slider& s, const juce::String& name, double defaultValue,
                                std::function<juce::String (double)> format)
{
    s.setName (name);
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (juce::degreesToRadians (225.f), juce::degreesToRadians (495.f), true);
    s.setMouseDragSensitivity (320);                 // long drag throw = fine control
    s.setDoubleClickReturnValue (true, defaultValue);
    s.textFromValueFunction = std::move (format);
    addAndMakeVisible (s);
}

void MonkTuneEditor::applyScalePreset()
{
    static const std::vector<std::vector<int>> scales = {
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 },    // chromatic
        { 0, 2, 4, 5, 7, 9, 11 },                    // major
        { 0, 2, 3, 5, 7, 8, 10 },                    // natural minor
        { 0, 2, 4, 7, 9 },                           // major pentatonic
        { 0, 3, 5, 7, 10 } };                        // minor pentatonic

    const int root = juce::jmax (0, keyBox.getSelectedItemIndex());
    const auto& iv = scales[(size_t) juce::jlimit (0, (int) scales.size() - 1, scaleBox.getSelectedItemIndex())];

    bool on[12] = {};
    for (int i : iv) on[(root + i) % 12] = true;

    for (int pc = 0; pc < 12; ++pc)
        if (auto* prm = proc.apvts.getParameter ("note" + juce::String (pc)))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (on[pc] ? 1.f : 0.f);
            prm->endChangeGesture();
        }
}

void MonkTuneEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (Monk::bgTop, 0.f, 0.f, Monk::bgBottom, 0.f, (float) getHeight(), false));
    g.fillAll();

    g.setColour (juce::Colours::white);
    g.setFont (Monk::font (28.f, true));
    g.drawText ("MonkTune", 26, 14, 300, 36, juce::Justification::centredLeft);

    g.setColour (juce::Colour (0x0fffffff));
    g.fillRoundedRectangle (knobPanel.toFloat(), 18.f);
    g.setColour (juce::Colour (0x1affffff));
    g.drawRoundedRectangle (knobPanel.toFloat().reduced (0.5f), 18.f, 1.f);
}

void MonkTuneEditor::resized()
{
    auto area = getLocalBounds().reduced (24);
    area.removeFromTop (46);                                  // title
    keyboard.setBounds (area.removeFromBottom (150));
    area.removeFromBottom (10);

    auto strip = area.removeFromBottom (34);
    area.removeFromBottom (10);
    lowLatency.setBounds (strip.removeFromLeft (130));
    strip.removeFromLeft (6);
    bypass.setBounds (strip.removeFromLeft (90));
    scaleBox.setBounds (strip.removeFromRight (160).reduced (0, 3));
    strip.removeFromRight (8);
    keyBox.setBounds (strip.removeFromRight (80).reduced (0, 3));

    orb.setBounds (area.removeFromLeft (area.getHeight()));   // square
    area.removeFromLeft (16);
    knobPanel = area;

    auto k = area.reduced (14);
    const int x = k.getX(), y = k.getY();
    speed.setBounds     (x,       y,       190, 214);
    tolerance.setBounds (x + 225, y + 6,   120, 140);
    amount.setBounds    (x + 210, y + 148, 156, 166);
    transpose.setBounds (x,       y + 214, 100, 100);
    reference.setBounds (x + 100, y + 214, 100, 100);
}
