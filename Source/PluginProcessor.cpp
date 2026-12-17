#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

using namespace pm;

namespace pmid
{
const char* const factoryNames[NumPatterns] = { "CINQUE SU QUATTRO", "ROLLING SU TRE", "ACIDO SU SETTE", "DUB SU TRE",
                                                 "SPEZZATO SU SEI", "MINIMALE", "SOLO CASSA", "VUOTO" };
const char* const voiceIds[NumVoices] = { "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7" };

juce::String voice (int v, const char* what) { return juce::String (voiceIds[juce::jlimit (0, NumVoices - 1, v)]) + "_" + what; }

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.f)) + " %"; };
    auto db = [] (float v, int) { return v <= -59.5f ? String ("-INF") : String (v, 1) + " DB"; };
    auto ms = [] (float v, int) { return String (roundToInt (v)) + " MS"; };
    auto hz = [] (float v, int) { return v >= 1000.f ? String (v / 1000.f, 2) + " KHZ" : String (roundToInt (v)) + " HZ"; };
    auto st = [] (float v, int) { const int s = roundToInt (v); return (s > 0 ? "+" : "") + String (s) + " ST"; };
    auto bipolar = [] (float v, int) { const int p = roundToInt (v * 100.f); return p == 0 ? String ("C") : (p < 0 ? "L" + String (-p) : "R" + String (p)); };

    auto add = [&l] (std::unique_ptr<RangedAudioParameter> p) { l.add (std::move (p)); };
    add (std::make_unique<AudioParameterFloat> (ParameterID { "tempo", 1 }, "Tempo", NormalisableRange<float> (60.f, 200.f, 0.1f), 128.f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " BPM"; })));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "swing", 1 }, "Swing", NormalisableRange<float> (0.f, 1.f), 0.f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "master", 1 }, "Volume generale", NormalisableRange<float> (-60.f, 6.f, 0.1f, 2.5f), -3.f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    add (std::make_unique<AudioParameterBool> (ParameterID { "metro", 1 }, "Metronomo", false));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "drumvol", 1 }, "Volume batteria", NormalisableRange<float> (0.f, 1.5f), 1.f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "bassvol", 1 }, "Volume basso", NormalisableRange<float> (0.f, 1.5f), 1.f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    StringArray roots;
    for (int i = 0; i < 12; ++i) roots.add (noteName (i));
    add (std::make_unique<AudioParameterChoice> (ParameterID { "root", 1 }, "Tonica", roots, 9));
    StringArray sc;
    for (int i = 0; i < NumScales; ++i) sc.add (String::fromUTF8 (scaleName (i)));
    add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scala", sc, 0));
    add (std::make_unique<AudioParameterInt> (ParameterID { "octave", 1 }, "Ottava basso", -2, 2, 0));

    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_wave", 1 }, "Basso forma", NormalisableRange<float> (0.f, 1.f), 0.f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                    return v < 0.02f ? String ("SEGA") : v > 0.98f ? String ("QUADRA") : String (roundToInt (v * 100.f)) + " % QUADRA"; })));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_sub", 1 }, "Basso sub", NormalisableRange<float> (0.f, 1.f), 0.3f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_cutoff", 1 }, "Basso taglio", NormalisableRange<float> (30.f, 6000.f, 0.f, 0.3f), 380.f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (hz)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_reso", 1 }, "Basso risonanza", NormalisableRange<float> (0.f, 1.f), 0.55f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_envmod", 1 }, "Basso inviluppo", NormalisableRange<float> (0.f, 1.f), 0.5f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_decay", 1 }, "Basso decadimento", NormalisableRange<float> (30.f, 2000.f, 0.f, 0.4f), 280.f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_accent", 1 }, "Basso accento", NormalisableRange<float> (0.f, 1.f), 0.6f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_slide", 1 }, "Basso slide", NormalisableRange<float> (5.f, 400.f, 0.f, 0.5f), 60.f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_drive", 1 }, "Basso drive", NormalisableRange<float> (0.f, 1.f), 0.3f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    add (std::make_unique<AudioParameterFloat> (ParameterID { "b_level", 1 }, "Basso livello", NormalisableRange<float> (0.f, 1.f), 0.7f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    add (std::make_unique<AudioParameterBool> (ParameterID { "b_mute", 1 }, "Basso muto", false));

    static const float defTone[NumVoices] = { 0.35f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.4f };
    static const float defDecay[NumVoices] = { 0.45f, 0.4f, 0.4f, 0.35f, 0.35f, 0.35f, 0.45f, 0.4f };
    static const float defPan[NumVoices] = { 0.f, 0.f, -0.2f, 0.25f, 0.25f, -0.3f, 0.2f, -0.25f };
    for (int v = 0; v < NumVoices; ++v)
    {
        const String n = String::fromUTF8 (voiceName (v)).toLowerCase();
        add (std::make_unique<AudioParameterFloat> (ParameterID { voice (v, "tune"), 1 }, n + " intonazione", NormalisableRange<float> (-12.f, 12.f, 0.1f), 0.f,
                                                    AudioParameterFloatAttributes().withStringFromValueFunction (st)));
        add (std::make_unique<AudioParameterFloat> (ParameterID { voice (v, "decay"), 1 }, n + " decadimento", NormalisableRange<float> (0.f, 1.f), defDecay[v],
                                                    AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
        add (std::make_unique<AudioParameterFloat> (ParameterID { voice (v, "tone"), 1 }, n + " tono", NormalisableRange<float> (0.f, 1.f), defTone[v],
                                                    AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
        add (std::make_unique<AudioParameterFloat> (ParameterID { voice (v, "level"), 1 }, n + " livello", NormalisableRange<float> (0.f, 1.f), 0.7f,
                                                    AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
        add (std::make_unique<AudioParameterFloat> (ParameterID { voice (v, "pan"), 1 }, n + " panorama", NormalisableRange<float> (-1.f, 1.f), defPan[v],
                                                    AudioParameterFloatAttributes().withStringFromValueFunction (bipolar)));
        add (std::make_unique<AudioParameterBool> (ParameterID { voice (v, "mute"), 1 }, n + " muto", false));
    }
    return l;
}
}

namespace
{
const char* const rawIds[] = { "tempo", "swing", "master", "metro", "drumvol", "bassvol", "root", "scale", "octave",
                               "b_wave", "b_sub", "b_cutoff", "b_reso", "b_envmod", "b_decay", "b_accent", "b_slide", "b_drive", "b_level", "b_mute" };
enum Raw { RTempo, RSwing, RMaster, RMetro, RDrumVol, RBassVol, RRoot, RScale, ROctave,
           RWave, RSub, RCutoff, RReso, REnv, RDecay, RAccent, RSlide, RDrive, RLevel, RMute, NumRaw };
const char* const voiceFields[] = { "tune", "decay", "tone", "level", "pan", "mute" };

inline float limiter (float x)
{
    const float a = std::abs (x);
    if (a <= 0.8f) return x;
    const float y = 0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f);
    return x < 0 ? -y : y;
}

// batteria General MIDI (canale 10) -> voce
int gmToVoice (int note)
{
    switch (note)
    {
        case 35: case 36: return Kick;
        case 38: case 39: case 40: return Clap;
        case 37: return Rim;
        case 42: case 44: return HatC;
        case 46: return HatO;
        case 51: case 53: case 59: return Ride;
        case 41: case 43: case 45: case 47: case 48: case 50: return Tom;
        case 56: case 54: case 70: case 75: case 76: return Perc;
        default: return -1;
    }
}

juce::MidiMessage stamped (juce::MidiMessage m)
{
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    return m;
}
}

//==============================================================================
PoliMetroProcessor::PoliMetroProcessor()
    : AudioProcessor (BusesProperties()
                          .withOutput ("Mix", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Batteria", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Basso", juce::AudioChannelSet::stereo(), false)),
      params (*this, nullptr, "POLIMETRO", pmid::createLayout())
{
    static_assert (sizeof (rawIds) / sizeof (rawIds[0]) == NumRaw, "parametri");
    for (int i = 0; i < NumRaw; ++i) raw[i] = params.getRawParameterValue (rawIds[i]);
    for (int v = 0; v < NumVoices; ++v)
        for (auto* f : voiceFields) voiceRaw.push_back (params.getRawParameterValue (pmid::voice (v, f)));
    for (int i = 0; i < NumPatterns; ++i) patternNames[i] = pmid::factoryNames[i];
    padNotes.reset (48000.0);

    // MIDI Learn: A il basso, B batteria (voce per voce il livello), C ritmo e tonalità, D intonazioni
    juce::StringArray levels, tunes;
    for (int v = 0; v < NumVoices; ++v) { levels.add (pmid::voice (v, "level")); tunes.add (pmid::voice (v, "tune")); }
    midiMap.setBanks ({ juce::StringArray { "b_cutoff", "b_reso", "b_envmod", "b_decay", "b_accent", "b_slide", "b_drive", "b_level" },
                        levels,
                        juce::StringArray { "tempo", "swing", "master", "drumvol", "bassvol", "root", "scale", "octave" },
                        tunes });
    midiMap.loadDefault();

    if (juce::SystemStats::getEnvironmentVariable ("POLIMETRO_NO_PAD", {}).isEmpty())
    {
        pad = std::make_unique<ControlSurface> (*this);
        pad->setKind (ControlSurface::Auto);   // il Push si trova da solo
    }
    startTimerHz (20);
}

PoliMetroProcessor::~PoliMetroProcessor()
{
    stopTimer();
    pad.reset();      // prima il Push: spegne luci e restituisce il controller
}

bool PoliMetroProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        const auto& s = layouts.outputBuses.getReference (i);
        if (! s.isDisabled() && s != juce::AudioChannelSet::stereo()) return false;
    }
    return layouts.inputBuses.isEmpty();
}

void PoliMetroProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    padNotes.reset (sampleRate);
    const int n = juce::jmax (16, samplesPerBlock);
    drumBuf.setSize (2, n);
    bassBuf.setSize (2, n);
    mixBuf.setSize (2, n);
}

void PoliMetroProcessor::readParams()
{
    auto r = [this] (int i) { return raw[i]->load(); };
    engine.global.swing = r (RSwing);
    engine.global.metronome = r (RMetro) > 0.5f;
    engine.global.drumsGain = r (RDrumVol);
    engine.global.bassGain = r (RBassVol);
    engine.global.solo = soloVoice;
    auto& b = engine.bass;
    b.root = juce::roundToInt (r (RRoot)); b.scale = juce::roundToInt (r (RScale)); b.octave = juce::roundToInt (r (ROctave));
    b.wave = r (RWave); b.sub = r (RSub); b.cutoff = r (RCutoff); b.reso = r (RReso); b.envmod = r (REnv); b.decayMs = r (RDecay);
    b.accent = r (RAccent); b.slideMs = r (RSlide); b.drive = r (RDrive); b.level = r (RLevel); b.mute = r (RMute) > 0.5f;
    for (int v = 0; v < NumVoices; ++v)
    {
        auto& vp = engine.voices[(size_t) v];
        auto* vr = &voiceRaw[(size_t) v * 6];
        vp.tune = vr[0]->load(); vp.decay = vr[1]->load(); vp.tone = vr[2]->load(); vp.level = vr[3]->load(); vp.pan = vr[4]->load(); vp.mute = vr[5]->load() > 0.5f;
    }
}

void PoliMetroProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (drumBuf.getNumSamples() < n)
    {
        drumBuf.setSize (2, n, false, false, true);
        bassBuf.setSize (2, n, false, false, true);
        mixBuf.setSize (2, n, false, false, true);
    }
    readParams();
    if (panicRequested.exchange (false)) engine.panic();

    pm::Transport tr;
    tr.bpm = raw[RTempo]->load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) tr.bpm = *bpm;
            if (pos->getIsPlaying())
                if (auto ppq = pos->getPpqPosition()) { tr.hostPlaying = true; tr.hostPpq = *ppq; }
        }
    hostPlaying.store (tr.hostPlaying);

    midiMap.process (midi);
    keyboardState.processNextMidiBuffer (midi, 0, n, true);
    juce::MidiBuffer fromPad;
    padNotes.removeNextBlockOfMessages (fromPad, n);
    midi.addEvents (fromPad, 0, n, 0);

    drumBuf.clear (0, n); bassBuf.clear (0, n); mixBuf.clear (0, n);
    float* dL = drumBuf.getWritePointer (0); float* dR = drumBuf.getWritePointer (1);
    float* bL = bassBuf.getWritePointer (0); float* bR = bassBuf.getWritePointer (1);
    float* mL = mixBuf.getWritePointer (0); float* mR = mixBuf.getWritePointer (1);

    engine.beginBlock (tr, n);
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > pos) { engine.render (pos, at - pos, mL, mR, dL, dR, bL, bR); pos = at; }
        const auto m = meta.getMessage();
        if (m.isAllSoundOff() || m.isAllNotesOff() || m.isResetAllControllers()) { engine.panic(); continue; }
        const int ch = m.getChannel();
        if (m.isNoteOn())
        {
            if (ch == 16) engine.hitDrum (m.getNoteNumber() - 36, m.getFloatVelocity());            // pad e pannello
            else if (ch == 10) engine.hitDrum (gmToVoice (m.getNoteNumber()), m.getFloatVelocity());
            else engine.liveBassOn (m.getNoteNumber(), m.getFloatVelocity());
        }
        else if (m.isNoteOff() && ch != 10 && ch != 16) engine.liveBassOff (m.getNoteNumber());
    }
    if (pos < n) engine.render (pos, n - pos, mL, mR, dL, dR, bL, bR);
    engine.endBlock();
    midi.clear();

    const float master = juce::Decibels::decibelsToGain (raw[RMaster]->load(), -59.5f);
    auto mainOut = getBusBuffer (buffer, false, 0);
    for (int c = 0; c < mainOut.getNumChannels() && c < 2; ++c)
    {
        auto* dst = mainOut.getWritePointer (c);
        const auto* src = mixBuf.getReadPointer (c);
        for (int i = 0; i < n; ++i) dst[i] = limiter (src[i] * master);
    }
    auto copyBus = [&] (int bus, const juce::AudioBuffer<float>& src)
    {
        if (getBusCount (false) <= bus || ! getBus (false, bus)->isEnabled()) return;
        auto out = getBusBuffer (buffer, false, bus);
        for (int c = 0; c < out.getNumChannels() && c < 2; ++c)
        {
            auto* dst = out.getWritePointer (c);
            const auto* s = src.getReadPointer (c);
            for (int i = 0; i < n; ++i) dst[i] = limiter (s[i] * master);
        }
    };
    copyBus (1, drumBuf);
    copyBus (2, bassBuf);
    for (int c = getTotalNumOutputChannels(); c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
}

//==============================================================================
void PoliMetroProcessor::setRunning (bool r)
{
    engine.internalRun.store (r);
    if (! r) padNotes.addMessageToQueue (stamped (juce::MidiMessage::allNotesOff (15)));
}

void PoliMetroProcessor::selectPattern (int index)
{
    index = juce::jlimit (0, NumPatterns - 1, index);
    if (isRunning() && index != pattern()) engine.nextPattern.store (index);
    else { engine.nextPattern.store (-1); engine.currentPattern.store (index); }
    edited();
}

juce::String PoliMetroProcessor::patternName (int i) const
{
    return i >= 0 && i < NumPatterns ? patternNames[i] : juce::String();
}

void PoliMetroProcessor::snapshotForUndo()
{
    undoBuffer.copyFrom (editPattern());
    undoPattern = pattern();
    undoFull = true;
}

void PoliMetroProcessor::edited() { editCounter.fetch_add (1); }

void PoliMetroProcessor::undo()
{
    if (! undoFull || undoPattern < 0) return;
    Pattern tmp;
    tmp.copyFrom (engine.patterns[undoPattern]);
    engine.patterns[undoPattern].copyFrom (undoBuffer);
    undoBuffer.copyFrom (tmp);     // un secondo ANNULLA rimette com'era
    edited();
}

void PoliMetroProcessor::setDrumLen (int steps)
{
    editPattern().drumLen.store (juce::jlimit (1, MaxSteps, steps));
    edited();
}

void PoliMetroProcessor::setBassLen (int steps)
{
    editPattern().bassLen.store (juce::jlimit (1, MaxSteps, steps));
    edited();
}

void PoliMetroProcessor::toggleDrum (int v, int step)
{
    if (v < 0 || v >= NumVoices || step < 0 || step >= MaxSteps) return;
    snapshotForUndo();
    auto& s = editPattern().drum[v][step];
    if (accentMode) s.store (s.load() == 2 ? 1 : 2);
    else s.store (s.load() ? 0 : 1);
    edited();
}

void PoliMetroProcessor::cycleDrumAccent (int v, int step)
{
    if (v < 0 || v >= NumVoices || step < 0 || step >= MaxSteps) return;
    snapshotForUndo();
    auto& s = editPattern().drum[v][step];
    s.store (s.load() == 2 ? 1 : 2);
    edited();
}

void PoliMetroProcessor::toggleBass (int step)
{
    if (step < 0 || step >= MaxSteps) return;
    if (accentMode) { toggleBassAccent (step); return; }
    if (slideMode) { toggleBassSlide (step); return; }
    snapshotForUndo();
    auto& p = editPattern();
    p.bassOn[step].store (p.bassOn[step].load() ? 0 : 1);
    selectedBassStep = step;
    edited();
}

void PoliMetroProcessor::toggleBassAccent (int step)
{
    if (step < 0 || step >= MaxSteps) return;
    snapshotForUndo();
    auto& p = editPattern();
    p.bassAcc[step].store (p.bassAcc[step].load() ? 0 : 1);
    p.bassOn[step].store (1);
    selectedBassStep = step;
    edited();
}

void PoliMetroProcessor::toggleBassSlide (int step)
{
    if (step < 0 || step >= MaxSteps) return;
    snapshotForUndo();
    auto& p = editPattern();
    p.bassSlide[step].store (p.bassSlide[step].load() ? 0 : 1);
    p.bassOn[step].store (1);
    selectedBassStep = step;
    edited();
}

void PoliMetroProcessor::setBassDegree (int step, int degree, bool turnOn)
{
    if (step < 0 || step >= MaxSteps) return;
    snapshotForUndo();
    auto& p = editPattern();
    p.bassDeg[step].store ((uint8_t) juce::jlimit (0, MaxDegree, degree));
    if (turnOn) p.bassOn[step].store (1);
    selectedBassStep = step;
    edited();
}

void PoliMetroProcessor::clearVoice (int v) { snapshotForUndo(); editPattern().clearDrumVoice (v); edited(); }
void PoliMetroProcessor::clearBass() { snapshotForUndo(); editPattern().clearBass(); edited(); }
void PoliMetroProcessor::clearPattern()
{
    snapshotForUndo();
    auto& p = editPattern();
    const int d = p.drumLen.load(), b = p.bassLen.load();
    p.clear();
    p.drumLen.store (d); p.bassLen.store (b);
    edited();
}

void PoliMetroProcessor::randomiseVoice (int v)
{
    snapshotForUndo();
    pm::randomiseDrumVoice (editPattern(), v, drumLen(), (uint32_t) juce::Random::getSystemRandom().nextInt());
    edited();
}

void PoliMetroProcessor::randomiseBass()
{
    snapshotForUndo();
    pm::randomiseBass (editPattern(), bassLen(), (uint32_t) juce::Random::getSystemRandom().nextInt());
    edited();
}

void PoliMetroProcessor::rotateBass (int by)
{
    snapshotForUndo();
    pm::rotateBass (editPattern(), bassLen(), by);
    edited();
}

void PoliMetroProcessor::copyPattern() { clipboard.copyFrom (editPattern()); clipboardFull = true; edited(); }
void PoliMetroProcessor::pastePattern()
{
    if (! clipboardFull) return;
    snapshotForUndo();
    editPattern().copyFrom (clipboard);
    edited();
}

void PoliMetroProcessor::duplicateToNext()
{
    const int next = (pattern() + 1) % NumPatterns;
    engine.patterns[next].copyFrom (editPattern());
    patternNames[next] = patternNames[pattern()] + " 2";
    selectPattern (next);
}

void PoliMetroProcessor::doubleBassLoop()
{
    const int len = bassLen();
    if (len * 2 > MaxSteps) return;
    snapshotForUndo();
    auto& p = editPattern();
    for (int i = 0; i < len; ++i)
    {
        p.bassOn[len + i].store (p.bassOn[i].load()); p.bassDeg[len + i].store (p.bassDeg[i].load());
        p.bassAcc[len + i].store (p.bassAcc[i].load()); p.bassSlide[len + i].store (p.bassSlide[i].load());
    }
    p.bassLen.store (len * 2);
    edited();
}

void PoliMetroProcessor::recordHit (int v)
{
    previewDrum (v);
    if (! recordArmed || ! isRunning()) return;
    const long long step = (long long) std::llround (engine.ppqNow.load() * 4.0);
    const int idx = pm::Engine::wrap (step, drumLen());
    auto& s = editPattern().drum[v][idx];
    if (s.load() == 0) { snapshotForUndo(); s.store (1); edited(); }
}

void PoliMetroProcessor::recordBassDegree (int degree)
{
    previewBass (degree);
    if (recordArmed && isRunning())
    {
        const long long step = (long long) std::llround (engine.ppqNow.load() * 4.0);
        setBassDegree (pm::Engine::wrap (step, bassLen()), degree, true);
    }
    else setBassDegree (selectedBassStep, degree, true);
}

void PoliMetroProcessor::previewDrum (int v, float velocity)
{
    if (v < 0 || v >= NumVoices) return;
    padNotes.addMessageToQueue (stamped (juce::MidiMessage::noteOn (16, 36 + v, velocity)));
}

void PoliMetroProcessor::previewBass (int degree)
{
    if (isRunning()) return;     // mentre suona il basso è del sequencer
    stopPreviewBass();
    previewNote = engine.bassNoteFor (degree);
    padNotes.addMessageToQueue (stamped (juce::MidiMessage::noteOn (15, previewNote, 0.8f)));
    previewOffAt = juce::Time::getMillisecondCounterHiRes() + 350.0;
}

void PoliMetroProcessor::stopPreviewBass()
{
    if (previewNote < 0) return;
    padNotes.addMessageToQueue (stamped (juce::MidiMessage::noteOff (15, previewNote)));
    previewNote = -1;
}

void PoliMetroProcessor::timerCallback()
{
    if (previewNote >= 0 && juce::Time::getMillisecondCounterHiRes() > previewOffAt) stopPreviewBass();
}

void PoliMetroProcessor::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    const double dt = now - lastTap;
    lastTap = now;
    if (dt > 2.0 || dt < 0.2) { tapCount = 0; tapSum = 0; return; }
    tapSum += dt; ++tapCount;
    setParam ("tempo", (float) (60.0 * tapCount / tapSum));
}

void PoliMetroProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (params.getParameter (id)))
        p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (p->getNormalisableRange().start, p->getNormalisableRange().end, v)));
}

void PoliMetroProcessor::nudgeParam (const juce::String& id, float delta)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (params.getParameter (id)))
        setParam (id, p->convertFrom0to1 (p->getValue()) + delta);
}

int PoliMetroProcessor::stepsToRealign() const
{
    const int cyc = cycleSteps();
    if (cyc <= 0) return 0;
    const long long k = currentStep();
    if (k < 0) return cyc;
    const int in = pm::Engine::wrap (k, cyc);
    return in == 0 ? cyc : cyc - in;
}

//==============================================================================
void PoliMetroProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = params.copyState();
    state.removeChild (state.getChildWithName ("PATTERNS"), nullptr);
    state.removeChild (state.getChildWithName ("MIDIMAP"), nullptr);
    juce::ValueTree pats ("PATTERNS");
    pats.setProperty ("current", pattern(), nullptr);
    for (int i = 0; i < NumPatterns; ++i)
    {
        juce::ValueTree p ("P");
        p.setProperty ("name", patternNames[i], nullptr);
        p.setProperty ("data", juce::String (engine.patterns[i].toText()), nullptr);
        pats.appendChild (p, nullptr);
    }
    state.appendChild (pats, nullptr);
    state.appendChild (midiMap.toValueTree(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void PoliMetroProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType (params.state.getType())) return;
    const auto pats = tree.getChildWithName ("PATTERNS");
    if (pats.isValid())
    {
        for (int i = 0; i < juce::jmin (NumPatterns, pats.getNumChildren()); ++i)
        {
            const auto p = pats.getChild (i);
            patternNames[i] = p.getProperty ("name", pmid::factoryNames[i]).toString();
            engine.patterns[i].fromText (p.getProperty ("data").toString().toStdString());
        }
        engine.currentPattern.store (juce::jlimit (0, NumPatterns - 1, (int) pats.getProperty ("current", 0)));
    }
    midiMap.fromValueTree (tree.getChildWithName ("MIDIMAP"));
    tree.removeChild (tree.getChildWithName ("PATTERNS"), nullptr);
    tree.removeChild (tree.getChildWithName ("MIDIMAP"), nullptr);
    params.replaceState (tree);
    edited();
}

juce::AudioProcessorEditor* PoliMetroProcessor::createEditor() { return new PoliMetroEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PoliMetroProcessor(); }
