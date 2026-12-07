#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters/ParameterLayout.h"
#include "Parameters/ParameterIDs.h"

NuSynthAudioProcessor::NuSynthAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "NuSynthState", nusynth::createParameterLayout()),
      presets (apvts),
      undo (apvts, [this] { syncShapesFromState(); }),
      promptBridge (apvts)
{
    setLatencySamples (0);
    tuning.bind (apvts);
    engine.bind (apvts, &tuning);
    engine.setNoiseSample (&noiseSample);
    nusynth::registerShared (&apvts, &shared);
    engine.setShared (&shared);
    engine.setOscSources (oscSlots);
    fx.setShared (&shared);
    shared.onUiEdit = [this] { undo.markDirty(); };
    noteMap.fill (-1);
    keyboardState.addListener (&collector);
    arp.bind (apvts);
    fx.bind (apvts);
    masterGainDb = apvts.getRawParameterValue (nusynth::ids::masterGainDb);
    presets.beforeSave = [this] { userContent.saveToState (apvts.state); };
    presets.afterSave  = [this] (const juce::String& name) { userContent.exportUsedAssets (apvts, name, nusynth::PresetManager::userWavetableFolder(), nusynth::PresetManager::userNoiseFolder()); };
    presets.beforeLoad = [this] { captureLocked(); };
    presets.afterLoad  = [this] { restoreLocked(); userContent.loadFromState (apvts.state); syncShapesFromState(); oscSrc.check(); clips.check(); arpChordSync.check(); };
    promptBridge.afterApply = [this] { restoreLocked(); syncShapesFromState(); oscSrc.check(); clips.check(); arpChordSync.check(); };
    promptBridge.beforeApply = [this] { captureLocked(); requestPanic(); };
    oscSrc.start();
    clips.start();
    arp.setSteps (&arpSteps);
    arpChordSync.start();
    syncShapesFromState();
    undo.start();
}

void NuSynthAudioProcessor::syncShapesFromState()
{
    for (int l = 0; l < nusynth::kNumLfos; ++l)
    {
        nusynth::LfoCustom c;
        const auto str = apvts.state.getProperty ("lfoShape" + juce::String (l + 1)).toString();
        if (str.isEmpty() || ! c.fromString (str)) c.setDefault();
        shared.lfo.set (l, c);
    }
}

void NuSynthAudioProcessor::processClip (const juce::MidiBuffer& in, juce::MidiBuffer& out, int n, double bpm)
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    static const double quant[6] = { 0.0, 0.25, 0.5, 1.0, 2.0, 4.0 };
    static const float rates[5] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
    nusynth::ClipSettings s;
    s.slot = juce::jlimit (0, nusynth::kNumClips - 1, (int) raw ("clip_slot") - 1);
    s.mono = raw ("clip_mono") > 0.5f;              s.retrig = raw ("clip_retrig") > 0.5f;
    s.veloTrig = raw ("clip_veloTrig") > 0.5f;      s.noteGate = raw ("clip_noteGate") > 0.5f;
    s.fixedPitch = raw ("clip_kbSpan") > 0.5f;      s.trans = (int) raw ("clip_trans");
    s.mode = juce::jlimit (0, 2, (int) raw ("clip_mode"));
    s.rateMul = rates[juce::jlimit (0, 4, (int) raw ("clip_rate"))];
    s.launchQ = quant[juce::jlimit (0, 5, (int) raw ("clip_launchQ"))];

    const double bps = std::max (20.0, bpm) / 60.0 / std::max (1.0, getSampleRate());
    const bool rec = clips.isRecording();
    if (rec && ! recWas)
    {
        clipOut.clear();
        clipPlayer.allNotesOff (0, clipOut);                             // the key-triggered clip stops; a previewed clip keeps looping (it is re-started below)
        for (const auto& e : clipOut) out.addEvent (juce::MidiMessage::noteOff (1, e.note), 0);
        recBeat = 0.0; recOpen.clear(); clips.takeRecordStart(); clipHeldCount = 0;
        lastPreview = -2;
    }
    const nusynth::ClipSet* set = clips.current();
    const int recClip = juce::jlimit (0, nusynth::kNumClips - 1, clips.recordingClip());
    const double clipLen = set != nullptr ? (double) set->clips[recClip].length : 4.0;
    // Where inside the clip is a played note? While the clip loops (preview button) the loop position is used, so you can play along and add notes;
    // otherwise a free running beat clock.
    const float head = clipPlayer.playhead();
    const bool useHead = head >= 0.0f && clips.preview() == recClip;
    const double bpsClip = bps * (double) s.rateMul;
    auto posAt = [&] (int sp)
    {
        const double a = useHead ? (double) head + (double) sp * bpsClip : recBeat + (double) sp * bps;
        return std::fmod (std::max (0.0, a), clipLen);
    };
    auto finishNote = [&] (int pitch, double endPos)
    {
        auto it = recOpen.find (pitch);
        if (it == recOpen.end() || set == nullptr) return;
        double st = it->second.first;
        double ln = endPos - st;
        if (ln <= 1.0e-6) ln += clipLen;                                  // the loop wrapped while the key was down
        st = std::round (st / 0.25) * 0.25;
        if (st >= clipLen - 1.0e-6) st = 0.0;
        ln = std::min (clipLen, std::max (0.25, std::round (ln / 0.25) * 0.25));
        nusynth::ClipManager::RecNote r;
        r.clip = recClip; r.note.start = (float) st; r.note.len = (float) ln; r.note.pitch = pitch; r.note.vel = it->second.second;
        clips.pushRecorded (r);
        recOpen.erase (it);
    };

    clipKeys.clear();
    for (const auto meta : in)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            if (rec) { out.addEvent (m, meta.samplePosition); clipPassed[(size_t) m.getNoteNumber()] = true; recOpen[m.getNoteNumber()] = { posAt (meta.samplePosition), (int) m.getVelocity() }; }   // you hear what you play
            else
            {
                if (clipHeldCount == 0) clipRestart = true;
                ++clipHeldCount;
                clipKeys.push_back ({ meta.samplePosition, true, m.getNoteNumber(), (int) m.getVelocity() });
            }
        }
        else if (m.isNoteOff())
        {
            if (rec) { out.addEvent (m, meta.samplePosition); clipPassed[(size_t) m.getNoteNumber()] = false; finishNote (m.getNoteNumber(), posAt (meta.samplePosition)); }
            else if (clipPassed[(size_t) m.getNoteNumber()])             // this note was started while recording and is still sounding: release it (it never reached the clip player)
            { out.addEvent (m, meta.samplePosition); clipPassed[(size_t) m.getNoteNumber()] = false; }
            else { clipHeldCount = std::max (0, clipHeldCount - 1); clipKeys.push_back ({ meta.samplePosition, false, m.getNoteNumber(), 0 }); }
        }
        else out.addEvent (m, meta.samplePosition);
    }
    if (recWas && ! rec)                                                  // recording stopped: close the notes that are still open
        for (auto it = recOpen.begin(); it != recOpen.end();) { const int p = it->first; ++it; finishNote (p, posAt (0)); }
    recBeat += (double) n * bps;
    recWas = rec;
    if (! rec && ! recOpen.empty()) recOpen.clear();

    if (clips.preview() != lastPreview) { lastPreview = clips.preview(); clipPlayer.setPreview (lastPreview); }
    clipOut.clear();
    clipPlayer.process (n, bpm, set, s, clipKeys, clipOut);            // (while recording only the previewed clip plays; the keys you play are passed through above)
    for (const auto& e : clipOut)
        out.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel) : juce::MidiMessage::noteOff (1, e.note), juce::jlimit (0, std::max (0, n - 1), e.sample));
    clips.playhead.store (clipPlayer.playhead() >= 0.0f ? clipPlayer.playhead() : (rec ? (float) std::fmod (recBeat, clipLen) : -1.0f));      // (while recording without a loop the free running position is shown)
}

void NuSynthAudioProcessor::captureLocked()
{
    lockedSnapshot.clear();
    const juce::ScopedLock sl (lockCs);
    for (const auto& id : lockedIds)
        if (auto* p = apvts.getParameter (id)) lockedSnapshot.push_back ({ id, p->getValue() });
}

void NuSynthAudioProcessor::restoreLocked()
{
    for (const auto& e : lockedSnapshot)
        if (auto* p = apvts.getParameter (e.first)) p->setValueNotifyingHost (e.second);
    lockedSnapshot.clear();
}

void NuSynthAudioProcessor::prepareToPlay (double sr, int blockSize)
{
    collector.reset (sr);
    auditionLeft.fill (0);
    engine.prepare (sr);
    arp.prepare (sr);
    clipPlayer.prepare (sr);
    fx.prepare (sr, blockSize);
    arpOut.ensureSize (8192);
}

bool NuSynthAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void NuSynthAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int n = buffer.getNumSamples();

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                bpm = *b;

    collector.removeNextBlockOfMessages (midi, n);      // on-screen keyboard + wheels

    for (const auto meta : midi)                        // MIDI learn: a CC moves the parameter it was learned for
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        const int cc = m.getControllerNumber();
        if (auto* target = learnTarget.load())
        {
            ccMap[(size_t) cc].store (target);
            learnTarget.store (nullptr);
        }
        if (auto* p = ccMap[(size_t) cc].load()) p->setValueNotifyingHost ((float) m.getControllerValue() / 127.0f);
    }

    if (panicRequested.exchange (false))
    {
        engine.killAll();
        arp.reset();
        noteMap.fill (-1);
        heldLo.store (0); heldHi.store (0);
    }

    // octave shift (every note-off uses the same transposition as its note-on, so nothing can hang)
    const int oct = (int) apvts.getRawParameterValue (nusynth::ids::octaveShift)->load();
    shifted.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            const int t = juce::jlimit (0, 127, m.getNoteNumber() + 12 * oct);
            noteMap[(size_t) m.getNoteNumber()] = t;
            lastNote.store (t); lastVelocity.store (m.getFloatVelocity());
            shifted.addEvent (juce::MidiMessage::noteOn (m.getChannel(), t, m.getVelocity()), meta.samplePosition);
        }
        else if (m.isNoteOff())
        {
            int t = noteMap[(size_t) m.getNoteNumber()];
            if (t < 0) t = juce::jlimit (0, 127, m.getNoteNumber() + 12 * oct);
            noteMap[(size_t) m.getNoteNumber()] = -1;
            shifted.addEvent (juce::MidiMessage::noteOff (m.getChannel(), t, m.getVelocity()), meta.samplePosition);
        }
        else shifted.addEvent (m, meta.samplePosition);
    }

    {   // CHORD MEMORY: with it on, every key plays the chord of the selected slot
        const bool cOn = apvts.getRawParameterValue ("arp_mode")->load() > 1.5f && apvts.getRawParameterValue ("chord_on")->load() > 0.5f;      // CHORD mode + ON
        const int cSlot = (int) apvts.getRawParameterValue ("chord_slot")->load() - 1;
        chord.process (shifted, chordOut, cOn, cSlot);
        shifted.swapWith (chordOut);
    }
    tuning.update();
    // CLIP mode also works while recording or previewing a clip (even when ARP ON is off)
    const float modeNow = apvts.getRawParameterValue ("arp_mode")->load();
    const bool clipMode = modeNow > 0.5f && modeNow < 1.5f
                          && (apvts.getRawParameterValue ("clip_on")->load() > 0.5f || clips.isRecording() || clips.preview() >= 0);
    if (clipMode)                                                // CLIP: the held keys play the active clip instead of the arpeggiator
    {
        arp.silence (arpOut);
        processClip (shifted, arpOut, n, bpm);
        clipWasActive = true;
    }
    else
    {
        arp.process (shifted, arpOut, n, bpm);
        if (clipWasActive)
        {
            clipOut.clear();
            clipPlayer.allNotesOff (0, clipOut);
            for (const auto& e : clipOut) arpOut.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel) : juce::MidiMessage::noteOff (1, e.note), 0);
            clipWasActive = false; clipHeldCount = 0; recOpen.clear();
        }
    }

    // which notes does the engine hold? (drives the on-screen keyboard highlight)
    {
        juce::uint64 lo = heldLo.load(), hi = heldHi.load();
        for (const auto meta : arpOut)
        {
            const auto m = meta.getMessage();
            const int note = m.getNoteNumber();
            if (note < 0 || note > 127) continue;
            const juce::uint64 bit = (juce::uint64) 1 << (note & 63);
            if (m.isNoteOn())       { if (note < 64) lo |= bit; else hi |= bit; }
            else if (m.isNoteOff()) { if (note < 64) lo &= ~bit; else hi &= ~bit; }
            else if (m.isAllNotesOff() || m.isAllSoundOff()) { lo = 0; hi = 0; }
        }
        heldLo.store (lo); heldHi.store (hi);
    }

    {   // notes of the piano roll / chord keys go straight to the engine; each one is released by its note-off or by the 2.5 s safety timeout
        int t = audTail.load (std::memory_order_relaxed);
        const int h = audHead.load (std::memory_order_acquire);
        while (t != h)
        {
            const auto e = auditionRing[(size_t) t];
            t = (t + 1) % (int) auditionRing.size();
            if (e.note < 0) { for (int k = 0; k < 128; ++k) if (auditionLeft[(size_t) k] > 0) { arpOut.addEvent (juce::MidiMessage::noteOff (1, k), 0); auditionLeft[(size_t) k] = 0; } }
            else if (e.on) { arpOut.addEvent (juce::MidiMessage::noteOn (1, e.note, (juce::uint8) juce::jlimit (1, 127, e.vel)), 0); auditionLeft[(size_t) e.note] = (int) (2.5 * getSampleRate()); }
            else if (auditionLeft[(size_t) e.note] > 0) { arpOut.addEvent (juce::MidiMessage::noteOff (1, e.note), 0); auditionLeft[(size_t) e.note] = 0; }
        }
        audTail.store (t, std::memory_order_release);
        for (int k = 0; k < 128; ++k)
            if (auditionLeft[(size_t) k] > 0 && (auditionLeft[(size_t) k] -= n) <= 0) { arpOut.addEvent (juce::MidiMessage::noteOff (1, k), juce::jmax (0, n - 1)); auditionLeft[(size_t) k] = 0; }
    }
    engine.setArp (arp.isActive() || clipMode, arp.consumeRestart() || clipRestart);
    clipRestart = false;      // ARP: LFOs restart per key press, not per arp step
    engine.process (buffer, arpOut, bpm);
    fx.setBpm (bpm);
    shared.bpm.store ((float) bpm, std::memory_order_relaxed);
    fx.process (buffer);

    buffer.applyGain (juce::Decibels::decibelsToGain (masterGainDb->load()));

    float pl = 0.0f, pr = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        float pk = 0.0f;
        for (int i = 0; i < n; ++i) { d[i] = juce::jlimit (-1.0f, 1.0f, d[i]); pk = std::max (pk, std::abs (d[i])); }
        (ch == 0 ? pl : pr) = pk;
    }
    peakL.store (std::max (peakL.load(), pl));
    peakR.store (std::max (peakR.load(), buffer.getNumChannels() > 1 ? pr : pl));
}

juce::AudioProcessorEditor* NuSynthAudioProcessor::createEditor() { return new NuSynthEditor (*this); }

void NuSynthAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    userContent.saveToState (apvts.state);
    if (auto xml = apvts.copyState().createXml())
    {
        juce::String map;
        for (int c = 0; c < 128; ++c)
            if (auto* p = ccMap[(size_t) c].load())
                if (auto* pw = dynamic_cast<juce::AudioProcessorParameterWithID*> (p)) map += juce::String (c) + "=" + pw->paramID + ";";
        xml->setAttribute ("nuMidiMap", map);
        { const juce::ScopedLock sl (lockCs); xml->setAttribute ("nuLocked", lockedIds.joinIntoString (";")); }
        copyXmlToBinary (*xml, dest);
    }
}

void NuSynthAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            nusynth::migrateLegacyState (tree);
            apvts.replaceState (tree);
            userContent.loadFromState (apvts.state);
            syncShapesFromState();
            for (auto& m : ccMap) m.store (nullptr);
            for (const auto& item : juce::StringArray::fromTokens (xml->getStringAttribute ("nuMidiMap"), ";", ""))
                if (item.contains ("=")) if (auto* p = apvts.getParameter (item.fromFirstOccurrenceOf ("=", false, false)))
                { const int c = item.upToFirstOccurrenceOf ("=", false, false).getIntValue(); if (c >= 0 && c < 128) ccMap[(size_t) c].store (p); }
            { const juce::ScopedLock sl (lockCs); lockedIds = juce::StringArray::fromTokens (xml->getStringAttribute ("nuLocked"), ";", ""); lockedIds.removeEmptyStrings(); }
            oscSrc.check();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NuSynthAudioProcessor(); }
