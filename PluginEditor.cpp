#include "PluginEditor.h"

namespace
{
const juce::Colour kBackground { 0xff0e0f12 };
const juce::Colour kPanel      { 0xff1a1d23 };
const juce::Colour kAccent     { 0xff3ddc97 };
const juce::Colour kAmber      { 0xffffb454 };
const juce::Colour kText       { 0xffe6e8ee };
const juce::Colour kDim        { 0xff8b93a3 };

// Works with JUCE 7 and JUCE 8 (JUCE 8 replaced the old Font constructor with FontOptions)
juce::Font makeFont (float height, bool bold = false)
{
   #if JUCE_MAJOR_VERSION >= 8
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
   #else
    return juce::Font (height, bold ? juce::Font::bold : juce::Font::plain);
   #endif
}

constexpr int kWhitePc[7]     = { 0, 2, 4, 5, 7, 9, 11 };
constexpr int kBlackAfter[5]  = { 0, 1, 3, 4, 5 };    // black key sits to the right of this white key
constexpr int kBlackPc[5]     = { 1, 3, 6, 8, 10 };
}

// ---------------------------------------------------------------------------------------------
// One-octave piano. Lit keys are allowed notes; click a key to allow / mute that note.
class PianoKeys : public juce::Component
{
public:
    std::function<uint16_t()> getMask;
    std::function<void (int)> onToggle;
    int targetPc = -1;

    void paint (juce::Graphics& g) override
    {
        const uint16_t mask = getMask ? getMask() : 0x0FFF;
        const auto area = getLocalBounds().toFloat();
        const float kw = area.getWidth() / 7.0f;

        for (int i = 0; i < 7; ++i)
        {
            const int pc = kWhitePc[i];
            const bool on = ((mask >> pc) & 1u) != 0;
            auto k = juce::Rectangle<float> (area.getX() + (float) i * kw, area.getY(), kw, area.getHeight()).reduced (1.5f, 0.0f);
            g.setColour (on ? juce::Colour (0xffeceff4) : juce::Colour (0xff2a2e37));
            g.fillRoundedRectangle (k, 4.0f);
            if (on)
            {
                g.setColour (kAccent);
                g.fillRoundedRectangle (k.removeFromBottom (6.0f).reduced (6.0f, 0.0f), 3.0f);
            }
            if (pc == targetPc)
            {
                g.setColour (kAmber);
                g.drawRoundedRectangle (juce::Rectangle<float> (area.getX() + (float) i * kw, area.getY(), kw, area.getHeight()).reduced (2.5f), 4.0f, 2.0f);
            }
        }

        for (int b = 0; b < 5; ++b)
        {
            const int pc = kBlackPc[b];
            const bool on = ((mask >> pc) & 1u) != 0;
            auto k = blackRect (b);
            g.setColour (on ? kAccent : juce::Colour (0xff15171c));
            g.fillRoundedRectangle (k, 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawRoundedRectangle (k, 3.0f, 1.0f);
            if (pc == targetPc)
            {
                g.setColour (kAmber);
                g.drawRoundedRectangle (k.reduced (1.0f), 3.0f, 2.0f);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto p = e.position;
        for (int b = 0; b < 5; ++b)
            if (blackRect (b).contains (p)) { if (onToggle) onToggle (kBlackPc[b]); return; }

        const float kw = (float) getWidth() / 7.0f;
        const int idx = juce::jlimit (0, 6, (int) (p.x / kw));
        if (onToggle) onToggle (kWhitePc[idx]);
    }

private:
    juce::Rectangle<float> blackRect (int b) const
    {
        const float kw = (float) getWidth() / 7.0f;
        const float bw = kw * 0.58f;
        const float cx = ((float) kBlackAfter[b] + 1.0f) * kw;
        return { cx - bw * 0.5f, 0.0f, bw, (float) getHeight() * 0.6f };
    }
};

// ---------------------------------------------------------------------------------------------
MonkTuneEditor::MonkTuneEditor (MonkTuneProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    setupCombo (keyBox,   keyLabel,   "KEY",   "key");
    setupCombo (scaleBox, scaleLabel, "SCALE", "scale");
    setupKnob  (retuneSlider,   retuneLabel,   "RETUNE SPEED");
    setupKnob  (humanizeSlider, humanizeLabel, "HUMANIZE");
    setupKnob  (amountSlider,   amountLabel,   "AMOUNT");

    retuneAtt   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "retune",   retuneSlider);
    humanizeAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "humanize", humanizeSlider);
    amountAtt   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "amount",   amountSlider);

    keysLabel.setText ("NOTES   (click a key to allow or mute it)", juce::dontSendNotification);
    keysLabel.setFont (makeFont (11.0f, true));
    keysLabel.setColour (juce::Label::textColourId, kDim);
    keysLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (keysLabel);

    keys = std::make_unique<PianoKeys>();
    keys->getMask  = [this] { return proc.getAllowedMask(); };
    keys->onToggle = [this] (int pc) { toggleNote (pc); };
    addAndMakeVisible (*keys);

    setSize (520, 470);
    startTimerHz (30);
}

MonkTuneEditor::~MonkTuneEditor() = default;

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

void MonkTuneEditor::setupCombo (juce::ComboBox& box, juce::Label& label, const juce::String& text, const juce::String& paramId)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (paramId)))
        box.addItemList (choice->choices, 1);

    box.setColour (juce::ComboBox::backgroundColourId, kPanel);
    box.setColour (juce::ComboBox::textColourId, kText);
    box.setColour (juce::ComboBox::outlineColourId, kDim.withAlpha (0.4f));
    box.setColour (juce::ComboBox::arrowColourId, kAccent);
    addAndMakeVisible (box);

    label.setText (text, juce::dontSendNotification);
    label.setFont (makeFont (11.0f, true));
    label.setColour (juce::Label::textColourId, kDim);
    label.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (label);

    auto att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, paramId, box);
    if (paramId == "key") keyAtt = std::move (att); else scaleAtt = std::move (att);
}

void MonkTuneEditor::setupKnob (juce::Slider& s, juce::Label& label, const juce::String& text)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    s.setColour (juce::Slider::rotarySliderFillColourId, kAccent);
    s.setColour (juce::Slider::rotarySliderOutlineColourId, kPanel.brighter (0.2f));
    s.setColour (juce::Slider::thumbColourId, kText);
    s.setColour (juce::Slider::textBoxTextColourId, kText);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (s);

    label.setText (text, juce::dontSendNotification);
    label.setFont (makeFont (11.0f, true));
    label.setColour (juce::Label::textColourId, kDim);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (label);
}

juce::String MonkTuneEditor::noteName (float midi)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int n = (int) std::lround (midi);
    return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
}

void MonkTuneEditor::timerCallback()
{
    const float d = proc.detectedMidi.load();
    const float t = proc.targetMidi.load();
    const uint16_t m = proc.getAllowedMask();

    if (m != shownMask || t != shownTarget)
    {
        shownMask = m;
        keys->targetPc = t >= 0.0f ? (((int) std::lround (t)) % 12 + 12) % 12 : -1;
        keys->repaint();
    }

    if (d != shownDetected || t != shownTarget)
    {
        shownDetected = d;
        shownTarget = t;
        repaint (meterArea);
    }
}

void MonkTuneEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBackground);

    g.setColour (kText);
    g.setFont (makeFont (22.0f, true));
    g.drawText ("MonkTune", 20, 14, 200, 30, juce::Justification::centredLeft);

    g.setColour (kDim);
    g.setFont (makeFont (12.0f));
    g.drawText ("pitch correction", 20, 40, 200, 16, juce::Justification::centredLeft);

    // --- pitch meter
    auto area = meterArea.toFloat();
    g.setColour (kPanel);
    g.fillRoundedRectangle (area, 8.0f);

    const bool active = shownDetected >= 0.0f && shownTarget >= 0.0f;
    auto inner = area.reduced (16.0f, 10.0f);

    g.setColour (active ? kText : kDim);
    g.setFont (makeFont (26.0f, true));
    g.drawText (active ? noteName (shownTarget) : "--", inner.removeFromLeft (90.0f).toNearestInt(), juce::Justification::centredLeft);

    inner.removeFromLeft (8.0f);
    auto bar = inner.withSizeKeepingCentre (inner.getWidth(), 8.0f);
    g.setColour (kBackground);
    g.fillRoundedRectangle (bar, 4.0f);
    g.setColour (kDim);
    g.fillRect (bar.getCentreX() - 1.0f, bar.getY() - 5.0f, 2.0f, bar.getHeight() + 10.0f);

    if (active)
    {
        const float centsOff = juce::jlimit (-50.0f, 50.0f, (shownDetected - shownTarget) * 100.0f);
        const float x = bar.getCentreX() + (centsOff / 50.0f) * (bar.getWidth() * 0.5f);
        g.setColour (std::abs (centsOff) < 10.0f ? kAccent : kAmber);
        g.fillEllipse (x - 7.0f, bar.getCentreY() - 7.0f, 14.0f, 14.0f);
    }
}

void MonkTuneEditor::resized()
{
    auto r = getLocalBounds().reduced (20);
    r.removeFromTop (46);

    meterArea = r.removeFromTop (56);
    r.removeFromTop (14);

    keysLabel.setBounds (r.removeFromTop (16));
    keys->setBounds (r.removeFromTop (84));
    r.removeFromTop (14);

    auto combos = r.removeFromTop (46);
    auto left  = combos.removeFromLeft (combos.getWidth() / 2).withTrimmedRight (8);
    auto right = combos.withTrimmedLeft (8);
    keyLabel.setBounds (left.removeFromTop (16));
    keyBox.setBounds (left.reduced (0, 2));
    scaleLabel.setBounds (right.removeFromTop (16));
    scaleBox.setBounds (right.reduced (0, 2));

    r.removeFromTop (10);

    auto knobs = r;
    const int w = knobs.getWidth() / 3;
    auto k1 = knobs.removeFromLeft (w);
    auto k2 = knobs.removeFromLeft (w);
    retuneLabel.setBounds (k1.removeFromTop (16));
    retuneSlider.setBounds (k1);
    humanizeLabel.setBounds (k2.removeFromTop (16));
    humanizeSlider.setBounds (k2);
    amountLabel.setBounds (knobs.removeFromTop (16));
    amountSlider.setBounds (knobs);
}
