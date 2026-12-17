// PoliMetro - foto del pannello e del display del Push senza DAW, più le prove del Push finto.
// Uso: PmSnapshot <cartella di uscita>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "push2/Push2Protocol.h"

#include <cstdio>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("ERRORE: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static void savePng (const juce::Image& img, const juce::File& f)
{
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png;
    png.writeImageToStream (img, os);
    std::printf ("foto: %s\n", f.getFullPathName().toRawUTF8());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory());
    outDir.createDirectory();
#if JUCE_WINDOWS
    _putenv ("POLIMETRO_NO_PAD=1");
#else
    setenv ("POLIMETRO_NO_PAD", "1", 1);
#endif
    PoliMetroProcessor proc;
    const double sr = 48000.0; const int block = 512;
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    auto pump = [&] (int blocks) { for (int i = 0; i < blocks; ++i) { proc.processBlock (buf, midi); midi.clear(); } };

    // suona il pattern 1 (basso su 5 battiti) per un po': la testina sta a metà del ciclo di 20 battiti
    proc.setRunning (true);
    float peak = 0;
    for (int i = 0; i < 560; ++i) { proc.processBlock (buf, midi); midi.clear(); peak = juce::jmax (peak, buf.getMagnitude (0, block)); }
    std::printf ("picco in uscita %.3f, passo %lld, riallineo tra %d sedicesimi\n", peak, proc.currentStep(), proc.stepsToRealign());
    CHECK (peak > 0.1f && peak <= 1.0f, "picco %.3f", peak);
    CHECK (proc.cycleSteps() == 80, "ciclo %d invece di 80", proc.cycleSteps());

    // pannello
    {
        PoliMetroEditor ed (proc);
        ed.setVisible (true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
        savePng (ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f), outDir.getChildFile ("pannello.png"));
    }

    // Push finto: conta cosa gli mandiamo
    ControlSurface cs (proc);
    int sentCount = 0, modeLive = 0;
    cs.sendHook = [&] (const juce::MidiMessage& m)
    {
        ++sentCount;
        if (m.isSysEx() && m.getSysExDataSize() == 7 && m.getSysExData()[5] == 0x0A && m.getSysExData()[6] == 0x00) ++modeLive;
    };
    cs.startIntroForTest();
    for (double t : { 0.5, 1.2, 2.6 })
        savePng (cs.renderIntro (t), outDir.getChildFile ("push-avvio-" + juce::String (t, 1).replace (".", "_") + ".png"));
    // il pad che chiude l'animazione non deve scrivere un passo
    const auto before = proc.editPattern().toText();
    cs.inject (juce::MidiMessage::noteOn (1, push2::padNote (1, 3), (juce::uint8) 100));
    CHECK (! cs.introRunning(), "l'animazione non si chiude con un pad");
    CHECK (proc.editPattern().toText() == before, "il pad che chiude l'animazione ha cambiato il pattern");

    // pad: passo della cassa sulla riga 2 (riga 1 dall'alto), colonna 2 = passo 3
    proc.selectedVoice = 0;
    const int was = proc.editPattern().drum[0][2].load();
    cs.inject (juce::MidiMessage::noteOn (1, push2::padNote (1, 2), (juce::uint8) 100));
    CHECK (proc.editPattern().drum[0][2].load() != was, "il pad non accende il passo della cassa");
    // passo del basso (riga 4 dall'alto = riga 3), colonna 1 = passo 2 (spento nel pattern 1)
    const int bwas = proc.editPattern().bassOn[1].load();
    cs.inject (juce::MidiMessage::noteOn (1, push2::padNote (3, 1), (juce::uint8) 100));
    CHECK (proc.editPattern().bassOn[1].load() != bwas, "il pad non accende il passo del basso");
    // nota del basso dalla riga 7 (riga 6): grado 4 sul passo scelto
    cs.inject (juce::MidiMessage::noteOn (1, push2::padNote (6, 4), (juce::uint8) 100));
    CHECK (proc.editPattern().bassDeg[1].load() == 4, "la tastiera del basso non cambia la nota (%d)", proc.editPattern().bassDeg[1].load());
    // riga in basso: sceglie la voce
    cs.inject (juce::MidiMessage::noteOn (1, push2::padNote (7, 3), (juce::uint8) 100));
    CHECK (proc.selectedVoice == 3, "la riga in basso non sceglie la voce");
    // tasto LOOP 7 della colonna a destra (CC 37) e PAGE > (sposta il basso)
    cs.inject (juce::MidiMessage::controllerEvent (1, 37, 127));
    CHECK (proc.bassLen() == 28, "LOOP 7: lunghezza %d", proc.bassLen());
    proc.setBassLen (20);
    // rotativo della pagina BASSO: taglio su
    cs.inject (juce::MidiMessage::controllerEvent (1, 103, 127));
    CHECK (cs.currentPage() == ControlSurface::Bass, "il tasto sopra il display non cambia pagina");
    const float cut0 = proc.param ("b_cutoff");
    for (int i = 0; i < 20; ++i) cs.inject (juce::MidiMessage::controllerEvent (1, 71, 3));
    CHECK (proc.param ("b_cutoff") > cut0, "il rotativo 1 non alza il taglio");
    // pagina LOOP: rotativo 1 allunga il basso di un sedicesimo ogni 4 scatti
    cs.inject (juce::MidiMessage::controllerEvent (1, 104, 127));
    for (int i = 0; i < 4; ++i) cs.inject (juce::MidiMessage::controllerEvent (1, 71, 1));
    CHECK (proc.bassLen() == 21, "lunghezza del basso dal rotativo: %d", proc.bassLen());
    proc.setBassLen (20);
    // pattern dal tasto sotto il display: mentre suona parte alla battuta
    cs.inject (juce::MidiMessage::controllerEvent (1, 21, 127));
    CHECK (proc.queuedPattern() == 1, "pattern 2 non in coda");
    pump (200);
    CHECK (proc.pattern() == 1 && proc.queuedPattern() < 0, "pattern 2 non partito (corrente %d)", proc.pattern() + 1);
    cs.inject (juce::MidiMessage::controllerEvent (1, 20, 127));
    pump (200);

    // foto delle pagine del display
    for (int pg = 0; pg < ControlSurface::NumPages; ++pg)
    {
        cs.setPageForTest (pg);
        savePng (cs.renderPage(), outDir.getChildFile (juce::String ("push-") + juce::String (pg + 1) + "-" + juce::String (ControlSurface::pageName (pg)).toLowerCase() + ".png"));
    }
    // luci: il primo giro le manda tutte
    sentCount = 0;
    cs.refreshNow();
    std::printf ("luci mandate al Push: %d\n", sentCount);
    CHECK (sentCount >= 64 + 50, "poche luci mandate (%d)", sentCount);
    // User: il Push torna a Live
    cs.inject (juce::MidiMessage::controllerEvent (1, 59, 127));
    CHECK (modeLive >= 1, "con User non si manda la modalità Live");

    // stato: salva e rileggi
    {
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        PoliMetroProcessor other;
        other.setStateInformation (mb.getData(), (int) mb.getSize());
        for (int i = 0; i < pm::NumPatterns; ++i)
            CHECK (other.engine.patterns[i].toText() == proc.engine.patterns[i].toText(), "pattern %d diverso dopo il salvataggio", i + 1);
        CHECK (std::abs (other.param ("b_cutoff") - proc.param ("b_cutoff")) < 0.01f, "parametri non salvati");
    }

    std::printf (failures == 0 ? "PROVE DEL PANNELLO E DEL PUSH: TUTTO A POSTO\n" : "%d ERRORI\n", failures);
    return failures == 0 ? 0 : 1;
}
