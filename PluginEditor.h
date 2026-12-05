#pragma once

#include "PluginProcessor.h"

// ---------------------------------------------------------------------------------------------
// Look: deep indigo background, violet / cyan / pink glow. Change colours here.
namespace monkui
{
    inline const juce::Colour bgTop    { 0xff0b0a1a };
    inline const juce::Colour bgBottom { 0xff1c1238 };
    inline const juce::Colour violet   { 0xff8b5cf6 };
    inline const juce::Colour cyan     { 0xff38d5ff };
    inline const juce::Colour pink     { 0xffff5fd2 };
    inline const juce::Colour good     { 0xff5dffb0 };
    inline const juce::Colour warn     { 0xffffc857 };

    inline constexpr const char* kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    // Works with JUCE 7 and JUCE 8
    inline juce::Font makeFont (float height, bool bold = false)
    {
       #if JUCE_MAJOR_VERSION >= 8
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
       #else
        return juce::Font (height, bold ? juce::Font::bold : juce::Font::plain);
       #endif
    }

    inline juce::String noteName (float midi)
    {
        const int n = (int) std::lround (midi);
        return juce::String (kNames[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
    }
}

// ---------------------------------------------------------------------------------------------
class MonkLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MonkLookAndFeel()
    {
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1d1840));
        setColour (juce::ComboBox::textColourId,       juce::Colours::white);
        setColour (juce::ComboBox::outlineColourId,    juce::Colour (0x44ffffff));
        setColour (juce::ComboBox::arrowColourId,      monkui::cyan);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff15122e));
        setColour (juce::PopupMenu::textColourId,       juce::Colours::white);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, monkui::violet);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        auto area  = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        auto label = area.removeFromBottom (20.0f);
        const float d = std::min (area.getWidth(), area.getHeight()) - 8.0f;
        auto kb = juce::Rectangle<float> (d, d).withCentre (area.getCentre());
        const float cx = kb.getCentreX(), cy = kb.getCentreY(), r = d * 0.5f;
        const float ang = startAngle + pos * (endAngle - startAngle);
        const bool hot = s.isMouseOverOrDragging();

        // soft halo
        g.setGradientFill (juce::ColourGradient (monkui::violet.withAlpha (hot ? 0.38f : 0.22f), cx, cy,
                                                 juce::Colours::transparentBlack, cx, cy - r * 1.4f, true));
        g.fillEllipse (kb.expanded (r * 0.4f));

        // body
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2656), cx, kb.getY(),
                                                 juce::Colour (0xff0d0a22), cx, kb.getBottom(), false));
        g.fillEllipse (kb);
        g.setColour (juce::Colour (0x30ffffff));
        g.drawEllipse (kb.reduced (0.5f), 1.0f);

        // track + value arc
        const float arcR  = r - 7.0f;
        const float thick = std::max (3.0f, d * 0.035f);
        juce::Path track, val;
        track.addCentredArc (cx, cy, arcR, arcR, 0.0f, startAngle, endAngle, true);
        val.addCentredArc   (cx, cy, arcR, arcR, 0.0f, startAngle, ang, true);

        g.setColour (juce::Colour (0x26ffffff));
        g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::FillType fill (juce::ColourGradient (monkui::cyan, kb.getX(), cy, monkui::pink, kb.getRight(), cy, false));
        fill.setOpacity (0.22f);
        g.setFillType (fill);
        g.strokePath (val, juce::PathStrokeType (thick * 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        fill.setOpacity (1.0f);
        g.setFillType (fill);
        g.strokePath (val, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // pointer dot
        const float pr = arcR - thick * 2.6f;
        g.setColour (juce::Colours::white);
        g.fillEllipse (cx + pr * std::sin (ang) - 2.5f, cy - pr * std::cos (ang) - 2.5f, 5.0f, 5.0f);

        // value + name
        g.setColour (juce::Colours::white);
        g.setFont (monkui::makeFont (d * 0.2f, true));
        g.drawFittedText (s.getTextFromValue (s.getValue()), kb.reduced (d * 0.2f).toNearestInt(),
                          juce::Justification::centred, 1);
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.setFont (monkui::makeFont (13.0f));
        g.drawText (s.getName(), label, juce::Justification::centred);
    }
};

// ---------------------------------------------------------------------------------------------
// The glowing orb: the 12-note ring shows allowed notes, the pink dot is the pitch you are
// singing, the cyan ring is the note it is being pulled to. Centre = target note + cents off.
class PitchOrb : public juce::Component, private juce::Timer
{
public:
    explicit PitchOrb (MonkTuneProcessor& p) : proc (p) { startTimerHz (60); }

    void paint (juce::Graphics& g) override
    {
        constexpr float twoPi = juce::MathConstants<float>::twoPi;
        auto b = getLocalBounds().toFloat().reduced (8.0f);
        const float d = std::min (b.getWidth(), b.getHeight());
        auto body = juce::Rectangle<float> (d, d).withCentre (b.getCentre());
        const auto c = body.getCentre();
        const float R = d * 0.5f;
        auto at = [&] (float angle, float rad) { return juce::Point<float> (c.x + rad * std::sin (angle), c.y - rad * std::cos (angle)); };
        const uint16_t mask = proc.getAllowedMask();

        // aura + glass body
        g.setGradientFill (juce::ColourGradient (monkui::violet.withAlpha (0.20f + 0.25f * presence), c.x, c.y,
                                                 juce::Colours::transparentBlack, c.x, c.y - R * 1.25f, true));
        g.fillEllipse (body.expanded (R * 0.25f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1646), c.x, c.y - R * 0.35f,
                                                 juce::Colour (0xff05040f), c.x, c.y + R, true));
        g.fillEllipse (body);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawEllipse (body.reduced (0.5f), 1.0f);

        // slowly rotating ring
        const int segs = 140;
        for (int i = 0; i < segs; ++i)
        {
            const float a = twoPi * (float) i / (float) segs;
            const float hue = 0.5f + 0.30f * (0.5f + 0.5f * std::sin (a * 2.0f + phase * 2.0f));
            const float al  = (0.30f + 0.55f * (0.5f + 0.5f * std::sin (a * 3.0f - phase * 3.0f))) * (0.55f + 0.45f * presence);
            g.setColour (juce::Colour::fromHSV (hue, 0.65f, 1.0f, al));
            g.drawLine (juce::Line<float> (at (a, R * 0.90f), at (a, R * 0.96f)), 3.0f);
        }

        // 12-note ring
        for (int pc = 0; pc < 12; ++pc)
        {
            const float a = twoPi * (float) pc / 12.0f;
            const bool on = ((mask >> pc) & 1u) != 0;
            const auto p = at (a, R * 0.76f);
            g.setColour (on ? monkui::violet.brighter (0.4f).withAlpha (0.95f) : juce::Colours::white.withAlpha (0.14f));
            g.fillEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f);
            g.setColour (juce::Colours::white.withAlpha (on ? 0.8f : 0.3f));
            g.setFont (monkui::makeFont (R * 0.07f));
            g.drawText (monkui::kNames[pc], juce::Rectangle<float> (30.0f, 16.0f).withCentre (at (a, R * 0.64f)),
                        juce::Justification::centred);
        }

        if (presence > 0.02f)
        {
            const auto tp = at (twoPi * tgtPc / 12.0f, R * 0.76f);
            g.setColour (monkui::cyan.withAlpha (presence));
            g.drawEllipse (tp.x - 9.0f, tp.y - 9.0f, 18.0f, 18.0f, 2.0f);

            const auto dp = at (twoPi * dispPc / 12.0f, R * 0.76f);
            g.setGradientFill (juce::ColourGradient (monkui::pink.withAlpha (0.8f * presence), dp.x, dp.y,
                                                     juce::Colours::transparentBlack, dp.x + 22.0f, dp.y, true));
            g.fillEllipse (dp.x - 22.0f, dp.y - 22.0f, 44.0f, 44.0f);
            g.setColour (juce::Colours::white.withAlpha (presence));
            g.fillEllipse (dp.x - 5.0f, dp.y - 5.0f, 10.0f, 10.0f);
        }

        // centre read-out
        const float cents = (shownMidi - shownTarget) * 100.0f;
        g.setColour (juce::Colours::white.withAlpha (0.25f + 0.75f * presence));
        g.setFont (monkui::makeFont (R * 0.30f, true));
        g.drawText (presence > 0.05f ? monkui::noteName (shownTarget) : juce::String ("--"),
                    juce::Rectangle<float> (R, R * 0.4f).withCentre (juce::Point<float> (c.x, c.y - R * 0.04f)),
                    juce::Justification::centred);
        if (presence > 0.05f)
        {
            g.setColour ((std::abs (cents) < 10.0f ? monkui::good : monkui::warn).withAlpha (presence));
            g.setFont (monkui::makeFont (R * 0.11f, true));
            g.drawText ((cents >= 0.0f ? "+" : "") + juce::String (juce::roundToInt (cents)) + " ct",
                        juce::Rectangle<float> (R, R * 0.2f).withCentre (juce::Point<float> (c.x, c.y + R * 0.2f)),
                        juce::Justification::centred);
        }
    }

private:
    void timerCallback() override
    {
        const float det = proc.detectedMidi.load();
        const float tgt = proc.targetMidi.load();
        const bool voiced = det >= 0.0f && tgt >= 0.0f;

        presence += 0.15f * ((voiced ? 1.0f : 0.0f) - presence);
        phase    += 0.010f + 0.04f * presence;

        if (voiced)
        {
            auto pcOf = [] (float m) { return std::fmod (std::fmod (m, 12.0f) + 12.0f, 12.0f); };
            if (! wasVoiced) { shownMidi = det; dispPc = pcOf (det); }

            float diff = pcOf (det) - dispPc;                 // shortest way round the circle
            if (diff > 6.0f)  diff -= 12.0f;
            if (diff < -6.0f) diff += 12.0f;
            dispPc = pcOf (dispPc + diff * 0.35f);
            tgtPc  = pcOf (tgt);
            shownMidi += 0.35f * (det - shownMidi);
            shownTarget = tgt;
        }
        wasVoiced = voiced;
        repaint();
    }

    MonkTuneProcessor& proc;
    bool  wasVoiced = false;
    float presence = 0.0f, phase = 0.0f, dispPc = 0.0f, tgtPc = 0.0f, shownMidi = 60.0f, shownTarget = 60.0f;
};

// ---------------------------------------------------------------------------------------------
// Two-octave keyboard. Lit keys are allowed notes. Click a key to allow / mute that note.
class NoteKeyboard : public juce::Component, private juce::Timer
{
public:
    std::function<void (int)> onToggle;

    explicit NoteKeyboard (MonkTuneProcessor& p) : proc (p) { startTimerHz (30); }

    void paint (juce::Graphics& g) override
    {
        const uint16_t mask = proc.getAllowedMask();
        const float t = proc.targetMidi.load();
        const int target = t >= 0.0f ? (((int) std::lround (t)) % 12 + 12) % 12 : -1;

        for (int k = 0; k < 14; ++k)
            drawKey (g, whiteRect (k), whitePc[k % 7], false, mask, target, monkui::kNames[whitePc[k % 7]]);
        for (int o = 0; o < 2; ++o)
            for (int k = 0; k < 5; ++k)
                drawKey (g, blackRect (o, k), blackPc[k], true, mask, target, nullptr);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int pc = pcAt (e.position);
        if (pc >= 0 && onToggle) onToggle (pc);
    }

private:
    static constexpr int whitePc[7]    = { 0, 2, 4, 5, 7, 9, 11 };
    static constexpr int blackPc[5]    = { 1, 3, 6, 8, 10 };
    static constexpr int blackAfter[5] = { 0, 1, 3, 4, 5 };

    void timerCallback() override { repaint(); }

    juce::Rectangle<float> whiteRect (int i) const
    {
        const float w = (float) getWidth() / 14.0f;
        return { w * (float) i + 1.0f, 0.0f, w - 2.0f, (float) getHeight() };
    }

    juce::Rectangle<float> blackRect (int octave, int k) const
    {
        const float w = (float) getWidth() / 14.0f, bw = w * 0.62f;
        return { w * (float) (octave * 7 + blackAfter[k] + 1) - bw * 0.5f, 0.0f, bw, (float) getHeight() * 0.62f };
    }

    int pcAt (juce::Point<float> p) const
    {
        for (int o = 0; o < 2; ++o)
            for (int k = 0; k < 5; ++k)
                if (blackRect (o, k).contains (p)) return blackPc[k];
        for (int k = 0; k < 14; ++k)
            if (whiteRect (k).contains (p)) return whitePc[k % 7];
        return -1;
    }

    void drawKey (juce::Graphics& g, juce::Rectangle<float> r, int pc, bool black, uint16_t mask, int target, const char* label)
    {
        const bool on = ((mask >> pc) & 1u) != 0;
        juce::Colour top, bottom;
        if (on) { top = black ? juce::Colour (0xff5b36d6) : juce::Colour (0xff9a7bff); bottom = black ? juce::Colour (0xff2c1a78) : juce::Colour (0xff5b3fd6); }
        else    { top = black ? juce::Colour (0xff14112c) : juce::Colour (0xff2b2850); bottom = black ? juce::Colour (0xff08070f) : juce::Colour (0xff181532); }

        g.setGradientFill (juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 5.0f);

        if (pc == target)
        {
            g.setColour (monkui::cyan.withAlpha (0.30f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (monkui::cyan);
            g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 2.0f);
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        }

        if (label != nullptr)
        {
            g.setColour (juce::Colours::white.withAlpha (on ? 0.9f : 0.35f));
            g.setFont (monkui::makeFont (13.0f, true));
            g.drawText (label, r.withTrimmedTop (r.getHeight() - 26.0f), juce::Justification::centred);
        }
    }

    MonkTuneProcessor& proc;
};

// ---------------------------------------------------------------------------------------------
class MonkTuneEditor : public juce::AudioProcessorEditor
{
public:
    explicit MonkTuneEditor (MonkTuneProcessor&);
    ~MonkTuneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void toggleNote (int pitchClass);
    void setupKnob (juce::Slider&, const juce::String& name);
    void setupCombo (juce::ComboBox&, const juce::String& paramId);

    MonkTuneProcessor& proc;
    MonkLookAndFeel laf;                     // declared before the components that use it

    PitchOrb orb;
    NoteKeyboard keyboard;
    juce::ComboBox keyBox, scaleBox;
    juce::Slider retuneSlider, humanizeSlider, amountSlider;
    juce::Rectangle<int> knobPanel, keyLabelArea, scaleLabelArea, hintArea;

    // attachments must be declared after the components they control
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   retuneAtt, humanizeAtt, amountAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonkTuneEditor)
};
