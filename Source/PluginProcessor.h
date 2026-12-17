// MBStudio91 PoliMetro - processore del plugin: batteria e basso techno con il basso su un loop di lunghezza libera.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "ControlSurface.h"
#include "MBStudioMidi.h"

namespace pmid
{
juce::String voice (int v, const char* what);      // "d3_tune"
juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
extern const char* const factoryNames[pm::NumPatterns];
}

class PoliMetroProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    PoliMetroProcessor();
    ~PoliMetroProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "PoliMetro"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "POLIMETRO"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState params;
    mbstudio::midi::MidiMapper midiMap { *this, "PoliMetro" };
    juce::MidiKeyboardState keyboardState;
    pm::Engine engine;

    // ---------------------------------------------------------- comandi (thread dei messaggi)
    void requestPanic() { panicRequested.store (true); }
    void setRunning (bool);
    bool isRunning() const { return engine.running.load(); }
    bool hostIsPlaying() const { return hostPlaying.load(); }
    void restart() { engine.restartRequest.store (true); }

    int pattern() const { return engine.currentPattern.load(); }
    int queuedPattern() const { return engine.nextPattern.load(); }
    void selectPattern (int index);                  // se suona, parte all'inizio della battuta
    pm::Pattern& editPattern() { return engine.patterns[pattern()]; }
    juce::String patternName (int i) const;

    // modifiche del pattern corrente (con un passo di annulla)
    void toggleDrum (int voice, int step);
    void cycleDrumAccent (int voice, int step);
    void toggleBass (int step);
    void toggleBassAccent (int step);
    void toggleBassSlide (int step);
    void setBassDegree (int step, int degree, bool turnOn);
    void clearVoice (int voice);
    void clearBass();
    void clearPattern();
    void randomiseVoice (int voice);
    void randomiseBass();
    void rotateBass (int by);
    void copyPattern();
    void pastePattern();
    bool hasClipboard() const { return clipboardFull; }
    void duplicateToNext();
    void undo();
    void doubleBassLoop();                           // raddoppia la lunghezza copiando i passi
    void recordHit (int voice);                      // REC: scrive la voce sul sedicesimo più vicino
    void recordBassDegree (int degree);
    void previewDrum (int voice, float velocity = 0.9f);
    void previewBass (int degree);
    void stopPreviewBass();
    void tapTempo();

    // parametri comodi
    float param (const juce::String& id) const { return params.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float realValue);
    void nudgeParam (const juce::String& id, float delta);
    int drumLen() const { return engine.patterns[pattern()].drumLen.load(); }
    int bassLen() const { return engine.patterns[pattern()].bassLen.load(); }
    void setDrumLen (int steps);
    void setBassLen (int steps);

    // ---------------------------------------------------------- stato di modifica condiviso da pannello e Push
    int selectedVoice = 0;
    int selectedBassStep = 0;
    int drumView = 0, bassView = 0;          // prima colonna mostrata (multipla di 16)
    bool follow = true;                      // le viste seguono la testina
    bool accentMode = false, slideMode = false, recordArmed = false;
    int soloVoice = -1;
    std::atomic<int> editCounter { 0 };      // cambia a ogni modifica: il pannello ridisegna

    // posizione per il pannello (thread dei messaggi)
    long long currentStep() const { return engine.absStep.load(); }
    int cycleSteps() const { return pm::lcm (drumLen(), bassLen()); }
    int stepsToRealign() const;

    std::unique_ptr<ControlSurface> pad;

private:
    std::atomic<bool> panicRequested { false }, hostPlaying { false };
    juce::MidiMessageCollector padNotes;     // note dei pad e del pannello verso il thread audio
    juce::AudioBuffer<float> drumBuf, bassBuf, mixBuf;
    pm::Pattern clipboard, undoBuffer;
    bool clipboardFull = false, undoFull = false;
    int undoPattern = -1;
    double lastTap = 0;
    int tapCount = 0;
    double tapSum = 0;
    int previewNote = -1;
    double previewOffAt = 0;
    juce::String patternNames[pm::NumPatterns];

    void snapshotForUndo();
    void edited();
    void readParams();
    void timerCallback() override;

    std::vector<std::atomic<float>*> voiceRaw;   // 6 per voce
    std::atomic<float>* raw[32] {};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PoliMetroProcessor)
};
