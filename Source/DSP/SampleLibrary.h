#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <map>
#include <set>
#include <vector>
#include "SampleOsc.h"

namespace nusynth
{
/** The sample browser of the Multisample / Sample / Granular / Spectral oscillators: factory samples + the user's own samples.
    Factory samples live in `Samples/<Category>/...` (inside the VST3 bundle, next to it in ProgramData / Application Support, or in
    Documents/Aron H/NuSynth/Samples - any folder that exists is scanned, the user folder is where you drop your own files). */
class SampleLibrary
{
public:
    struct Sample { juce::String id, category, sub, name; juce::File file; int root = 60; };
    struct Instrument { juce::String id, category, name; std::vector<int> samples; };      // indices into samples(); id "multi:Cat/Stem" for a group

    static SampleLibrary& get() { static SampleLibrary lib; return lib; }

    static juce::File userFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Aron H").getChildFile ("NuSynth").getChildFile ("Samples");
    }

    /** The only sample folder: Documents/Aron H/NuSynth/Samples (factory samples are copied there on the first start, your own go to "User samples"). */
    static std::vector<juce::File> roots() { return { userFolder() }; }

    static juce::File userSamplesFolder() { return userFolder().getChildFile ("User samples"); }

    /** Pristine copy of the factory samples inside the VST3 bundle (only used as the source of the first-start copy). */
    static juce::File factorySeedFolder()
    {
        auto f = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        for (int i = 0; i < 6 && f != juce::File(); ++i)                         // .../NuSynth.vst3/Contents/<arch>/NuSynth.vst3  -> .../Contents/Resources/FactorySamples
        {
            if (f.isDirectory() && f.getFileExtension().equalsIgnoreCase (".vst3"))
                return f.getChildFile ("Contents").getChildFile ("Resources").getChildFile ("FactorySamples");
            const auto p = f.getParentDirectory();
            if (p == f) break;
            f = p;
        }
        return {};
    }

    /** First start (and after an update with new samples): copies the factory samples that are not in the Documents folder yet.
        Files you deleted or renamed are NOT brought back once the marker file of this version exists. Call from a worker thread. */
    static void seedFactory()
    {
        constexpr const char* marker = ".factory_samples_v4";
        const auto dst = userFolder();
        dst.createDirectory();
        userSamplesFolder().createDirectory();
        if (dst.getChildFile (marker).existsAsFile()) return;
        const auto src = factorySeedFolder();
        if (! src.isDirectory()) return;
        bool ok = true;
        for (const auto& f : src.findChildFiles (juce::File::findFiles, true, "*"))
        {
            if (f.getFileName().startsWith (".")) continue;
            const auto target = dst.getChildFile (f.getRelativePathFrom (src).replaceCharacter ('\\', '/'));
            if (target.existsAsFile()) continue;
            target.getParentDirectory().createDirectory();
            ok = f.copyFileTo (target) && ok;
        }
        if (ok) dst.getChildFile (marker).create();
    }

    /** Gives a sample the plug-in can reference by a short id: files already inside the Samples folder keep their relative path, any other
        file is COPIED into Documents/Aron H/NuSynth/Samples/User samples (so presets keep working and the file shows up in the browser). */
    juce::String importUserSample (const juce::File& src)
    {
        if (! src.existsAsFile()) return {};
        const auto root = userFolder();
        if (src.isAChildOf (root)) return src.getRelativePathFrom (root).replaceCharacter ('\\', '/');
        auto dir = userSamplesFolder();
        dir.createDirectory();
        auto target = dir.getChildFile (src.getFileName());
        for (int i = 2; target.existsAsFile() && i < 1000; ++i)
        {
            if (target.getSize() == src.getSize()) break;                                   // the very same file was imported before
            target = dir.getChildFile (src.getFileNameWithoutExtension() + " (" + juce::String (i) + ")" + src.getFileExtension());
        }
        if (! target.existsAsFile() && ! src.copyFileTo (target)) return {};
        rescan();
        return target.getRelativePathFrom (root).replaceCharacter ('\\', '/');
    }

    static bool isAudio (const juce::File& f)
    {
        static const char* ext[] = { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg" };
        for (auto* e : ext) if (f.getFileName().endsWithIgnoreCase (e)) return true;
        return false;
    }

    void rescan()
    {
        std::vector<Sample> s;
        std::set<juce::String> seen;
        userFolder().createDirectory();
        for (const auto& root : roots())
        {
            if (! root.isDirectory()) continue;
            for (const auto& f : root.findChildFiles (juce::File::findFiles, true, "*"))
            {
                if (! isAudio (f) || f.getFileName().startsWith (".") || f.getFileName().startsWith ("._")) continue;
                const auto rel = f.getRelativePathFrom (root).replaceCharacter ('\\', '/');
                if (! seen.insert (rel).second) continue;
                Sample e;
                e.id = rel;
                const auto parts = juce::StringArray::fromTokens (rel, "/", "");
                e.category = parts.size() > 1 ? parts[0] : juce::String ("Other");
                for (int i = 1; i < parts.size() - 1; ++i) e.sub += (e.sub.isEmpty() ? "" : "/") + parts[i];
                e.name = f.getFileNameWithoutExtension().trim();
                e.file = f;
                e.root = rootFromName (e.name);
                s.push_back (std::move (e));
            }
        }
        std::sort (s.begin(), s.end(), [] (const Sample& a, const Sample& b)
        {
            const int c = a.category.compareNatural (b.category);
            if (c != 0) return c < 0;
            const int d = a.sub.compareNatural (b.sub);
            return d != 0 ? d < 0 : a.name.compareNatural (b.name) < 0;
        });

        // instruments: files that only differ by a trailing note name ("Egtr E1k Mid A1", "... D2") are ONE multisample
        std::map<juce::String, std::vector<int>> groups;
        for (int i = 0; i < (int) s.size(); ++i)
        {
            juce::String stem;
            if (noteOfTrailingToken (s[(size_t) i].name, stem) >= 0 && stem.isNotEmpty())
                groups[s[(size_t) i].category + "/" + s[(size_t) i].sub + "/" + stem.toLowerCase()].push_back (i);
        }
        std::vector<Instrument> inst;
        std::vector<char> grouped (s.size(), 0);
        for (auto& g : groups)
        {
            if (g.second.size() < 2) continue;
            Instrument in;
            juce::String stem;
            noteOfTrailingToken (s[(size_t) g.second[0]].name, stem);
            in.category = s[(size_t) g.second[0]].category;
            in.name = stem;
            in.id = "multi:" + in.category + (s[(size_t) g.second[0]].sub.isEmpty() ? "" : "/" + s[(size_t) g.second[0]].sub) + "/" + stem;
            in.samples = g.second;
            for (int i : g.second) grouped[(size_t) i] = 1;
            inst.push_back (std::move (in));
        }
        for (int i = 0; i < (int) s.size(); ++i)
            if (! grouped[(size_t) i]) { Instrument in; in.id = s[(size_t) i].id; in.category = s[(size_t) i].category; in.name = s[(size_t) i].name; in.samples = { i }; inst.push_back (std::move (in)); }
        std::sort (inst.begin(), inst.end(), [] (const Instrument& a, const Instrument& b)
        {
            const int c = a.category.compareNatural (b.category);
            return c != 0 ? c < 0 : a.name.compareNatural (b.name) < 0;
        });

        const juce::ScopedLock sl (lock);
        list = std::move (s);
        insts = std::move (inst);
        scanned = true;
    }

    void ensureScanned() { bool need; { const juce::ScopedLock sl (lock); need = ! scanned; } if (need) rescan(); }

    /** Copies (message thread); the library itself is only changed by rescan(). */
    std::vector<Sample> samples() { ensureScanned(); const juce::ScopedLock sl (lock); return list; }
    std::vector<Instrument> instruments() { ensureScanned(); const juce::ScopedLock sl (lock); return insts; }

    juce::String defaultSampleId()
    {
        const auto s = samples();
        for (const auto& e : s) if (e.id == "Bowed/Strings Heady.flac") return e.id;
        return s.empty() ? juce::String() : s.front().id;
    }
    juce::String defaultMultiId()
    {
        const auto s = instruments();
        for (const auto& e : s) if (e.name == "Egtr E1k Mid") return e.id;
        return s.empty() ? juce::String() : s.front().id;
    }

    /** Menu / display name of an id ("Piano/Piano Middle C.flac" -> "Piano Middle C", "file:C:/x/y.wav" -> "y", "multi:Plucked/Stem" -> "Stem"). */
    static juce::String displayName (const juce::String& id)
    {
        if (id.isEmpty()) return {};
        if (id.startsWith ("file:")) return juce::File (id.fromFirstOccurrenceOf ("file:", false, false)).getFileNameWithoutExtension();
        if (id.startsWith ("multi:")) return id.fromLastOccurrenceOf ("/", false, false);
        return juce::File::createFileWithoutCheckingPath (id).getFileNameWithoutExtension().trim();
    }

    juce::File fileFor (const juce::String& id)
    {
        if (id.startsWith ("file:")) return juce::File (id.fromFirstOccurrenceOf ("file:", false, false));
        ensureScanned();
        const juce::ScopedLock sl (lock);
        for (const auto& e : list) if (e.id == id) return e.file;
        return {};
    }

    /** MIDI note of a trailing note name ("... F#1" -> 42, C3 = 60); -1 if the name has none. Special case: "Middle C". */
    static int rootFromName (const juce::String& name)
    {
        if (name.trim().endsWithIgnoreCase ("middle c")) return 60;
        juce::String stem;
        const int n = noteOfTrailingToken (name, stem);
        return n >= 0 ? n : 60;
    }

    static int noteOfTrailingToken (const juce::String& name, juce::String& stem)
    {
        const auto t = name.trim();
        const auto tok = t.fromLastOccurrenceOf (" ", false, false);
        stem = t.upToLastOccurrenceOf (" ", false, false).trim();
        if (tok.isEmpty() || tok == t) { stem = {}; return -1; }
        const int n = parseNote (tok);
        if (n < 0) { stem = {}; return -1; }
        return n;
    }

    static int parseNote (const juce::String& tok)
    {
        if (tok.length() < 2 || tok.length() > 4) return -1;
        static const juce::String letters ("CDEFGAB");
        static const int pcs[7] = { 0, 2, 4, 5, 7, 9, 11 };
        const int li = letters.indexOfChar (juce::CharacterFunctions::toUpperCase (tok[0]));
        if (li < 0) return -1;
        int pc = pcs[li], pos = 1;
        if (tok[pos] == '#') { ++pc; ++pos; }
        else if (tok[pos] == 'b') { --pc; ++pos; }
        const auto rest = tok.substring (pos);
        if (rest.isEmpty() || ! rest.containsOnly ("-0123456789")) return -1;
        return std::max (0, std::min (127, 12 * (rest.getIntValue() + 2) + pc));
    }

    /** Decodes one file into a zone (any thread). */
    static bool readZone (juce::AudioFormatManager& fm, const juce::File& file, int root, sosc::Zone& z)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples < 16 || reader->sampleRate <= 0.0) return false;
        const int n = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60.0));      // at most one minute
        const int chans = (int) std::min<unsigned> (2u, std::max<unsigned> (1u, reader->numChannels));
        juce::AudioBuffer<float> buf (chans, n);
        reader->read (&buf, 0, n, 0, true, chans > 1);
        z.channels = chans; z.length = n; z.sr = reader->sampleRate; z.root = root;
        float peak = 1.0e-6f;
        for (int c = 0; c < chans; ++c)
        {
            z.d[c].assign (buf.getReadPointer (c), buf.getReadPointer (c) + n);
            for (float v : z.d[c]) peak = std::max (peak, std::abs (v));
        }
        const float g = 0.8f / peak;                                            // same loudness for every sample
        for (int c = 0; c < chans; ++c) for (auto& v : z.d[c]) v *= g;
        return true;
    }

    /** Builds an oscillator source from an id (any thread). multi = the id may be a multisample group. */
    std::unique_ptr<sosc::Source> load (const juce::String& id, bool multi, bool wantSpectral)
    {
        ensureScanned();
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::vector<std::pair<juce::File, int>> files;
        if (multi && id.startsWith ("multi:"))
        {
            const juce::ScopedLock sl (lock);
            for (const auto& in : insts)
                if (in.id == id) for (int i : in.samples) files.push_back ({ list[(size_t) i].file, list[(size_t) i].root });
        }
        else
        {
            const auto f = fileFor (id);
            if (f.existsAsFile()) files.push_back ({ f, rootFromName (f.getFileNameWithoutExtension()) });
        }
        if (files.empty()) return nullptr;

        auto src = std::make_unique<sosc::Source>();
        src->name = displayName (id).toStdString();
        for (const auto& fr : files)
        {
            sosc::Zone z;
            if (readZone (fm, fr.first, fr.second, z)) src->zones.push_back (std::move (z));
        }
        if (src->zones.empty()) return nullptr;
        std::sort (src->zones.begin(), src->zones.end(), [] (const sosc::Zone& a, const sosc::Zone& b) { return a.root < b.root; });
        for (size_t i = 0; i < src->zones.size(); ++i)
        {
            src->zones[i].lo = i == 0 ? 0 : src->zones[i - 1].hi + 1;
            src->zones[i].hi = i + 1 < src->zones.size() ? (src->zones[i].root + src->zones[i + 1].root) / 2 : 127;
        }
        if (wantSpectral) sosc::buildSpectral (*src);
        return src;
    }

private:
    SampleLibrary() = default;
    juce::CriticalSection lock;
    std::vector<Sample> list;
    std::vector<Instrument> insts;
    bool scanned = false;
};
}
