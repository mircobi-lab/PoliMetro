// MBStudio91 PoliMetro - pannello: corsie del poliritmo, griglia dei passi, suoni.
#pragma once

#include "PluginProcessor.h"
#include "MBStudioLookAndFeel.h"

class PolyDisplay : public juce::Component
{
public:
    explicit PolyDisplay (PoliMetroProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    PoliMetroProcessor& proc;
};

class StepGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StepGrid (PoliMetroProcessor& p) : proc (p) { setTooltip (juce::String::fromUTF8 ("CLIC: ACCENDE/SPEGNE   SHIFT: ACCENTO   ALT: SLIDE   TRASCINA SU/GIÙ O ROTELLA SUL BASSO: NOTA")); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    int view = 0;                          // primo passo mostrato (0 o 32)
    static constexpr int columns = 32, labelW = 112;
private:
    PoliMetroProcessor& proc;
    int dragStep = -1, dragStartDeg = 0, dragStartY = 0;
    bool dragged = false;
    float wheelAcc = 0;
    juce::Rectangle<float> cell (int row, int col) const;
    int rowAt (int y) const;
    int colAt (int x) const;
    int rowHeight (int row) const { return row < pm::NumVoices ? 22 : 44; }
    int rowY (int row) const { return row < pm::NumVoices ? row * 22 : pm::NumVoices * 22 + 6; }
    void bassMenu (int step);
};

class PoliMetroEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PoliMetroEditor (PoliMetroProcessor&);
    ~PoliMetroEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    struct Knob
    {
        juce::Slider s { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::String label, id;
        std::unique_ptr<APVTS::SliderAttachment> a;
    };

    PoliMetroProcessor& proc;
    mbstudio::ui::HardwareLookAndFeel lnf;
    PolyDisplay display { proc };
    StepGrid grid { proc };

    juce::TextButton playBtn { "PLAY" }, restartBtn { "RIPARTI" }, metroBtn { "METRONOMO" }, recBtn { "REC" };
    juce::TextButton patBtn[pm::NumPatterns];
    juce::TextButton copyBtn { "COPIA" }, pasteBtn { "INCOLLA" }, undoBtn { "ANNULLA" };
    juce::TextButton viewPrev { "< PASSI" }, viewNext { "PASSI >" }, followBtn { "SEGUI" };
    juce::TextButton drumLenDown { "-" }, drumLenUp { "+" }, bassLenDown { "-" }, bassLenUp { "+" }, bassDouble { "X2" };
    juce::TextButton rotLeft { "<" }, rotRight { ">" };
    juce::TextButton accentBtn { "ACCENTO" }, slideBtn { "SLIDE" }, randBtn { "CASUALE" }, clearBtn { "CANCELLA" };
    juce::TextButton panicBtn { "PANIC" }, soloBtn { "SOLO" };
    juce::ComboBox voiceBox;
    juce::TextButton voiceMute { "MUTE" };
    std::unique_ptr<APVTS::ButtonAttachment> metroA, voiceMuteA;
    mbstudio::midi::MidiControls midiButtons { proc.midiMap };
    mbstudio::midi::MidiLearnOverlay midiOverlay { proc.midiMap };

    juce::OwnedArray<Knob> drumKnobs, bassKnobs, loopKnobs;
    int shownVoice = -1, lastEdit = -1, panicFlash = 0;
    long long lastStep = -2;
    juce::String pushState;
    juce::Rectangle<int> drumLenArea, bassLenArea, rotArea, drumSec, bassSec, loopSec, pushArea;

    Knob& knob (juce::OwnedArray<Knob>&, const juce::String& id, const juce::String& label);
    void bindVoice (int v);
    void timerCallback() override;
    void refreshButtons();
};
