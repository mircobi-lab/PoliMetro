// MBStudio91 PoliMetro - motore senza JUCE: batteria a 8 voci, basso monofonico e sequencer polimetrico.
// La batteria gira su un ciclo di drumLen sedicesimi, il basso su uno di bassLen: si riallineano ogni mcm(drumLen, bassLen).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

namespace pm
{
constexpr int NumVoices = 8, MaxSteps = 64, NumPatterns = 8, NumScales = 8, MaxDegree = 14;
enum Voice { Kick = 0, Clap, Rim, HatC, HatO, Ride, Tom, Perc };
const char* voiceName (int v);          // "CASSA", "CLAP", ...
const char* scaleName (int s);          // "MINORE", "FRIGIO", ...
const char* noteName (int pc);          // "DO", "DO#", ...
int scaleSize (int s);
int degreeToSemis (int scale, int degree);   // grado (0..14) -> semitoni dalla tonica
int gcd (int a, int b);
int lcm (int a, int b);

// valori dei passi della batteria: 0 spento, 1 acceso, 2 con accento
struct Pattern
{
    std::atomic<uint8_t> drum[NumVoices][MaxSteps];
    std::atomic<uint8_t> bassOn[MaxSteps], bassDeg[MaxSteps], bassAcc[MaxSteps], bassSlide[MaxSteps];
    std::atomic<int> drumLen { 16 }, bassLen { 20 };    // sedicesimi del ciclo di batteria e di basso (1..64)
    Pattern() { clear(); }
    void clear();
    void clearDrumVoice (int v);
    void clearBass();
    void copyFrom (const Pattern&);
    std::string toText() const;          // per salvare lo stato: righe "D v ..." e "B ..."
    bool fromText (const std::string&);
};

void makeFactoryPattern (Pattern&, int index);
void randomiseDrumVoice (Pattern&, int voice, int length, uint32_t seed);
void randomiseBass (Pattern&, int length, uint32_t seed);
void rotateBass (Pattern&, int length, int by);

struct VoiceParams { float tune = 0, decay = 0.5f, tone = 0.5f, level = 0.7f, pan = 0; bool mute = false; };
struct BassParams
{
    float wave = 0, sub = 0.3f, cutoff = 400, reso = 0.6f, envmod = 0.5f, decayMs = 300, accent = 0.5f, slideMs = 60, drive = 0.3f, level = 0.7f;
    int root = 9, scale = 0, octave = 0;   // LA minore, ottava del LA 1
    bool mute = false;
};
struct GlobalParams
{
    float swing = 0;             // 0..1 = sedicesimi dispari spostati da 0 a mezzo passo
    float drumsGain = 1, bassGain = 1;
    bool metronome = false;
    int solo = -1;               // voce in solo, -1 nessuna
};

// ------------------------------------------------------------------ DSP
struct Svf    // filtro a variabili di stato (Cytomic), passa basso / banda / alto
{
    float ic1 = 0, ic2 = 0, g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
    void set (float sr, float fc, float q);
    void reset() { ic1 = ic2 = 0; }
    inline void tick (float x, float& lp, float& bp, float& hp)
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

class DrumVoice
{
public:
    static constexpr int ClickType = 8;   // metronomo
    void prepare (float sampleRate, int voice);
    void trigger (float velocity, const VoiceParams&);
    void choke() { amp = 0; active = false; }
    void render (float* l, float* r, int n);   // somma in l/r
    bool isActive() const { return active; }
private:
    int type = 0;
    float sr = 48000, t = 0, dt = 1.f / 48000, gain = 1, amp = 0, env2 = 0, coefA = 0, coef2 = 0, panL = 0.7f, panR = 0.7f;
    float f0 = 50, decay = 0.3f, tone = 0.5f, phase = 0, phase2 = 0, ratio = 1.5f;
    float metal[6] {}, metalInc[6] {};
    uint32_t noise = 22222;
    Svf f1, f2;
    bool active = false;
    float nextNoise() { noise = noise * 1664525u + 1013904223u; return (float) (int32_t) noise * (1.0f / 2147483648.0f); }
    float metalSum();
};

// Decimatore 2:1 a fase lineare (63 prese, finestra di Blackman, taglio a 0,22 della frequenza interna):
// il basso lavora al doppio della frequenza della DAW e torna giù senza aliasing udibile.
class Decimator2
{
public:
    Decimator2();
    void reset();
    float process (float a, float b);    // due campioni interni -> uno in uscita
private:
    static constexpr int taps = 63;
    float h[taps] {};
    float hist[taps * 2] {};
    int pos = 0;
};

class BassVoice
{
public:
    void prepare (float sampleRate);
    void noteOn (int note, bool accent, bool legato, const BassParams&);
    void noteOff() { gate = false; }
    void kill() { gate = false; ampEnv = 0; active = false; filt1.reset(); filt2.reset(); dec.reset(); }
    void render (float* l, float* r, int n, const BassParams&);
    bool isActive() const { return active; }
private:
    Decimator2 dec;
    int ctr = 0;
    float sr = 96000, phase = 0, subPhase = 0, freq = 110, target = 110, ampEnv = 0, fEnv = 0, accentAmt = 0, cutoffSmooth = 400;
    bool gate = false, active = false;
    Svf filt1, filt2;
};

// ------------------------------------------------------------------ motore
struct Transport
{
    bool hostPlaying = false;    // il DAW suona: si segue la sua posizione
    double hostPpq = 0;          // posizione in semiminime all'inizio del blocco
    double bpm = 120;
};

class Engine
{
public:
    Engine();
    void prepare (double sampleRate);
    void panic();

    // parametri (scritti dal processore all'inizio di ogni blocco, sullo stesso thread)
    std::array<VoiceParams, NumVoices> voices;
    BassParams bass;
    GlobalParams global;

    Pattern patterns[NumPatterns];
    std::atomic<int> currentPattern { 0 }, nextPattern { -1 };
    std::atomic<bool> internalRun { false };
    std::atomic<bool> restartRequest { false };

    // stato visibile al pannello e al Push
    std::atomic<long long> absStep { -1 };    // sedicesimo corrente dall'inizio
    std::atomic<double> ppqNow { 0 };
    std::atomic<bool> running { false };
    std::atomic<float> drumLevel { 0 }, bassLevel { 0 };
    std::atomic<uint32_t> voiceHits { 0 };     // un bit per voce colpita, lo azzera chi legge

    // blocco: prima beginBlock, poi render a pezzi (gli eventi MIDI stanno tra un pezzo e l'altro)
    void beginBlock (const Transport&, int numSamples);
    void render (int start, int num, float* mixL, float* mixR, float* drL, float* drR, float* baL, float* baR);
    void endBlock();

    // suono dal vivo (MIDI o pad)
    void hitDrum (int voice, float velocity);
    void liveBassOn (int note, float velocity);
    void liveBassOff (int note);

    // passo assoluto -> passo nel ciclo di batteria e basso
    static int wrap (long long step, int len) { const long long m = step % len; return (int) (m < 0 ? m + len : m); }
    int bassNoteFor (int degree) const;

private:
    double sr = 48000;
    DrumVoice drums[NumVoices];
    DrumVoice click;
    BassVoice bassVoice;
    double ppqStart = 0, ppqPerSample = 0;
    double internalPpq = 0;
    bool wasRunning = false, usingHost = false;
    long long lastStepDone = -1, lastHalfDone = -1;
    int liveNote = -1;
    bool bassHeld = false;
    double expectedPpq = -1;
    void resync (double ppq);
    double halfTime (long long step) const { return 0.5 * (stepTime (step) + stepTime (step + 1)); }
    int blockLen = 0;
    float peakD = 0, peakB = 0;
    void stepEvent (long long step);
    void halfStepEvent (long long step);
    void metronomeClick (long long step);
    double stepTime (long long step) const;   // in semiminime, con lo swing
};
} // namespace pm
