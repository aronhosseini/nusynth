    /** Plays a note straight into the engine (piano roll / chord keys audition), bypassing arp, clip and chord memory. */
    void auditionNote (int note, bool on, int velocity = 100)
    {
        auto m = on ? juce::MidiMessage::noteOn (1, note, (juce::uint8) velocity)
                    : juce::MidiMessage::noteOff (1, note);
        m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
        auditionCollector.addMessageToQueue (m);
    }

    void auditionAllOff()
    {
        for (int note = 0; note < 128; ++note)
            auditionNote(note, false);
    }

