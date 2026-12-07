#pragma once
#include "Widgets.h"
#include "Displays.h"
#include "FxGraphs.h"
#include "WaveWidgets.h"
#include "OscWidgets.h"
#include "ArpClipEditor.h"
#include "ImportMenu.h"
#include "BottomBar.h"
#include "Parameters/FxSpecs.h"
#include "PluginProcessor.h"
#include <map>
#include <algorithm>

namespace nusynth::ui
{
// ------------------------------------------------------------------ OSC A / B / C
inline bool isAudioFile (const juce::String& name)
{
    static const char* ext[] = { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg", ".m4a" };
    for (auto* e : ext) if (name.endsWithIgnoreCase (e)) return true;
    return false;
}

/** The warp selector of an oscillator: one button, a menu with the warp types grouped like Serum 2
    (Off / Sync / Alt Warp > / Filter > / Distortion > / FM > / PD > / AM > / RM >; FM, PD, AM and RM pick their source in the sub-menu). */
struct WarpMenuButton final : juce::Component, juce::SettableTooltipClient, private juce::Timer
{
    WarpMenuButton (APVTS& a, int o, int slot = 0)
        : apvts (a), osc (o), modeId (ids::osc (o, slot == 0 ? "warpMode" : "warp2Mode")), srcId (ids::osc (o, slot == 0 ? "warpSrc" : "warp2Src"))
    {
        setTooltip ("Warp type. FM / PD / AM / RM take their signal from another oscillator, the sub, the noise or a filter");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        startTimerHz (10);
    }
    ~WarpMenuButton() override { stopTimer(); }

    int mode() const { return (int) getParamReal (apvts, modeId); }
    int src() const  { return (int) getParamReal (apvts, srcId); }

    void timerCallback() override { const auto t = warpDisplayText (mode(), src()); if (t != shown) repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colours::panelDark);
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (mode() == WM_Off ? colours::outline : colours::accent.withAlpha (0.8f));
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        shown = warpDisplayText (mode(), src());
        g.setColour (mode() == WM_Off ? colours::textDim : colours::text);
        g.setFont (juce::FontOptions (11.5f));
        g.drawText (shown, getLocalBounds().reduced (8, 0).withTrimmedRight (14), juce::Justification::centredLeft, true);
        g.setColour (colours::textDim);
        g.drawText ("v", getLocalBounds().withTrimmedRight (6), juce::Justification::centredRight);
    }

    void mouseDown (const juce::MouseEvent&) override { showMenu(); }

    void showMenu()
    {
        const int cur = mode(), curSrc = src();
        auto idOf = [] (int m, int s) { return 1000 + m * 10 + s; };
        juce::PopupMenu root;
        root.addItem (idOf (WM_Off, 0), "Off", true, cur == WM_Off);
        root.addItem (idOf (WM_Sync, 0), "Sync", true, cur == WM_Sync);
        for (const char* group : { "Alt Warp", "Filter", "Distortion" })
        {
            juce::PopupMenu sub;
            bool ticked = false;
            for (const auto& it : warpMenuItems())
                if (juce::String (it.group) == group) { sub.addItem (idOf (it.mode, 0), it.label, true, cur == it.mode); ticked = ticked || cur == it.mode; }
            root.addSubMenu (group, sub, true, nullptr, ticked);
        }
        const auto sources = warpSourceNames();
        const struct { int mode; const char* name; } srcModes[4] = { { WM_FM, "FM" }, { WM_PD, "PD" }, { WM_AM, "AM" }, { WM_RM, "RM" } };
        for (const auto& sm : srcModes)
        {
            juce::PopupMenu sub;
            for (int si = 0; si < sources.size(); ++si)
                sub.addItem (idOf (sm.mode, si), sources[si], si != osc, cur == sm.mode && curSrc == si);     // (an oscillator cannot modulate itself)
            root.addSubMenu (sm.name, sub, true, nullptr, cur == sm.mode);
        }
        juce::Component::SafePointer<WarpMenuButton> safe (this);
        root.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
        {
            if (safe == nullptr || r < 1000) return;
            const int m = (r - 1000) / 10, si = (r - 1000) % 10;
            setParamReal (safe->apvts, safe->modeId, (float) m);
            if (warpUsesSource (m)) setParamReal (safe->apvts, safe->srcId, (float) si);
            safe->repaint();
        });
    }

    APVTS& apvts;
    int osc;
    juce::String modeId, srcId, shown;
};

struct OscPanel final : Panel, juce::FileDragAndDropTarget, private juce::Timer
{
    OscPanel (NuSynthAudioProcessor& p, int o)
        : Panel (juce::String ("OSC ") + juce::String::charToString ((juce::juce_wchar) ('A' + o))), proc (p), oscIndex (o), display (p.apvts, o),
          sampleDisplay (p, o), sampleSel (p, o), wave (p.apvts, o), typeBtn (p.apvts, o), routeBtn (p.apvts, o),
          warpMenu1 (p.apvts, o, 0), warpMenu2 (p.apvts, o, 1), loopBtn (p.apvts, o), specBox (p.apvts, o),
          level (p.apvts, ids::osc (o, "level"), "LEVEL"), pan (p.apvts, ids::osc (o, "pan"), "PAN"),
          position (p.apvts, ids::osc (o, "position"), "WT POS"),
          warp (p.apvts, ids::osc (o, "warp"), "1"), warp2 (p.apvts, ids::osc (o, "warp2"), "2"),
          detune (p.apvts, ids::osc (o, "detune"), "DETUNE"), blend (p.apvts, ids::osc (o, "blend"), "BLEND"), spread (p.apvts, ids::osc (o, "spread"), "SPREAD"),
          specCut (p.apvts, ids::osc (o, "specCut"), "CUT"), specMix (p.apvts, ids::osc (o, "specMix"), "MIX"),
          gDens (p.apvts, ids::osc (o, "gDens"), "DENS"), gLen (p.apvts, ids::osc (o, "gLen"), "LENGTH"), gOffset (p.apvts, ids::osc (o, "gOffset"), "OFFSET"),
          gDir (p.apvts, ids::osc (o, "gDir"), "DIR"), gPitch (p.apvts, ids::osc (o, "gPitch"), "PITCH"),
          gRand1 (p.apvts, ids::osc (o, "gRand1"), "RAND"), gRand2 (p.apvts, ids::osc (o, "gRand2"), "RAND"), gRand3 (p.apvts, ids::osc (o, "gRand3"), "RAND"),
          oct (p.apvts, ids::osc (o, "pitch"), "OCT"), sem (p.apvts, ids::osc (o, "pitch"), "SEM"),
          fin (p.apvts, ids::osc (o, "fine"), "FIN"), crs (p.apvts, ids::osc (o, "coarse"), "CRS"),
          voices (p.apvts, ids::osc (o, "unison"), "UNISON"), phase (p.apvts, ids::osc (o, "phase"), "PHASE", 0, " deg"),
          loopStart (p.apvts, ids::osc (o, "loopStart"), "LS"), loopEnd (p.apvts, ids::osc (o, "loopEnd"), "LE"), loopFade (p.apvts, ids::osc (o, "loopFade"), "XFADE", 0, " %")
    {
        display.onLoadFile = [this] (int slot, const juce::File& f) { importDropped (slot, f, true); };
        addPower (p.apvts, ids::osc (o, "on"));
        pencil.onClick = [this] { if (auto* h = findParentComponentOfClass<HarmonicHost>()) h->openHarmonicEditor (oscIndex); };
        addAndMakeVisible (pencil);

        oct.show = [] (float v) { return std::trunc (v / 12.0f); };
        oct.make = [] (float n, float v) { return n * 12.0f + (v - 12.0f * std::trunc (v / 12.0f)); };
        sem.show = [] (float v) { return v - 12.0f * std::trunc (v / 12.0f); };
        sem.make = [] (float n, float v) { return 12.0f * std::trunc (v / 12.0f) + juce::jlimit (-11.0f, 11.0f, n); };
        sem.signedText = fin.signedText = crs.signedText = true;
        crs.decimals = 1;

        typeBtn.onPick = [this] (int t) { applyType (t); };

        for (juce::Component* c : std::initializer_list<juce::Component*> { &display, &sampleDisplay, &sampleSel, &wave, &typeBtn, &routeBtn, &warpMenu1, &warpMenu2, &loopBtn, &specBox,
                                                                           &level, &pan, &position, &warp, &warp2, &detune, &blend, &spread, &specCut, &specMix,
                                                                           &gDens, &gLen, &gOffset, &gDir, &gPitch, &gRand1, &gRand2, &gRand3,
                                                                           &oct, &sem, &fin, &crs, &voices, &phase, &loopStart, &loopEnd, &loopFade })
            addAndMakeVisible (c);
        dynamicParts = { &warpMenu1, &warpMenu2, &loopBtn, &specBox, &level, &pan, &position, &warp, &warp2, &detune, &blend, &spread, &specCut, &specMix,
                         &gDens, &gLen, &gOffset, &gDir, &gPitch, &gRand1, &gRand2, &gRand3, &voices, &phase, &loopStart, &loopEnd, &loopFade };
        shownType = currentType();
        startTimerHz (8);
    }
    ~OscPanel() override { stopTimer(); }

    int currentType() const { return juce::jlimit (0, 3, (int) getParamReal (proc.apvts, ids::osc (oscIndex, "type"))); }

    void timerCallback() override
    {
        const int t = currentType();
        if (t != shownType) { shownType = t; resized(); repaint(); }
    }

    /** Switching the type also puts the knobs that change their meaning (WT POS / TIMBRE / SCAN) and the playback mode on sensible values. */
    void applyType (int t)
    {
        const int old = currentType();
        setParamReal (proc.apvts, ids::osc (oscIndex, "type"), (float) t);
        if (old != t)
        {
            static const float pos[4] = { 1.0f, 0.0f, 0.35f, 0.0f };
            setParamReal (proc.apvts, ids::osc (oscIndex, "position"), pos[t]);
        }
        const int lm = (int) getParamReal (proc.apvts, ids::osc (oscIndex, "loopMode"));
        if (t == 2 && old != 2) setParamReal (proc.apvts, ids::osc (oscIndex, "loopMode"), 3.0f);
        else if (t != 2 && lm == 3) setParamReal (proc.apvts, ids::osc (oscIndex, "loopMode"), 0.0f);
        proc.getOscSources().check();
        shownType = t;
        resized();
        repaint();
    }

    // ---- drag & drop: an audio file dropped on this oscillator becomes its sample (Multisample / Sample / Granular / Spectral) or its wavetable
    bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() > 0 && isAudioFile (files[0]); }
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dragOver = false;
        repaint();
        if (files.size() == 0) return;
        if (currentType() >= 1)
        {
            const auto id = SampleLibrary::get().importUserSample (juce::File (files[0]));
            if (id.isNotEmpty()) proc.getOscSources().setId (oscIndex, currentType(), id);
            return;
        }
        const int cur = (int) getParamReal (proc.apvts, ids::osc (oscIndex, "wavetable"));
        const int slot = WavetableBank::isUserIndex (cur) ? cur - WavetableBank::kFirstUser : oscIndex;            // OSC A -> User 1, B -> User 2, C -> User 3
        importDropped (slot, juce::File (files[0]), true);
    }

    void importDropped (int slot, const juce::File& f, bool askMode)
    {
        auto done = [this, slot] (bool ok)
        {
            if (! ok) return;
            setParamReal (proc.apvts, ids::osc (oscIndex, "wavetable"), (float) (WavetableBank::kFirstUser + slot));
            ++display.editStamp;
            display.repaint();
        };
        if (! askMode) { done (proc.getUserContent().importWave (slot, f, UserContent::ImportMode::Default)); return; }
        juce::Component::SafePointer<OscPanel> safe (this);
        showWavetableImportMenu (&display, [safe, slot, f, done] (UserContent::ImportMode m)
        {
            if (safe != nullptr) done (safe->proc.getUserContent().importWave (slot, f, m));
        });
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! dragOver) return;
        g.setColour (colours::accent.withAlpha (0.18f));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 8.0f);
        g.setColour (colours::accent);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 8.0f, 2.0f);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (currentType() >= 1 ? "Drop to load as sample" : "Drop to import as wavetable", getLocalBounds(), juce::Justification::centred);
    }

    struct Cell { juce::Component* c; float w; int fixedH; };
    struct RowSpec { float h; std::vector<Cell> cells; };

    void layoutRows (juce::Rectangle<int> area, const std::vector<RowSpec>& rows)
    {
        float total = 0.0f;
        for (const auto& r : rows) total += r.h;
        float y = (float) area.getY();
        for (const auto& r : rows)
        {
            const int rh = (int) ((float) area.getHeight() * r.h / total);
            float sw = 0.0f;
            for (const auto& c : r.cells) sw += c.w;
            float x = (float) area.getX();
            for (const auto& c : r.cells)
            {
                const int cw = (int) ((float) area.getWidth() * c.w / sw);
                juce::Rectangle<int> cell ((int) x, (int) y, cw, rh);
                if (c.fixedH > 0) cell = cell.withSizeKeepingCentre (std::max (8, cw - 4), std::min (c.fixedH, rh));
                c.c->setBounds (cell);
                c.c->setVisible (true);
                x += (float) cw;
            }
            y += (float) rh;
        }
    }

    void resized() override
    {
        placeHeader();
        {
            auto h = getLocalBounds().reduced (8, 4).removeFromTop (20);
            routeBtn.setBounds (h.removeFromRight (50));
            h.removeFromRight (4);
            const int x0 = power != nullptr ? power->getRight() + 6 : 80;
            typeBtn.setBounds (juce::Rectangle<int> (x0, h.getY(), std::max (40, h.getRight() - x0), h.getHeight()));
        }
        const int t = shownType;
        auto r = content();
        auto d = r.removeFromTop ((int) ((float) r.getHeight() * 0.24f));
        display.setVisible (t == 0); pencil.setVisible (t == 0); wave.setVisible (t == 0);
        sampleDisplay.setVisible (t != 0); sampleSel.setVisible (t != 0);
        display.setBounds (d); sampleDisplay.setBounds (d);
        pencil.setBounds (d.getRight() - 24, d.getY() + 3, 20, 20);
        pencil.toFront (false);                   // must sit above the wave display
        r.removeFromTop (3);
        auto sel = r.removeFromTop (22);
        wave.setBounds (sel); sampleSel.setBounds (sel);
        r.removeFromTop (3);
        row (r.removeFromTop (20), { &oct, &sem, &fin, &crs });
        r.removeFromTop (3);

        for (auto* c : dynamicParts) c->setVisible (false);
        static const char* posName[4] = { "WT POS", "SCAN", "SCAN", "SCAN" };
        position.setLabel (posName[t]);
        const int B = 22;                                       // height of number bars / menus inside a taller row
        auto K = [] (juce::Component& c, float w = 1.0f) { return Cell { &c, w, 0 }; };
        auto F = [B] (juce::Component& c, float w = 1.0f, int h = 0) { return Cell { &c, w, h > 0 ? h : B }; };
        const RowSpec warps { 1.5f, { K (warp, 0.8f), F (warpMenu1, 1.7f, 24), F (warpMenu2, 1.7f, 24), K (warp2, 0.8f) } };
        switch (t)
        {
            case 0: layoutRows (r, { { 2.1f, { K (position), F (voices, 1.25f), K (detune), K (blend), K (pan), K (level) } }, warps,
                                     { 1.4f, { F (phase, 1.6f), K (spread) } } }); break;
            case 1: layoutRows (r, { { 2.1f, { K (position), F (voices, 1.25f), K (detune), K (blend), K (pan), K (level) } }, warps,
                                     { 1.4f, { F (loopBtn, 1.6f), K (spread) } } }); break;      // (loop start / end / cross-fade are set on the waveform)
            case 2: layoutRows (r, { { 2.0f, { K (position), K (gDens), K (gLen), K (pan), K (level) } },
                                     { 2.0f, { K (gOffset), K (gDir), K (gPitch), K (gRand1), K (gRand2), K (gRand3) } },
                                     { 1.0f, { F (loopBtn, 1.5f), F (voices, 1.3f), K (detune), K (spread) } }, warps }); break;
            default: layoutRows (r, { { 2.1f, { K (position), K (specCut), K (specBox, 1.7f), K (specMix), K (pan), K (level) } }, warps,
                                      { 1.4f, { F (voices, 1.25f), K (detune), K (blend), K (spread) } } }); break;
        }
    }

    NuSynthAudioProcessor& proc;
    int oscIndex;
    int shownType = 0;
    bool dragOver = false;
    WaveDisplay display;
    SampleDisplay sampleDisplay;
    SampleSelector sampleSel;
    PencilButton pencil;
    WaveSelector wave;
    OscTypeButton typeBtn;
    FilterRouteButton routeBtn;
    WarpMenuButton warpMenu1, warpMenu2;
    LoopModeButton loopBtn;
    SpecFilterBox specBox;
    ParamKnob level, pan, position, warp, warp2, detune, blend, spread, specCut, specMix, gDens, gLen, gOffset, gDir, gPitch, gRand1, gRand2, gRand3;
    NumberBar oct, sem, fin, crs, voices, phase, loopStart, loopEnd, loopFade;
    std::vector<juce::Component*> dynamicParts;
};

// ------------------------------------------------------------------ Noise
struct NoisePanel final : Panel, juce::FileDragAndDropTarget
{
    explicit NoisePanel (NuSynthAudioProcessor& p)
        : Panel ("NOISE OSC"), proc (p), display (p.apvts, p.getNoiseSample()), selector (p.apvts, ids::noiseType),
          loop (p.apvts, ids::noiseLoop, "LOOP"),
          cutoff (p.apvts, ids::noiseCutoff, "Filter"), hp (p.apvts, ids::noiseHP, "HP"), lp (p.apvts, ids::noiseLP, "LP"), level (p.apvts, ids::noiseLevel, "Level"),
          pitch (p.apvts, ids::noisePitch, "Pitch"), fine (p.apvts, ids::noiseFine, "Fine"), pan (p.apvts, ids::noisePan, "Pan")
    {
        addPower (p.apvts, ids::noiseOn);
        {   // menu order: Analog (the old basic noises + the analog set), Organic, S2 Noises, then Sample (parameter indices stay unchanged for old presets)
            constexpr int a0 = catalog::kFirstExtraNoise, b0 = a0 + catalog::kNoiseA, o0 = b0 + catalog::kNoiseB, end = o0 + catalog::kNoiseOrg;
            ChoiceSelector::Group analog { "Analog", { 0, 1, 2, 3, 4 } }, organic { "Organic", {} }, s2 { "S2 Noises", {} }, sampleItem { {}, { 5 } };
            for (int i = a0; i < b0; ++i) analog.items.push_back (i);
            for (int i = b0; i < o0; ++i) s2.items.push_back (i);
            for (int i = o0; i < end; ++i) organic.items.push_back (i);
            selector.groups = { analog, organic, s2, sampleItem };
        }
        loadButton.setButtonText ("LOAD");
        loadButton.setTooltip ("Sample menu: factory noise samples, or load your own audio file (or drop a file here)");
        loop.setTooltip ("Sample playback: lit = loop, off = one-shot");
        loadButton.onClick = [this] { showSampleMenu(); };
        for (juce::Component* c : std::initializer_list<juce::Component*> { &display, &selector, &loadButton, &loop, &cutoff, &hp, &lp, &level, &pitch, &fine, &pan })
            addAndMakeVisible (c);
    }

    /** Sample menu of the noise oscillator: the factory noise folders (Attacks_Kick, Attacks_Misc, FP_Inharms ...) first, then every other sample folder, then "Load Sample...". */
    void showSampleMenu()
    {
        struct Item { juce::File file; };
        auto items = std::make_shared<std::vector<juce::File>>();
        juce::PopupMenu root;
        const auto all = SampleLibrary::get().samples();
        juce::StringArray noiseSubs, others;
        for (const auto& e : all)
        {
            if (e.category == "Noises") noiseSubs.addIfNotAlreadyThere (e.sub.isEmpty() ? juce::String ("Noises") : e.sub);
            else others.addIfNotAlreadyThere (e.category);
        }
        auto addFolder = [&] (juce::PopupMenu& menu, const juce::String& name, auto&& match)
        {
            juce::PopupMenu sub;
            for (const auto& e : all)
                if (match (e)) { items->push_back (e.file); sub.addItem ((int) items->size(), e.name); }
            menu.addSubMenu (name, sub);
        };
        for (const auto& sn : noiseSubs)
            addFolder (root, sn, [&] (const SampleLibrary::Sample& e) { return e.category == "Noises" && (e.sub.isEmpty() ? juce::String ("Noises") : e.sub) == sn; });
        if (! others.isEmpty())
        {
            root.addSeparator();
            for (const auto& c : others) addFolder (root, c, [&] (const SampleLibrary::Sample& e) { return e.category == c; });
        }
        if (all.empty()) root.addItem (-1, "No factory samples found", false);
        root.addSeparator();
        root.addItem (100000, "Load Sample...");
        juce::Component::SafePointer<NoisePanel> safe (this);
        root.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&loadButton), [safe, items] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r == 100000)
            {
                safe->chooser = std::make_shared<juce::FileChooser> ("Choose a sample for the noise oscillator", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
                safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
                {
                    if (safe != nullptr && fc.getResult().existsAsFile()) safe->loadSample (fc.getResult());
                });
                return;
            }
            if (r - 1 < (int) items->size()) safe->loadSample ((*items)[(size_t) (r - 1)]);
        });
    }

    void loadSample (const juce::File& fIn)
    {
        auto f = fIn;
        if (const auto id = SampleLibrary::get().importUserSample (fIn); id.isNotEmpty()) f = SampleLibrary::get().fileFor (id);      // your own files are kept in "User samples"
        if (proc.getUserContent().loadNoiseSample (f))
            setParamReal (proc.apvts, ids::noiseType, 5.0f);        // switch to "Sample"
    }

    bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() > 0 && isAudioFile (files[0]); }
    void filesDropped (const juce::StringArray& files, int, int) override { loadSample (juce::File (files[0])); }

    void resized() override
    {
        placeHeader();
        auto r = content();
        display.setBounds (r.removeFromTop ((int) ((float) r.getHeight() * 0.27f)));
        r.removeFromTop (3);
        auto selRow = r.removeFromTop (24);                       // (LOAD / LOOP live here, so they can never cover the on / off button in the header)
        loop.setBounds (selRow.removeFromRight (44));
        selRow.removeFromRight (3);
        loadButton.setBounds (selRow.removeFromRight (44));
        selRow.removeFromRight (3);
        selector.setBounds (selRow);
        r.removeFromTop (3);
        auto top = r.removeFromTop (r.getHeight() / 2);
        const int w = top.getWidth() / 4;
        cutoff.setBounds (top.removeFromLeft (w));
        hp.setBounds (centred (top.removeFromLeft (w), w - 6, 22));
        lp.setBounds (centred (top.removeFromLeft (w), w - 6, 22));
        level.setBounds (top);
        row (r, { &pitch, &fine, &pan });
    }

    NuSynthAudioProcessor& proc;
    NoiseDisplay display;
    ChoiceSelector selector;
    juce::TextButton loadButton;
    ParamToggle loop;
    ParamKnob cutoff;
    ParamToggle hp, lp;
    ParamKnob level, pitch, fine, pan;
    std::shared_ptr<juce::FileChooser> chooser;
};

// ------------------------------------------------------------------ Sub
struct SubPanel final : Panel
{
    explicit SubPanel (APVTS& a)
        : Panel ("SUB OSC"), wave (a, ids::subWave, true), octave (a, ids::subOctave, "Octave"), level (a, ids::subLevel, "Level"),
          pan (a, ids::subPan, "Pan")
    {
        addPower (a, ids::subOn);
        wave.fontSize = 10.0f;
        addAndMakeVisible (wave); addAndMakeVisible (octave); addAndMakeVisible (level); addAndMakeVisible (pan);
    }

    void resized() override
    {
        placeHeader();
        auto r = content();
        wave.setBounds (r.removeFromTop (24));
        r.removeFromTop (2);
        row (r, { &octave, &level, &pan });
    }

    ChoiceList wave;
    ParamKnob octave, level, pan;
};

// ------------------------------------------------------------------ Filters (two instances + routing)
struct FilterControls final : juce::Component
{
    FilterControls (APVTS& a, int f)
        : on (a, ids::filter (f, "on"), "ON"), key (a, ids::filter (f, "keytrack"), "KEY"), type (a, ids::filter (f, "type")), display (a, f),
          cutoff (a, ids::filter (f, "cutoff"), "Cutoff"), res (a, ids::filter (f, "res"), "Resonance"),
          drive (a, ids::filter (f, "drive"), "Drive"), mix (a, ids::filter (f, "mix"), "Mix")
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &on, &key, &type, &display, &cutoff, &res, &drive, &mix })
            addAndMakeVisible (c);
        key.setTooltip ("Key track: the cutoff follows the played note (1 octave per octave)");
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (24);
        on.setBounds (top.removeFromLeft (40));
        top.removeFromLeft (3);
        key.setBounds (top.removeFromLeft (40));
        top.removeFromLeft (4);
        type.setBounds (top);
        r.removeFromTop (4);
        auto knobs = r.removeFromBottom (juce::jmax (52, (int) ((float) r.getHeight() * 0.4f)));
        display.setBounds (r.reduced (0, 2));
        row (knobs, { &cutoff, &res, &drive, &mix });
    }

    ParamToggle on, key;
    ParamCombo type;
    FilterDisplay display;
    ParamKnob cutoff, res, drive, mix;
};

struct FilterPanel final : MultiPanel
{
    explicit FilterPanel (APVTS& a) : MultiPanel ("FILTER", { "F1", "F2" })
    {
        addPage (std::make_unique<FilterControls> (a, 0));
        addPage (std::make_unique<FilterControls> (a, 1));
        const char* names[5]  = { "Osc A", "Osc B", "Osc C", "Sub", "Noise" };
        const char* routes[5] = { "oscA", "oscB", "oscC", "sub", "noise" };
        for (int i = 0; i < 5; ++i)
        {
            labels[(size_t) i].setText (names[i], juce::dontSendNotification);
            labels[(size_t) i].setColour (juce::Label::textColourId, colours::textDim);
            labels[(size_t) i].setFont (juce::FontOptions (11.0f));
            addAndMakeVisible (labels[(size_t) i]);
            combos[(size_t) i] = std::make_unique<ParamCombo> (a, ids::route (routes[i]));
            addAndMakeVisible (*combos[(size_t) i]);
        }
        select (0);
    }

    juce::Rectangle<int> pageBounds() const override { return content().withTrimmedBottom (88); }

    void paintExtra (juce::Graphics& g) override
    {
        g.setColour (colours::textDim);
        g.setFont (10.0f);
        g.drawText ("SIGNAL ROUTING", 10, getHeight() - 96, 120, 12, juce::Justification::centredLeft);
    }

    void resized() override
    {
        MultiPanel::resized();
        auto r = getLocalBounds().reduced (8);
        r = r.removeFromBottom (82);
        auto left = r.removeFromLeft (r.getWidth() / 2);
        auto place = [] (juce::Rectangle<int> cell, juce::Label& l, juce::Component& c)
        {
            l.setBounds (cell.removeFromLeft (42));
            c.setBounds (cell.reduced (2, 1));
        };
        place (left.removeFromTop (27), labels[0], *combos[0]);
        place (left.removeFromTop (27), labels[1], *combos[1]);
        place (left.removeFromTop (27), labels[2], *combos[2]);
        place (r.removeFromTop (27),    labels[3], *combos[3]);
        place (r.removeFromTop (27),    labels[4], *combos[4]);
    }

    std::array<juce::Label, 5> labels;
    std::array<std::unique_ptr<ParamCombo>, 5> combos;
};

// ------------------------------------------------------------------ LFOs (drag key sits in the header, behind the 1 2 3 buttons)
struct LfoControls final : juce::Component
{
    LfoControls (APVTS& a, int l)
        : editor (a, l), shape (a, ids::lfo (l, "shape")), mode (a, ids::lfo (l, "mode")), sync (a, ids::lfo (l, "sync"), "SYNC"), div (a, ids::lfo (l, "div")),
          rate (a, ids::lfo (l, "rate"), "Rate"), depth (a, ids::lfo (l, "depth"), "Depth"),
          phase (a, ids::lfo (l, "phase"), "Phase"), smooth (a, ids::lfo (l, "smooth"), "Smooth")
    {
        mode.setTooltip ("Free: the LFO keeps running between notes.  Retrig: restarts on every note.  Envelope: plays once per note, then holds its last value");
        for (juce::Component* c : std::initializer_list<juce::Component*> { &editor, &shape, &mode, &sync, &div, &rate, &depth, &phase, &smooth })
            addAndMakeVisible (c);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        editor.setBounds (r.removeFromTop ((int) ((float) r.getHeight() * 0.46f)));
        r.removeFromTop (4);
        auto mid = r.removeFromTop (22);
        div.setBounds (mid.removeFromRight (74));
        sync.setBounds (mid.removeFromRight (56).reduced (2, 0));
        mode.setBounds (mid.removeFromRight (78).reduced (2, 0));
        shape.setBounds (mid.withTrimmedRight (2));
        row (r, { &rate, &depth, &phase, &smooth });
    }

    LfoEditor editor;
    ParamCombo shape, mode;
    ParamToggle sync;
    ParamCombo div;
    ParamKnob rate, depth, phase, smooth;
};

struct LfoPanel final : MultiPanel
{
    explicit LfoPanel (APVTS& a) : MultiPanel ("6 LFOs", { "1", "2", "3", "4", "5", "6" }, MS_Lfo1, "LFO")
    {
        for (int i = 0; i < kNumLfos; ++i) addPage (std::make_unique<LfoControls> (a, i));
        select (0);
    }
};

// ------------------------------------------------------------------ Envelopes
struct EnvControls final : juce::Component
{
    EnvControls (APVTS& a, int e)
        : editor (a, e), attack (a, ids::env (e, "attack"), "Attack"), decay (a, ids::env (e, "decay"), "Decay"),
          sustain (a, ids::env (e, "sustain"), "Sustain"), release (a, ids::env (e, "release"), "Release")
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &editor, &attack, &decay, &sustain, &release })
            addAndMakeVisible (c);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        editor.setBounds (r.removeFromTop ((int) ((float) r.getHeight() * 0.6f)));
        r.removeFromTop (4);
        row (r, { &attack, &decay, &sustain, &release });
    }

    EnvEditor editor;
    ParamKnob attack, decay, sustain, release;
};

struct EnvPanel final : MultiPanel
{
    explicit EnvPanel (APVTS& a) : MultiPanel ("4 ENVELOPES", { "1", "2", "3", "4" }, MS_Env1, "ENV")
    {
        for (int i = 0; i < kNumEnvs; ++i) addPage (std::make_unique<EnvControls> (a, i));
        select (0);
    }
};

// ------------------------------------------------------------------ Play modes + polyphony + arpeggiator
struct PlayPanel final : Panel
{
    explicit PlayPanel (NuSynthAudioProcessor& p)
        : Panel ("PLAY MODES & ARPEGGIATOR"), apvts (p.apvts), mode (p.apvts, ids::playMode, true),
          glide (p.apvts, ids::glideTime, "Porta"), portaAlways (p.apvts, "porta_always", "ALWAYS"), curve (p.apvts, ids::glideCurve, "Curve"), voices (p.apvts, ids::maxVoices, "Polyphony"),
          arpOn (p.apvts), arpClip (p.apvts, "arp_mode", true),
          pattern (p.apvts, ids::arpPattern), rate (p.apvts, ids::arpRate),
          octaves (p.apvts, ids::arpOctaves, "Octaves"), gate (p.apvts, ids::arpGate, "Gate"), swing (p.apvts, ids::arpSwing, "Swing"), display (p.apvts),
          clipNum (p.apvts, "clip_slot", "CLIP", 0, ""), clipMode (p.apvts, "clip_mode"), clipRate (p.apvts, "clip_rate"), clipQuant (p.apvts, "clip_launchQ"),
          clipTrans (p.apvts, "clip_trans", "TRANS"), clipRetrig (p.apvts, "clip_retrig", "RETRIG"), clipVelo (p.apvts, "clip_veloTrig", "VELO TRIG"), clipGate (p.apvts, "clip_noteGate", "NOTE GATE"),
          chordType (p), chordSlot (p.apvts, "chord_slot", "SLOT"), chordInv (p), chordKeys (p)
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &mode, &glide, &portaAlways, &curve, &voices, &arpOn, &arpClip, &editBtn, &pattern, &rate, &octaves, &gate, &swing, &display,
                                                                           &clipNum, &clipMode, &clipRate, &clipQuant, &clipTrans, &clipRetrig, &clipVelo, &clipGate,
                                                                           &chordType, &chordSlot, &chordInv, &chordKeys })
            addAndMakeVisible (c);
        clipNum.format = [] (float v) { return "Clip " + juce::String (juce::roundToInt (v)); };
        clipTrans.signedText = true;
        editBtn.setButtonText ("EDIT");
        editBtn.setTooltip ("Open the editor of the selected mode (ARP: step grid, pattern, transpose ... - CLIP: piano roll - CHORD: chord memory)");
        editBtn.onClick = [this] { if (auto* h = findParentComponentOfClass<ArpEditorHost>()) h->openArpEditor(); };
        poll.owner = this;
        poll.startTimerHz (8);
        shownMode = currentMode();
    }
    ~PlayPanel() override { poll.stopTimer(); }

    int currentMode() const { return juce::jlimit (0, 2, (int) getParamReal (apvts, "arp_mode")); }

    void resized() override
    {
        auto r = content();
        auto top = r.removeFromTop (66);
        auto knobsTop = top.removeFromRight ((int) ((float) top.getWidth() * 0.54f));
        mode.setBounds (top.withSizeKeepingCentre (top.getWidth() - 4, 28));
        row (knobsTop, { &glide, &curve, &voices });
        { auto gb = glide.getBounds(); portaAlways.setBounds (gb.removeFromTop (16).reduced (2, 0)); glide.setBounds (gb); }      // PORTA: ALWAYS check + time
        r.removeFromTop (2);
        auto modeRow = r.removeFromTop (22);
        editBtn.setBounds (modeRow.removeFromRight (52).reduced (1));
        arpClip.setBounds (modeRow.reduced (1, 0));
        r.removeFromTop (2);

        // the options below follow the selected mode: ARP (pattern, rate, octaves ...), CLIP (clip, mode, rate ...), CHORD (chord, slot, inversion, keys)
        for (juce::Component* c : std::initializer_list<juce::Component*> { &pattern, &rate, &octaves, &gate, &swing, &display, &clipNum, &clipMode, &clipRate, &clipQuant, &clipTrans,
                                                                           &clipRetrig, &clipVelo, &clipGate, &chordType, &chordSlot, &chordInv, &chordKeys })
            c->setVisible (false);
        auto combos = r.removeFromTop (24);
        arpOn.setBounds (combos.removeFromLeft (72));
        combos.removeFromLeft (4);
        r.removeFromTop (2);
        const int m = shownMode;
        auto show = [] (juce::Component& c, juce::Rectangle<int> b) { c.setBounds (b); c.setVisible (true); };
        if (m == 0)
        {
            show (pattern, combos.removeFromLeft ((int) ((float) combos.getWidth() * 0.55f)));
            combos.removeFromLeft (4);
            show (rate, combos);
            auto left = r.removeFromLeft ((int) ((float) r.getWidth() * 0.62f));
            row (left, { &octaves, &gate, &swing });
            for (auto* k : { &octaves, &gate, &swing }) k->setVisible (true);
            show (display, r.reduced (4, 2));
        }
        else if (m == 1)
        {
            show (clipNum, combos.removeFromLeft ((int) ((float) combos.getWidth() * 0.45f)));
            combos.removeFromLeft (4);
            show (clipMode, combos);
            auto r1 = r.removeFromTop (24);
            const int w = r1.getWidth() / 3;
            show (clipRate, r1.removeFromLeft (w).reduced (1, 0)); show (clipQuant, r1.removeFromLeft (w).reduced (1, 0)); show (clipTrans, r1.reduced (1, 0));
            r.removeFromTop (3);
            auto r2 = r.removeFromTop (24);
            show (clipRetrig, r2.removeFromLeft (w).reduced (1, 0)); show (clipVelo, r2.removeFromLeft (w).reduced (1, 0)); show (clipGate, r2.reduced (1, 0));
        }
        else
        {
            show (chordType, combos);
            auto r1 = r.removeFromTop (24);
            show (chordSlot, r1.removeFromLeft (r1.getWidth() / 2).reduced (1, 0)); show (chordInv, r1.reduced (1, 0));
            r.removeFromTop (3);
            show (chordKeys, r.withTrimmedBottom (2));
        }
    }

    struct Poll final : juce::Timer
    {
        void timerCallback() override { if (owner != nullptr && owner->currentMode() != owner->shownMode) { owner->shownMode = owner->currentMode(); owner->resized(); owner->repaint(); } }
        PlayPanel* owner = nullptr;
    } poll;

    APVTS& apvts;
    int shownMode = 0;
    ChoiceList mode;
    ParamKnob glide;
    ParamToggle portaAlways;
    ParamKnob curve, voices;
    ModeOnButton arpOn;                  // ON of the selected mode (ARP / CLIP / CHORD)
    ChoiceList arpClip;                  // ARP | CLIP | CHORD: what the held keys trigger
    ParamCombo pattern, rate;
    ParamKnob octaves, gate, swing;
    ArpDisplay display;
    NumberBar clipNum;
    ParamCombo clipMode, clipRate, clipQuant;
    NumberBar clipTrans;
    FlatToggle clipRetrig, clipVelo, clipGate;
    ChordTypeButton chordType;
    NumberBar chordSlot;
    ChordInvBar chordInv;
    ChordKeys chordKeys;
    juce::TextButton editBtn;
};

// ------------------------------------------------------------------ AI sound designer (compact)
struct AiPanel final : Panel
{
    explicit AiPanel (NuSynthAudioProcessor& p) : Panel ("AI SOUND DESIGNER"), proc (p)
    {
        prompt.setMultiLine (true, true);
        prompt.setReturnKeyStartsNewLine (false);
        prompt.setFont (juce::FontOptions (13.0f));
        prompt.setTextToShowWhenEmpty ("warm analog pad, slow, wide, with moving filter...", colours::textDim);
        prompt.onReturnKey = [this] { generate(); };
        addAndMakeVisible (prompt);

        button.getProperties().set ("generate", true);                     // gradient cyan -> pink button (see NuLookAndFeel)
        button.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff04222a));
        button.onClick = [this] { generate(); };
        addAndMakeVisible (button);

        // OFFLINE (built-in designer, default) <-> ONLINE (OpenAI-compatible endpoint; NO fallback: shows an error when not connected)
        modeButton.setClickingTogglesState (true);
        modeButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff1f7a5a));
        modeButton.setToggleState (proc.getPromptBridge().isOnlineMode(), juce::dontSendNotification);
        modeButton.setButtonText (modeButton.getToggleState() ? "ONLINE" : "OFFLINE");
        modeButton.setTooltip ("OFFLINE: built-in sound designer. ONLINE: ask the configured AI endpoint (shows an error if it is not connected).");
        modeButton.onClick = [this]
        {
            const bool on = modeButton.getToggleState();
            proc.getPromptBridge().setOnlineMode (on);
            modeButton.setButtonText (on ? "ONLINE" : "OFFLINE");
            status.setColour (juce::Label::textColourId, colours::textDim);
            status.setText (on ? "Online mode: sounds come from the AI endpoint. If it is not connected you get an error (no offline fallback)."
                               : "Offline mode: built-in sound designer.", juce::dontSendNotification);
        };
        addAndMakeVisible (modeButton);

        status.setColour (juce::Label::textColourId, colours::textDim);
        status.setFont (juce::FontOptions (10.5f));
        status.setJustificationType (juce::Justification::topLeft);
        status.setText ("Uses oscillators, filters, envelopes, LFOs, mod matrix, FX and arp.", juce::dontSendNotification);
        addAndMakeVisible (status);
    }

    void generate()
    {
        const auto text = prompt.getText().trim();
        if (text.isEmpty()) return;
        button.setEnabled (false);
        status.setColour (juce::Label::textColourId, colours::textDim);
        status.setText (proc.getPromptBridge().isOnlineMode() ? "Designing (Online)..." : "Designing (Offline)...", juce::dontSendNotification);
        juce::Component::SafePointer<AiPanel> safe (this);
        proc.getPromptBridge().submit (text, [safe] (bool ok, const juce::String& msg)
        {
            if (safe == nullptr) return;
            safe->button.setEnabled (true);
            safe->status.setColour (juce::Label::textColourId, ok ? colours::textDim : juce::Colour (0xffff6b6b));     // red: online not connected
            safe->status.setText (msg, juce::dontSendNotification);
        });
    }

    void resized() override
    {
        auto r = content();
        auto row = r.removeFromBottom (26);
        modeButton.setBounds (row.removeFromRight (juce::jmin (84, row.getWidth() / 3)));
        row.removeFromRight (4);
        button.setBounds (row);
        r.removeFromBottom (4);
        status.setBounds (r.removeFromBottom ((int) ((float) r.getHeight() * 0.42f)));
        r.removeFromBottom (3);
        prompt.setBounds (r);
    }

    NuSynthAudioProcessor& proc;
    juce::TextEditor prompt;
    juce::TextButton button { "GENERATE" };
    juce::TextButton modeButton { "OFFLINE" };
    juce::Label status;
};

// ------------------------------------------------------------------ Mod matrix (scrolls; rows appear as connections are used)
struct ModPanel final : Panel
{
    ModPanel (APVTS& a, int rows, bool curve, const juce::String& title = "MOD MATRIX")
        : Panel (title), numRows (rows), view (a, rows, curve)
    {
        viewport.setViewedComponent (&view, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
    }

    void paintExtra (juce::Graphics& g) override
    {
        g.setColour (colours::textDim);
        g.setFont (10.5f);
        g.drawText ("Tip: drag a pink LFO / ENV / VEL / KEY key onto any knob to create a row automatically",
                    getWidth() - 560, 6, 550, 16, juce::Justification::centredRight);
    }

    void resized() override
    {
        viewport.setBounds (content());
        view.setSize (std::max (100, viewport.getWidth() - viewport.getScrollBarThickness()), view.heightForRows());
    }

    void showDest (int dest) { const int y = view.showDest (dest); viewport.setViewPosition (0, std::max (0, y - 40)); }

    int numRows;
    ModMatrixView view;
    juce::Viewport viewport;
};

// ------------------------------------------------------------------ FX rack (Serum-style modules with graphs)
struct LabeledCombo final : juce::Component
{
    LabeledCombo (APVTS& a, const juce::String& id, const juce::String& text) : combo (a, id)
    {
        label.setText (text, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, colours::textDim);
        label.setFont (juce::FontOptions (11.0f));
        addAndMakeVisible (label);
        addAndMakeVisible (combo);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (3, 0);
        label.setBounds (r.removeFromBottom (14));
        combo.setBounds (r.withSizeKeepingCentre (r.getWidth(), 24));
    }
    juce::Label label;
    ParamCombo combo;
};

/** Is this rack slot part of the rack?  (added through "+ FX", or switched on - old presets only set "on"). */
inline bool fxSlotVisible (APVTS& a, int slot)
{
    return getParamReal (a, ids::fx (slot, "added")) > 0.5f || getParamReal (a, ids::fx (slot, "on")) > 0.5f;
}

/** Slots in the rack, in processing order. */
inline std::vector<int> fxVisibleOrder (APVTS& a)
{
    std::vector<int> v;
    for (int i = 0; i < kNumFxSlots; ++i) if (fxSlotVisible (a, i)) v.push_back (i);
    std::stable_sort (v.begin(), v.end(), [&a] (int x, int y) { return getParamReal (a, ids::fx (x, "order")) < getParamReal (a, ids::fx (y, "order")); });
    return v;
}

/** Grip on the left of every effect header: drag it up / down to re-order the chain. */
struct FxGrip final : juce::Component, juce::SettableTooltipClient
{
    std::function<void (int, float)> callback;          // phase (0 start, 1 drag, 2 end), y in the rack
    juce::Component* rack = nullptr;

    FxGrip() { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); setTooltip ("Drag up / down to re-order the effect chain"); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (3.0f, 6.0f);
        g.setColour (colours::textDim);
        for (int i = 0; i < 3; ++i) g.fillRoundedRectangle (b.getX(), b.getY() + (float) i * b.getHeight() / 3.0f + 1.0f, b.getWidth(), 2.0f, 1.0f);
    }
    float rackY (const juce::MouseEvent& e) const { return rack != nullptr ? e.getEventRelativeTo (rack).position.y : e.position.y; }
    void mouseDown (const juce::MouseEvent& e) override { if (callback) callback (0, rackY (e)); }
    void mouseDrag (const juce::MouseEvent& e) override { if (callback) callback (1, rackY (e)); }
    void mouseUp (const juce::MouseEvent& e) override   { if (callback) callback (2, rackY (e)); }
};

/** One effect of the rack (slot = type + 12 * copy). The compressor shows the controls of its current mode (SINGLE / OTT). */
struct FxModule final : juce::Component, private juce::Timer
{
    std::function<void (juce::Point<int>)> onBlankRightClick;      // right-click on the empty background of this effect -> "+ FX" menu
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onBlankRightClick) onBlankRightClick (e.getScreenPosition());
    }

    FxModule (APVTS& a, int slotIdx, juce::Component* rackComp, std::function<void (int, int, float)> onDrag, std::function<void (int)> onRemove)
        : slot (slotIdx), type (fxTypeOf (slotIdx)),
          on (a, ids::fx (slotIdx, "on"), fxNames()[fxTypeOf (slotIdx)] + (fxCopyOf (slotIdx) > 0 ? " " + juce::String (fxCopyOf (slotIdx) + 1) : juce::String())),
          graph (a, slotIdx)
    {
        on.setColour (juce::TextButton::buttonOnColourId, fxColour (type));
        grip.rack = rackComp;
        grip.callback = [this, onDrag] (int phase, float y) { onDrag (slot, phase, y); };
        addAndMakeVisible (grip); addAndMakeVisible (on); addAndMakeVisible (graph);

        remove.setButtonText ("x");
        remove.setTooltip ("Remove this effect from the rack");
        remove.onClick = [this, onRemove] { onRemove (slot); };
        addAndMakeVisible (remove);

        if (type == 7 || type == 8)          // dynamics effects: live input level + gain reduction display
        {
            meter = std::make_unique<FxMeterView> (a, slotIdx);
            addAndMakeVisible (*meter);
            if (type == 7) { mbView = std::make_unique<MultibandView> (a, slotIdx); addAndMakeVisible (*mbView); }      // OTT mode: 3 draggable bands
        }
        if (type == 7) modeParam = a.getRawParameterValue (ids::fxp (slotIdx, 6));

        const auto& specs = fxSpecs (type);
        for (int k = 0; k < (int) specs.size(); ++k)
        {
            const auto& sp = specs[(size_t) k];
            const juce::String id = ids::fxp (slotIdx, k);
            if (type == 7 && k == 6)                   controls.push_back (std::make_unique<ChoiceList> (a, id, true));   // SINGLE | OTT toggle
            else if (sp.kind == FxParamSpec::Float)    controls.push_back (std::make_unique<ParamKnob> (a, id, sp.name));
            else if (sp.kind == FxParamSpec::Choice)   controls.push_back (std::make_unique<LabeledCombo> (a, id, sp.name));
            else                                       controls.push_back (std::make_unique<ParamToggle> (a, id, sp.name));
            controlParam.push_back (k);
        }
        if (fxHasMix (type)) { controls.push_back (std::make_unique<ParamKnob> (a, ids::fx (slotIdx, "mix"), "Mix")); controlParam.push_back (-1); }
        for (auto& c : controls) addAndMakeVisible (*c);
        updateModeVisibility();
        if (type == 7) startTimerHz (8);
    }
    ~FxModule() override { stopTimer(); }

    int modeIdx() const { return modeParam != nullptr ? (int) std::lround (modeParam->load()) : 0; }     // 0 Single, 1 OTT
    bool isOttMode() const { return modeIdx() == 1; }

    /** Compressor: parameters 0..5 belong to OTT, 7..12 to Single; 6 (the mode toggle) and Mix are always shown. */
    bool controlShown (size_t i) const
    {
        if (type != 7) return true;
        const int k = controlParam[i];
        if (k == 6 || k < 0) return true;
        if (k >= 13) return false;                                       // the OTT crossovers live on the band visualizer
        if (k >= 2 && k <= 4) return false;                              // so do the three band gains
        return k < 6 ? isOttMode() : ! isOttMode();
    }

    void updateModeVisibility()
    {
        for (size_t i = 0; i < controls.size(); ++i) controls[i]->setVisible (controlShown (i));
        if (meter != nullptr && mbView != nullptr) { meter->setVisible (modeIdx() != 1); mbView->setVisible (modeIdx() == 1); }      // OTT: the 3-band visualizer replaces the level meter
        resized();
    }

    void timerCallback() override
    {
        const int m = modeIdx();
        if (m != lastMode) { lastMode = m; updateModeVisibility(); }
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        gfx::panelBackground (g, b, 7.0f, 0.55f);                       // same teal -> violet glass as the main panels, a bit darker
        g.setColour (fxColour (type));
        g.fillRoundedRectangle (b.withWidth (5.0f).reduced (0.0f, 3.0f), 2.0f);
        if (dragging) { g.setColour (colours::accent); g.drawRoundedRectangle (b, 7.0f, 2.0f); }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 6);
        auto head = r.removeFromTop (24);
        remove.setBounds (head.removeFromRight (24));
        grip.setBounds (head.removeFromLeft (20));
        on.setBounds (head.removeFromLeft (170));
        r.removeFromTop (4);
        graph.setBounds (r.removeFromLeft (juce::jmax (170, (int) ((float) r.getWidth() * (meter != nullptr ? 0.26f : 0.32f)))));
        if (meter != nullptr)
        {
            r.removeFromLeft (6);
            const auto mr = r.removeFromLeft (juce::jmax (150, (int) ((float) r.getWidth() * (mbView != nullptr && modeIdx() == 1 ? 0.36f : 0.22f))));
            meter->setBounds (mr);
            if (mbView != nullptr) mbView->setBounds (mr);
        }
        r.removeFromLeft (8);

        // always two rows, so every knob has the same size in every effect (a short effect no longer gets giant knobs)
        std::vector<juce::Component*> shown;
        for (size_t i = 0; i < controls.size(); ++i) if (controlShown (i)) shown.push_back (controls[i].get());
        const int n = (int) shown.size();
        const int cols = juce::jmax (1, (n + 1) / 2), rowsN = 2;
        const int cw = r.getWidth() / cols, ch = r.getHeight() / rowsN;
        for (int i = 0; i < n; ++i)
        {
            auto cell = juce::Rectangle<int> (r.getX() + (i % cols) * cw, r.getY() + (i / cols) * ch, cw, ch);
            if (dynamic_cast<ParamToggle*> (shown[(size_t) i]) != nullptr || dynamic_cast<ChoiceList*> (shown[(size_t) i]) != nullptr) cell = centred (cell, cw - 8, 24);
            shown[(size_t) i]->setBounds (cell);
        }
    }

    int slot, type;
    bool dragging = false;
    int lastMode = -1;
    FxGrip grip;
    ParamToggle on;
    FxGraph graph;
    juce::TextButton remove;
    std::unique_ptr<FxMeterView> meter;
    std::unique_ptr<MultibandView> mbView;
    std::atomic<float>* modeParam = nullptr;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::vector<int> controlParam;            // spec index of each control (-1 = the mix knob)
};

/** Old presets only set "on" (there was no "added" flag): an effect that is on is part of the rack FOR GOOD, so muting it later does not make it vanish. */
inline void fxPromoteOnToAdded (APVTS& a)
{
    for (int slot = 0; slot < kNumFxSlots; ++slot)
        if (getParamReal (a, ids::fx (slot, "on")) > 0.5f && getParamReal (a, ids::fx (slot, "added")) < 0.5f)
            setParamReal (a, ids::fx (slot, "added"), 1.0f);
}

/** The rack: only effects that were added are shown (and exist as components). "+ FX" adds one, "x" removes one. */
struct FxRack final : juce::Component, private juce::Timer
{
    static constexpr int kModuleH = 152, kGap = 6;

    explicit FxRack (APVTS& a) : apvts (a)
    {
        setBufferedToImage (true);                 // smooth scrolling of the long effect list
        fxPromoteOnToAdded (apvts);
        syncModules();
        startTimerHz (6);
    }
    ~FxRack() override { stopTimer(); }

    std::function<void()> onHeightChanged;

    int totalHeight() const { return juce::jmax (1, (int) modules.size()) * (kModuleH + kGap); }

    /** Adds a new instance of an effect type at the end of the chain (returns false when all kFxCopies copies are in use). */
    bool addEffect (int type)
    {
        int slot = -1;
        for (int c = 0; c < kFxCopies && slot < 0; ++c)
            if (! fxSlotVisible (apvts, type + kNumFxTypes * c)) slot = type + kNumFxTypes * c;
        if (slot < 0) return false;

        const auto cur = fxVisibleOrder (apvts);
        for (size_t q = 0; q < cur.size(); ++q) setParamReal (apvts, ids::fx (cur[q], "order"), (float) q);     // 0..n-1
        resetSlot (slot);
        setParamReal (apvts, ids::fx (slot, "order"), (float) cur.size());
        if (type == 7) setParamReal (apvts, ids::fxp (slot, 6), 0.0f);                                              // a new compressor starts in SINGLE mode
        setParamReal (apvts, ids::fx (slot, "added"), 1.0f);
        setParamReal (apvts, ids::fx (slot, "on"), 1.0f);
        syncModules();
        return true;
    }

    void removeEffect (int slot)
    {
        resetSlot (slot);
        setParamReal (apvts, ids::fx (slot, "added"), 0.0f);
        setParamReal (apvts, ids::fx (slot, "on"), 0.0f);
        juce::Component::SafePointer<FxRack> safe (this);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->syncModules(); });       // never delete a module from inside its own button click
    }

    void resetSlot (int slot)
    {
        auto reset = [this] (const juce::String& id) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->getDefaultValue()); };
        const int n = (int) fxSpecs (slot).size();
        for (int k = 0; k < n; ++k) reset (ids::fxp (slot, k));
        reset (ids::fx (slot, "mix"));
    }

    std::vector<int> currentOrder() const { return fxVisibleOrder (apvts); }

    /** order of the modules while one is being dragged (the dragged module is inserted where it would land) */
    std::vector<int> previewOrder() const
    {
        const int H = kModuleH + kGap;
        std::vector<int> others;
        for (int fx : dragOrder) if (fx != dragFx) others.push_back (fx);
        const int target = juce::jlimit (0, (int) others.size(), (int) ((dragY + (float) H * 0.5f) / (float) H));
        others.insert (others.begin() + target, dragFx);
        return others;
    }

    void layoutModules()
    {
        const int H = kModuleH + kGap;
        const auto ord = dragFx >= 0 ? previewOrder() : currentOrder();
        for (size_t q = 0; q < ord.size(); ++q)
        {
            const int fx = ord[q];
            auto it = modules.find (fx);
            if (it == modules.end()) continue;
            if (fx == dragFx) { it->second->setBounds (0, (int) dragY, getWidth(), kModuleH); it->second->toFront (false); }
            else              it->second->setBounds (0, (int) q * H, getWidth(), kModuleH);
        }
    }

    /** Creates / deletes module components so they match the effects that are in the rack. */
    void syncModules()
    {
        if (dragFx >= 0) return;
        bool changed = false;
        const auto vis = fxVisibleOrder (apvts);
        for (auto it = modules.begin(); it != modules.end();)
        {
            if (std::find (vis.begin(), vis.end(), it->first) == vis.end()) { removeChildComponent (it->second.get()); it = modules.erase (it); changed = true; }
            else ++it;
        }
        for (int slot : vis)
            if (modules.find (slot) == modules.end())
            {
                auto m = std::make_unique<FxModule> (apvts, slot, this, [this] (int fxIdx, int phase, float y) { onModuleDrag (fxIdx, phase, y); },
                                                     [this] (int s) { removeEffect (s); });
                m->onBlankRightClick = [this] (juce::Point<int> pos) { if (onBlankRightClick) onBlankRightClick (pos); };
                addAndMakeVisible (*m);
                modules[slot] = std::move (m);
                changed = true;
            }
        lastSig = signature();
        layoutModules();
        if (changed && onHeightChanged) onHeightChanged();
    }

    float signature() const
    {
        float sig = 0.0f;
        for (int i = 0; i < kNumFxSlots; ++i)
            if (fxSlotVisible (apvts, i)) sig += (getParamReal (apvts, ids::fx (i, "order")) + 1.0f) * (float) (i + 1) + (float) (i * 1000);
        return sig;
    }

    void onModuleDrag (int fx, int phase, float yInRack)
    {
        const int H = kModuleH + kGap;
        if (phase == 0)
        {
            dragFx = fx;
            dragOrder = currentOrder();
            grabOffset = yInRack - (float) modules[fx]->getY();
            modules[fx]->dragging = true;
        }
        if (dragFx < 0) return;
        dragY = juce::jlimit (0.0f, (float) (std::max (0, (int) modules.size() - 1) * H), yInRack - grabOffset);
        if (phase == 2)
        {
            const auto ord = previewOrder();
            for (size_t q = 0; q < ord.size(); ++q) setParamReal (apvts, ids::fx (ord[q], "order"), (float) q);
            modules[dragFx]->dragging = false;
            modules[dragFx]->repaint();
            dragFx = -1;
        }
        layoutModules();
    }

    void resized() override { layoutModules(); }

    std::function<void (juce::Point<int>)> onBlankRightClick;
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onBlankRightClick) onBlankRightClick (e.getScreenPosition());
    }

    void timerCallback() override
    {
        if (dragFx >= 0) return;
        fxPromoteOnToAdded (apvts);                // (an effect that is on stays in the rack when it is muted)
        if (signature() != lastSig) syncModules();
    }

    APVTS& apvts;
    std::map<int, std::unique_ptr<FxModule>> modules;
    std::vector<int> dragOrder;
    int dragFx = -1;
    float dragY = 0.0f, grabOffset = 0.0f, lastSig = -1.0f;
};

struct FxPanel final : Panel
{
    explicit FxPanel (APVTS& a) : Panel ("FX RACK"), rack (a)
    {
        viewport.setViewedComponent (&rack, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        rack.onHeightChanged = [this] { resizeRack(); };
        rack.onBlankRightClick = [this] (juce::Point<int> pos) { showAddMenu (pos); };

        addButton.setButtonText ("+ FX");
        addButton.setTooltip ("Add an effect to the rack - you can add as many as you like (several reverbs, several distortions ...)");
        addButton.onClick = [this] { showAddMenu(); };
        addAndMakeVisible (addButton);
    }

    void showAddMenu (juce::Point<int> screenPos = { -1, -1 })
    {
        juce::PopupMenu m;
        m.addSectionHeader ("+ FX");
        const auto names = fxNames();
        for (int t : fxMenuTypes()) m.addItem (t + 1, names[t]);
        juce::Component::SafePointer<FxPanel> safe (this);
        auto opts = screenPos.x >= 0 ? juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (screenPos.x, screenPos.y, 1, 1))
                                     : juce::PopupMenu::Options().withTargetComponent (&addButton);
        m.showMenuAsync (opts, [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (! safe->rack.addEffect (r - 1))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "FX rack",
                                                        "All " + juce::String (kFxCopies) + " copies of this effect are already in the rack.");
            safe->resizeRack();
            safe->viewport.setViewPosition (0, std::max (0, safe->rack.getHeight() - safe->viewport.getHeight()));      // show the new effect
        });
    }

    void paintExtra (juce::Graphics& g) override
    {
        g.setColour (colours::textDim);
        g.setFont (10.5f);
        g.drawText ("+ FX or right-click empty space adds an effect  -  drag the grip (left) to re-order  -  x removes  -  drop pink keys on any knob  -  EQ: drag the nodes",
                    getWidth() - 880, 6, 810, 16, juce::Justification::centredRight);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) showAddMenu (e.getScreenPosition());
    }

    void resizeRack() { rack.setSize (std::max (200, viewport.getWidth() - viewport.getScrollBarThickness()), std::max (rack.totalHeight(), viewport.getHeight())); }

    void resized() override
    {
        addButton.setBounds (10 + title.length() * 9 + 8, 5, 50, 17);
        viewport.setBounds (content());
        resizeRack();
    }

    FxRack rack;
    juce::Viewport viewport;
    juce::TextButton addButton;
};

// ------------------------------------------------------------------ Microtune (lives on the OTHER page, below the matrix)
// ------------------------------------------------------------------ Microtune page
struct MicrotunePanel final : Panel
{
    explicit MicrotunePanel (APVTS& a) : Panel ("PER-KEY MICROTUNING"), keyboard (a)
    {
        addAndMakeVisible (keyboard);
        reset.setButtonText ("RESET");
        reset.onClick = [this] { keyboard.resetAll(); };
        addAndMakeVisible (reset);
    }

    void paintExtra (juce::Graphics& g) override
    {
        g.setColour (colours::textDim);
        g.setFont (10.0f);
        g.drawText ("click a key - drag the slider (-100 / +100 cents) - applies to ALL octaves - double-click a key to TYPE its value - right-click: reset",
                    10, getHeight() - 20, getWidth() - 20, 14, juce::Justification::centredLeft);
    }

    void resized() override
    {
        reset.setBounds (getWidth() - 64, 5, 56, 17);
        auto r = content();
        r.removeFromBottom (14);
        keyboard.setBounds (r);
    }

    MicroKeyboard keyboard;
    juce::TextButton reset;
};

// ------------------------------------------------------------------ Voicing (Serum 2 style)
struct VoicePanel final : Panel
{
    explicit VoicePanel (NuSynthAudioProcessor& p)
        : Panel ("VOICING"), proc (p), mode (p.apvts, ids::playMode, true),
          voices (p.apvts, ids::maxVoices, "Polyphony"), glide (p.apvts, ids::glideTime, "Glide"), curve (p.apvts, ids::glideCurve, "Curve"),
          bendUp (p.apvts, ids::bendUp, "Bend +"), bendDown (p.apvts, ids::bendDown, "Bend -"), octave (p.apvts, ids::octaveShift, "Octave")
    {
        panic.setButtonText ("PANIC");
        panic.setTooltip ("Silence every voice immediately (use it if a note ever hangs)");
        panic.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff7a2b2b));
        panic.setColour (juce::TextButton::textColourOffId, colours::text);
        panic.onClick = [this] { proc.requestPanic(); };
        for (juce::Component* c : std::initializer_list<juce::Component*> { &mode, &voices, &glide, &curve, &bendUp, &bendDown, &octave, &panic })
            addAndMakeVisible (c);
    }

    void paintExtra (juce::Graphics& g) override
    {
        g.setColour (colours::textDim);
        g.setFont (10.0f);
        g.drawText ("MODE", 12, 30, 60, 12, juce::Justification::centredLeft);
        g.drawText ("PITCH BEND RANGE: up to +/- 24 semitones", 12, getHeight() - 20, getWidth() - 24, 14, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = content();
        r.removeFromTop (14);
        mode.setBounds (r.removeFromTop (26).reduced (0, 1));
        r.removeFromTop (4);
        r.removeFromBottom (16);
        panic.setBounds (getWidth() - 70, 5, 60, 17);
        grid (r, 3, 2, { &voices, &glide, &curve, &bendUp, &bendDown, &octave });
    }

    NuSynthAudioProcessor& proc;
    ChoiceList mode;
    ParamKnob voices, glide, curve, bendUp, bendDown, octave;
    juce::TextButton panic;
};

// ------------------------------------------------------------------ top strip on MAIN: modulation keys + master tune + master volume
struct TopStrip final : juce::Component
{
    explicit TopStrip (APVTS& a, juce::String hint = "Drag a pink key (LFO, ENV, KEY, MOD, M1-M8) onto any knob to modulate it")
        : macros (a), text (std::move (hint)) { addAndMakeVisible (macros); }

    void paint (juce::Graphics& g) override
    {
        gfx::panelBackground (g, getLocalBounds().toFloat(), 9.0f, 0.38f);
        g.setColour (colours::text.withAlpha (0.8f));
        g.setFont (12.0f);
        g.drawText (text, 14, 0, getWidth() / 2 - 20, getHeight(), juce::Justification::centredLeft, true);
    }

    void resized() override { macros.setBounds (getLocalBounds().removeFromRight (getWidth() / 2).reduced (14, 2)); }

    MacroBar macros;
    juce::String text;
};
}
