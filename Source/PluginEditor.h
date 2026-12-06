#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/NuLookAndFeel.h"
#include "UI/PresetBar.h"
#include "UI/BottomBar.h"
#include "UI/HeaderBar.h"
#include "UI/HarmonicEditor.h"
#include "UI/ArpClipEditor.h"

class NuSynthEditor final : public juce::AudioProcessorEditor,
                            public juce::DragAndDropContainer,       // lets LFO / ENV / VEL / KEY / MOD / macro keys be dragged onto knobs
                            public nusynth::ui::HarmonicHost,
                            public nusynth::ui::ArpEditorHost,
                            public nusynth::ui::KnobHost             // right-click on a knob: Show in Matrix / MIDI Learn / Lock Parameter
{
public:
    explicit NuSynthEditor (NuSynthAudioProcessor&);
    ~NuSynthEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void openHarmonicEditor (int oscIndex) override;
    void openArpEditor() override;

    void showInMatrix (int dest) override;
    bool isParamLocked (const juce::String& id) override { return proc.isLocked (id); }
    void setParamLocked (const juce::String& id, bool locked) override { proc.setLocked (id, locked); }
    bool isParamLearning (const juce::String& id) override { return proc.isLearning (id); }
    void startParamLearn (const juce::String& id) override { proc.startMidiLearn (id); }
    void cancelParamLearn() override { proc.cancelMidiLearn(); }
    int  paramCc (const juce::String& id) override { return proc.midiCcOf (id); }
    void clearParamCc (const juce::String& id) override { proc.clearMidiMap (id); }

private:
    static constexpr int kNumTabs = 3;
    void showPage (int index);

    NuSynthAudioProcessor& proc;
    nusynth::NuLookAndFeel laf;                      // declared first -> destroyed last
    juce::TooltipWindow tooltipWindow { this, 1000 };      // knob descriptions after 1 s
    juce::HyperlinkButton aronLink { "developed by Aron H", juce::URL ("https://www.instagram.com/aronh.official") };
    nusynth::ui::PresetBar presetBar;
    nusynth::ui::HeaderRight headerRight;
    nusynth::ui::KeyboardBar bottomBar;
    std::array<juce::TextButton, kNumTabs> tabButtons;
    std::array<std::unique_ptr<juce::Component>, kNumTabs> pages;
    nusynth::ui::HarmonicEditor harmonic;
    nusynth::ui::ArpClipEditor arpEditor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NuSynthEditor)
};
