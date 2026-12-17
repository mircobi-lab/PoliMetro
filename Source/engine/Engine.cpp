#include "Engine.h"

#include <algorithm>
#include <iterator>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <sstream>

namespace pm
{
namespace
{
constexpr float twoPi = 6.28318530718f;
const char* voiceNames[NumVoices] = { "CASSA", "CLAP", "RIM", "HAT CHIUSO", "HAT APERTO", "RIDE", "TOM", "PERC" };
const char* scaleNames[NumScales] = { "MINORE", "FRIGIO", "DORICO", "MISOLIDIO", "MAGGIORE", "MINORE ARMONICA", "PENTATONICA MIN.", "CROMATICA" };
const int scales[NumScales][12] = {
    { 0, 2, 3, 5, 7, 8, 10 }, { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 },
    { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 3, 5, 7, 10 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } };
const int scaleSizes[NumScales] = { 7, 7, 7, 7, 7, 7, 5, 12 };
const char* noteNames[12] = { "DO", "DO#", "RE", "RE#", "MI", "FA", "FA#", "SOL", "SOL#", "LA", "LA#", "SI" };

inline float polyBlep (float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
    if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
    return 0.f;
}
inline float fastTanh (float x) { const float x2 = x * x; return x * (27.f + x2) / (27.f + 9.f * x2); }
inline float softClip (float x) { return x > 3.f ? 1.f : (x < -3.f ? -1.f : fastTanh (x)); }

uint32_t rnd (uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
}

const char* voiceName (int v) { return v >= 0 && v < NumVoices ? voiceNames[v] : ""; }
const char* scaleName (int s) { return s >= 0 && s < NumScales ? scaleNames[s] : ""; }
const char* noteName (int pc) { return noteNames[((pc % 12) + 12) % 12]; }
int scaleSize (int s) { return scaleSizes[std::clamp (s, 0, NumScales - 1)]; }
int degreeToSemis (int scale, int degree)
{
    scale = std::clamp (scale, 0, NumScales - 1);
    const int n = scaleSizes[scale];
    degree = std::max (0, degree);
    return 12 * (degree / n) + scales[scale][degree % n];
}
int gcd (int a, int b) { while (b != 0) { const int t = a % b; a = b; b = t; } return a < 0 ? -a : a; }
int lcm (int a, int b) { return a <= 0 || b <= 0 ? 0 : a / gcd (a, b) * b; }

//==============================================================================
void Pattern::clear()
{
    for (int v = 0; v < NumVoices; ++v) clearDrumVoice (v);
    clearBass();
    drumLen.store (16); bassLen.store (16);
}
void Pattern::clearDrumVoice (int v) { for (auto& s : drum[v]) s.store (0); }
void Pattern::clearBass()
{
    for (int i = 0; i < MaxSteps; ++i) { bassOn[i].store (0); bassDeg[i].store (0); bassAcc[i].store (0); bassSlide[i].store (0); }
}
void Pattern::copyFrom (const Pattern& o)
{
    for (int v = 0; v < NumVoices; ++v)
        for (int i = 0; i < MaxSteps; ++i) drum[v][i].store (o.drum[v][i].load());
    for (int i = 0; i < MaxSteps; ++i)
    {
        bassOn[i].store (o.bassOn[i].load()); bassDeg[i].store (o.bassDeg[i].load());
        bassAcc[i].store (o.bassAcc[i].load()); bassSlide[i].store (o.bassSlide[i].load());
    }
    drumLen.store (o.drumLen.load()); bassLen.store (o.bassLen.load());
}
std::string Pattern::toText() const
{
    static const char* hex = "0123456789abcdef";
    std::string s = "L " + std::to_string (drumLen.load()) + " " + std::to_string (bassLen.load()) + "\n";
    for (int v = 0; v < NumVoices; ++v)
    {
        s += "D";
        for (int i = 0; i < MaxSteps; ++i) s += (char) ('0' + std::min<int> (2, drum[v][i].load()));
        s += "\n";
    }
    s += "B";
    for (int i = 0; i < MaxSteps; ++i)
    {
        s += bassOn[i].load() ? '1' : '0';
        s += hex[std::min<int> (15, bassDeg[i].load())];
        s += bassAcc[i].load() ? '1' : '0';
        s += bassSlide[i].load() ? '1' : '0';
    }
    s += "\n";
    return s;
}
bool Pattern::fromText (const std::string& text)
{
    std::istringstream in (text);
    std::string line;
    int v = 0;
    bool any = false;
    while (std::getline (in, line))
    {
        if (line.size() > 2 && line[0] == 'L')
        {
            int a = 16, b = 16;
            if (std::sscanf (line.c_str() + 1, "%d %d", &a, &b) == 2) { drumLen.store (std::clamp (a, 1, MaxSteps)); bassLen.store (std::clamp (b, 1, MaxSteps)); }
        }
        else if (line.size() >= 1 + MaxSteps && line[0] == 'D' && v < NumVoices)
        {
            for (int i = 0; i < MaxSteps; ++i) drum[v][i].store ((uint8_t) std::clamp (line[(size_t) i + 1] - '0', 0, 2));
            ++v; any = true;
        }
        else if (line.size() >= 1 + 4 * MaxSteps && line[0] == 'B')
        {
            auto hv = [] (char c) { return c >= 'a' ? c - 'a' + 10 : c - '0'; };
            for (int i = 0; i < MaxSteps; ++i)
            {
                const char* p = line.c_str() + 1 + 4 * i;
                bassOn[i].store (p[0] == '1'); bassDeg[i].store ((uint8_t) std::clamp (hv (p[1]), 0, MaxDegree));
                bassAcc[i].store (p[2] == '1'); bassSlide[i].store (p[3] == '1');
            }
            any = true;
        }
    }
    return any;
}

//==============================================================================
// Pattern di fabbrica. La batteria scrive su tutti i 64 passi ripetendo la battuta, il basso ripete il suo motivo:
// così qualsiasi lunghezza scelta suona subito.
namespace
{
void drumsEvery (Pattern& p, int v, std::initializer_list<int> stepsIn16, uint8_t val = 1)
{
    for (int bar = 0; bar < MaxSteps / 16; ++bar)
        for (int s : stepsIn16) p.drum[v][bar * 16 + s].store (val);
}
struct BassNote { int step, deg; bool acc, slide; };
void bassMotif (Pattern& p, int motifLen, std::initializer_list<BassNote> notes)
{
    for (int base = 0; base < MaxSteps; base += motifLen)
        for (auto& n : notes)
        {
            const int i = base + n.step;
            if (i >= MaxSteps) continue;
            p.bassOn[i].store (1); p.bassDeg[i].store ((uint8_t) n.deg); p.bassAcc[i].store (n.acc); p.bassSlide[i].store (n.slide);
        }
}
}

void makeFactoryPattern (Pattern& p, int index)
{
    p.clear();
    static const int bassLens[NumPatterns] = { 20, 12, 28, 12, 24, 20, 16, 16 };
    p.drumLen.store (16);
    p.bassLen.store (bassLens[std::clamp (index, 0, NumPatterns - 1)]);
    switch (index)
    {
        case 0:   // CINQUE SU QUATTRO: basso su 5 battiti (20 passi) sopra una cassa dritta
            drumsEvery (p, Kick, { 0, 4, 8, 12 });
            drumsEvery (p, Clap, { 4, 12 });
            drumsEvery (p, HatC, { 2, 6, 10, 14 });
            drumsEvery (p, HatO, { 14 }, 0);
            drumsEvery (p, Ride, { 2, 6, 10, 14 });
            for (int i = 0; i < MaxSteps; ++i) if (p.drum[Ride][i].load()) p.drum[Ride][i].store (i % 8 == 2 ? 1 : 0);
            bassMotif (p, 20, { { 0, 0, true, false }, { 2, 0, false, false }, { 3, 0, false, false }, { 5, 7, false, true },
                                { 6, 7, false, false }, { 8, 0, true, false }, { 10, 3, false, false }, { 11, 0, false, false },
                                { 13, 0, false, false }, { 14, 5, false, true }, { 15, 4, false, false }, { 17, 0, true, false } });
            break;
        case 1:   // ROLLING: tre sedicesimi del basso dopo ogni cassa
            drumsEvery (p, Kick, { 0, 4, 8, 12 });
            drumsEvery (p, Clap, { 4, 12 });
            drumsEvery (p, HatC, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 });
            drumsEvery (p, HatC, { 2, 6, 10, 14 }, 2);
            drumsEvery (p, HatO, { 2, 10 });
            bassMotif (p, 12, { { 1, 0, false, false }, { 2, 0, true, false }, { 3, 0, false, false },
                                { 5, 0, false, false }, { 6, 0, true, false }, { 7, 7, false, false },
                                { 9, 0, false, false }, { 10, 0, true, false }, { 11, 3, false, false } });
            break;
        case 2:   // ACIDO: 16 passi con accenti e slide su 7 battiti
            drumsEvery (p, Kick, { 0, 4, 8, 12 });
            drumsEvery (p, Rim, { 3, 11 });
            drumsEvery (p, HatC, { 2, 6, 10, 14 });
            drumsEvery (p, Perc, { 7, 15 });
            bassMotif (p, 28, { { 0, 0, true, false }, { 1, 0, false, true }, { 2, 7, false, false }, { 4, 3, true, false },
                                { 5, 0, false, false }, { 6, 10, false, true }, { 7, 9, false, false }, { 9, 0, true, false },
                                { 11, 5, false, true }, { 12, 4, false, false }, { 13, 0, false, false }, { 15, 7, true, false },
                                { 16, 0, false, false }, { 18, 3, false, true }, { 19, 2, false, false }, { 20, 0, true, false },
                                { 22, 7, false, false }, { 23, 0, false, false }, { 25, 10, true, true }, { 26, 7, false, false } });
            break;
        case 3:   // DUB: ride e rim, basso lungo su 3 battiti
            drumsEvery (p, Kick, { 0, 4, 8, 12 });
            drumsEvery (p, Rim, { 6, 14 });
            drumsEvery (p, Ride, { 2, 6, 10, 14 });
            drumsEvery (p, HatC, { 3, 7, 11, 15 });
            bassMotif (p, 12, { { 0, 0, true, true }, { 1, 0, false, false }, { 6, 3, false, false }, { 9, 4, false, false } });
            break;
        case 4:   // SPEZZATO: cassa fuori asse, basso su 6 battiti
            drumsEvery (p, Kick, { 0, 6, 10 });
            drumsEvery (p, Clap, { 4, 12 });
            drumsEvery (p, HatC, { 0, 2, 4, 6, 8, 10, 12, 14 });
            drumsEvery (p, Tom, { 13 });
            drumsEvery (p, Perc, { 3, 9 });
            bassMotif (p, 24, { { 2, 0, true, false }, { 3, 0, false, false }, { 7, 7, false, false }, { 8, 5, false, true },
                                { 9, 4, false, false }, { 14, 0, true, false }, { 18, 3, false, false }, { 21, 0, false, false } });
            break;
        case 5:   // MINIMALE
            drumsEvery (p, Kick, { 0, 4, 8, 12 });
            drumsEvery (p, HatC, { 2, 6, 10, 14 });
            drumsEvery (p, Perc, { 11 });
            bassMotif (p, 20, { { 2, 0, false, false }, { 10, 0, true, false } });
            break;
        case 6:   // SOLO CASSA
            drumsEvery (p, Kick, { 0, 4, 8, 12 });
            break;
        default:  // vuoto
            break;
    }
}

void randomiseDrumVoice (Pattern& p, int v, int length, uint32_t seed)
{
    if (seed == 0) seed = 0x9e3779b9u;
    static const float density[NumVoices] = { 0.3f, 0.15f, 0.2f, 0.55f, 0.15f, 0.35f, 0.12f, 0.2f };
    const int len = std::clamp (length, 1, MaxSteps);
    for (int i = 0; i < MaxSteps; ++i) p.drum[v][i].store (0);
    for (int i = 0; i < len; ++i)
    {
        float d = density[v];
        if (v == Kick && i % 4 == 0) d = 0.95f;
        if (v == Clap && i % 8 == 4) d = 0.85f;
        if (v == HatC && i % 4 == 2) d = 0.9f;
        const float r = (float) (rnd (seed) % 1000) / 1000.f;
        if (r < d) p.drum[v][i].store ((rnd (seed) % 5) == 0 ? 2 : 1);
    }
    for (int i = len; i < MaxSteps; ++i) p.drum[v][i].store (p.drum[v][i % len].load());
}

void randomiseBass (Pattern& p, int length, uint32_t seed)
{
    if (seed == 0) seed = 0x85ebca6bu;
    static const int degs[] = { 0, 0, 0, 0, 7, 3, 5, 4, 2, 10 };
    const int len = std::clamp (length, 1, MaxSteps);
    p.clearBass();
    for (int i = 0; i < len; ++i)
    {
        const bool on = (rnd (seed) % 100) < (i % 4 == 0 ? 35u : 60u);
        if (! on) continue;
        p.bassOn[i].store (1);
        p.bassDeg[i].store ((uint8_t) degs[rnd (seed) % 10]);
        p.bassAcc[i].store ((rnd (seed) % 4) == 0);
        p.bassSlide[i].store ((rnd (seed) % 5) == 0);
    }
    for (int i = len; i < MaxSteps; ++i)
    {
        const int s = i % len;
        p.bassOn[i].store (p.bassOn[s].load()); p.bassDeg[i].store (p.bassDeg[s].load());
        p.bassAcc[i].store (p.bassAcc[s].load()); p.bassSlide[i].store (p.bassSlide[s].load());
    }
}

void rotateBass (Pattern& p, int length, int by)
{
    const int len = std::clamp (length, 1, MaxSteps);
    uint8_t on[MaxSteps], dg[MaxSteps], ac[MaxSteps], sl[MaxSteps];
    for (int i = 0; i < len; ++i) { on[i] = p.bassOn[i].load(); dg[i] = p.bassDeg[i].load(); ac[i] = p.bassAcc[i].load(); sl[i] = p.bassSlide[i].load(); }
    for (int i = 0; i < len; ++i)
    {
        const int s = Engine::wrap ((long long) i - by, len);
        p.bassOn[i].store (on[s]); p.bassDeg[i].store (dg[s]); p.bassAcc[i].store (ac[s]); p.bassSlide[i].store (sl[s]);
    }
}

//==============================================================================
void Svf::set (float sr, float fc, float q)
{
    fc = std::clamp (fc, 10.f, sr * 0.45f);
    g = std::tan (3.14159265f * fc / sr);
    k = 1.f / std::max (0.05f, q);
    a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
}

//==============================================================================
void DrumVoice::prepare (float sampleRate, int voice)
{
    sr = sampleRate; dt = 1.f / sr; type = voice; active = false;
    noise = 22222u + (uint32_t) voice * 7919u;
    f1.reset(); f2.reset();
}

void DrumVoice::trigger (float velocity, const VoiceParams& p)
{
    const float tuneMul = std::pow (2.f, p.tune / 12.f);
    const float pan = std::clamp (p.pan, -1.f, 1.f);
    panL = std::cos ((pan + 1.f) * 0.785398f); panR = std::sin ((pan + 1.f) * 0.785398f);
    gain = p.level * velocity;
    tone = p.tone;
    t = 0; amp = 1; env2 = 1; phase = 0; phase2 = 0; active = true;
    auto coef = [this] (float seconds) { return std::exp (-1.f / (std::max (0.0005f, seconds) * sr)); };
    switch (type)
    {
        case Kick:
            f0 = 46.f * tuneMul; decay = 0.12f + p.decay * 1.0f; coef2 = coef (0.028f); break;
        case Clap:
            decay = 0.08f + p.decay * 0.5f; f1.set (sr, 800.f + tone * 1800.f, 1.4f); f2.set (sr, 500.f, 0.7f); break;
        case Rim:
            f0 = 1650.f * tuneMul; decay = 0.012f + p.decay * 0.06f; coef2 = coef (0.003f); f1.set (sr, 2200.f + tone * 3000.f, 0.8f); break;
        case HatC: case HatO: case Ride:
        {
            static const float hatRatios[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };
            static const float rideRatios[6] = { 180.0f, 258.0f, 331.0f, 423.0f, 489.0f, 617.0f };
            const float* rr = type == Ride ? rideRatios : hatRatios;
            const float mul = (type == Ride ? 1.6f : 1.9f) * tuneMul;
            for (int i = 0; i < 6; ++i) { metalInc[i] = rr[i] * mul / sr; metal[i] = (float) i * 0.13f; }
            decay = type == HatC ? 0.02f + p.decay * 0.14f : type == HatO ? 0.15f + p.decay * 0.9f : 0.4f + p.decay * 2.2f;
            f1.set (sr, (type == Ride ? 4200.f : 6500.f) + tone * 4000.f, 0.7f);
            f2.set (sr, (type == Ride ? 6000.f : 9000.f) + tone * 3000.f, 1.2f);
            break;
        }
        case Tom:
            f0 = 92.f * tuneMul; decay = 0.1f + p.decay * 0.6f; coef2 = coef (0.06f); break;
        case Perc:
            f0 = 560.f * tuneMul; decay = 0.03f + p.decay * 0.35f; coef2 = coef (0.02f + tone * 0.06f); ratio = 1.41f + tone * 2.2f; break;
        case ClickType:
            f0 = 1000.f * tuneMul; decay = 0.018f; break;
        default: break;
    }
    coefA = coef (decay);
}

float DrumVoice::metalSum()
{
    // onde quadre con polyBLEP: gli spigoli senza aliasing (le quadre ingenue riempiono gli acuti di frequenze spurie)
    float s = 0;
    for (int i = 0; i < 6; ++i)
    {
        const float d = metalInc[i];
        metal[i] += d;
        if (metal[i] >= 1.f) metal[i] -= 1.f;
        float half = metal[i] + 0.5f;
        if (half >= 1.f) half -= 1.f;
        s += (metal[i] < 0.5f ? 1.f : -1.f) + polyBlep (metal[i], d) - polyBlep (half, d);
    }
    return s * (1.f / 6.f);
}

void DrumVoice::render (float* l, float* r, int n)
{
    if (! active) return;
    for (int i = 0; i < n; ++i)
    {
        float out = 0, lp, bp, hp;
        switch (type)
        {
            case Kick:
            {
                const float f = f0 * (1.f + 5.f * env2);
                phase += f * dt; if (phase >= 1.f) phase -= 1.f;
                float body = std::sin (twoPi * phase) * amp;
                const float click = nextNoise() * (t < 0.003f ? 1.f - t / 0.003f : 0.f) * (0.2f + tone * 0.5f);
                out = softClip ((body + click) * (1.f + tone * 2.5f)) * 1.05f;
                env2 *= coef2; amp *= coefA;
                break;
            }
            case Clap:
            {
                float e = 0;
                if (t < 0.032f) e = std::exp (-std::fmod (t, 0.0105f) * 260.f);
                if (t >= 0.021f) e += amp, amp *= coefA;
                f1.tick (nextNoise(), lp, bp, hp);
                float lp2, bp2, hp2;
                f2.tick (bp, lp2, bp2, hp2);
                out = hp2 * e * 0.9f;
                if (t > 0.04f && amp < 1e-4f) active = false;
                break;
            }
            case Rim:
            {
                phase += f0 * dt; if (phase >= 1.f) phase -= 1.f;
                f1.tick (nextNoise(), lp, bp, hp);
                out = (std::sin (twoPi * phase) * 0.45f + hp * 0.35f * env2) * amp;
                env2 *= coef2; amp *= coefA;
                break;
            }
            case HatC: case HatO: case Ride:
            {
                const float m = metalSum();
                f1.tick (m, lp, bp, hp);
                float lp2, bp2, hp2;
                f2.tick (hp + nextNoise() * 0.15f, lp2, bp2, hp2);
                out = (type == Ride ? (bp2 * 0.8f + hp * 0.4f) : (hp2 * 0.9f + bp2 * 0.5f)) * amp * (type == Ride ? 1.2f : 1.8f);
                amp *= coefA;
                break;
            }
            case Tom:
            {
                phase += f0 * (1.f + 0.7f * env2) * dt; if (phase >= 1.f) phase -= 1.f;
                out = std::sin (twoPi * phase) * amp * 0.9f;
                env2 *= coef2; amp *= coefA;
                break;
            }
            case Perc:
            {
                phase2 += f0 * ratio * dt; if (phase2 >= 1.f) phase2 -= 1.f;
                phase += f0 * dt; if (phase >= 1.f) phase -= 1.f;
                out = std::sin (twoPi * phase + std::sin (twoPi * phase2) * 3.f * env2) * amp * 0.6f;
                env2 *= coef2; amp *= coefA;
                break;
            }
            case ClickType:
            {
                phase += f0 * dt; if (phase >= 1.f) phase -= 1.f;
                out = std::sin (twoPi * phase) * amp * 0.35f;
                amp *= coefA;
                break;
            }
            default: break;
        }
        out *= gain;
        l[i] += out * panL;
        r[i] += out * panR;
        t += dt;
        if (type != Clap && amp < 1e-4f) { active = false; break; }
    }
}

//==============================================================================
Decimator2::Decimator2()
{
    constexpr int m = taps / 2;
    constexpr double fc = 0.22, pi = 3.14159265358979;
    double sum = 0;
    double tmp[taps];
    for (int k = 0; k < taps; ++k)
    {
        const double x = k - m;
        const double sinc = x == 0 ? 2.0 * fc : std::sin (2.0 * pi * fc * x) / (pi * x);
        const double w = 0.42 - 0.5 * std::cos (2.0 * pi * k / (taps - 1)) + 0.08 * std::cos (4.0 * pi * k / (taps - 1));
        tmp[k] = sinc * w;
        sum += tmp[k];
    }
    for (int k = 0; k < taps; ++k) h[k] = (float) (tmp[k] / sum);
}

void Decimator2::reset()
{
    std::fill (std::begin (hist), std::end (hist), 0.f);
    pos = 0;
}

float Decimator2::process (float a, float b)
{
    // storia doppia: la finestra di 63 campioni è sempre contigua in memoria
    for (float x : { a, b })
    {
        hist[pos] = hist[pos + taps] = x;
        if (++pos >= taps) pos = 0;
    }
    const float* w = hist + pos;    // dal più vecchio al più recente
    float acc = 0;
    for (int k = 0; k < taps; ++k) acc += h[k] * w[k];
    return acc;
}

void BassVoice::prepare (float sampleRate)
{
    sr = sampleRate * 2.f;    // oscillatore, filtro e drive al doppio della frequenza
    kill();
}

void BassVoice::noteOn (int note, bool accent, bool legato, const BassParams& p)
{
    target = 440.f * std::pow (2.f, (float) (note - 69) / 12.f);
    if (! legato || ! active)
    {
        freq = target;
        fEnv = 1.f;
        phase = 0; subPhase = 0;
    }
    accentAmt = accent ? p.accent : 0.f;
    if (accent && legato) fEnv = std::max (fEnv, 0.6f);
    gate = true;
    active = true;
}

void BassVoice::render (float* l, float* r, int n, const BassParams& p)
{
    if (! active) return;
    const float glide = std::exp (-1.f / (std::max (1.f, p.slideMs) * 0.001f * sr));
    const float att = std::exp (-1.f / (0.0015f * sr)), rel = std::exp (-1.f / (0.012f * sr));
    const float fdec = std::exp (-1.f / (std::max (10.f, p.decayMs * (accentAmt > 0 ? 0.6f : 1.f)) * 0.001f * sr));
    const float smooth = std::exp (-1.f / (0.01f * sr));
    const float level = p.level * 0.55f * (1.f + accentAmt * 0.7f) * (p.mute ? 0.f : 1.f);
    const float drive = 1.f + p.drive * 6.f, makeUp = 1.f / (1.f + p.drive * 1.2f);
    const float q1 = 0.55f + p.reso * 11.f;
    auto tick = [&]() -> float
    {
        freq = target + (freq - target) * glide;
        ampEnv = gate ? 1.f + (ampEnv - 1.f) * att : ampEnv * rel;
        fEnv *= fdec;
        if ((ctr++ & 15) == 0)
        {
            cutoffSmooth = p.cutoff + (cutoffSmooth - p.cutoff) * std::pow (smooth, 16.f);
            const float envAmt = p.envmod * (1.f + accentAmt);
            const float fc = cutoffSmooth * std::pow (2.f, fEnv * envAmt * 5.f);
            filt1.set (sr, fc, q1);
            filt2.set (sr, fc, 0.6f);
        }
        const float dtp = freq / sr;
        phase += dtp; if (phase >= 1.f) phase -= 1.f;
        subPhase += dtp * 0.5f; if (subPhase >= 1.f) subPhase -= 1.f;
        const float saw = 2.f * phase - 1.f - polyBlep (phase, dtp);
        float ph2 = phase + 0.5f; if (ph2 >= 1.f) ph2 -= 1.f;
        const float sq = (phase < 0.5f ? 1.f : -1.f) + polyBlep (phase, dtp) - polyBlep (ph2, dtp);
        const float osc = saw * (1.f - p.wave) + sq * p.wave * 0.8f;
        float lp, bp, hp, lp2, bp2, hp2;
        filt1.tick (osc, lp, bp, hp);
        filt2.tick (lp, lp2, bp2, hp2);
        float y = lp2 + std::sin (twoPi * subPhase) * p.sub * 0.8f;
        return softClip (y * drive) * makeUp * ampEnv * level;
    };
    for (int i = 0; i < n; ++i)
    {
        const float a = tick();
        const float b = tick();
        const float y = dec.process (a, b);
        l[i] += y; r[i] += y;
    }
    if (! gate && ampEnv < 1e-5f) active = false;
}

//==============================================================================
Engine::Engine()
{
    for (int i = 0; i < NumPatterns; ++i) makeFactoryPattern (patterns[i], i);
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate;
    for (int v = 0; v < NumVoices; ++v) drums[v].prepare ((float) sr, v);
    click.prepare ((float) sr, DrumVoice::ClickType);
    bassVoice.prepare ((float) sr);
    expectedPpq = -1;
}

void Engine::panic()
{
    for (auto& d : drums) d.choke();
    click.choke();
    bassVoice.kill();
    bassHeld = false;
    liveNote = -1;
}

int Engine::bassNoteFor (int degree) const
{
    return std::clamp (24 + bass.root + 12 * bass.octave + degreeToSemis (bass.scale, degree), 12, 96);
}

double Engine::stepTime (long long step) const
{
    return (double) step * 0.25 + ((step & 1) != 0 ? (double) global.swing * 0.125 : 0.0);
}

void Engine::resync (double ppq)
{
    long long k = (long long) std::floor (ppq * 4.0) - 2;
    while (stepTime (k + 1) < ppq - 1e-9) ++k;
    lastStepDone = k;
    long long h = (long long) std::floor (ppq * 4.0) - 2;
    while (halfTime (h + 1) < ppq - 1e-9) ++h;
    lastHalfDone = h;
}

void Engine::beginBlock (const Transport& tr, int numSamples)
{
    blockLen = numSamples;
    const double bpm = std::clamp (tr.bpm, 20.0, 400.0);
    ppqPerSample = bpm / 60.0 / sr;
    const bool run = tr.hostPlaying || internalRun.load();
    if (tr.hostPlaying)
    {
        ppqStart = tr.hostPpq;
        if (! usingHost || std::abs (ppqStart - expectedPpq) > 1e-3) resync (ppqStart);
        usingHost = true;
    }
    else
    {
        if (usingHost || ! wasRunning || restartRequest.exchange (false))
        {
            internalPpq = 0;
            if (run) resync (0);
        }
        usingHost = false;
        ppqStart = internalPpq;
    }
    if (! run && wasRunning) { bassVoice.noteOff(); bassHeld = false; }
    wasRunning = run;
    running.store (run);
    expectedPpq = ppqStart + numSamples * ppqPerSample;
    if (run && ! tr.hostPlaying) internalPpq = expectedPpq;
    peakD = peakB = 0;
}

void Engine::stepEvent (long long k)
{
    // cambio di pattern all'inizio della battuta
    if (wrap (k, 16) == 0)
    {
        const int np = nextPattern.exchange (-1);
        if (np >= 0 && np < NumPatterns) currentPattern.store (np);
    }
    absStep.store (k);
    const Pattern& p = patterns[currentPattern.load()];
    const int dLen = std::clamp (p.drumLen.load(), 1, MaxSteps), bLen = std::clamp (p.bassLen.load(), 1, MaxSteps);
    const int di = wrap (k, dLen);
    uint32_t hits = 0;
    for (int v = 0; v < NumVoices; ++v)
    {
        const int val = p.drum[v][di].load();
        if (val == 0 || voices[(size_t) v].mute || (global.solo >= 0 && global.solo != v)) continue;
        if (v == HatC) drums[HatO].choke();
        drums[v].trigger (val == 2 ? 1.f : 0.72f, voices[(size_t) v]);
        hits |= 1u << v;
    }
    if (hits != 0) voiceHits.fetch_or (hits);
    if (global.metronome && wrap (k, 4) == 0)
    {
        VoiceParams cp; cp.tune = wrap (k, 16) == 0 ? 7.f : 0.f; cp.level = 0.8f;
        click.trigger (1.f, cp);
    }
    const int bi = wrap (k, bLen);
    if (p.bassOn[bi].load() && ! bass.mute && global.solo < 0)
    {
        const bool legato = bassHeld;
        bassVoice.noteOn (bassNoteFor (p.bassDeg[bi].load()), p.bassAcc[bi].load() != 0, legato, bass);
    }
    else if (bassHeld) { bassVoice.noteOff(); }
    bassHeld = false;
}

void Engine::halfStepEvent (long long k)
{
    const Pattern& p = patterns[currentPattern.load()];
    const int bLen = std::clamp (p.bassLen.load(), 1, MaxSteps);
    const int bi = wrap (k, bLen), next = wrap (k + 1, bLen);
    if (! p.bassOn[bi].load()) return;
    if (p.bassSlide[bi].load() && p.bassOn[next].load()) { bassHeld = true; return; }
    bassVoice.noteOff();
}

void Engine::render (int start, int num, float* mixL, float* mixR, float* drL, float* drR, float* baL, float* baR)
{
    const bool run = running.load();
    int pos = start;
    const int end = start + num;
    while (pos < end)
    {
        int segEnd = end;
        int which = 0;   // 1 = passo, 2 = mezzo passo
        if (run)
        {
            const double ppqPos = ppqStart + pos * ppqPerSample;
            const double ts = stepTime (lastStepDone + 1), th = halfTime (lastHalfDone + 1);
            const double tNext = std::min (ts, th);
            const int at = std::max (pos, (int) std::ceil ((tNext - ppqStart) / ppqPerSample - 1e-9));
            if (tNext <= ppqPos + 1e-12) { segEnd = pos; which = ts <= th ? 1 : 2; }
            else if (at < end) { segEnd = at; which = ts <= th ? 1 : 2; }
        }
        const int n = segEnd - pos;
        if (n > 0)
        {
            for (auto& d : drums) d.render (drL + pos, drR + pos, n);
            click.render (drL + pos, drR + pos, n);
            bassVoice.render (baL + pos, baR + pos, n, bass);
            pos = segEnd;
        }
        if (which == 1) { ++lastStepDone; stepEvent (lastStepDone); }
        else if (which == 2) { ++lastHalfDone; halfStepEvent (lastHalfDone); }
    }
    for (int i = start; i < end; ++i)
    {
        drL[i] *= global.drumsGain; drR[i] *= global.drumsGain;
        baL[i] *= global.bassGain; baR[i] *= global.bassGain;
        peakD = std::max (peakD, std::max (std::abs (drL[i]), std::abs (drR[i])));
        peakB = std::max (peakB, std::max (std::abs (baL[i]), std::abs (baR[i])));
        mixL[i] = drL[i] + baL[i];
        mixR[i] = drR[i] + baR[i];
    }
}

void Engine::endBlock()
{
    ppqNow.store (ppqStart + blockLen * ppqPerSample);
    drumLevel.store (std::max (peakD, drumLevel.load() * 0.85f));
    bassLevel.store (std::max (peakB, bassLevel.load() * 0.85f));
}

void Engine::hitDrum (int v, float velocity)
{
    if (v < 0 || v >= NumVoices) return;
    if (v == HatC) drums[HatO].choke();
    drums[v].trigger (velocity, voices[(size_t) v]);
    voiceHits.fetch_or (1u << v);
}

void Engine::liveBassOn (int note, float velocity)
{
    bassVoice.noteOn (note, velocity > 0.85f, liveNote >= 0, bass);
    liveNote = note;
}

void Engine::liveBassOff (int note)
{
    if (note == liveNote) { bassVoice.noteOff(); liveNote = -1; }
}
} // namespace pm
