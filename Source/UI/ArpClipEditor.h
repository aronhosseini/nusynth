#pragma once
// ARP / CLIP editor overlay: the arpeggiator editor (pattern, transpose, playback, retrigger, velocity, 12 slots) and the clip editor
// (piano roll, clip settings, record, 12 clips). Opened from the PLAY panel; the ARP | CLIP switch chooses what the keys trigger.
#include "Widgets.h"
#include "OscWidgets.h"
#include "Displays.h"
#include "PluginProcessor.h"

namespace nusynth::ui
{
// ------------------------------------------------------------------ small helpers
struct SectionBox : juce::Component
{
    explicit SectionBox (const juce::String& t) : title (t) {}
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (colours::outline.withAlpha (0.6f));
        g.drawLine (b.getX() + 4.0f, 11.0f, b.getX() + 24.0f, 11.0f);
        g.drawLine (b.getRight() - 24.0f, 11.0f, b.getRight() - 4.0f, 11.0f);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (title, getLocalBounds().removeFromTop (22), juce::Justification::centred);
    }
    juce::Rectangle<int> inner() const { return getLocalBounds().withTrimmedTop (24).reduced (6, 2); }
    juce::String title;
};

/** Knob over a choice parameter (RATE). */
struct ChoiceKnob final : juce::Component
{
    ChoiceKnob (APVTS& a, const juce::String& id, const juce::String& text) : param (P (a, id)), caption (text)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setScrollWheelEnabled (false);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        attach = std::make_unique<juce::SliderParameterAttachment> (*param, slider, nullptr);
        addAndMakeVisible (slider);
        slider.onValueChange = [this] { repaint(); };
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (28).reduced (2)); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::accent);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (param->getCurrentValueAsText(), getLocalBounds().removeFromBottom (28).removeFromTop (14), juce::Justification::centred);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText (caption, getLocalBounds().removeFromBottom (14), juce::Justification::centred);
    }
    juce::RangedAudioParameter* param;
    juce::String caption;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attach;
};

/** Pattern selector with the menu order of the Serum screenshot (Pattern, Up, Down, Up/Down, ...). */
struct PatternPicker final : juce::Component, juce::SettableTooltipClient
{
    PatternPicker (APVTS& a, const juce::String& id, const juce::String& text = {}) : apvts (a), paramId (id), caption (text)
    {
        param = P (a, id);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (param)) names = c->choices;
        attach = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v) { value = (int) std::round (v); repaint(); }, nullptr);
        attach->sendInitialUpdate();
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Click: choose the pattern. Arrows: previous / next");
    }

    struct Entry { const char* label; int index; };
    static const std::vector<Entry>& order()
    {
        static const std::vector<Entry> o = { { "Pattern", 17 }, { "Up", 0 }, { "Down", 1 }, { "Up/Down", 2 }, { "Down/Up", 3 }, { "Up+Down", 18 }, { "Down+Up", 19 },
                                              { "Thumb Up", 10 }, { "Thumb UD", 20 }, { "Pinky Up", 9 }, { "Pinky UD", 21 }, { "Converge", 7 }, { "Diverge", 8 },
                                              { "Con+Diverge", 22 }, { "Played", 5 }, { "Chord", 6 }, { "Random", 4 }, { "Rand No Dup", 23 }, { "Rand Drift", 24 }, { "Rand Once", 25 } };
        return o;
    }
    static juce::String labelOf (int index, const juce::StringArray& names)
    {
        for (const auto& e : order()) if (e.index == index) return e.label;
        return index >= 0 && index < names.size() ? names[index] : juce::String();
    }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        int x = 8;
        if (caption.isNotEmpty()) { g.drawText (caption, 8, 0, 44, getHeight(), juce::Justification::centredLeft); x = 52; }
        g.setColour (colours::accent);
        g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
        g.drawText (labelOf (value, names), x, 0, getWidth() - x - 40, getHeight(), juce::Justification::centred);
        g.setColour (colours::textDim);
        g.drawText ("<", getWidth() - 38, 0, 18, getHeight(), juce::Justification::centred);
        g.drawText (">", getWidth() - 20, 0, 18, getHeight(), juce::Justification::centred);
    }
    void set (int idx) { attach->setValueAsCompleteGesture ((float) idx); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.x > getWidth() - 40)
        {
            const auto& o = order();
            int pos = 0;
            for (size_t i = 0; i < o.size(); ++i) if (o[i].index == value) pos = (int) i;
            pos = (pos + (e.x > getWidth() - 20 ? 1 : -1) + (int) o.size()) % (int) o.size();
            set (o[(size_t) pos].index);
            return;
        }
        juce::PopupMenu m;
        for (const auto& en : order()) m.addItem (en.index + 1, en.label, true, en.index == value);
        juce::PopupMenu more;
        for (int i : { 11, 12, 13, 14, 15, 16 }) more.addItem (i + 1, names[i], true, i == value);
        m.addSeparator();
        m.addSubMenu ("More", more);
        juce::Component::SafePointer<PatternPicker> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r) { if (safe != nullptr && r > 0) safe->set (r - 1); });
    }
    APVTS& apvts;
    juce::String paramId, caption;
    juce::RangedAudioParameter* param = nullptr;
    juce::StringArray names;
    std::unique_ptr<juce::ParameterAttachment> attach;
    int value = 0;
};

/** Text toggle over a bool parameter (flat look). */
struct FlatToggle final : juce::TextButton
{
    FlatToggle (APVTS& a, const juce::String& id, const juce::String& text)
    {
        setButtonText (text);
        setClickingTogglesState (true);
        attach = std::make_unique<juce::ButtonParameterAttachment> (*P (a, id), *this, nullptr);
    }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        const bool on = getToggleState();
        g.setColour (on ? colours::accentDim : (over ? colours::panelDark.brighter (0.1f) : colours::panelDark));
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (on ? colours::accent : colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (on ? juce::Colours::white : colours::textDim);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
    }
    std::unique_ptr<juce::ButtonParameterAttachment> attach;
};

/** Chord type of the selected chord-memory slot: shows its name, the menu (grouped bank) changes the slot. */
struct ChordTypeButton final : juce::TextButton, private juce::Timer
{
    explicit ChordTypeButton (NuSynthAudioProcessor& p) : proc (p)
    {
        setTooltip ("Chord of the selected slot - click for the chord bank (triads, 6, 7, 9, 11, 13, jazz, open voicings)");
        startTimerHz (8);
        refresh();
    }
    ~ChordTypeButton() override { stopTimer(); }
    int slot() const { return juce::jlimit (0, 15, (int) getParamReal (proc.apvts, "chord_slot") - 1); }
    juce::String currentName() const
    {
        const auto m = proc.getChord().mask[(size_t) slot()].load();
        for (const auto& c : chordBank()) if (chordMask (c.iv) == m) return c.name;
        return "Custom";
    }
    void refresh() { const auto n = currentName(); if (getButtonText() != n) setButtonText (n); }
    void timerCallback() override { refresh(); }
    void clicked() override
    {
        juce::PopupMenu root;
        juce::StringArray groups;
        const auto& bank = chordBank();
        for (const auto& c : bank) groups.addIfNotAlreadyThere (c.group);
        const auto cur = proc.getChord().mask[(size_t) slot()].load();
        for (const auto& gname : groups)
        {
            juce::PopupMenu sub;
            bool ticked = false;
            for (int i = 0; i < (int) bank.size(); ++i)
                if (juce::String (bank[(size_t) i].group) == gname)
                {
                    const bool on = chordMask (bank[(size_t) i].iv) == cur;
                    ticked = ticked || on;
                    sub.addItem (i + 1, bank[(size_t) i].name, true, on);
                }
            root.addSubMenu (gname, sub, true, nullptr, ticked);
        }
        juce::Component::SafePointer<ChordTypeButton> safe (this);
        root.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            const auto& c = chordBank()[(size_t) (r - 1)];
            safe->proc.getChord().mask[(size_t) safe->slot()].store (chordMask (c.iv));
            safe->proc.getChord().inv[(size_t) safe->slot()].store (0);
            safe->proc.getArpChordSync().commitChord();
            safe->refresh();
        });
    }
    NuSynthAudioProcessor& proc;
};

/** INV < n > of the selected chord slot. */
struct ChordInvBar final : juce::Component, juce::SettableTooltipClient
{
    explicit ChordInvBar (NuSynthAudioProcessor& p) : proc (p) { setTooltip ("Inversion of the chord: the lowest notes move up an octave"); }
    int slot() const { return juce::jlimit (0, 15, (int) getParamReal (proc.apvts, "chord_slot") - 1); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("<", 4, 0, 16, getHeight(), juce::Justification::centred);
        g.drawText (">", getWidth() - 20, 0, 16, getHeight(), juce::Justification::centred);
        g.setColour (colours::accent);
        g.drawText ("INV " + juce::String (proc.getChord().inv[(size_t) slot()].load()), getLocalBounds().reduced (20, 0), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        auto& v = proc.getChord().inv[(size_t) slot()];
        const int d = e.x < getWidth() / 2 ? -1 : 1;
        v.store (juce::jlimit (0, 6, v.load() + d));
        proc.getArpChordSync().commitChord();
        repaint();
    }
    NuSynthAudioProcessor& proc;
};

/** ON switch of the selected mode: ARP -> arpeggiator on, CLIP -> clip player on, CHORD -> chord memory on. */
struct ModeOnButton final : juce::TextButton, private juce::Timer
{
    explicit ModeOnButton (APVTS& a) : apvts (a)
    {
        setButtonText ("ON");
        setClickingTogglesState (false);
        setTooltip ("Switches the selected mode on / off: ARP (arpeggiator), CLIP (clip player) or CHORD (chord memory)");
        startTimerHz (10);
        refresh();
    }
    ~ModeOnButton() override { stopTimer(); }
    juce::String currentId() const
    {
        const int m = (int) getParamReal (apvts, "arp_mode");
        return m == 1 ? juce::String ("clip_on") : (m == 2 ? juce::String ("chord_on") : juce::String (ids::arpOn));
    }
    void refresh() { const bool on = getParamReal (apvts, currentId()) > 0.5f; if (getToggleState() != on) setToggleState (on, juce::dontSendNotification); }
    void clicked() override { setParamReal (apvts, currentId(), getParamReal (apvts, currentId()) > 0.5f ? 0.0f : 1.0f); refresh(); }
    void timerCallback() override { refresh(); }
    APVTS& apvts;
};

// ------------------------------------------------------------------ ARP slots (12 stored setups of the arpeggiator)
struct ArpSlots
{
    static const std::vector<juce::String>& ids()
    {
        static const std::vector<juce::String> v = { "arp_pattern", "arp_rate", "arp_octaves", "arp_gate", "arp_swing", "arp_transpose", "arp_shift", "arp_range", "arp_offset", "arp_repeats",
                                                     "arp_chance", "arp_trip", "arp_dot", "arp_velRetrig", "arp_velDecay", "arp_velTarget", "arp_retrigRate", "arp_retrigNote", "arp_retrigFirst", "arp_retrigLaunch" };
        return v;
    }
    static juce::String prop (int slot) { return "arpSlot" + juce::String (slot); }
    static int current (APVTS& a) { return juce::jlimit (0, 11, (int) a.state.getProperty ("arpSlotCur", 0)); }

    static juce::String snapshot (APVTS& a)
    {
        juce::String s;
        for (const auto& id : ids()) s << id << "=" << juce::String (getParamReal (a, id), 3) << ";";
        return s;
    }
    static void apply (APVTS& a, const juce::String& text)
    {
        for (const auto& item : juce::StringArray::fromTokens (text, ";", ""))
            if (item.contains ("=")) setParamReal (a, item.upToFirstOccurrenceOf ("=", false, false), item.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    }
    static void select (APVTS& a, int slot)
    {
        const int cur = current (a);
        if (cur == slot) return;
        a.state.setProperty (prop (cur), snapshot (a), nullptr);
        const auto stored = a.state.getProperty (prop (slot)).toString();
        a.state.setProperty ("arpSlotCur", slot, nullptr);
        if (stored.isNotEmpty()) apply (a, stored);
    }
    static juce::String labelOf (APVTS& a, int slot)
    {
        const auto text = slot == current (a) ? snapshot (a) : a.state.getProperty (prop (slot)).toString();
        if (text.isEmpty()) return "Up\n1/16";
        float pat = 0.0f, rate = 4.0f;
        for (const auto& item : juce::StringArray::fromTokens (text, ";", ""))
        {
            if (item.startsWith ("arp_pattern=")) pat = item.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
            if (item.startsWith ("arp_rate=")) rate = item.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        }
        static const char* rates[9] = { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T" };
        return PatternPicker::labelOf ((int) pat, {}) + "\n" + rates[juce::jlimit (0, 8, (int) rate)];
    }
};

struct SlotStrip final : juce::Component
{
    SlotStrip (APVTS& a, std::function<juce::String (int)> label, std::function<int()> current, std::function<void (int)> pick, std::function<bool (int)> hasPlay = {},
               std::function<void (int)> playClicked = {}, std::function<bool (int)> playing = {})
        : apvts (a), labelOf (std::move (label)), currentOf (std::move (current)), onPick (std::move (pick)), hasPlayBtn (std::move (hasPlay)),
          onPlay (std::move (playClicked)), isPlaying (std::move (playing)) {}

    juce::Rectangle<int> cell (int i) const { return { i * getWidth() / 12, 0, getWidth() / 12, getHeight() }; }
    void paint (juce::Graphics& g) override
    {
        const int cur = currentOf();
        for (int i = 0; i < 12; ++i)
        {
            auto c = cell (i).reduced (1);
            g.setColour (i == cur ? colours::accentDim : colours::panelDark);
            g.fillRect (c);
            g.setColour (i == cur ? colours::accent : colours::outline);
            g.drawRect (c, 1);
            g.setColour (colours::textDim);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (juce::String (i + 1), c.removeFromTop (16).withTrimmedLeft (6), juce::Justification::centredLeft);
            if (hasPlayBtn)
            {
                auto pr = c.removeFromBottom (20);
                const bool pl = isPlaying && isPlaying (i);
                g.setColour (pl ? colours::accent : colours::textDim);
                juce::Path tri;
                const auto cx = (float) pr.getCentreX(), cy = (float) pr.getCentreY();
                tri.addTriangle (cx - 4.0f, cy - 5.0f, cx - 4.0f, cy + 5.0f, cx + 6.0f, cy);
                g.fillPath (tri);
            }
            g.setColour (i == cur ? juce::Colours::white : colours::text);
            g.setFont (juce::FontOptions (11.0f));
            g.drawFittedText (labelOf (i), c, juce::Justification::centred, 2);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 12; ++i)
            if (cell (i).contains (e.getPosition()))
            {
                if (hasPlayBtn && onPlay && e.y > getHeight() - 22) onPlay (i); else onPick (i);
                repaint();
            }
    }
    APVTS& apvts;
    std::function<juce::String (int)> labelOf;
    std::function<int()> currentOf;
    std::function<void (int)> onPick;
    std::function<bool (int)> hasPlayBtn;
    std::function<void (int)> onPlay;
    std::function<bool (int)> isPlaying;
};

// ------------------------------------------------------------------ step grid of the arp (velocity bars, mute, loop markers, tools)
struct ArpStepEditor final : juce::Component, private juce::Timer
{
    explicit ArpStepEditor (NuSynthAudioProcessor& p) : proc (p), steps (p.getArpSteps()), sync (p.getArpChordSync())
    {
        static const char* names[6] = { "DRAW", "SELECT", "RAND", "COPY", "PASTE", "CLEAR" };
        for (int i = 0; i < 6; ++i)
        {
            auto& b = tools[(size_t) i];
            b.setButtonText (names[i]);
            if (i < 2) { b.setClickingTogglesState (true); b.setRadioGroupId (4711); }
            addAndMakeVisible (b);
        }
        tools[0].setToggleState (true, juce::dontSendNotification);
        tools[0].setTooltip ("Draw: click or drag in the bars to set the velocity of the steps");
        tools[1].setTooltip ("Select: drag over steps to select them (for RAND, COPY, PASTE)");
        tools[2].setTooltip ("Random velocities for the selected steps (or the whole loop)");
        tools[3].onClick = [this] { copySel(); };
        tools[4].onClick = [this] { pasteSel(); };
        tools[5].onClick = [this] { clearAll(); };
        tools[2].onClick = [this] { randomise(); };
        tools[0].onClick = [this] { tool = 0; };
        tools[1].onClick = [this] { tool = 1; };
        startTimerHz (20);
    }
    ~ArpStepEditor() override { stopTimer(); }

    static constexpr int N = ArpSteps::kMax;
    float stepW() const { return (float) getWidth() / (float) N; }
    juce::Rectangle<int> flagArea() const { return { 0, 28, getWidth(), 14 }; }
    juce::Rectangle<int> barArea() const { return { 0, 44, getWidth(), std::max (20, getHeight() - 44 - 22) }; }
    juce::Rectangle<int> muteArea() const { return { 0, getHeight() - 20, getWidth(), 18 }; }
    int stepAt (float x) const { return juce::jlimit (0, N - 1, (int) (x / stepW())); }

    void resized() override
    {
        auto r = getLocalBounds().removeFromTop (26);
        for (int i = 5; i >= 0; --i) tools[(size_t) i].setBounds (r.removeFromRight (i < 2 ? 56 : 50).reduced (1, 0));
    }

    void timerCallback() override
    {
        const int cur = steps.current.load(), rev = sync.revisionNow();
        if (cur != lastCur || rev != lastRev) { lastCur = cur; lastRev = rev; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const auto bars = barArea();
        const int ls = steps.loopStart.load(), le = steps.loopEnd.load();
        g.setColour (colours::panelDark.darker (0.5f));
        g.fillRect (getLocalBounds().withTrimmedTop (28));
        for (int i = 0; i < N; ++i)
        {
            const float x = (float) i * stepW();
            const bool inLoop = i >= ls && i <= le;
            const int v = steps.vel[(size_t) i].load();
            const bool muted = steps.mute[(size_t) i].load();
            const float h = (float) bars.getHeight() * (float) v / 127.0f;
            if (selA >= 0 && i >= std::min (selA, selB) && i <= std::max (selA, selB)) { g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (x, (float) bars.getY(), stepW(), (float) bars.getHeight()); }
            auto col = muted ? juce::Colour (0xff3a4650) : (inLoop ? colours::accent : colours::accent.withAlpha (0.28f));
            g.setColour (col);
            g.fillRect (x + 2.0f, (float) bars.getBottom() - h, stepW() - 4.0f, h);
            if (i == lastCur && inLoop)
            {
                g.setColour (juce::Colours::white);
                g.drawRect (x + 1.0f, (float) bars.getBottom() - h, stepW() - 2.0f, h, 2.0f);
            }
            g.setColour (colours::textDim.withAlpha (0.8f));
            g.setFont (juce::FontOptions (9.0f));
            if (i % 4 == 0) g.drawText (juce::String (i + 1), (int) x + 2, bars.getY() + 1, 24, 10, juce::Justification::centredLeft);
            // mute button of the step
            auto mb = juce::Rectangle<float> (x + 3.0f, (float) muteArea().getY() + 2.0f, stepW() - 6.0f, 14.0f);
            g.setColour (muted ? juce::Colour (0xff3a4650) : (inLoop ? colours::accentDim : colours::accentDim.withAlpha (0.4f)));
            g.fillRoundedRectangle (mb, 3.0f);
            g.setColour (muted ? colours::textDim : colours::accent);
            g.drawRoundedRectangle (mb, 3.0f, 1.0f);
        }
        // loop markers
        const auto fa = flagArea();
        g.setColour (colours::panelDark);
        g.fillRect (fa);
        g.setColour (colours::accent);
        juce::Path f1, f2;
        const float x1 = (float) ls * stepW(), x2 = (float) (le + 1) * stepW();
        f1.addTriangle (x1, (float) fa.getY(), x1 + 9.0f, (float) fa.getY() + 7.0f, x1, (float) fa.getBottom());
        f2.addTriangle (x2, (float) fa.getY(), x2 - 9.0f, (float) fa.getY() + 7.0f, x2, (float) fa.getBottom());
        g.fillPath (f1); g.fillPath (f2);
        g.drawVerticalLine ((int) x1, (float) fa.getBottom(), (float) muteArea().getY());
        g.drawVerticalLine ((int) x2 - 1, (float) fa.getBottom(), (float) muteArea().getY());
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("STEPS", 4, 28, 60, 14, juce::Justification::centredLeft);
    }

    void setVel (juce::Point<float> p)
    {
        const auto bars = barArea();
        const int i = stepAt (p.x);
        const int v = juce::jlimit (1, 127, (int) std::round ((float) (bars.getBottom() - p.y) / (float) bars.getHeight() * 127.0f));
        steps.vel[(size_t) i].store (v);
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        mode = None;
        const auto p = e.position;
        if (flagArea().toFloat().expanded (0.0f, 4.0f).contains (p))
        {
            const float a = std::abs (p.x - (float) steps.loopStart.load() * stepW()), b = std::abs (p.x - (float) (steps.loopEnd.load() + 1) * stepW());
            mode = a <= b ? LoopStart : LoopEnd;
            dragFlag (p);
            return;
        }
        if (muteArea().toFloat().contains (p))
        {
            const int i = stepAt (p.x);
            steps.mute[(size_t) i].store (! steps.mute[(size_t) i].load());
            sync.commitSteps(); repaint();
            return;
        }
        if (barArea().toFloat().contains (p))
        {
            if (e.mods.isPopupMenu()) { const int i = stepAt (p.x); steps.mute[(size_t) i].store (! steps.mute[(size_t) i].load()); sync.commitSteps(); repaint(); return; }
            if (tool == 0) { mode = Draw; setVel (p); }
            else { mode = Select; selA = selB = stepAt (p.x); repaint(); }
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto p = e.position;
        if (mode == Draw) setVel (p);
        else if (mode == Select) { selB = stepAt (p.x); repaint(); }
        else if (mode == LoopStart || mode == LoopEnd) dragFlag (p);
    }
    void mouseUp (const juce::MouseEvent&) override { if (mode != None && mode != Select) sync.commitSteps(); mode = None; }

    void dragFlag (juce::Point<float> p)
    {
        if (mode == LoopStart) steps.loopStart.store (juce::jlimit (0, steps.loopEnd.load(), (int) std::round (p.x / stepW())));
        else                   steps.loopEnd.store (juce::jlimit (steps.loopStart.load(), N - 1, (int) std::round (p.x / stepW()) - 1));
        repaint();
    }

    std::pair<int, int> range() const
    {
        if (selA >= 0) return { std::min (selA, selB), std::max (selA, selB) };
        return { steps.loopStart.load(), steps.loopEnd.load() };
    }
    void randomise()
    {
        juce::Random r;
        const auto rg = range();
        for (int i = rg.first; i <= rg.second; ++i) steps.vel[(size_t) i].store (juce::jlimit (1, 127, 50 + r.nextInt (78)));
        sync.commitSteps(); repaint();
    }
    void copySel()
    {
        clip.clear();
        const auto rg = range();
        for (int i = rg.first; i <= rg.second; ++i) clip.push_back ({ steps.vel[(size_t) i].load(), steps.mute[(size_t) i].load() });
    }
    void pasteSel()
    {
        const int start = selA >= 0 ? std::min (selA, selB) : steps.loopStart.load();
        for (size_t k = 0; k < clip.size() && start + (int) k < N; ++k)
        {
            steps.vel[(size_t) start + k].store (clip[k].first);
            steps.mute[(size_t) start + k].store (clip[k].second);
        }
        sync.commitSteps(); repaint();
    }
    void clearAll()
    {
        const auto ls = steps.loopStart.load(), le = steps.loopEnd.load();
        steps.clear();
        steps.loopStart.store (ls); steps.loopEnd.store (le);
        selA = selB = -1;
        sync.commitSteps(); repaint();
    }

    enum Mode { None, Draw, Select, LoopStart, LoopEnd };
    NuSynthAudioProcessor& proc;
    ArpSteps& steps;
    ArpChordSync& sync;
    juce::TextButton tools[6];
    Mode mode = None;
    int tool = 0, selA = -1, selB = -1, lastCur = -2, lastRev = -1;
    std::vector<std::pair<int, bool>> clip;
};

// ------------------------------------------------------------------ chord memory (16 slots, chord bank, inversion, keys)
struct ChordKeys final : juce::Component, juce::SettableTooltipClient
{
    explicit ChordKeys (NuSynthAudioProcessor& p) : proc (p)
    {
        setTooltip ("Click keys to add or remove notes of the chord (the lowest C is the key you press)");
    }
    int slot() const { return juce::jlimit (0, 15, (int) getParamReal (proc.apvts, "chord_slot") - 1); }
    static bool black (int k) { const int m = k % 12; return m == 1 || m == 3 || m == 6 || m == 8 || m == 10; }
    static constexpr int kKeys = 36;

    juce::Rectangle<float> keyRect (int k) const
    {
        int whites = 0;
        for (int i = 0; i < k; ++i) if (! black (i)) ++whites;
        const float ww = (float) getWidth() / 21.0f;
        if (! black (k)) return { (float) whites * ww, 0.0f, ww, (float) getHeight() };
        return { (float) whites * ww - ww * 0.3f, 0.0f, ww * 0.6f, (float) getHeight() * 0.62f };
    }
    int keyAt (juce::Point<float> p) const
    {
        for (int k = 0; k < kKeys; ++k) if (black (k) && keyRect (k).contains (p)) return k;
        for (int k = 0; k < kKeys; ++k) if (! black (k) && keyRect (k).contains (p)) return k;
        return -1;
    }
    void paint (juce::Graphics& g) override
    {
        const auto mask = proc.getChord().mask[(size_t) slot()].load();
        const auto notes = proc.getChord().notesOf (slot());
        auto lit = [&] (int k) { for (int n : notes) if (n == k) return true; return false; };
        (void) mask;
        for (int k = 0; k < kKeys; ++k) if (! black (k))
        {
            auto r = keyRect (k);
            g.setColour (lit (k) ? colours::accent : juce::Colour (0xffe8edf2));
            g.fillRect (r.reduced (0.5f));
            g.setColour (juce::Colour (0xff33414d));
            g.drawRect (r, 1.0f);
            if (k % 12 == 0) { g.setColour (juce::Colours::black.withAlpha (0.7f)); g.setFont (juce::FontOptions (9.0f)); g.drawText ("C", r.toNearestInt().removeFromBottom (12), juce::Justification::centred); }
        }
        for (int k = 0; k < kKeys; ++k) if (black (k))
        {
            auto r = keyRect (k);
            g.setColour (lit (k) ? colours::accentDim : juce::Colour (0xff151c23));
            g.fillRect (r);
            g.setColour (lit (k) ? colours::accent : juce::Colour (0xff33414d));
            g.drawRect (r, 1.0f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int k = keyAt (e.position);
        if (k < 0) return;
        auto& m = proc.getChord().mask[(size_t) slot()];
        m.store (m.load() ^ ((std::uint64_t) 1 << k));
        proc.getChord().inv[(size_t) slot()].store (0);
        proc.getArpChordSync().commitChord();
        repaint();
        if (auto* p = getParentComponent()) p->repaint();
    }
    NuSynthAudioProcessor& proc;
};

struct ChordMemoryPanel final : juce::Component, private juce::Timer
{
    explicit ChordMemoryPanel (NuSynthAudioProcessor& p) : proc (p), onBtn (p.apvts, "chord_on", "ON"), keys (p)
    {
        addAndMakeVisible (onBtn);
        addAndMakeVisible (keys);
        for (auto* b : { &typeBtn, &invDown, &invUp })
        {
            addAndMakeVisible (*b);
        }
        invDown.setButtonText ("<");
        invUp.setButtonText (">");
        typeBtn.onClick = [this] { chordMenu(); };
        invDown.onClick = [this] { shiftInv (-1); };
        invUp.onClick = [this] { shiftInv (1); };
        onBtn.setTooltip ("Chord memory on / off: every key you press plays the chord of the selected slot");
        startTimerHz (10);
    }
    ~ChordMemoryPanel() override { stopTimer(); }

    int slot() const { return juce::jlimit (0, 15, (int) getParamReal (proc.apvts, "chord_slot") - 1); }

    juce::String currentName() const
    {
        const auto m = proc.getChord().mask[(size_t) slot()].load();
        for (const auto& c : chordBank()) if (chordMask (c.iv) == m) return c.name;
        return "Custom";
    }

    void timerCallback() override
    {
        const auto n = currentName() + juce::String (slot()) + juce::String ((int) proc.getChord().inv[(size_t) slot()].load());
        if (n != lastName) { lastName = n; typeBtn.setButtonText (currentName()); repaint(); keys.repaint(); }
    }

    void shiftInv (int d)
    {
        auto& v = proc.getChord().inv[(size_t) slot()];
        v.store (juce::jlimit (0, 6, v.load() + d));
        proc.getArpChordSync().commitChord();
        keys.repaint(); repaint();
    }

    void chordMenu()
    {
        juce::PopupMenu root;
        juce::StringArray groups;
        const auto& bank = chordBank();
        for (const auto& c : bank) groups.addIfNotAlreadyThere (c.group);
        const auto curMask = proc.getChord().mask[(size_t) slot()].load();
        for (const auto& gname : groups)
        {
            juce::PopupMenu sub;
            bool ticked = false;
            for (int i = 0; i < (int) bank.size(); ++i)
                if (juce::String (bank[(size_t) i].group) == gname)
                {
                    const bool on = chordMask (bank[(size_t) i].iv) == curMask;
                    ticked = ticked || on;
                    sub.addItem (i + 1, bank[(size_t) i].name, true, on);
                }
            root.addSubMenu (gname, sub, true, nullptr, ticked);
        }
        juce::Component::SafePointer<ChordMemoryPanel> safe (this);
        root.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&typeBtn), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            const auto& c = chordBank()[(size_t) (r - 1)];
            safe->proc.getChord().mask[(size_t) safe->slot()].store (chordMask (c.iv));
            safe->proc.getChord().inv[(size_t) safe->slot()].store (0);
            safe->proc.getArpChordSync().commitChord();
            safe->keys.repaint(); safe->repaint();
        });
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 4);
        auto head = r.removeFromTop (24);
        onBtn.setBounds (head.removeFromRight (46).reduced (1));
        head.removeFromRight (6);
        invUp.setBounds (head.removeFromRight (26).reduced (1));
        invDown.setBounds (head.removeFromRight (26).reduced (1));
        head.removeFromRight (30);
        typeBtn.setBounds (head.removeFromRight (230).reduced (1));
        slotArea = r.removeFromTop (26);
        r.removeFromTop (4);
        keys.setBounds (r);
    }

    juce::Rectangle<int> slotCell (int i) const { return { slotArea.getX() + i * slotArea.getWidth() / 16, slotArea.getY(), slotArea.getWidth() / 16, slotArea.getHeight() }; }

    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::panelDark.darker (0.3f));
        g.fillRect (getLocalBounds());
        g.setColour (colours::outline);
        g.drawRect (getLocalBounds(), 1);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("CHORD MEMORY", 10, 4, 160, 24, juce::Justification::centredLeft);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("INV " + juce::String (proc.getChord().inv[(size_t) slot()].load()), invDown.getRight() - 94, 4, 60, 24, juce::Justification::centredRight);
        for (int i = 0; i < 16; ++i)
        {
            auto c = slotCell (i).reduced (1);
            const bool sel = i == slot();
            g.setColour (sel ? colours::accent : colours::panelDark);
            g.fillRoundedRectangle (c.toFloat(), 3.0f);
            g.setColour (sel ? colours::accent : colours::outline);
            g.drawRoundedRectangle (c.toFloat(), 3.0f, 1.0f);
            g.setColour (sel ? juce::Colours::black : colours::text);
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (juce::String (i + 1), c, juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 16; ++i)
            if (slotCell (i).contains (e.getPosition())) { setParamReal (proc.apvts, "chord_slot", (float) (i + 1)); keys.repaint(); repaint(); return; }
    }

    NuSynthAudioProcessor& proc;
    FlatToggle onBtn;
    ChordKeys keys;
    juce::TextButton typeBtn, invDown, invUp;
    juce::Rectangle<int> slotArea;
    juce::String lastName;
};

// ------------------------------------------------------------------ presets of the three editors (10 factory presets each + your own)
struct EditorPresets
{
    enum Kind { Arp = 0, Clip = 1, Chord = 2 };
    struct Preset { juce::String name, data; bool factory = false; };

    static const char* kindName (int k) { return k == 0 ? "Arp" : (k == 1 ? "Clip" : "Chord"); }
    static juce::File folder (int k)
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Aron H").getChildFile ("NuSynth").getChildFile ("Presets").getChildFile ("Editor").getChildFile (kindName (k));
    }

    // ---------------------------------------------------------------- snapshot / apply
    static const std::vector<juce::String>& clipIds()
    {
        static const std::vector<juce::String> v = { "clip_trans", "clip_mode", "clip_rate", "clip_launchQ", "clip_kbSpan", "clip_retrig", "clip_veloTrig", "clip_noteGate", "clip_mono" };
        return v;
    }

    static juce::String snapshot (int k, NuSynthAudioProcessor& p)
    {
        auto& a = p.apvts;
        if (k == Arp) return ArpSlots::snapshot (a) + "\n@steps " + juce::String (p.getArpSteps().toString());
        if (k == Clip)
        {
            juce::String s;
            for (const auto& id : clipIds()) s << id << "=" << juce::String (getParamReal (a, id), 3) << ";";
            const int slot = juce::jlimit (0, kNumClips - 1, (int) getParamReal (a, "clip_slot") - 1);
            return s + "\n@clip " + juce::String (ClipSet::clipToString (p.getClips().working().clips[slot]));
        }
        return juce::String (p.getChord().toString()) + "\n@slot " + juce::String ((int) getParamReal (a, "chord_slot"));
    }

    static void apply (int k, NuSynthAudioProcessor& p, const juce::String& data)
    {
        auto& a = p.apvts;
        const auto head = data.upToFirstOccurrenceOf ("\n@", false, false);
        const auto tail = data.contains ("\n@") ? data.fromFirstOccurrenceOf ("\n@", false, false) : juce::String();
        if (k == Arp)
        {
            ArpSlots::apply (a, head);
            if (tail.startsWith ("steps ")) { p.getArpSteps().fromString (tail.fromFirstOccurrenceOf ("steps ", false, false).toStdString()); p.getArpChordSync().commitSteps(); }
        }
        else if (k == Clip)
        {
            ArpSlots::apply (a, head);
            if (tail.startsWith ("clip "))
            {
                nusynth::Clip c;                       // ("Clip" alone would be the enumerator of Kind)
                if (ClipSet::clipFromString (tail.fromFirstOccurrenceOf ("clip ", false, false).toStdString(), c))
                {
                    const int slot = juce::jlimit (0, kNumClips - 1, (int) getParamReal (a, "clip_slot") - 1);
                    p.getClips().working().clips[slot] = c;
                    p.getClips().commit();
                }
            }
        }
        else
        {
            if (p.getChord().fromString (head.toStdString())) p.getArpChordSync().commitChord();
            if (tail.startsWith ("slot ")) setParamReal (a, "chord_slot", (float) tail.fromFirstOccurrenceOf ("slot ", false, false).getIntValue());
        }
    }

    // ---------------------------------------------------------------- factory presets
    static juce::String steps (std::vector<int> vel, int loopEnd = 15)
    {
        vel.resize ((size_t) ArpSteps::kMax, 127);
        juce::String s (juce::String ("0,") + juce::String (loopEnd));
        for (int v : vel) s << ";" << v << ":0";
        return s;
    }
    static juce::String arpPreset (int pattern, int rate, int oct, float gate, float swing, const juce::String& extra = {}, const juce::String& stepText = {})
    {
        juce::String s;
        s << "arp_pattern=" << pattern << ";arp_rate=" << rate << ";arp_octaves=" << oct << ";arp_gate=" << juce::String (gate, 3) << ";arp_swing=" << juce::String (swing, 3)
          << ";arp_transpose=0;arp_shift=0;arp_range=0;arp_offset=0;arp_repeats=33;arp_chance=100;arp_trip=0;arp_dot=0;arp_velRetrig=0;arp_velDecay=30;arp_velTarget=100;"
             "arp_retrigRate=0;arp_retrigNote=0;arp_retrigFirst=0;arp_retrigLaunch=1;";
        s << extra;                                                                    // later entries win
        return s + "\n@steps " + (stepText.isEmpty() ? steps ({}) : stepText);
    }

    static juce::String clipPreset (float len, const std::vector<std::array<float, 4>>& notes, const juce::String& extra = {})
    {
        juce::String s (juce::String ("clip_trans=0;clip_mode=0;clip_rate=2;clip_launchQ=1;clip_kbSpan=0;clip_retrig=0;clip_veloTrig=0;clip_noteGate=1;clip_mono=1;") + extra);
        nusynth::Clip c;
        c.length = len;
        for (const auto& n : notes) { ClipNote cn; cn.start = n[0]; cn.len = n[1]; cn.pitch = (int) n[2]; cn.vel = (int) n[3]; c.notes.push_back (cn); }
        return s + "\n@clip " + juce::String (ClipSet::clipToString (c));
    }
    static std::vector<std::array<float, 4>> grid (float step, float len, const std::vector<int>& pitches, int count, int vel = 100)
    {
        std::vector<std::array<float, 4>> n;
        for (int i = 0; i < count; ++i) n.push_back ({ (float) i * step, len, (float) pitches[(size_t) i % pitches.size()], (float) vel });
        return n;
    }

    static juce::String chordPreset (const std::vector<const char*>& names, int inv = 0)
    {
        ChordMemory m;
        for (int i = 0; i < ChordMemory::kSlots; ++i)
        {
            const std::string want = i < (int) names.size() ? names[(size_t) i] : "Major";
            std::uint64_t mask = chordMask ({ 0, 4, 7 });
            for (const auto& c : chordBank()) if (want == c.name) { mask = chordMask (c.iv); break; }
            m.mask[(size_t) i].store (mask);
            m.inv[(size_t) i].store (inv);
        }
        return juce::String (m.toString()) + "\n@slot 1";
    }

    static std::vector<Preset> factory (int k)
    {
        std::vector<Preset> v;
        auto add = [&v] (const char* n, const juce::String& d) { v.push_back ({ n, d, true }); };
        if (k == Arp)
        {
            add ("Classic Up 1/16",       arpPreset (0, 4, 1, 0.80f, 0.00f));
            add ("Down 1/8",              arpPreset (1, 3, 1, 0.85f, 0.00f));
            add ("Octave Climb",          arpPreset (0, 4, 1, 0.80f, 0.00f, "arp_transpose=0;arp_shift=12;arp_range=2;"));
            add ("Up/Down 2 Octaves",     arpPreset (2, 4, 2, 0.75f, 0.00f));
            add ("Random 1/16",           arpPreset (4, 4, 2, 0.70f, 0.00f));
            add ("Played Stabs 1/8",      arpPreset (5, 3, 1, 0.45f, 0.10f));
            add ("Pinky Up 1/16",         arpPreset (9, 4, 2, 0.80f, 0.00f));
            add ("Converge 3 Octaves",    arpPreset (7, 4, 3, 0.80f, 0.00f));
            add ("Thumb UD Swing",        arpPreset (20, 4, 2, 0.70f, 0.25f));
            add ("Accent Pump",           arpPreset (18, 4, 2, 0.75f, 0.00f, "", steps ({ 127, 60, 90, 60, 127, 60, 90, 60, 127, 60, 90, 60, 127, 60, 90, 60 })));
            return v;
        }
        if (k == Clip)
        {
            add ("Octave Pulse",       clipPreset (4.0f, grid (0.5f, 0.4f, { 60, 72 }, 8)));
            add ("Minor Arp Up",       clipPreset (4.0f, grid (0.25f, 0.22f, { 60, 63, 67, 72 }, 16)));
            add ("Major Arp Down",     clipPreset (4.0f, grid (0.25f, 0.22f, { 72, 67, 64, 60 }, 16)));
            add ("Offbeat Bass",       clipPreset (4.0f, { { 0.5f, 0.4f, 48, 110 }, { 1.5f, 0.4f, 48, 100 }, { 2.5f, 0.4f, 48, 110 }, { 3.5f, 0.4f, 51, 100 } }));
            add ("Gate Chops",         clipPreset (4.0f, grid (0.25f, 0.12f, { 60, 60, 63, 60 }, 16, 105)));
            add ("Syncopated Stabs",   clipPreset (4.0f, { { 0.0f, 0.25f, 60, 110 }, { 0.0f, 0.25f, 64, 100 }, { 0.0f, 0.25f, 67, 100 }, { 0.75f, 0.25f, 60, 95 }, { 0.75f, 0.25f, 64, 90 }, { 0.75f, 0.25f, 67, 90 },
                                                  { 1.5f, 0.25f, 60, 105 }, { 1.5f, 0.25f, 64, 95 }, { 1.5f, 0.25f, 67, 95 }, { 2.5f, 0.25f, 60, 100 }, { 2.5f, 0.25f, 64, 95 }, { 2.5f, 0.25f, 67, 95 } }));
            add ("Rising Fifths",      clipPreset (4.0f, grid (1.0f, 0.9f, { 60, 67, 72, 79 }, 4)));
            add ("Eighth Roll",        clipPreset (4.0f, grid (0.5f, 0.45f, { 60, 62, 64, 65, 67, 65, 64, 62 }, 8)));
            add ("Pentatonic Run",     clipPreset (4.0f, grid (0.25f, 0.22f, { 60, 62, 64, 67, 69, 72, 69, 67 }, 16)));
            add ("Walking Bass",       clipPreset (4.0f, grid (1.0f, 0.9f, { 48, 52, 55, 53 }, 4, 105)));
            return v;
        }
        add ("Pop Triads",      chordPreset ({ "Major", "Minor", "Sus4", "Sus2", "Major", "Minor", "Diminished", "Augmented", "6", "m6", "add9", "madd9", "Power (5)", "Octave", "Major spread", "Minor spread" }));
        add ("Jazz 7ths",       chordPreset ({ "maj7", "m7", "7", "m7b5 (half dim)", "dim7", "mMaj7", "7sus4", "7b9", "7#9 (Hendrix)", "7alt (b9 #5)", "maj7#11", "7#5 (aug7)", "6/9", "m6/9", "Maj7 shell (R 3 7)", "Min7 shell (R b3 b7)" }));
        add ("Extended 9 11 13", chordPreset ({ "9", "maj9", "m9", "9sus4", "11", "maj11", "m11", "13", "maj13", "m13", "13sus4", "7b13", "13b9", "13#11", "add11", "mMaj9" }));
        add ("Sus & Add",       chordPreset ({ "Sus2", "Sus4", "7sus4", "9sus4", "13sus4", "add9", "madd9", "add11", "7sus2", "6/9", "Cluster (R 2 3)", "Add2 (cluster)", "Quartal (stacked 4ths)", "Quintal (stacked 5ths)", "Major spread", "Minor spread" }));
        add ("Neo Soul",        chordPreset ({ "maj9", "m9", "m11", "13", "maj7#11", "7#9 (Hendrix)", "9", "m7", "Rootless A (3 5 7 9)", "Rootless B (7 9 3 5)", "Rootless m7 (b3 5 b7 9)", "Maj9 shell (3 7 9)", "Kenny Barron (Maj7 9)", "So What (quartal m11)", "Min6/9 voicing", "Tristan (m7b5 add)" }));
        add ("Open Voicings",   chordPreset ({ "Fifths + octaves", "Octaves x3", "Maj add9 wide", "Min add9 wide", "Major spread", "Minor spread", "Quintal x4", "Quartal x4", "Pentatonic (1 2 3 5 6)", "Minor pentatonic", "Whole tone", "Diminished stack", "Power (5) + Octave", "Maj7 spread (R 5 7 3)", "Dom9 spread (R 7 3 5 9)", "Lydian dominant (7#11 13)" }));
        add ("Quartal",         chordPreset ({ "Quartal (stacked 4ths)", "Quartal x4", "So What (quartal m11)", "Quintal (stacked 5ths)", "Quintal x4", "Sus4", "7sus4", "9sus4", "13sus4", "Sus2", "7sus2", "Cluster (R 2 3)", "Add2 (cluster)", "Power (5)", "Octave", "Whole tone" }));
        add ("Dark Minor",      chordPreset ({ "Minor", "m7", "m9", "m11", "m13", "mMaj7", "mMaj9", "m6", "m6/9", "m7b5 (half dim)", "Diminished", "dim7", "Dim maj7", "m9b5", "m11b5", "madd9" }));
        add ("Bright Major",    chordPreset ({ "Major", "maj7", "maj9", "maj11", "maj13", "maj7#11", "maj9#11", "6", "6/9", "add9", "Lydian triad", "maj7#5", "maj7b5", "Mu major (add9)", "Maj7 shell (R 3 7)", "Sus2" }));
        add ("Cinematic",       chordPreset ({ "Power (5) + Octave", "Minor", "Sus2", "Sus4", "m9", "maj9", "Quartal x4", "Quintal x4", "Cluster (R 2 3)", "Whole tone", "Diminished stack", "mMaj9", "13#11", "So What (quartal m11)", "Octaves x3", "Dim maj7" }));
        return v;
    }

    // ---------------------------------------------------------------- user presets (files)
    static std::vector<Preset> all (int k)
    {
        auto v = factory (k);
        const auto dir = folder (k);
        if (dir.isDirectory())
        {
            auto files = dir.findChildFiles (juce::File::findFiles, false, "*.nsep");
            std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
            for (const auto& f : files) v.push_back ({ f.getFileNameWithoutExtension(), f.loadFileAsString(), false });
        }
        return v;
    }
    static bool save (int k, NuSynthAudioProcessor& p, const juce::String& nameIn)
    {
        const auto name = juce::File::createLegalFileName (nameIn.trim());
        if (name.isEmpty()) return false;
        const auto dir = folder (k);
        dir.createDirectory();
        return dir.getChildFile (name + ".nsep").replaceWithText (snapshot (k, p));
    }
};

struct EditorPresetBar final : juce::Component, juce::SettableTooltipClient
{
    explicit EditorPresetBar (NuSynthAudioProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("Presets of this editor: 10 factory presets + your own (Save...)"); }
    void setKind (int k) { kind = k; repaint(); }
    juce::String propName() const { return juce::String ("editorPreset") + EditorPresets::kindName (kind); }
    juce::String current() const { const auto n = proc.apvts.state.getProperty (propName()).toString(); return n.isEmpty() ? juce::String ("Init") : n; }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("<", 4, 0, 18, getHeight(), juce::Justification::centred);
        g.drawText (">", getWidth() - 62, 0, 18, getHeight(), juce::Justification::centred);
        g.setColour (colours::accent);
        g.drawText ("SAVE", getWidth() - 44, 0, 40, getHeight(), juce::Justification::centred);
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (current(), 22, 0, getWidth() - 86, getHeight(), juce::Justification::centred);
    }

    void load (const EditorPresets::Preset& pr)
    {
        EditorPresets::apply (kind, proc, pr.data);
        proc.apvts.state.setProperty (propName(), pr.name, nullptr);
        repaint();
    }

    void step (int d)
    {
        const auto list = EditorPresets::all (kind);
        if (list.empty()) return;
        int idx = -1;
        for (int i = 0; i < (int) list.size(); ++i) if (list[(size_t) i].name == current()) idx = i;
        idx = idx < 0 ? (d > 0 ? 0 : (int) list.size() - 1) : (idx + d + (int) list.size()) % (int) list.size();
        load (list[(size_t) idx]);
    }

    void saveAs()
    {
        auto* w = new juce::AlertWindow ("Save " + juce::String (EditorPresets::kindName (kind)) + " preset", "Name of the preset (it is stored in Documents/Aron H/NuSynth/Presets/Editor/" + juce::String (EditorPresets::kindName (kind)) + ")", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("n", current() == "Init" ? juce::String() : current(), juce::String());
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<EditorPresetBar> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
        {
            if (r != 1 || safe == nullptr) return;
            const auto name = w->getTextEditorContents ("n").trim();
            if (name.isNotEmpty() && EditorPresets::save (safe->kind, safe->proc, name)) { safe->proc.apvts.state.setProperty (safe->propName(), name, nullptr); safe->repaint(); }
        }), true);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.x < 22) { step (-1); return; }
        if (e.x > getWidth() - 44) { saveAs(); return; }
        if (e.x > getWidth() - 62) { step (1); return; }
        const auto list = std::make_shared<std::vector<EditorPresets::Preset>> (EditorPresets::all (kind));
        juce::PopupMenu m;
        int firstUser = -1;
        for (int i = 0; i < (int) list->size(); ++i)
        {
            if (! (*list)[(size_t) i].factory && firstUser < 0) { firstUser = i; m.addSeparator(); }
            m.addItem (i + 1, (*list)[(size_t) i].name, true, (*list)[(size_t) i].name == current());
        }
        m.addSeparator();
        m.addItem (100000, "Save as...");
        m.addItem (100001, "Open preset folder");
        juce::Component::SafePointer<EditorPresetBar> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, list] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r == 100000) { safe->saveAs(); return; }
            if (r == 100001) { auto d = EditorPresets::folder (safe->kind); d.createDirectory(); d.revealToUser(); return; }
            if (r - 1 < (int) list->size()) safe->load ((*list)[(size_t) (r - 1)]);
        });
    }

    NuSynthAudioProcessor& proc;
    int kind = 0;
};

// ------------------------------------------------------------------ the ARP editor
struct ArpView final : juce::Component
{
    explicit ArpView (NuSynthAudioProcessor& p)
        : apvts (p.apvts), proc (p),
          sGlobal ("GLOBAL"), sPattern ("PATTERN"), sTranspose ("TRANSPOSE"), sPlayback ("PLAYBACK"), sRetrig ("RETRIGGER"), sVel ("VELOCITY"),
          launchQ (p.apvts, "arp_launchQ"), shape (p.apvts, ids::arpPattern, "SHAPE:"), rate (p.apvts, ids::arpRate, "RATE"),
          trip (p.apvts, "arp_trip", "TRIP"), dot (p.apvts, "arp_dot", "DOT"), octaves (p.apvts, ids::arpOctaves, "OCTAVES"), swing (p.apvts, ids::arpSwing, "SWING", 2),
          trType (p.apvts, "arp_transpose"), shift (p.apvts, "arp_shift", "SHIFT"), range (p.apvts, "arp_range", "RANGE"),
          latch (p.apvts, "arp_latch", "LATCH"), thru (p.apvts, "arp_thru", "THRU"), offset (p.apvts, "arp_offset", "OFFSET"), repeats (p.apvts, "arp_repeats", "REPEATS"),
          gate (p.apvts, ids::arpGate, "GATE"), chance (p.apvts, "arp_chance", "CHANCE"),
          rtLaunch (p.apvts, "arp_retrigLaunch", "LAUNCH"), rtNote (p.apvts, "arp_retrigNote", "NOTE"), rtFirst (p.apvts, "arp_retrigFirst", "FIRST"), rtRate (p.apvts, "arp_retrigRate"),
          velRetrig (p.apvts, "arp_velRetrig", "RETRIG"), velDecay (p.apvts, "arp_velDecay", "DECAY"), velTarget (p.apvts, "arp_velTarget", "TARGET"),
          stepEditor (p),
          slots (p.apvts, [&a = p.apvts] (int i) { return ArpSlots::labelOf (a, i); }, [&a = p.apvts] { return ArpSlots::current (a); }, [&a = p.apvts] (int i) { ArpSlots::select (a, i); })
    {
        repeats.format = [] (float v) { return v >= 33.0f ? juce::String ("inf") : juce::String (juce::roundToInt (v)); };
        shift.signedText = true;
        for (juce::Component* c : std::initializer_list<juce::Component*> { &sGlobal, &sPattern, &sTranspose, &sPlayback, &sRetrig, &sVel, &launchQ, &shape, &rate, &trip, &dot, &octaves, &swing,
                                                                           &trType, &shift, &range, &latch, &thru, &offset, &repeats, &gate, &chance, &rtLaunch, &rtNote, &rtFirst, &rtRate,
                                                                           &velRetrig, &velDecay, &velTarget, &stepEditor, &slots })
            addAndMakeVisible (c);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        slots.setBounds (r.removeFromBottom (64));
        r.removeFromBottom (4);
        auto strip = r.removeFromTop (146);
        const float w[6] = { 1.15f, 2.7f, 1.9f, 3.0f, 1.7f, 1.9f };
        float tot = 0.0f; for (float x : w) tot += x;
        SectionBox* boxes[6] = { &sGlobal, &sPattern, &sTranspose, &sPlayback, &sRetrig, &sVel };
        float x = (float) strip.getX();
        for (int i = 0; i < 6; ++i)
        {
            const int cw = (int) ((float) strip.getWidth() * w[i] / tot);
            boxes[i]->setBounds ((int) x, strip.getY(), cw, strip.getHeight());
            x += (float) cw;
        }
        auto fieldRow = [] (juce::Rectangle<int> a, int h) { return a.removeFromTop (h); };
        { auto in = sGlobal.inner(); auto b = sGlobal.getBounds(); in.translate (b.getX(), b.getY()); launchQ.setBounds (fieldRow (in.withTrimmedTop (28), 26)); }
        {
            auto in = sPattern.inner(); in.translate (sPattern.getX(), sPattern.getY());
            shape.setBounds (in.removeFromTop (26));
            in.removeFromTop (4);
            auto bottom = in;
            rate.setBounds (bottom.removeFromLeft (70));
            auto tg = bottom.removeFromLeft (64);
            trip.setBounds (tg.removeFromTop (24).reduced (1)); dot.setBounds (tg.removeFromTop (24).reduced (1));
            octaves.setBounds (bottom.removeFromTop (28).reduced (2, 1));
            swing.setBounds (bottom.removeFromTop (28).reduced (2, 1));
        }
        {
            auto in = sTranspose.inner(); in.translate (sTranspose.getX(), sTranspose.getY());
            trType.setBounds (in.removeFromTop (26));
            in.removeFromTop (6);
            auto row = in.removeFromTop (26);
            shift.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2, 0)); range.setBounds (row.reduced (2, 0));
        }
        {
            auto in = sPlayback.inner(); in.translate (sPlayback.getX(), sPlayback.getY());
            auto left = in.removeFromLeft (64);
            latch.setBounds (left.removeFromTop (30).reduced (1)); thru.setBounds (left.removeFromTop (30).reduced (1));
            const int cw = in.getWidth() / 4;
            offset.setBounds (in.removeFromLeft (cw).withHeight (24).translated (0, 4).reduced (2, 0));
            repeats.setBounds (in.removeFromLeft (cw).withHeight (24).translated (0, 4).reduced (2, 0));
            gate.setBounds (in.removeFromLeft (cw).reduced (2, 0));
            chance.setBounds (in.reduced (2, 0));
        }
        {
            auto in = sRetrig.inner(); in.translate (sRetrig.getX(), sRetrig.getY());
            rtLaunch.setBounds (in.removeFromTop (26).reduced (1));
            rtNote.setBounds (in.removeFromTop (26).reduced (1));
            rtFirst.setBounds (in.removeFromTop (26).reduced (1));
            rtRate.setBounds (in.removeFromTop (24).reduced (1));
        }
        {
            auto in = sVel.inner(); in.translate (sVel.getX(), sVel.getY());
            velRetrig.setBounds (in.removeFromTop (26).reduced (1));
            auto kn = in;
            velDecay.setBounds (kn.removeFromLeft (kn.getWidth() / 2)); velTarget.setBounds (kn);
        }
        r.removeFromTop (4);
        stepEditor.setBounds (r);
    }

    APVTS& apvts;
    NuSynthAudioProcessor& proc;
    SectionBox sGlobal, sPattern, sTranspose, sPlayback, sRetrig, sVel;
    ParamCombo launchQ;
    PatternPicker shape;
    ChoiceKnob rate;
    FlatToggle trip, dot;
    NumberBar octaves, swing;
    PatternPicker trType;
    NumberBar shift, range;
    FlatToggle latch, thru;
    NumberBar offset, repeats;
    ParamKnob gate, chance;
    FlatToggle rtLaunch, rtNote, rtFirst;
    ParamCombo rtRate;
    FlatToggle velRetrig;
    ParamKnob velDecay, velTarget;
    ArpStepEditor stepEditor;
    SlotStrip slots;
};

// ------------------------------------------------------------------ the CLIP piano roll
struct ClipRoll final : juce::Component, private juce::Timer
{
    explicit ClipRoll (NuSynthAudioProcessor& p) : proc (p), apvts (p.apvts), clips (p.getClips())
    {
        startTimerHz (24);
        setWantsKeyboardFocus (false);
    }
    ~ClipRoll() override { stopTimer(); stopAudition(); }

    void audition (int pitch)
    {
        if (pitch == auditionNow) return;
        stopAudition();
        proc.auditionNote (pitch, true, 100);
        auditionNow = pitch;
    }
    void stopAudition() { if (auditionNow >= 0) { proc.auditionNote (auditionNow, false); auditionNow = -1; } }

    static constexpr int keysW = 46, velH = 78, rows = 30;
    int slot() const { return juce::jlimit (0, kNumClips - 1, (int) getParamReal (apvts, "clip_slot") - 1); }
    Clip& clip() { return clips.working().clips[slot()]; }

    juce::Rectangle<float> rollArea() const { return getLocalBounds().toFloat().withTrimmedLeft ((float) keysW).withTrimmedBottom ((float) velH + 6.0f); }
    juce::Rectangle<float> velArea() const { return getLocalBounds().toFloat().withTrimmedLeft ((float) keysW).removeFromBottom ((float) velH); }
    float rowH() const { return rollArea().getHeight() / (float) rows; }
    float xOf (float beat) { const auto r = rollArea(); return r.getX() + beat / clip().length * r.getWidth(); }
    float beatOf (float x) { const auto r = rollArea(); return (x - r.getX()) / r.getWidth() * clip().length; }
    float yOf (int pitch) { const auto r = rollArea(); return r.getBottom() - (float) (pitch - lowNote + 1) * rowH(); }
    int pitchOf (float y) { const auto r = rollArea(); return lowNote + (int) std::floor ((r.getBottom() - y) / rowH()); }
    static float snapBeat (float b) { return std::round (b / 0.25f) * 0.25f; }
    static bool isBlack (int pitch) { const int k = ((pitch % 12) + 12) % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

    juce::Rectangle<float> noteRect (const ClipNote& n) { return { xOf (n.start), yOf (n.pitch), std::max (3.0f, xOf (n.start + n.len) - xOf (n.start)), rowH() }; }

    void visibilityChanged() override { if (! isShowing()) { stopAudition(); proc.auditionAllOff(); } }

    void timerCallback() override
    {
        if (auditionNow >= 0 && ! juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) stopAudition();      // (a lost mouse-up can never leave a note hanging)
        const float ph = clips.playhead.load();
        const int rev = clips.revisionNow();
        if (ph != lastPh || rev != lastRev || slot() != lastSlot) { lastPh = ph; lastRev = rev; lastSlot = slot(); repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = rollArea();
        g.setColour (colours::panelDark.darker (0.4f));
        g.fillRect (r);
        for (int i = 0; i < rows; ++i)                                                    // rows (black keys darker)
        {
            const int pitch = lowNote + i;
            const float y = r.getBottom() - (float) (i + 1) * rowH();
            g.setColour (isBlack (pitch) ? juce::Colour (0x40000000) : juce::Colour (0x10ffffff));
            g.fillRect (r.getX(), y, r.getWidth(), rowH());
            if (pitch % 12 == 0) { g.setColour (colours::outline); g.drawHorizontalLine ((int) (y + rowH()), r.getX(), r.getRight()); }
        }
        const float len = clip().length;
        for (float b = 0.0f; b <= len + 0.001f; b += 0.25f)                               // grid: 1/16, beats, bars
        {
            const bool beat = std::fmod (b, 1.0f) < 0.001f, bar = std::fmod (b, 4.0f) < 0.001f;
            g.setColour (bar ? colours::textDim.withAlpha (0.8f) : (beat ? colours::outline : colours::outline.withAlpha (0.35f)));
            g.drawVerticalLine ((int) xOf (b), r.getY(), r.getBottom());
        }
        for (int i = 0; i < (int) clip().notes.size(); ++i)                              // notes
        {
            const auto& n = clip().notes[(size_t) i];
            if (n.pitch < lowNote || n.pitch >= lowNote + rows) continue;
            auto nr = noteRect (n).reduced (0.5f, 1.0f);
            g.setColour (i == sel ? juce::Colour (0xffffd24a) : colours::accent.withAlpha (0.55f + 0.45f * (float) n.vel / 127.0f));
            g.fillRoundedRectangle (nr, 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawRoundedRectangle (nr, 2.0f, 1.0f);
        }
        if (lastPh >= 0.0f)                                                               // playhead
        {
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.drawVerticalLine ((int) xOf (lastPh), r.getY(), r.getBottom());
        }
        // keyboard
        for (int i = 0; i < rows; ++i)
        {
            const int pitch = lowNote + i;
            const float y = r.getBottom() - (float) (i + 1) * rowH();
            g.setColour (isBlack (pitch) ? juce::Colour (0xff22303a) : juce::Colour (0xffcfd8dc));
            g.fillRect ((float) 0, y + 0.5f, (float) keysW - 2.0f, rowH() - 1.0f);
            if (pitch % 12 == 0)
            {
                g.setColour (juce::Colours::black);
                g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
                g.drawText ("C" + juce::String (pitch / 12 - 1), 2, (int) y, keysW - 6, (int) rowH(), juce::Justification::centredRight);      // (C4 = key 60 like the keyboard of the plug-in)
            }
        }
        // velocity lane
        const auto v = velArea();
        g.setColour (colours::panelDark.darker (0.3f));
        g.fillRect (v);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText ("Velocity", 2, (int) v.getY(), keysW - 4, 14, juce::Justification::centredLeft);
        for (int i = 0; i < (int) clip().notes.size(); ++i)
        {
            const auto& n = clip().notes[(size_t) i];
            const float x = xOf (n.start), h = v.getHeight() * (float) n.vel / 127.0f;
            g.setColour (i == sel ? juce::Colour (0xffffd24a) : colours::accent);
            g.fillRect (x, v.getBottom() - h, 3.0f, h);
            g.fillEllipse (x - 2.0f, v.getBottom() - h - 3.0f, 7.0f, 7.0f);
        }
    }

    int hitNote (juce::Point<float> p, bool& onEdge)
    {
        for (int i = (int) clip().notes.size() - 1; i >= 0; --i)
        {
            const auto nr = noteRect (clip().notes[(size_t) i]);
            if (nr.contains (p)) { onEdge = p.x > nr.getRight() - 6.0f; return i; }
        }
        return -1;
    }

    void changed() { clips.commit(); repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        mode = None;
        const auto p = e.position;
        if (p.x < (float) keysW && p.y < rollArea().getBottom()) { mode = KeysAudition; audition (juce::jlimit (0, 127, pitchOf (p.y))); return; }       // the keys on the left are playable
        if (velArea().contains (p))
        {
            int best = -1; float bd = 1.0e9f;
            for (int i = 0; i < (int) clip().notes.size(); ++i) { const float d = std::abs (xOf (clip().notes[(size_t) i].start) - p.x); if (d < bd) { bd = d; best = i; } }
            if (best >= 0 && bd < 14.0f) { sel = best; mode = Velocity; setVel (p); }
            return;
        }
        if (! rollArea().contains (p)) return;
        bool edge = false;
        const int hit = hitNote (p, edge);
        if (e.mods.isPopupMenu()) { if (hit >= 0) { clip().notes.erase (clip().notes.begin() + hit); sel = -1; changed(); } return; }
        if (hit >= 0)
        {
            sel = hit;
            grabBeat = beatOf (p.x) - clip().notes[(size_t) hit].start;
            mode = edge ? Resize : Move;
            audition (clip().notes[(size_t) hit].pitch);
            repaint();
            return;
        }
        ClipNote n;
        n.start = juce::jlimit (0.0f, clip().length - 0.25f, snapBeat (beatOf (p.x)));
        n.len = lastLen;
        n.pitch = juce::jlimit (0, 127, pitchOf (p.y));
        n.vel = lastVel;
        clip().notes.push_back (n);
        sel = (int) clip().notes.size() - 1;
        mode = Resize;
        audition (n.pitch);
        changed();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (mode == KeysAudition) { audition (juce::jlimit (0, 127, pitchOf (e.position.y))); return; }
        if (sel < 0 || sel >= (int) clip().notes.size()) return;
        auto& n = clip().notes[(size_t) sel];
        const auto p = e.position;
        if (mode == Move)
        {
            n.start = juce::jlimit (0.0f, clip().length - 0.25f, snapBeat (beatOf (p.x) - grabBeat));
            n.pitch = juce::jlimit (0, 127, pitchOf (p.y));
            audition (n.pitch);
            changed();
        }
        else if (mode == Resize)
        {
            const float maxLen = std::max (0.25f, clip().length - n.start);
            n.len = juce::jlimit (0.25f, maxLen, snapBeat (beatOf (p.x) - n.start));
            changed();
        }
        else if (mode == Velocity) setVel (p);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        stopAudition();
        if (sel >= 0 && sel < (int) clip().notes.size() && mode != None && mode != KeysAudition)
        {
            lastLen = clip().notes[(size_t) sel].len;
            lastVel = clip().notes[(size_t) sel].vel;
        }
        mode = None;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        bool edge = false;
        const int hit = hitNote (e.position, edge);
        if (hit >= 0) { clip().notes.erase (clip().notes.begin() + hit); sel = -1; changed(); }
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        lowNote = juce::jlimit (0, 127 - rows, lowNote + (w.deltaY > 0.0f ? 3 : -3));
        repaint();
    }

    void setVel (juce::Point<float> p)
    {
        const auto v = velArea();
        clip().notes[(size_t) sel].vel = juce::jlimit (1, 127, (int) std::round ((v.getBottom() - p.y) / v.getHeight() * 127.0f));
        changed();
    }

    enum Mode { None, Move, Resize, Velocity, KeysAudition };
    NuSynthAudioProcessor& proc;
    APVTS& apvts;
    ClipManager& clips;
    int auditionNow = -1;
    int lowNote = 48, sel = -1, lastRev = -1, lastSlot = -1;
    float lastPh = -2.0f, grabBeat = 0.0f, lastLen = 0.25f;
    int lastVel = 100;
    Mode mode = None;
};

// ------------------------------------------------------------------ the CLIP editor (settings column + piano roll + 12 clips)
struct ClipLengthField final : juce::Component, juce::SettableTooltipClient
{
    explicit ClipLengthField (NuSynthAudioProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); setTooltip ("Clip length (bars. beats. ticks): drag up / down"); }
    int slot() const { return juce::jlimit (0, kNumClips - 1, (int) getParamReal (proc.apvts, "clip_slot") - 1); }
    float length() { return proc.getClips().working().clips[slot()].length; }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        const float len = length();
        const int bars = (int) (len / 4.0f), beats = (int) std::fmod (len, 4.0f);
        g.setColour (colours::accent);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (juce::String (bars) + ".  " + juce::String (beats) + ".  0", getLocalBounds(), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override { base = length(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float v = juce::jlimit (1.0f, 64.0f, base + (float) (-e.getDistanceFromDragStartY() / 8));
        auto& c = proc.getClips().working().clips[slot()];
        if (std::abs (c.length - v) < 0.01f) return;
        c.length = std::round (v);
        proc.getClips().commit();
        repaint();
        if (auto* p = getParentComponent()) p->repaint();
    }
    NuSynthAudioProcessor& proc;
    float base = 4.0f;
};

struct ClipView final : juce::Component, private juce::Timer
{
    explicit ClipView (NuSynthAudioProcessor& p)
        : proc (p), apvts (p.apvts), roll (p),
          clipNum (p.apvts, "clip_slot", "CLIP", 0, ""), lengthField (p), kbSpan (p.apvts, "clip_kbSpan"), trans (p.apvts, "clip_trans", "TRANS"),
          mode (p.apvts, "clip_mode"), rate (p.apvts, "clip_rate"), launchQ (p.apvts, "clip_launchQ"),
          retrig (p.apvts, "clip_retrig", "RETRIG"), veloTrig (p.apvts, "clip_veloTrig", "VELO TRIG"), noteGate (p.apvts, "clip_noteGate", "NOTE GATE"),
          mono (p.apvts, "clip_mono", "MONO"), poly (p.apvts, "clip_mono", "POLY"), replaceBtn (p.apvts, "clip_recReplace", "REPLACE"),
          slots (p.apvts,
                 [this] (int i) { const auto& c = proc.getClips().working().clips[i]; return c.notes.empty() ? juce::String() : juce::String ((int) c.notes.size()) + " notes"; },
                 [this] { return juce::jlimit (0, 11, (int) getParamReal (apvts, "clip_slot") - 1); },
                 [this] (int i) { setParamReal (apvts, "clip_slot", (float) (i + 1)); roll.repaint(); },
                 [] (int) { return true; },
                 [this] (int i) { auto& cm = proc.getClips(); cm.setPreview (cm.preview() == i ? -1 : i); },
                 [this] (int i) { return proc.getClips().preview() == i; })
    {
        clipNum.format = [] (float v) { return "Clip " + juce::String (juce::roundToInt (v)); };
        trans.signedText = true;
        poly.setClickingTogglesState (true);
        poly.attach.reset();
        poly.setToggleState (! (getParamReal (apvts, "clip_mono") > 0.5f), juce::dontSendNotification);
        poly.onClick = [this] { setParamReal (apvts, "clip_mono", poly.getToggleState() ? 0.0f : 1.0f); };
        record.setButtonText ("RECORD");
        record.setClickingTogglesState (true);
        record.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc0392b));
        record.onClick = [this]
        {
            const bool on = record.getToggleState();
            proc.getClips().setRecording (on, juce::jlimit (0, 11, (int) getParamReal (apvts, "clip_slot") - 1));
            if (on) proc.getClips().setPreview (-1);
        };
        clearBtn.setButtonText ("CLEAR");
        clearBtn.onClick = [this]
        {
            auto& cm = proc.getClips();
            cm.working().clips[juce::jlimit (0, 11, (int) getParamReal (apvts, "clip_slot") - 1)].notes.clear();
            cm.commit();
            roll.repaint();
        };
        for (juce::Component* c : std::initializer_list<juce::Component*> { &roll, &clipNum, &lengthField, &kbSpan, &trans, &mode, &rate, &launchQ, &retrig, &veloTrig, &noteGate,
                                                                           &mono, &poly, &slots, &record, &clearBtn, &replaceBtn })
            addAndMakeVisible (c);
        replaceBtn.setTooltip ("Record mode. OFF = overdub (the notes you play are added). ON = replace (the notes of the loop are erased as the playhead passes while you record).");
        record.setTooltip ("Record what you play. Works when the clip is stopped (free running loop) and while it plays (press the play button of the clip, then play): overdub or replace.");
        startTimerHz (30);
    }
    ~ClipView() override { stopTimer(); if (proc.getClips().isRecording()) proc.getClips().setRecording (false, 0); proc.auditionAllOff(); }

    /** REPLACE mode: while recording, the original notes of the clip are erased once the playhead has passed them. */
    void applyReplace()
    {
        auto& cm = proc.getClips();
        if (! (cm.isRecording() && getParamReal (apvts, "clip_recReplace") > 0.5f)) { replaceActive = false; return; }
        auto& clip = cm.working().clips[juce::jlimit (0, kNumClips - 1, cm.recordingClip())];
        if (! replaceActive) { replaceActive = true; orig = clip.notes; lastPh = -1.0f; }
        const float ph = cm.playhead.load();
        if (ph < 0.0f) return;
        if (lastPh >= 0.0f)
        {
            const float a = lastPh, b = ph;
            const bool wrap = b < a;
            auto passed = [&] (float s) { return wrap ? (s >= a || s < b) : (s >= a && s < b); };
            auto isOriginal = [this] (const ClipNote& n) { for (const auto& o : orig) if (o.pitch == n.pitch && std::abs (o.start - n.start) < 1.0e-4f && std::abs (o.len - n.len) < 1.0e-4f && o.vel == n.vel) return true; return false; };
            bool changed = false;
            for (size_t i = 0; i < clip.notes.size();)
                if (passed (clip.notes[i].start) && isOriginal (clip.notes[i])) { clip.notes.erase (clip.notes.begin() + (long) i); changed = true; }
                else ++i;
            if (changed) cm.commit();
        }
        lastPh = ph;
    }

    void timerCallback() override
    {
        applyReplace();
        const bool recNow = proc.getClips().isRecording();
        if (record.getToggleState() != recNow) record.setToggleState (recNow, juce::dontSendNotification);
        const bool isPoly = getParamReal (apvts, "clip_mono") < 0.5f;
        if (poly.getToggleState() != isPoly) poly.setToggleState (isPoly, juce::dontSendNotification);
        slots.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("GLOBAL", 8, 6, 172, 16, juce::Justification::centred);
        g.drawText ("CLIP SETTINGS", 8, clipTitleY, 172, 16, juce::Justification::centred);
        for (const auto& l : labels) g.drawText (l.first, 8, l.second, 70, 24, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        auto left = r.removeFromLeft (172);
        r.removeFromLeft (8);
        labels.clear();
        left.removeFromTop (18);
        auto mp = left.removeFromTop (26);
        mono.setBounds (mp.removeFromLeft (mp.getWidth() / 2).reduced (1)); poly.setBounds (mp.reduced (1));
        left.removeFromTop (8);
        clipTitleY = left.getY(); left.removeFromTop (18);
        clipNum.setBounds (left.removeFromTop (24));
        left.removeFromTop (5);
        auto line = [&] (const juce::String& label, juce::Component& c, int h = 24)
        {
            auto row = left.removeFromTop (h);
            labels.push_back ({ label, row.getY() });
            c.setBounds (row.withTrimmedLeft (74));
            left.removeFromTop (5);
        };
        line ("LENGTH:", lengthField);
        line ("KB SPAN:", kbSpan);
        line ("TRANS:", trans);
        line ("MODE:", mode);
        line ("RATE:", rate);
        line ("QUANT:", launchQ);
        left.removeFromTop (2);
        retrig.setBounds (left.removeFromTop (22)); left.removeFromTop (3);
        veloTrig.setBounds (left.removeFromTop (22)); left.removeFromTop (3);
        noteGate.setBounds (left.removeFromTop (22));

        auto bottom = r.removeFromBottom (92);
        auto btns = bottom.removeFromLeft (110);
        record.setBounds (btns.removeFromTop (36).reduced (2));
        replaceBtn.setBounds (btns.removeFromTop (26).reduced (2));
        clearBtn.setBounds (btns.removeFromTop (26).reduced (2));
        slots.setBounds (bottom.reduced (2, 0));
        r.removeFromBottom (6);
        roll.setBounds (r);
    }

    NuSynthAudioProcessor& proc;
    APVTS& apvts;
    ClipRoll roll;
    NumberBar clipNum;
    ClipLengthField lengthField;
    ParamCombo kbSpan;
    NumberBar trans;
    ParamCombo mode, rate, launchQ;
    FlatToggle retrig, veloTrig, noteGate, mono, poly, replaceBtn;
    SlotStrip slots;
    juce::TextButton record, clearBtn;
    std::vector<std::pair<juce::String, int>> labels;
    std::vector<ClipNote> orig;
    bool replaceActive = false;
    float lastPh = -1.0f;
    int labelY = 0, clipTitleY = 0;
};

// ------------------------------------------------------------------ overlay
struct ArpClipEditor final : juce::Component
{
    explicit ArpClipEditor (NuSynthAudioProcessor& p) : proc (p), arpView (p), clipView (p), chordView (p), onToggle (p.apvts), presetBar (p)
    {
        addAndMakeVisible (presetBar);
        addChildComponent (arpView);
        addChildComponent (clipView);
        addChildComponent (chordView);
        addAndMakeVisible (onToggle);
        for (auto* b : { &arpBtn, &clipBtn, &chordBtn })
        {
            b->setClickingTogglesState (false);
            addAndMakeVisible (*b);
        }
        arpBtn.setButtonText ("ARP");
        clipBtn.setButtonText ("CLIP");
        chordBtn.setButtonText ("CHORD");
        arpBtn.onClick = [this] { setMode (0); };
        clipBtn.onClick = [this] { setMode (1); };
        chordBtn.onClick = [this] { setMode (2); };
        closeBtn.setButtonText ("X");
        closeBtn.onClick = [this] { setVisible (false); };
        addAndMakeVisible (closeBtn);
    }

    int modeNow() const { return juce::jlimit (0, 2, (int) getParamReal (proc.apvts, "arp_mode")); }
    void setMode (int m)
    {
        setParamReal (proc.apvts, "arp_mode", (float) m);
        refresh();
    }
    void refresh()
    {
        const int m = modeNow();
        arpView.setVisible (m == 0);
        clipView.setVisible (m == 1);
        chordView.setVisible (m == 2);
        arpBtn.setToggleState (m == 0, juce::dontSendNotification);
        clipBtn.setToggleState (m == 1, juce::dontSendNotification);
        chordBtn.setToggleState (m == 2, juce::dontSendNotification);
        arpBtn.setColour (juce::TextButton::buttonColourId, m == 0 ? colours::accentDim : colours::panelDark);
        clipBtn.setColour (juce::TextButton::buttonColourId, m == 1 ? colours::accentDim : colours::panelDark);
        chordBtn.setColour (juce::TextButton::buttonColourId, m == 2 ? colours::accentDim : colours::panelDark);
        arpBtn.repaint(); clipBtn.repaint(); chordBtn.repaint();
        presetBar.setKind (m);
        resized();
    }
    void open() { setVisible (true); toFront (true); refresh(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panelDark.darker (0.5f));
        g.setColour (colours::outline);
        g.drawRect (getLocalBounds(), 1);
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (modeNow() == 0 ? "ARP EDITOR" : (modeNow() == 1 ? "CLIP EDITOR" : "CHORD MEMORY"), 14, 6, 200, 26, juce::Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (36).reduced (8, 4);
        closeBtn.setBounds (top.removeFromRight (34));
        top.removeFromRight (6);
        onToggle.setBounds (top.removeFromRight (60));
        top.removeFromRight (10);
        chordBtn.setBounds (top.removeFromRight (80));
        clipBtn.setBounds (top.removeFromRight (80));
        arpBtn.setBounds (top.removeFromRight (80));
        top.removeFromRight (14);
        presetBar.setBounds (top.removeFromRight (260).withTrimmedLeft (0));
        arpView.setBounds (r);
        clipView.setBounds (r);
        chordView.setBounds (r.reduced (0, 0).withTrimmedBottom (r.getHeight() > 360 ? r.getHeight() - 330 : 0));
    }

    NuSynthAudioProcessor& proc;
    ArpView arpView;
    ClipView clipView;
    ChordMemoryPanel chordView;
    ModeOnButton onToggle;
    EditorPresetBar presetBar;
    juce::TextButton arpBtn, clipBtn, chordBtn, closeBtn;
};
}
