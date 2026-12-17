// Ableton Push 2 come pannello di PoliMetro: passi di batteria e basso sui pad, rotativi sui suoni,
// display con le due corsie e il conto del riallineo. Apre direttamente le porte MIDI del Push (porta User).
// Connessione, avvio, tavolozza e uscita sono quelli di BellafrateArranger e Sample Forge.
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>

#include <array>
#include <functional>
#include <map>

class Push2Display;
class PoliMetroProcessor;

class ControlSurface : private juce::MidiInputCallback, private juce::Timer
{
public:
    enum Kind { None = 0, Push2 = 2, Auto = 3 };
    enum Page { Drums = 0, Bass, Loop, Mix, Help, NumPages };

    explicit ControlSurface (PoliMetroProcessor&);
    ~ControlSurface() override;

    void setKind (Kind);
    Kind kind() const noexcept { return choice; }
    bool connected() const noexcept { return out != nullptr; }
    bool inputOpen() const noexcept { return in != nullptr; }
    juce::String portName() const { return name; }
    juce::String displayState() const;          // per il pannello: CERCO, OCCUPATO (LIVE), COLLEGATO

    // prove senza hardware
    void inject (const juce::MidiMessage& m) { handle (m); }
    std::function<void (const juce::MidiMessage&)> sendHook;
    void refreshNow() { pushLeds (true); }
    juce::Image renderIntro (double t) const;
    juce::Image renderPage() const;
    bool introRunning() const noexcept { return intro; }
    void startIntroForTest() { want = Push2; startIntro(); }
    void setPageForTest (int p) { page = p; }
    static int introShade (int row, int col, double t);
    static const char* pageName (int);
    int currentPage() const noexcept { return page; }

private:
    PoliMetroProcessor& proc;
    Kind want = None, choice = None;
    std::unique_ptr<juce::MidiInput> in;
    std::unique_ptr<juce::MidiOutput> out, liveOut;
    juce::String name, lastSeen;
    std::map<int, int> sent;                 // chiave (nota o 1000 + CC) -> colore inviato
    int scanTicks = 0, pageTicks = 0, fullRefresh = 0;

    std::unique_ptr<Push2Display> display;
    bool intro = false, paletteSet = false, suspended = false;
    double introStart = 0;
    uint32_t paletteGot = 0;
    std::array<std::array<uint8_t, 4>, 17> paletteBackup {};

    int page = Drums;
    bool shift = false, select = false, deleteHeld = false;
    double encAccum[16] {};
    double rotateAccum = 0;
    juce::String flashText;
    double flashUntil = 0;
    uint32_t hitFlash[8] {};

    void startIntro();
    void tickIntro();
    void endIntro();
    void setIntroPalette();
    void restorePalette();
    void writeStandardPalette();
    void parseSysEx (const juce::MidiMessage&);
    void sendSysEx (const std::vector<uint8_t>& withF0F7);
    void updatePage();
    void suspendPush();
    void resumePush();
    void flash (const juce::String&);

    void handle (const juce::MidiMessage&);
    void button (int cc, bool down);
    void pad (int row, int col, float velocity);
    void encoder (int index, int delta);
    void pushLeds (bool force);
    juce::String encoderParam (int index) const;
    juce::String encoderLabel (int index) const;

    bool stillPresent() const;
    bool isPort (const juce::String& name, bool input, bool userPort) const;
    void sendPushMode (bool user);
    void log (const juce::String&);
    void excludeFromHost();
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void timerCallback() override;
    void open();
    void close();
    void send (const juce::MidiMessage&);
    void setLed (int key, int value, bool force);
    JUCE_DECLARE_WEAK_REFERENCEABLE (ControlSurface)
};
