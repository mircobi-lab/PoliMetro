// Prove del motore di PoliMetro senza JUCE.
//   engine_test check                 controlli automatici (esce con 1 se qualcosa non va)
//   engine_test demo <out.wav> [pattern] [secondi] [bpm]   rende un pezzo in WAV 48 kHz stereo
#include "Engine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace pm;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("ERRORE: " __VA_ARGS__); std::printf ("\n"); } } while (0)

// WAV PCM 24 bit stereo (il formato di consegna da studio; il motore calcola in virgola mobile a 32 bit)
static void writeWav (const char* path, const std::vector<float>& l, const std::vector<float>& r, int sr)
{
    FILE* f = std::fopen (path, "wb");
    if (f == nullptr) { std::printf ("non riesco a scrivere %s\n", path); return; }
    const uint32_t n = (uint32_t) l.size(), dataBytes = n * 6;
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (2); u32 ((uint32_t) sr); u32 ((uint32_t) sr * 6); u16 (6); u16 (24);
    std::fwrite ("data", 1, 4, f); u32 (dataBytes);
    auto put24 = [f] (float x)
    {
        const int32_t v = (int32_t) std::lround (std::fmax (-1.f, std::fmin (1.f, x)) * 8388607.f);
        const uint8_t b[3] = { (uint8_t) (v & 0xff), (uint8_t) ((v >> 8) & 0xff), (uint8_t) ((v >> 16) & 0xff) };
        std::fwrite (b, 1, 3, f);
    };
    for (uint32_t i = 0; i < n; ++i) { put24 (l[i]); put24 (r[i]); }
    std::fclose (f);
}

struct Runner
{
    Engine e;
    int sr = 48000, block = 480;
    std::vector<float> outL, outR;
    std::vector<long long> stepsSeen;
    float peak = 0;
    bool nan = false;

    void run (double seconds, double bpm, bool host = false, double hostStart = 0)
    {
        std::vector<float> mL (block), mR (block), dL (block), dR (block), bL (block), bR (block);
        const int blocks = (int) (seconds * sr / block);
        double hostPpq = hostStart;
        long long last = -2;
        for (int b = 0; b < blocks; ++b)
        {
            for (auto* v : { &dL, &dR, &bL, &bR }) std::fill (v->begin(), v->end(), 0.f);
            Transport t; t.bpm = bpm; t.hostPlaying = host; t.hostPpq = hostPpq;
            e.beginBlock (t, block);
            // blocco spezzato in due, come fa il processore con un evento MIDI nel mezzo
            e.render (0, 173, mL.data(), mR.data(), dL.data(), dR.data(), bL.data(), bR.data());
            e.render (173, block - 173, mL.data(), mR.data(), dL.data(), dR.data(), bL.data(), bR.data());
            e.endBlock();
            hostPpq += block * bpm / 60.0 / sr;
            const long long s = e.absStep.load();
            if (s != last) { stepsSeen.push_back (s); last = s; }
            for (int i = 0; i < block; ++i)
            {
                if (! std::isfinite (mL[(size_t) i]) || ! std::isfinite (mR[(size_t) i])) nan = true;
                peak = std::fmax (peak, std::fmax (std::fabs (mL[(size_t) i]), std::fabs (mR[(size_t) i])));
                outL.push_back (mL[(size_t) i]); outR.push_back (mR[(size_t) i]);
            }
        }
    }
};

static int check()
{
    // mcm e riallineo: 4/4 (16 passi) contro 5 battiti (20 passi) = 80 passi = 20 battiti
    CHECK (lcm (16, 20) == 80, "mcm(16,20) = %d", lcm (16, 20));
    CHECK (lcm (16, 28) == 112, "mcm(16,28) = %d", lcm (16, 28));
    CHECK (lcm (16, 16) == 16, "mcm(16,16)");
    CHECK (Engine::wrap (-1, 20) == 19, "wrap negativo");
    CHECK (degreeToSemis (0, 7) == 12, "grado 7 in minore = ottava");
    CHECK (degreeToSemis (6, 5) == 12, "pentatonica: grado 5 = ottava");

    // testo del pattern: andata e ritorno
    {
        Pattern a, b;
        makeFactoryPattern (a, 2);
        b.fromText (a.toText());
        CHECK (a.toText() == b.toText(), "pattern: salvataggio e lettura non coincidono");
    }

    // tutti i pattern di fabbrica suonano senza NaN e senza saturare troppo
    for (int p = 0; p < NumPatterns; ++p)
    {
        Runner r;
        r.e.prepare (r.sr);
        r.e.currentPattern.store (p);
        r.e.internalRun.store (true);
        r.run (6.0, 128);
        CHECK (! r.nan, "pattern %d: NaN", p + 1);
        CHECK (r.peak < 1.2f, "pattern %d: picco %.2f", p + 1, r.peak);
        if (p < 6) CHECK (r.peak > 0.05f, "pattern %d: silenzio (picco %.3f)", p + 1, r.peak);
        std::printf ("pattern %d: picco %.2f\n", p + 1, r.peak);
    }

    // i passi avanzano uno alla volta: a 128 BPM in 6 s sono 51,2 sedicesimi
    {
        Runner r;
        r.e.prepare (r.sr);
        r.e.internalRun.store (true);
        r.e.global.swing = 0.6f;
        r.run (6.0, 128);
        bool monotone = true;
        for (size_t i = 1; i < r.stepsSeen.size(); ++i) monotone = monotone && r.stepsSeen[i] > r.stepsSeen[i - 1];
        CHECK (monotone, "con lo swing i passi non avanzano in ordine");
        const long long lastStep = r.e.absStep.load();
        // 12,8 battiti: il passo 51 (dispari) con lo swing cade a 12,825, quindi l'ultimo suonato e' il 50
        CHECK (lastStep == 50, "ultimo passo %lld invece di 50", lastStep);
    }

    // segue il DAW: parte dalla battuta 3 (ppq 8 = passo 32), batteria e basso nella posizione giusta
    {
        Runner r;
        r.e.prepare (r.sr);
        r.run (0.05, 120, true, 8.0);
        CHECK (r.e.absStep.load() == 32, "con il DAW a ppq 8 il passo e' %lld", r.e.absStep.load());
        CHECK (Engine::wrap (32, 20) == 12, "passo del basso");
    }

    // posizione del riallineo: ogni 80 passi batteria e basso ripartono insieme
    {
        int together = 0;
        for (long long k = 0; k < 400; ++k)
            if (Engine::wrap (k, 16) == 0 && Engine::wrap (k, 20) == 0) ++together;
        CHECK (together == 5, "riallineamenti in 400 passi: %d", together);
    }

    // rotazione del basso: sposta di un passo dentro la lunghezza
    {
        Pattern p;
        p.clearBass();
        p.bassOn[0].store (1);
        rotateBass (p, 20, 1);
        CHECK (p.bassOn[1].load() == 1 && p.bassOn[0].load() == 0, "rotazione +1");
        rotateBass (p, 20, -2);
        CHECK (p.bassOn[19].load() == 1, "rotazione -2 con ritorno");
    }

    std::printf (failures == 0 ? "TUTTO A POSTO\n" : "%d ERRORI\n", failures);
    return failures == 0 ? 0 : 1;
}

int main (int argc, char** argv)
{
    if (argc > 1 && std::strcmp (argv[1], "check") == 0) return check();
    if (argc > 2 && std::strcmp (argv[1], "demo") == 0)
    {
        Runner r;
        if (const char* rate = std::getenv ("PM_RATE")) r.sr = std::atoi (rate);
        r.e.prepare (r.sr);
        r.e.currentPattern.store (argc > 3 ? std::atoi (argv[3]) - 1 : 0);
        r.e.internalRun.store (true);
        r.run (argc > 4 ? std::atof (argv[4]) : 20.0, argc > 5 ? std::atof (argv[5]) : 128.0);
        // -3 dB come il volume generale di partenza del plugin
        for (auto* ch : { &r.outL, &r.outR }) for (auto& x : *ch) x *= 0.708f;
        writeWav (argv[2], r.outL, r.outR, r.sr);
        std::printf ("scritto %s, picco %.2f (prima del volume generale)\n", argv[2], r.peak);
        return r.nan ? 1 : 0;
    }
    std::printf ("uso: engine_test check | demo out.wav [pattern] [secondi] [bpm]\n");
    return 2;
}
