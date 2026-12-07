#pragma once
// Widgets of the Serum-2 style oscillators: type menu, sample selector + display, number bars, filter routing popup, spectral filter box.
#include "Widgets.h"
#include "Displays.h"
#include "PluginProcessor.h"
#include <vector>

namespace nusynth::ui
{
// ------------------------------------------------------------------ small number field (OCT / SEM / FIN / CRS / UNISON / LS / LE ...)
struct NumberBar final : juce::Component, juce::SettableTooltipClient
{
    NumberBar (APVTS& a, const juce::String& id, const juce::String& text, int decimalPlaces = 0, const juce::String& unitText = {})
        : label (text), decimals (decimalPlaces), unit (unitText), param (P (a, id))
    {
        attach = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v) { value = v; repaint(); }, nullptr);
        attach->sendInitialUpdate();
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        setTooltip ("Drag up / down to change, double-click to type, right-click to reset");
    }

    std::function<float (float)> show;                 // parameter value -> number shown (default: identity)
    std::function<float (float, float)> make;          // (number typed / dragged, current parameter value) -> parameter value
    std::function<juce::String (float)> format;        // optional text of the shown number (e.g. 33 -> "inf")
    bool signedText = false;

    float shown() const { return show ? show (value) : value; }
    float stepSize() const { return decimals > 0 ? std::pow (10.0f, (float) -decimals) : 1.0f; }

    void setShown (float n)
    {
        const float real = make ? make (n, value) : n;
        const auto& r = param->getNormalisableRange();
        attach->setValueAsCompleteGesture (juce::jlimit (r.start, r.end, real));
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText (label, getLocalBounds().reduced (6, 0), juce::Justification::centredLeft);
        const float n = shown();
        juce::String t = decimals > 0 ? juce::String (n, decimals) : juce::String (juce::roundToInt (n));
        if (signedText && n > 0.0f) t = "+" + t;
        if (format) t = format (n);
        g.setColour (colours::accent);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (t + unit, getLocalBounds().reduced (6, 0), juce::Justification::centredRight);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { attach->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue())); return; }
        dragBase = shown();
        attach->beginGesture();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        const float d = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY());
        const float perPixel = decimals > 0 ? stepSize() : 1.0f / 5.0f;
        float n = dragBase + d * perPixel * (decimals > 0 ? 4.0f : 1.0f);
        if (decimals == 0) n = std::round (n);
        const float real = make ? make (n, value) : n;
        const auto& r = param->getNormalisableRange();
        attach->setValueAsPartOfGesture (juce::jlimit (r.start, r.end, real));
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) attach->endGesture(); }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        auto* w = new juce::AlertWindow (label, "Type a value", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("v", decimals > 0 ? juce::String (shown(), decimals) : juce::String (juce::roundToInt (shown())), juce::String());
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<NumberBar> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
        {
            if (r != 1 || safe == nullptr) return;
            const auto text = w->getTextEditorContents ("v").replaceCharacter (',', '.').retainCharacters ("0123456789.+-");
            if (text.isNotEmpty()) safe->setShown (text.getFloatValue());
        }), true);
    }

    juce::String label, unit;
    int decimals;
    juce::RangedAudioParameter* param;
    std::unique_ptr<juce::ParameterAttachment> attach;
    float value = 0.0f, dragBase = 0.0f;
};

// ------------------------------------------------------------------ oscillator type (header drop-down)
struct OscTypeButton final : juce::Component, juce::SettableTooltipClient
{
    OscTypeButton (APVTS& a, int o) : apvts (a), id (ids::osc (o, "type")) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("Oscillator type"); }
    std::function<void (int)> onPick;
    int type() const { return (int) getParamReal (apvts, id); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (oscTypeNames()[juce::jlimit (0, 3, type())].toUpperCase(), getLocalBounds().withTrimmedRight (14), juce::Justification::centred);
        g.setColour (colours::textDim);
        g.drawText ("v", getLocalBounds().withTrimmedRight (5), juce::Justification::centredRight);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu m;
        const auto names = oscTypeNames();
        for (int i = 0; i < names.size(); ++i) m.addItem (i + 1, names[i], true, i == type());
        juce::Component::SafePointer<OscTypeButton> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r) { if (safe != nullptr && r > 0 && safe->onPick) safe->onPick (r - 1); });
    }
    APVTS& apvts;
    juce::String id;
};

// ------------------------------------------------------------------ loop / playback mode
struct LoopModeButton final : juce::Component, juce::SettableTooltipClient
{
    LoopModeButton (APVTS& a, int o) : apvts (a), id (ids::osc (o, "loopMode")), typeId (ids::osc (o, "type")) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("Playback: one-shot, loop, ping-pong (granular: hold = the read position stays at SCAN)"); }
    int mode() const { return (int) getParamReal (apvts, id); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (loopModeNames()[juce::jlimit (0, 3, mode())].toUpperCase(), getLocalBounds().withTrimmedRight (12), juce::Justification::centred);
        g.setColour (colours::textDim);
        g.drawText ("v", getLocalBounds().withTrimmedRight (4), juce::Justification::centredRight);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu m;
        const auto names = loopModeNames();
        const int count = (int) getParamReal (apvts, typeId) == 2 ? 4 : 3;      // "Hold" is a granular mode
        for (int i = 0; i < count; ++i) m.addItem (i + 1, names[i], true, i == mode());
        juce::Component::SafePointer<LoopModeButton> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r) { if (safe != nullptr && r > 0) { setParamReal (safe->apvts, safe->id, (float) (r - 1)); safe->repaint(); } });
    }
    APVTS& apvts;
    juce::String id, typeId;
};

// ------------------------------------------------------------------ sample / instrument selector (menu of folders, < > buttons)
struct SampleSelector final : juce::Component, juce::SettableTooltipClient, private juce::Timer
{
    SampleSelector (NuSynthAudioProcessor& p, int o) : proc (p), osc (o)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Click: sample browser. Arrows: previous / next. Drop an audio file on the oscillator to load it.");
        startTimerHz (5);
    }
    ~SampleSelector() override { stopTimer(); }

    int type() const { return proc.getOscSources().typeOf (osc); }
    juce::String currentId() const
    {
        auto id = proc.getOscSources().idFor (osc, type());
        return id;
    }
    void timerCallback() override
    {
        const auto t = text();
        if (t != shown) repaint();
    }
    juce::String text() const
    {
        auto& m = proc.getOscSources();
        auto n = m.currentName (osc);
        if (n.isEmpty()) return SampleLibrary::get().samples().empty() ? "no samples found" : "-";
        return m.isLoading (osc) ? n + " ..." : n;
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        shown = text();
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (shown, getLocalBounds().withTrimmedRight (44).reduced (8, 0), juce::Justification::centred, true);
        g.setColour (colours::textDim);
        g.drawText ("<", getRight() - getX() - 42, 0, 18, getHeight(), juce::Justification::centred);
        g.drawText (">", getRight() - getX() - 22, 0, 18, getHeight(), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.x > getWidth() - 44) { step (e.x > getWidth() - 22 ? 1 : -1); return; }
        showMenu();
    }

    void step (int dir)
    {
        const int t = type();
        if (t < 1) return;
        std::vector<juce::String> ids;
        for (const auto& s : SampleLibrary::get().samples()) ids.push_back (s.id);
        if (ids.empty()) return;
        auto cur = currentId();
        if (cur.isEmpty()) cur = SampleLibrary::get().defaultSampleId();
        int idx = 0;
        for (int i = 0; i < (int) ids.size(); ++i) if (ids[(size_t) i] == cur) { idx = i; break; }
        idx = (idx + dir + (int) ids.size()) % (int) ids.size();
        proc.getOscSources().setId (osc, t, ids[(size_t) idx]);
        repaint();
    }

    void showMenu()
    {
        const int t = type();
        if (t < 1) return;
        struct Item { juce::String id, category, sub, name; };
        auto items = std::make_shared<std::vector<Item>>();
        for (const auto& s : SampleLibrary::get().samples()) items->push_back ({ s.id, s.category, s.sub, s.name });
        const auto cur = currentId();

        juce::PopupMenu root;
        juce::StringArray cats;
        for (const auto& it : *items) cats.addIfNotAlreadyThere (it.category);
        for (const auto& cat : cats)
        {
            juce::PopupMenu sub;
            juce::StringArray subs;
            for (const auto& it : *items) if (it.category == cat && it.sub.isNotEmpty()) subs.addIfNotAlreadyThere (it.sub);
            bool ticked = false;
            for (int i = 0; i < (int) items->size(); ++i)
                if ((*items)[(size_t) i].category == cat && (*items)[(size_t) i].sub.isEmpty())
                {
                    const bool on = (*items)[(size_t) i].id == cur;
                    ticked = ticked || on;
                    sub.addItem (i + 1, (*items)[(size_t) i].name, true, on);
                }
            for (const auto& sn : subs)
            {
                juce::PopupMenu inner;
                bool innerTick = false;
                for (int i = 0; i < (int) items->size(); ++i)
                    if ((*items)[(size_t) i].category == cat && (*items)[(size_t) i].sub == sn)
                    {
                        const bool on = (*items)[(size_t) i].id == cur;
                        innerTick = innerTick || on;
                        inner.addItem (i + 1, (*items)[(size_t) i].name, true, on);
                    }
                sub.addSubMenu (sn, inner, true, nullptr, innerTick);
                ticked = ticked || innerTick;
            }
            root.addSubMenu (cat, sub, true, nullptr, ticked);
        }
        if (cats.isEmpty()) root.addItem (-1, "No samples found - put audio files in Documents/Aron H/NuSynth/Samples", false);
        root.addSeparator();
        root.addItem (100000, "Load Sample...");
        root.addItem (100001, "Rescan sample folders");

        juce::Component::SafePointer<SampleSelector> safe (this);
        root.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, items, t] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r == 100001) { SampleLibrary::get().rescan(); safe->repaint(); return; }
            if (r == 100000) { safe->loadFromDisk(); return; }
            if (r - 1 < (int) items->size()) { safe->proc.getOscSources().setId (safe->osc, t, (*items)[(size_t) (r - 1)].id); safe->repaint(); }
        });
    }

    void loadFromDisk()
    {
        chooser = std::make_shared<juce::FileChooser> ("Load a sample", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        juce::Component::SafePointer<SampleSelector> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (safe == nullptr || ! f.existsAsFile()) return;
            const auto id = SampleLibrary::get().importUserSample (f);                 // copied to ".../Samples/User samples"
            if (id.isNotEmpty()) safe->proc.getOscSources().setId (safe->osc, safe->type(), id);
            safe->repaint();
        });
    }

    NuSynthAudioProcessor& proc;
    int osc;
    juce::String shown;
    std::shared_ptr<juce::FileChooser> chooser;
};

// ------------------------------------------------------------------ sample / spectrum display
struct SampleDisplay final : juce::Component, juce::SettableTooltipClient, private juce::Timer
{
    SampleDisplay (NuSynthAudioProcessor& p, int o) : proc (p), osc (o), apvts (p.apvts)
    {
        setTooltip ("Drag to set SCAN (the position in the sample). With a loop mode: drag the orange lines for the start and end (they also set the region of a one-shot), and drag the flag at the top of a line for the fade.");
        startTimerHz (10);
    }
    ~SampleDisplay() override { stopTimer(); }

    float prm (const char* n) const { return getParamReal (apvts, ids::osc (osc, n)); }
    int type() const { return (int) prm ("type"); }

    float signature() const
    {
        return (float) proc.getOscSources().version (osc) * 7.0f + prm ("position") * 311.0f + prm ("loopStart") + prm ("loopEnd") * 3.0f
               + prm ("loopMode") * 17.0f + (float) type() * 101.0f + (proc.getOscSources().isLoading (osc) ? 1.0f : 0.0f);
    }
    void timerCallback() override { const float s = signature(); if (s != lastSig) { lastSig = s; repaint(); } }

    /** Waveform peaks (and, for the spectral type, a small spectrogram) of the current source - rebuilt only when the data changed. */
    void rebuild (const sosc::Source* src, int width)
    {
        const int ver = proc.getOscSources().version (osc);
        const int t = type();
        const int zoneIdx = 0;
        if (ver == builtVersion && width == builtWidth && t == builtType) return;
        builtVersion = ver; builtWidth = width; builtType = t;
        peaks.clear(); spectro = juce::Image();
        if (src == nullptr || src->zones.empty()) return;
        const auto& z = src->zones[(size_t) zoneIdx];
        const int cols = std::max (8, width);
        peaks.assign ((size_t) cols * 2, 0.0f);
        for (int c = 0; c < cols; ++c)
        {
            const int a = (int) ((long long) z.length * c / cols), b = std::max (a + 1, (int) ((long long) z.length * (c + 1) / cols));
            float mn = 0.0f, mx = 0.0f;
            const int stride = std::max (1, (b - a) / 64);
            for (int i = a; i < b && i < z.length; i += stride)
            {
                float v = z.d[0][(size_t) i];
                if (z.channels > 1) v = 0.5f * (v + z.d[1][(size_t) i]);
                mn = std::min (mn, v); mx = std::max (mx, v);
            }
            peaks[(size_t) c * 2] = mn; peaks[(size_t) c * 2 + 1] = mx;
        }
        if (t == 3 && z.length > 1024)
        {
            const int N = 512, nCols = 96, nRows = 40;
            spectro = juce::Image (juce::Image::ARGB, nCols, nRows, true);
            std::vector<std::complex<float>> buf ((size_t) N);
            for (int c = 0; c < nCols; ++c)
            {
                const long centre = (long) ((double) c / (nCols - 1) * (double) (z.length - 1));
                for (int i = 0; i < N; ++i)
                {
                    const long k = centre - N / 2 + i;
                    const float w = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N);
                    buf[(size_t) i] = std::complex<float> ((k >= 0 && k < z.length) ? z.d[0][(size_t) k] * w : 0.0f, 0.0f);
                }
                sosc::fft (buf, false);
                for (int r = 0; r < nRows; ++r)
                {
                    const float f0 = std::pow ((float) (N / 2 - 2), (float) r / (float) nRows), f1 = std::pow ((float) (N / 2 - 2), (float) (r + 1) / (float) nRows);
                    float m = 0.0f;
                    for (int k = (int) f0 + 1; k <= (int) f1 + 1 && k < N / 2; ++k) m = std::max (m, std::abs (buf[(size_t) k]));
                    const float db = juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (m / (float) N * 8.0f + 1.0e-6f) + 70.0f) / 70.0f);
                    spectro.setPixelAt (c, nRows - 1 - r, juce::Colour::fromHSV (0.38f - 0.12f * db, 0.85f, db * 0.95f, 1.0f));
                }
            }
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        drawDisplayBackground (g, b);
        b = b.reduced (4.0f);
        const auto* src = proc.getOscSources().source (osc);
        const int t = type();
        rebuild (src, (int) b.getWidth());

        if (src == nullptr || src->zones.empty())
        {
            g.setColour (colours::textDim);
            g.setFont (juce::FontOptions (11.0f));
            g.drawFittedText (proc.getOscSources().isLoading (osc) ? "loading ..." : "No samples found.\nPut audio files in\nDocuments/Aron H/NuSynth/Samples", b.toNearestInt(), juce::Justification::centred, 3);
            return;
        }

        if (t == 3 && spectro.isValid())
        {
            g.drawImage (spectro, b, juce::RectanglePlacement::stretchToFit);
        }
        else
        {
            const float mid = b.getCentreY(), hh = b.getHeight() * 0.48f;
            g.setColour (juce::Colour (0xff7ed957));
            const int cols = (int) peaks.size() / 2;
            for (int c = 0; c < cols; ++c)
            {
                const float x = b.getX() + (float) c * b.getWidth() / (float) cols;
                g.drawVerticalLine ((int) x, mid - peaks[(size_t) c * 2 + 1] * hh - 0.5f, mid - peaks[(size_t) c * 2] * hh + 0.5f);
            }
        }

        if (t >= 1)                                                // SCAN marker + loop region
        {
            if (loopActive())
            {
                const float a = std::min (prm ("loopStart"), prm ("loopEnd")) * 0.01f, e = std::max (prm ("loopStart"), prm ("loopEnd")) * 0.01f;
                const float xa = b.getX() + b.getWidth() * a, xe = b.getX() + b.getWidth() * e;
                g.setColour (colours::accent.withAlpha (0.14f));
                g.fillRect (xa, b.getY(), xe - xa, b.getHeight());
                const float xf = (xe - xa) * 0.5f * prm ("loopFade") * 0.01f, xi = (xe - xa) * 0.5f * prm ("loopFadeIn") * 0.01f;      // end / start fades
                if (t == 1 && xf > 1.0f)
                {
                    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, xe - xf, 0.0f, juce::Colour (0xffffa94d).withAlpha (0.45f), xe, 0.0f, false));
                    g.fillRect (xe - xf, b.getY(), xf, b.getHeight());
                }
                if (t == 1 && xi > 1.0f)
                {
                    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffa94d).withAlpha (0.45f), xa, 0.0f, juce::Colours::transparentBlack, xa + xi, 0.0f, false));
                    g.fillRect (xa, b.getY(), xi, b.getHeight());
                }
                const juce::Colour lc (0xffffa94d);                                       // the two loop lines (draggable)
                g.setColour (lc);
                g.drawVerticalLine ((int) xa, b.getY(), b.getBottom());
                g.drawVerticalLine ((int) xe, b.getY(), b.getBottom());
                juce::Path hs, he;
                hs.addTriangle (xa, b.getY(), xa + 8.0f, b.getY(), xa, b.getY() + 9.0f);
                he.addTriangle (xe, b.getY(), xe - 8.0f, b.getY(), xe, b.getY() + 9.0f);
                g.fillPath (hs); g.fillPath (he);
                if (t == 1)                                                              // the flags: drag a flag away from its line = fade-in (start) / cross-fade or fade-out (end)
                {
                    g.setColour (juce::Colour (0xffffe08a));
                    juce::Path fs, fe;
                    fs.addTriangle (xa + xi, b.getY(), xa + xi + 9.0f, b.getY() + 5.0f, xa + xi, b.getY() + 10.0f);
                    fe.addTriangle (xe - xf, b.getY(), xe - xf - 9.0f, b.getY() + 5.0f, xe - xf, b.getY() + 10.0f);
                    g.fillPath (fs); g.fillPath (fe);
                    if (xi > 1.0f) g.drawLine (xa, b.getBottom(), xa + xi, b.getY() + 5.0f, 1.0f);
                    if (xf > 1.0f) g.drawLine (xe - xf, b.getY() + 5.0f, xe, b.getBottom(), 1.0f);
                }
            }
            const float x = b.getX() + b.getWidth() * juce::jlimit (0.0f, 1.0f, prm ("position"));
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawVerticalLine ((int) x, b.getY(), b.getBottom());
        }
    }

    bool loopActive() const
    {
        const int t = type(), mode = (int) prm ("loopMode");
        return t == 1 || (t == 2 && (mode == 1 || mode == 2));                  // Sample: start / end lines in EVERY mode (one-shot plays that region)
    }

    void setScan (const juce::MouseEvent& e)
    {
        const int t = type();
        if (t < 1) return;
        if (dragMarker >= 3)                                                   // dragging a flag: 3 = end fade, 4 = start fade
        {
            const float w = std::max (1.0f, (float) getWidth() - 8.0f);
            const float xa = 4.0f + w * std::min (prm ("loopStart"), prm ("loopEnd")) * 0.01f, xe = 4.0f + w * std::max (prm ("loopStart"), prm ("loopEnd")) * 0.01f;
            const float half = std::max (1.0f, (xe - xa) * 0.5f);
            if (dragMarker == 3) setParamReal (apvts, ids::osc (osc, "loopFade"), juce::jlimit (0.0f, 100.0f, (xe - e.position.x) / half * 100.0f));
            else                 setParamReal (apvts, ids::osc (osc, "loopFadeIn"), juce::jlimit (0.0f, 100.0f, (e.position.x - xa) / half * 100.0f));
            repaint();
            return;
        }
        if (dragMarker != 0)                                                   // dragging a loop line
        {
            const float v = juce::jlimit (0.0f, 100.0f, (e.position.x - 4.0f) / std::max (1.0f, (float) getWidth() - 8.0f) * 100.0f);
            const char* id = dragMarker == 1 ? "loopStart" : "loopEnd";
            setParamReal (apvts, ids::osc (osc, id), v);
            repaint();
            return;
        }
        const float v = juce::jlimit (0.0f, 1.0f, (e.position.x - 4.0f) / std::max (1.0f, (float) getWidth() - 8.0f));
        setParamReal (apvts, ids::osc (osc, "position"), v);
        repaint();
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragMarker = 0;
        if (loopActive())                                                      // grab the nearer loop line when the click is close to one
        {
            const float w = std::max (1.0f, (float) getWidth() - 8.0f);
            const float xa = 4.0f + w * prm ("loopStart") * 0.01f, xe = 4.0f + w * prm ("loopEnd") * 0.01f;
            const float half = (xe - xa) * 0.5f;
            const float xsf = xa + half * prm ("loopFadeIn") * 0.01f, xef = xe - half * prm ("loopFade") * 0.01f;       // the flag tips
            const float da = std::abs (e.position.x - xa), de = std::abs (e.position.x - xe);
            const float dsf = std::abs (e.position.x - xsf), def = std::abs (e.position.x - xef);
            if (type() == 1 && e.position.y < 16.0f && std::min (dsf, def) < 10.0f) dragMarker = dsf <= def ? 4 : 3;      // the flags at the top of the lines
            else if (std::min (da, de) < 8.0f) dragMarker = da <= de ? 1 : 2;
        }
        setScan (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { setScan (e); }
    void mouseUp (const juce::MouseEvent&) override { dragMarker = 0; }

    NuSynthAudioProcessor& proc;
    int osc;
    APVTS& apvts;
    float lastSig = -1.0f;
    int dragMarker = 0;                         // 0 none, 1 loop start, 2 loop end
    int builtVersion = -1, builtWidth = -1, builtType = -1;
    std::vector<float> peaks;
    juce::Image spectro;
};

// ------------------------------------------------------------------ filter routing of one oscillator ("F1" button + popup with the 1 <-> 2 mix knob)
struct FilterRoutePopup final : juce::Component
{
    FilterRoutePopup (APVTS& a, int o) : apvts (a), routeId (ids::route (juce::String ("osc") + juce::String::charToString ((juce::juce_wchar) ('A' + o)))), mixId (routeId + "_mix")
    {
        // old routings become a mix position (so the knob always shows what is happening)
        const int r = (int) getParamReal (apvts, routeId);
        if (r == 1) { setParamReal (apvts, mixId, 0.0f); setParamReal (apvts, routeId, 5.0f); }
        else if (r == 2) { setParamReal (apvts, mixId, 1.0f); setParamReal (apvts, routeId, 5.0f); }
        else if (r == 3) { setParamReal (apvts, mixId, 0.5f); setParamReal (apvts, routeId, 5.0f); }

        mode.addItem ("Filter Mix", 1);
        mode.addItem ("Series (1 > 2)", 2);
        mode.addItem ("Bypass", 3);
        const int rr = (int) getParamReal (apvts, routeId);
        mode.setSelectedId (rr == 4 ? 2 : (rr == 0 ? 3 : 1), juce::dontSendNotification);
        mode.onChange = [this]
        {
            const int id = mode.getSelectedId();
            setParamReal (apvts, routeId, id == 2 ? 4.0f : (id == 3 ? 0.0f : 5.0f));
        };
        addAndMakeVisible (mode);

        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        knob.setScrollWheelEnabled (false);
        attach = std::make_unique<juce::SliderParameterAttachment> (*P (apvts, mixId), knob, nullptr);
        knob.onValueChange = [this]
        {
            const int r = (int) getParamReal (apvts, routeId);
            if (r != 5) { setParamReal (apvts, routeId, 5.0f); mode.setSelectedId (1, juce::dontSendNotification); }
        };
        addAndMakeVisible (knob);
        setSize (170, 124);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panelDark);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ("FILTER", 8, 4, 60, 14, juce::Justification::centredLeft);
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        const auto k = knob.getBounds();
        g.drawText ("1", k.getX() - 14, k.getBottom() - 16, 14, 14, juce::Justification::centred);
        g.drawText ("2", k.getRight(), k.getBottom() - 16, 14, 14, juce::Justification::centred);
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText ("left = filter 1, middle = both, right = filter 2", getLocalBounds().removeFromBottom (14), juce::Justification::centred);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        r.removeFromTop (14);
        mode.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        r.removeFromBottom (14);
        knob.setBounds (r.withSizeKeepingCentre (64, 64));
    }
    APVTS& apvts;
    juce::String routeId, mixId;
    juce::ComboBox mode;
    juce::Slider knob;
    std::unique_ptr<juce::SliderParameterAttachment> attach;
};

struct FilterRouteButton final : juce::Component, juce::SettableTooltipClient, private juce::Timer
{
    FilterRouteButton (APVTS& a, int o) : apvts (a), osc (o), routeId (ids::route (juce::String ("osc") + juce::String::charToString ((juce::juce_wchar) ('A' + o)))), mixId (routeId + "_mix")
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Filter routing of this oscillator: mix between filter 1 and filter 2, series or bypass");
        startTimerHz (6);
    }
    ~FilterRouteButton() override { stopTimer(); }

    juce::String text() const
    {
        const int r = (int) getParamReal (apvts, routeId);
        const float m = getParamReal (apvts, mixId);
        if (r == 0) return "BYP";
        if (r == 1) return "F1";
        if (r == 2) return "F2";
        if (r == 3) return "F1+2";
        if (r == 4) return "SER";
        return m < 0.08f ? "F1" : (m > 0.92f ? "F2" : (std::abs (m - 0.5f) < 0.08f ? "F1+2" : "F1>2"));
    }
    void timerCallback() override { if (text() != shown) repaint(); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        shown = text();
        g.setColour (colours::accent);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (shown, getLocalBounds().withTrimmedRight (10), juce::Justification::centred);
        g.setColour (colours::textDim);
        g.drawText (">", getLocalBounds().withTrimmedRight (3), juce::Justification::centredRight);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        juce::CallOutBox::launchAsynchronously (std::make_unique<FilterRoutePopup> (apvts, osc), getScreenBounds(), nullptr);
    }
    APVTS& apvts;
    int osc;
    juce::String routeId, mixId, shown;
};

// ------------------------------------------------------------------ spectral filter box (curve of the selected type; click = choose Low / High / Band pass)
struct SpecFilterBox final : juce::Component, juce::SettableTooltipClient, private juce::Timer
{
    SpecFilterBox (APVTS& a, int o) : apvts (a), typeId (ids::osc (o, "specFilter")), cutId (ids::osc (o, "specCut"))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Spectral filter type (click). CUT and MIX are the knobs next to it.");
        startTimerHz (10);
    }
    ~SpecFilterBox() override { stopTimer(); }
    void timerCallback() override { const float s = getParamReal (apvts, typeId) * 10.0f + getParamReal (apvts, cutId); if (s != lastSig) { lastSig = s; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (2.0f, 6.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        const int t = (int) getParamReal (apvts, typeId);
        const float cut = getParamReal (apvts, cutId);
        juce::Path p;
        const auto r = b.reduced (6.0f, 8.0f);
        for (int i = 0; i <= 60; ++i)
        {
            const float x = (float) i / 60.0f;
            float y;
            const float c = 0.1f + cut * 0.8f;
            auto slope = [] (float d) { return 1.0f / (1.0f + std::exp (d * 14.0f)); };
            if (t == 0)      y = slope (x - c);
            else if (t == 1) y = slope (c - x);
            else             y = slope (x - std::min (0.97f, c + 0.15f)) * slope (std::max (0.03f, c - 0.2f) - x);
            const float px = r.getX() + x * r.getWidth(), py = r.getBottom() - y * r.getHeight();
            if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        g.setColour (colours::accent);
        g.strokePath (p, juce::PathStrokeType (1.8f));
        g.setColour (colours::textDim);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText (specFilterNames()[juce::jlimit (0, 2, t)].toUpperCase(), getLocalBounds().removeFromBottom (11), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu m;
        const auto names = specFilterNames();
        const int cur = (int) getParamReal (apvts, typeId);
        for (int i = 0; i < names.size(); ++i) m.addItem (i + 1, names[i], true, i == cur);
        juce::Component::SafePointer<SpecFilterBox> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r) { if (safe != nullptr && r > 0) { setParamReal (safe->apvts, safe->typeId, (float) (r - 1)); safe->repaint(); } });
    }
    APVTS& apvts;
    juce::String typeId, cutId;
    float lastSig = -1.0f;
};
}
