#include "ControlSurface.h"
#include "PluginProcessor.h"
#if defined (JucePlugin_Build_Standalone) && JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/juce_audio_plugin_client.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif
#include "push2/Push2Display.h"
#include "push2/Push2Protocol.h"
#include "MBStudioLookAndFeel.h"
#include "MBStudioUIFonts.h"

#include <cmath>

namespace ui = mbstudio::ui;
using namespace pm;

// Numeri dei controlli: Ableton push-interface (doc/Push2-map.json e "MIDI and Display Interface Manual"),
// gli stessi già provati in Sample Forge, Consolle e BellafrateArranger.
//   pad note 36-99 (36 in basso a sinistra), tasti sopra il display CC 102-109, sotto il display CC 20-27,
//   colonna a destra CC 43 (in alto) - 36 (in basso), rotativi CC 71-78 relativi, Tempo 14, Swing 15, Master 79.
// Tavolozza documentata: 0 nero, 122 bianco, 123 grigio chiaro, 124 grigio scuro, 125 blu, 126 verde, 127 rosso.
// Le voci 1-6 vengono riscritte dopo l'avvio (come in Consolle) e rimesse com'erano all'uscita.

namespace
{
constexpr int black = 0, white = 122, blue = 125, green = 126, red = 127;
constexpr int dimBlue = 1, dimGreen = 2, dimWhite = 3, amber = 4, dimAmber = 5, dimRed = 6;
constexpr int wOff = 0, wDim = 16, wOn = 127;
const juce::Colour paletteRgb[7] = { {}, juce::Colour (0, 22, 80), juce::Colour (0, 60, 12), juce::Colour (34, 34, 34),
                                     juce::Colour (255, 110, 0), juce::Colour (70, 26, 0), juce::Colour (80, 0, 0) };

bool rgbButton (int cc)
{
    return (cc >= 20 && cc <= 27) || (cc >= 102 && cc <= 109) || (cc >= 36 && cc <= 43) || cc == 60 || cc == 61 || cc == 29 || cc == 89 || cc == 86 || cc == 85;
}

// tutti i 65 tasti (Push2-map.json)
const int allButtons[] = { 3, 9, 118, 119, 60, 61, 29, 35, 117, 116, 88, 87, 90, 89, 86, 85,
                           102, 103, 104, 105, 106, 107, 108, 109, 20, 21, 22, 23, 24, 25, 26, 27,
                           43, 42, 41, 40, 39, 38, 37, 36, 30, 59, 52, 53, 110, 112, 111, 113, 28,
                           46, 47, 44, 45, 56, 57, 58, 31, 50, 51, 55, 54, 62, 63, 49, 48 };

const char* const pageNames[ControlSurface::NumPages] = { "BATTERIA", "BASSO", "LOOP", "MIX", "AIUTO" };
const char* const commandNames[8] = { "PLAY", "RIPARTI", "COPIA", "INCOLLA", "CANCELLA", "CASUALE", "ACCENTO", "SLIDE" };
const int sideLoops[4] = { 3, 4, 5, 7 };    // tasti LOOP della colonna a destra, in battiti

juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

juce::String lenText (int steps)
{
    // in battiti, con la virgola per i sedicesimi che avanzano (21 passi = 5,25 battiti)
    if (steps % 4 == 0) return juce::String (steps / 4) + (steps == 4 ? " BATTITO" : " BATTITI");
    return juce::String ((double) steps / 4.0, 2).trimCharactersAtEnd ("0").replaceCharacter ('.', ',') + " BATTITI";
}
}

const char* ControlSurface::pageName (int i) { return i >= 0 && i < NumPages ? pageNames[i] : ""; }

ControlSurface::ControlSurface (PoliMetroProcessor& p) : proc (p) {}

ControlSurface::~ControlSurface()
{
    stopTimer();
    close();
}

void ControlSurface::setKind (Kind k)
{
    if (k == choice) return;
    close();
    choice = k;
    want = k == Auto ? None : k;
    if (choice == None) { stopTimer(); return; }
    scanTicks = 1000;
    if (want != None) open();
    startTimerHz (30);
}

juce::String ControlSurface::displayState() const
{
    if (! connected()) return "PUSH 2: NON TROVATO";
    if (suspended) return "PUSH 2: A LIVE (USER)";
    if (display == nullptr) return "PUSH 2: COLLEGATO";
    switch (display->getState())
    {
        case Push2Display::State::connected: return "PUSH 2: COLLEGATO";
        case Push2Display::State::busy: return "PUSH 2: DISPLAY OCCUPATO";
        case Push2Display::State::simulator: return "PUSH 2: SIMULATORE";
        default: return "PUSH 2: CERCO IL DISPLAY";
    }
}

bool ControlSurface::stillPresent() const
{
    if (out == nullptr) return false;
    for (auto& d : juce::MidiOutput::getAvailableDevices()) if (d.name == name) return true;
    return false;
}

void ControlSurface::log (const juce::String& line)
{
    // ~/Library/Logs/MBStudio91/PoliMetro-Push2.log (Mac): porte viste, porte aperte, modalità, display
    auto f = juce::FileLogger::getSystemLogFileFolder().getChildFile ("MBStudio91").getChildFile ("PoliMetro-Push2.log");
    f.getParentDirectory().createDirectory();
    if (f.getSize() > 512 * 1024) f.deleteFile();
    f.appendText (juce::Time::getCurrentTime().toString (true, true, true, true) + "  " + line + "\n");
}

bool ControlSurface::isPort (const juce::String& n, bool input, bool userPort) const
{
    const auto s = n.toLowerCase();
    if (! (s.contains ("push 2") || s.contains ("push2"))) return false;
    if (! userPort) return true;
    // porta User: sul Mac "Ableton Push 2 User Port" oppure "Ableton Push 2 Port 2", su Windows MIDIIN2 / MIDIOUT2
    return s.contains ("user") || s.contains ("port 2") || s.contains (input ? "midiin2" : "midiout2");
}

void ControlSurface::sendPushMode (bool user)
{
    const juce::uint8 body[] = { 0x00, 0x21, 0x1D, 0x01, 0x01, 0x0A, (juce::uint8) (user ? 0x01 : 0x00) };
    const auto msg = juce::MidiMessage::createSysExMessage (body, sizeof (body));
    send (msg);
    // vale da tutte e due le porte: lo mandiamo anche dalla porta Live
    if (liveOut == nullptr && user)
        for (auto& d : juce::MidiOutput::getAvailableDevices())
            if (isPort (d.name, false, false) && ! isPort (d.name, false, true))
                if ((liveOut = juce::MidiOutput::openDevice (d.identifier)) != nullptr) { log ("porta Live aperta per il comando: " + d.name); break; }
    if (liveOut != nullptr) liveOut->sendMessageNow (msg);
    log (U ("modalità ") + (user ? "User" : "Live") + " mandata" + (liveOut != nullptr ? " (porta User e porta Live)" : ""));
    if (! user) liveOut.reset();
}

void ControlSurface::open()
{
    if (want == None) return;
    juce::StringArray seen;
    juce::MidiDeviceInfo inInfo, outInfo;
    for (auto& d : juce::MidiInput::getAvailableDevices()) { seen.add ("in: " + d.name); if (inInfo.identifier.isEmpty() && isPort (d.name, true, true)) inInfo = d; }
    for (auto& d : juce::MidiOutput::getAvailableDevices()) { seen.add ("out: " + d.name); if (outInfo.identifier.isEmpty() && isPort (d.name, false, true)) outInfo = d; }
    const auto seenText = seen.joinIntoString (" | ");
    if (seenText != lastSeen) { log ("porte MIDI: " + seenText); lastSeen = seenText; }
    if (in == nullptr && inInfo.identifier.isNotEmpty())
    {
        in = juce::MidiInput::openDevice (inInfo.identifier, this);
        log (in != nullptr ? "ingresso aperto: " + inInfo.name : "ingresso NON aperto: " + inInfo.name);
        if (in != nullptr) in->start();
    }
    if (out == nullptr && outInfo.identifier.isNotEmpty())
    {
        out = juce::MidiOutput::openDevice (outInfo.identifier);
        log (out != nullptr ? "uscita aperta: " + outInfo.name : "uscita NON aperta: " + outInfo.name);
        if (out != nullptr)
        {
            name = outInfo.name;
            sent.clear();
            sendPushMode (true);
            sendSysEx (push2::setTouchStripConfig (push2::stripPitchBend));
            if (display == nullptr && juce::SystemStats::getEnvironmentVariable ("PM_NO_PUSH_DISPLAY", {}).isEmpty())
            {
                display = std::make_unique<Push2Display>();
                display->onLog = [] (const juce::String& line)
                {
                    auto f = juce::FileLogger::getSystemLogFileFolder().getChildFile ("MBStudio91").getChildFile ("PoliMetro-Push2.log");
                    f.appendText ("display: " + line + "\n");
                };
            }
            if (juce::SystemStats::getEnvironmentVariable ("PM_NO_PAD_INTRO", {}).isEmpty()) startIntro();
            else writeStandardPalette();
        }
    }
    if (out != nullptr && ! intro) pushLeds (true);
    excludeFromHost();
}

void ControlSurface::close()
{
    if (out != nullptr)
    {
        for (int n = 36; n < 100; ++n) send (juce::MidiMessage::noteOn (1, n, (juce::uint8) 0));
        for (int cc : allButtons) send (juce::MidiMessage::controllerEvent (1, cc, 0));
        restorePalette();
        sendPushMode (false);
        juce::Thread::sleep (100);
        log ("chiuso " + name);
    }
    if (in != nullptr) in->stop();
    in.reset();
    out.reset();
    liveOut.reset();
    intro = false;
    suspended = false;
    if (display != nullptr) display->setResetOnClose (true);
    display.reset();     // libera il display e azzera l'USB: il Push riparte da solo
    sent.clear();
    name.clear();
}

void ControlSurface::send (const juce::MidiMessage& m)
{
    if (sendHook) sendHook (m);
    if (out != nullptr) out->sendMessageNow (m);
}

void ControlSurface::sendSysEx (const std::vector<uint8_t>& b)
{
    if (b.size() >= 2) send (juce::MidiMessage::createSysExMessage (b.data() + 1, (int) b.size() - 2));
}

void ControlSurface::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (! (m.isNoteOnOrOff() || m.isSysEx() || m.isController())) return;
    juce::MessageManager::callAsync ([w = juce::WeakReference<ControlSurface> (this), m]
    {
        if (auto* s = w.get()) s->handle (m);
    });
}

void ControlSurface::timerCallback()
{
    if (intro) { tickIntro(); return; }
    if (choice != None && ++scanTicks >= 60)    // ogni 2 secondi
    {
        scanTicks = 0;
        excludeFromHost();
        if (connected() && ! stillPresent())
        {
            log ("Push scollegato: " + name);
            close();
            if (choice == Auto) want = None;
        }
        if (choice == Auto && want == None)
        {
            for (auto& d : juce::MidiOutput::getAvailableDevices())
                if (d.name.toLowerCase().contains ("push 2") || d.name.toLowerCase().contains ("push2")) { want = Push2; log ("AUTOMATICO: trovato Push 2"); break; }
        }
        if (want != None && (! connected() || ! inputOpen())) open();
    }
    if (suspended) return;
    if (display != nullptr && ++pageTicks >= 3) { pageTicks = 0; updatePage(); }
    if (connected() || sendHook) pushLeds (false);
}

void ControlSurface::flash (const juce::String& t)
{
    flashText = t;
    flashUntil = juce::Time::getMillisecondCounterHiRes() / 1000.0 + 1.6;
}

//==============================================================================
// Avvio: lo stesso di Sample Forge e BellafrateArranger, con i colori blu e verde

void ControlSurface::startIntro()
{
    intro = true;
    paletteSet = false;
    paletteGot = 0;
    introStart = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    sent.clear();
    for (int cc : allButtons) send (juce::MidiMessage::controllerEvent (1, cc, 0));
    for (int i = 1; i <= 16; ++i)
    {
        const uint8_t get[] = { 0x00, 0x21, 0x1D, 0x01, 0x01, 0x04, (uint8_t) i };   // "Get LED Color Palette Entry"
        send (juce::MidiMessage::createSysExMessage (get, (int) sizeof (get)));
    }
}

void ControlSurface::parseSysEx (const juce::MidiMessage& m)
{
    const auto* d = m.getSysExData();
    if (m.getSysExDataSize() < 15 || d[0] != 0x00 || d[1] != 0x21 || d[2] != 0x1D || d[5] != 0x04) return;
    const int idx = d[6];
    if (idx < 1 || idx > 16) return;
    if (paletteSet && (paletteGot & (1u << idx)) != 0) return;   // la copia di fabbrica si prende una volta sola
    auto v = [&] (int k) { return (uint8_t) ((d[k] & 0x7F) | ((d[k + 1] & 0x01) << 7)); };
    paletteBackup[(size_t) idx] = { v (7), v (9), v (11), v (13) };
    paletteGot |= 1u << idx;
}

void ControlSurface::setIntroPalette()
{
    const juce::Colour stops[] = { juce::Colour (0, 10, 50), juce::Colour (0, 70, 210), juce::Colour (40, 150, 255),
                                   juce::Colour (20, 200, 170), juce::Colour (62, 224, 92) };
    for (int i = 1; i <= 16; ++i)
    {
        const float x = (float) (i - 1) / 15.f * 4.f;
        const int k = juce::jmin (3, (int) x);
        const auto c = stops[k].interpolatedWith (stops[k + 1], x - (float) k);
        sendSysEx (push2::setPaletteEntry (i, c.getRed(), c.getGreen(), c.getBlue(), 0));
    }
    sendSysEx (push2::reapplyPalette());
    paletteSet = true;
}

void ControlSurface::writeStandardPalette()
{
    for (int i = 1; i <= 6; ++i)
    {
        const auto& c = paletteRgb[i];
        sendSysEx (push2::setPaletteEntry (i, c.getRed(), c.getGreen(), c.getBlue(), i == dimWhite ? 24 : 0));
    }
    sendSysEx (push2::reapplyPalette());
    paletteSet = true;
    sent.clear();
}

void ControlSurface::restorePalette()
{
    if (! paletteSet) return;
    for (int i = 1; i <= 16; ++i)
        if (paletteGot & (1u << i))
        {
            const auto& b = paletteBackup[(size_t) i];
            sendSysEx (push2::setPaletteEntry (i, b[0], b[1], b[2], b[3]));
        }
    sendSysEx (push2::reapplyPalette());
    paletteSet = false;
}

int ControlSurface::introShade (int row, int col, double t)
{
    const double dist = std::hypot (col - 3.5, row - 3.5);
    const double v = 0.5 + 0.5 * std::sin (t * 3.2 - dist * 1.1);
    return 1 + juce::jlimit (0, 15, (int) std::lround (v * 15.0));
}

void ControlSurface::tickIntro()
{
    const double t = juce::Time::getMillisecondCounterHiRes() / 1000.0 - introStart;
    if (! paletteSet && (paletteGot == 0x1FFFEu || t > 0.4)) setIntroPalette();
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            send (juce::MidiMessage::noteOn (1, push2::padNote (r, c), (juce::uint8) (paletteSet ? introShade (r, c, t) : 125)));
    if (display != nullptr) display->setImage (renderIntro (t));
}

void ControlSurface::endIntro()
{
    intro = false;
    writeStandardPalette();   // dopo l'onda la tavolozza di lavoro; quella di fabbrica torna all'uscita
    pushLeds (true);
    pageTicks = 0;
    updatePage();
}

juce::Image ControlSurface::renderIntro (double t) const
{
    juce::Image img (juce::Image::RGB, push2::displayWidth, push2::displayHeight, true);
    juce::Graphics g (img);
    g.fillAll (juce::Colours::black);
    const float cx = push2::displayWidth * 0.5f, cy = push2::displayHeight * 0.45f;
    juce::Random rnd (91);
    const juce::Colour cols[] = { juce::Colours::white, ui::colours::ledBlue, ui::colours::ledGreen, juce::Colour (110, 210, 255), juce::Colour (20, 200, 170) };
    const bool still = ui::systemReducesMotion();
    for (int i = 0; i < 70 && ! still; ++i)
    {
        const float ang = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
        const float speed = 260.f + rnd.nextFloat() * 520.f;
        const float spin = (rnd.nextFloat() - 0.5f) * 9.f;
        const float size0 = 3.f + rnd.nextFloat() * 6.f;
        const float delay = rnd.nextFloat() * 0.45f;
        const auto col = cols[i % 5];
        const float tau = (float) t - delay;
        if (tau < 0) continue;
        const float r = speed * tau * (0.6f + tau);
        const float size = size0 * (1.f + tau * 9.f);
        const float x = cx + std::cos (ang) * r * 1.6f, y = cy + std::sin (ang) * r * 0.55f;
        if (x < -size * 2 || x > push2::displayWidth + size * 2 || y < -size * 2 || y > push2::displayHeight + size * 2) continue;
        juce::Path tri;
        tri.addTriangle (0, -size, size * 0.87f, size * 0.5f, -size * 0.87f, size * 0.5f);
        tri.applyTransform (juce::AffineTransform::rotation (ang + spin * tau).translated (x, y));
        g.setColour (col.withAlpha (juce::jlimit (0.f, 1.f, 1.2f - tau * 0.6f)));
        if (i % 3 == 0) g.strokePath (tri, juce::PathStrokeType (1.5f + tau * 2.f)); else g.fillPath (tri);
    }
    int size = 0;
    if (const char* data = MBStudioUIFonts::getNamedResource ("mbstudio91logo_png", size))
    {
        const auto logo = juce::ImageCache::getFromMemory (data, size);
        const float a = still ? 1.f : (float) juce::jlimit (0.0, 1.0, (t - 0.35) / 0.9);
        const float ease = 1.f - (1.f - a) * (1.f - a);
        const float w = 440.f * (1.35f - 0.35f * ease), h = w * (float) logo.getHeight() / (float) logo.getWidth();
        g.setOpacity (ease);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (logo, juce::Rectangle<float> (cx - w * 0.5f, 50.f - h * 0.5f, w, h));
        g.setOpacity (1.f);
    }
    if (t > 1.0 || still)
    {
        g.setColour (ui::colours::ledGreen.withAlpha (still ? 1.f : (float) juce::jmin (1.0, (t - 1.0) / 0.5)));
        g.setFont (ui::Fonts::display (20.f));
        g.drawText ("POLIMETRO", 0, 102, push2::displayWidth, 22, juce::Justification::centred, false);
    }
    if (t > 1.8 || still)
    {
        const float blink = still ? 1.f : (float) (0.55 + 0.45 * std::sin ((t - 1.8) * 4.0));
        g.setColour (juce::Colours::white.withAlpha (juce::jlimit (0.f, 1.f, still ? 1.f : blink * (float) juce::jmin (1.0, (t - 1.8) / 0.4))));
        g.setFont (ui::Fonts::display (24.f));
        g.drawText ("PREMI UN PAD PER CONTINUARE", 0, 130, push2::displayWidth, 26, juce::Justification::centred, false);
    }
    return img;
}

void ControlSurface::updatePage()
{
    if (display != nullptr && ! intro && ! suspended) display->setImage (renderPage());
}

void ControlSurface::suspendPush()
{
    // tasto User: il Push torna ad Ableton Live, le porte restano aperte; il prossimo User lo riprende
    for (int n = 36; n < 100; ++n) send (juce::MidiMessage::noteOn (1, n, (juce::uint8) 0));
    for (int cc : allButtons) send (juce::MidiMessage::controllerEvent (1, cc, 0));
    restorePalette();
    sendPushMode (false);
    if (display != nullptr) display->setResetOnClose (true);
    display.reset();
    suspended = true;
    intro = false;
    sent.clear();
    log ("Push restituito ad Ableton Live (tasto User)");
}

void ControlSurface::resumePush()
{
    suspended = false;
    sendPushMode (true);
    if (display == nullptr && juce::SystemStats::getEnvironmentVariable ("PM_NO_PUSH_DISPLAY", {}).isEmpty())
        display = std::make_unique<Push2Display>();
    log ("Push ripreso (tasto User)");
    startIntro();
}

//==============================================================================
void ControlSurface::handle (const juce::MidiMessage& m)
{
    if (m.isSysEx()) { parseSysEx (m); return; }
    if (suspended)
    {
        if (m.isController() && m.getControllerNumber() == 59 && m.getControllerValue() > 0) resumePush();
        return;
    }
    if (intro)
    {
        // durante l'animazione un pad la chiude e non fa altro
        if (m.isNoteOn() && m.getNoteNumber() >= 36 && m.getNoteNumber() < 100) endIntro();
        else if (m.isController() && m.getControllerNumber() == 59 && m.getControllerValue() > 0) suspendPush();
        return;
    }
    if (m.isController())
    {
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (cc >= push2::trackEncoderCC && cc < push2::trackEncoderCC + 8) encoder (cc - push2::trackEncoderCC, push2::encoderDelta (v));
        else if (cc == push2::tempoEncoderCC) encoder (8, push2::encoderDelta (v));
        else if (cc == push2::swingEncoderCC) encoder (9, push2::encoderDelta (v));
        else if (cc == push2::masterEncoderCC) encoder (10, push2::encoderDelta (v));
        else button (cc, v > 0);
    }
    else if (m.isNoteOn())
    {
        if (auto pos = push2::padPosition (m.getNoteNumber())) pad (pos->first, pos->second, m.getFloatVelocity());
    }
    pushLeds (false);
    updatePage();
}

void ControlSurface::button (int cc, bool down)
{
    if (cc == 49) { shift = down; return; }
    if (cc == 48) { select = down; return; }
    if (cc == 118) { deleteHeld = down; return; }
    if (! down) return;
    auto& p = proc;
    auto toggleParam = [&p] (const juce::String& id) { p.setParam (id, p.param (id) > 0.5f ? 0.f : 1.f); };
    auto setPage = [this] (int pg) { page = pg; };
    if (cc >= 102 && cc <= 106) { setPage (cc - 102); return; }
    switch (cc)
    {
        case 107: p.follow = false; p.drumView = juce::jmax (0, p.drumView - 16); p.bassView = juce::jmax (0, p.bassView - 16); break;
        case 108: p.follow = false; p.drumView = juce::jmin (48, p.drumView + 16); p.bassView = juce::jmin (48, p.bassView + 16); break;
        case 109: p.follow = ! p.follow; break;
        case 20: case 21: case 22: case 23: case 24: case 25: case 26: case 27:
            p.selectPattern (cc - 20);
            flash ("PATTERN " + juce::String (cc - 19) + "  " + p.patternName (cc - 20));
            break;
        // colonna a destra (43 in alto)
        case 43: toggleParam ("b_mute"); break;
        case 42:
        {
            bool anyOn = false;
            for (int v = 0; v < NumVoices; ++v) anyOn = anyOn || p.param (pmid::voice (v, "mute")) < 0.5f;
            for (int v = 0; v < NumVoices; ++v) p.setParam (pmid::voice (v, "mute"), anyOn ? 1.f : 0.f);
            break;
        }
        case 41: p.restart(); flash ("RIPARTE DA 1: BATTERIA E BASSO ALLINEATI"); break;
        case 40: case 39: case 38: case 37:
        {
            const int beats = sideLoops[40 - cc];
            p.setBassLen (beats * 4);
            flash ("LOOP DEL BASSO: " + lenText (beats * 4));
            break;
        }
        case 36: p.requestPanic(); flash ("PANIC"); break;
        // trasporto
        case 85: p.setRunning (! p.isRunning()); break;
        case 29: if (shift) { p.requestPanic(); flash ("PANIC"); } else p.setRunning (false); break;
        case 86: p.recordArmed = ! p.recordArmed; break;
        case 3: p.tapTempo(); break;
        case 9: toggleParam ("metro"); break;
        // voce scelta
        case 60: toggleParam (pmid::voice (p.selectedVoice, "mute")); break;
        case 61: p.soloVoice = p.soloVoice == p.selectedVoice ? -1 : p.selectedVoice; break;
        // modifiche
        case 119: p.undo(); flash ("ANNULLA"); break;
        case 88: p.duplicateToNext(); flash ("PATTERN COPIATO NEL SUCCESSIVO"); break;
        case 87: p.clearPattern(); flash ("PATTERN VUOTO"); break;
        case 117: p.doubleBassLoop(); flash ("LOOP DEL BASSO RADDOPPIATO: " + lenText (p.bassLen())); break;
        case 116: p.setBassLen (p.drumLen()); flash ("BASSO ALLINEATO ALLA BATTERIA"); break;
        case 90: p.setDrumLen (16); flash ("BATTERIA SU 16 PASSI"); break;
        case 57: p.accentMode = ! p.accentMode; if (p.accentMode) p.slideMode = false; break;
        case 58:
        {
            const int s = juce::roundToInt (p.param ("scale"));
            p.setParam ("scale", (float) ((s + (shift ? NumScales - 1 : 1)) % NumScales));
            flash ("SCALA " + U (scaleName (juce::roundToInt (p.param ("scale")))));
            break;
        }
        // pagine anche dai tasti con il nome
        case 51: setPage (Drums); break;
        case 50: setPage (Bass); break;
        case 110: setPage (Loop); break;
        case 112: setPage (Mix); break;
        case 28: setPage (Help); break;
        // frecce
        case 44: p.follow = false; p.drumView = juce::jmax (0, p.drumView - 16); p.bassView = juce::jmax (0, p.bassView - 16); break;
        case 45: p.follow = false; p.drumView = juce::jmin (48, p.drumView + 16); p.bassView = juce::jmin (48, p.bassView + 16); break;
        case 46: p.selectPattern ((p.pattern() + NumPatterns - 1) % NumPatterns); break;
        case 47: p.selectPattern ((p.pattern() + 1) % NumPatterns); break;
        case 54: p.nudgeParam ("octave", -1.f); break;
        case 55: p.nudgeParam ("octave", 1.f); break;
        case 62: p.rotateBass (-1); flash ("BASSO SPOSTATO A SINISTRA"); break;
        case 63: p.rotateBass (1); flash ("BASSO SPOSTATO A DESTRA"); break;
        case 59: suspendPush(); break;
        default: break;
    }
}

void ControlSurface::pad (int row, int col, float velocity)
{
    auto& p = proc;
    if (row == 0)
    {
        switch (col)
        {
            case 0: p.setRunning (! p.isRunning()); break;
            case 1: p.restart(); flash ("RIPARTE DA 1"); break;
            case 2: p.copyPattern(); flash ("PATTERN COPIATO"); break;
            case 3: p.pastePattern(); flash (p.hasClipboard() ? "PATTERN INCOLLATO" : "NIENTE DA INCOLLARE"); break;
            case 4:
                if (page == Bass) { p.clearBass(); flash ("BASSO CANCELLATO"); }
                else if (page == Drums) { p.clearVoice (p.selectedVoice); flash (U (voiceName (p.selectedVoice)) + " CANCELLATA"); }
                else { p.clearPattern(); flash ("PATTERN CANCELLATO"); }
                break;
            case 5:
                if (page == Bass || page == Loop) { p.randomiseBass(); flash ("BASSO CASUALE"); }
                else { p.randomiseVoice (p.selectedVoice); flash (U (voiceName (p.selectedVoice)) + " CASUALE"); }
                break;
            case 6: p.accentMode = ! p.accentMode; if (p.accentMode) p.slideMode = false; break;
            case 7: p.slideMode = ! p.slideMode; if (p.slideMode) p.accentMode = false; break;
            default: break;
        }
        return;
    }
    if (row == 1 || row == 2)
    {
        const int step = p.drumView + (row - 1) * 8 + col;
        if (step >= p.drumLen()) return;
        if (deleteHeld) { if (p.editPattern().drum[p.selectedVoice][step].load()) p.toggleDrum (p.selectedVoice, step); }
        else p.toggleDrum (p.selectedVoice, step);
        return;
    }
    if (row == 3 || row == 4)
    {
        const int step = p.bassView + (row - 3) * 8 + col;
        if (step >= p.bassLen()) return;
        if (deleteHeld) { auto& pt = p.editPattern(); if (pt.bassOn[step].load()) { pt.bassOn[step].store (0); p.editCounter++; } p.selectedBassStep = step; }
        else if (shift) { p.selectedBassStep = step; p.previewBass (p.editPattern().bassDeg[step].load()); }   // SHIFT: sceglie senza cambiare
        else p.toggleBass (step);
        return;
    }
    if (row == 5)
    {
        p.setParam (pmid::voice (col, "mute"), p.param (pmid::voice (col, "mute")) > 0.5f ? 0.f : 1.f);
        return;
    }
    if (row == 6)
    {
        const int degree = col + (shift ? 7 : 0);
        p.recordBassDegree (degree);
        flash ("NOTA " + U (noteName (p.engine.bassNoteFor (degree))) + "  PASSO " + juce::String (p.selectedBassStep + 1));
        return;
    }
    if (row == 7)
    {
        if (deleteHeld) { p.clearVoice (col); flash (U (voiceName (col)) + " CANCELLATA"); return; }
        p.selectedVoice = col;
        p.recordHit (col);
        juce::ignoreUnused (velocity);
        return;
    }
}

juce::String ControlSurface::encoderParam (int i) const
{
    static const char* drumsF[5] = { "tune", "decay", "tone", "level", "pan" };
    switch (page)
    {
        case Drums:
            if (i < 5) return pmid::voice (proc.selectedVoice, drumsF[i]);
            return i == 5 ? "*druml" : i == 6 ? "swing" : "drumvol";
        case Bass:
        {
            static const char* ids[8] = { "b_cutoff", "b_reso", "b_envmod", "b_decay", "b_accent", "b_slide", "b_drive", "b_level" };
            return ids[i];
        }
        case Loop:
        {
            static const char* ids[8] = { "*bassl", "*druml", "root", "scale", "octave", "*rotate", "b_wave", "b_sub" };
            return ids[i];
        }
        case Mix: return pmid::voice (i, "level");
        default: return {};
    }
}

juce::String ControlSurface::encoderLabel (int i) const
{
    const auto id = encoderParam (i);
    if (id == "*druml") return "LUNGH. BATTERIA";
    if (id == "*bassl") return "LUNGH. BASSO";
    if (id == "*rotate") return "SPOSTA BASSO";
    static const char* drumsL[5] = { "INTONAZIONE", "DECADIMENTO", "TONO", "LIVELLO", "PANORAMA" };
    if (page == Drums && i < 5) return drumsL[i];
    if (page == Mix) return U (voiceName (i));
    static const std::pair<const char*, const char*> names[] = {
        { "swing", "SWING" }, { "drumvol", "VOL. BATTERIA" }, { "b_cutoff", "TAGLIO" }, { "b_reso", "RISONANZA" }, { "b_envmod", "INVILUPPO" },
        { "b_decay", "DECADIMENTO" }, { "b_accent", "ACCENTO" }, { "b_slide", "SLIDE" }, { "b_drive", "DRIVE" }, { "b_level", "LIVELLO" },
        { "root", "TONICA" }, { "scale", "SCALA" }, { "octave", "OTTAVA" }, { "b_wave", "FORMA" }, { "b_sub", "SUB" } };
    for (auto& [k, v] : names) if (id == k) return U (v);
    return {};
}

void ControlSurface::encoder (int index, int delta)
{
    if (delta == 0) return;
    auto& p = proc;
    const bool fine = select || shift;
    auto& acc = encAccum[(size_t) juce::jlimit (0, 15, index)];
    auto stepped = [&] (double per) -> int
    {
        acc += delta;
        const double perStep = fine ? per * 2.0 : per;
        const int steps = (int) (acc / perStep);
        acc -= steps * perStep;
        return steps;
    };
    juce::String id;
    if (index == 8)
    {
        // Tempo: 1 BPM a scatto, 0,1 con Shift
        p.nudgeParam ("tempo", (float) delta * (fine ? 0.1f : 1.f));
        return;
    }
    if (index == 9) id = "swing";
    else if (index == 10) id = "master";
    else id = encoderParam (index);
    if (id.isEmpty()) return;
    if (id == "*druml") { if (int s = stepped (4.0)) p.setDrumLen (p.drumLen() + s); return; }
    if (id == "*bassl") { if (int s = stepped (4.0)) { p.setBassLen (p.bassLen() + s); } return; }
    if (id == "*rotate") { if (int s = stepped (6.0)) p.rotateBass (s); return; }
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (p.params.getParameter (id));
    if (prm == nullptr) return;
    const auto& r = prm->getNormalisableRange();
    const bool isStepped = dynamic_cast<juce::AudioParameterChoice*> (prm) != nullptr || dynamic_cast<juce::AudioParameterInt*> (prm) != nullptr;
    if (isStepped)
    {
        if (int s = stepped (4.0)) p.setParam (id, prm->convertFrom0to1 (prm->getValue()) + (float) s);
        return;
    }
    // continui: un giro (circa 210 scatti) copre la corsa; piano = un quinto. Si lavora sul valore normalizzato (curve logaritmiche comprese)
    const float d = (float) delta / (fine ? 1000.f : 200.f);
    prm->setValueNotifyingHost (juce::jlimit (0.f, 1.f, prm->getValue() + d));
    juce::ignoreUnused (r);
}

//==============================================================================
void ControlSurface::setLed (int key, int value, bool force)
{
    auto it = sent.find (key);
    if (! force && it != sent.end() && it->second == value) return;
    sent[key] = value;
    if (key >= 1000) send (juce::MidiMessage::controllerEvent (1, key - 1000, value));
    else send (juce::MidiMessage::noteOn (1, key, (juce::uint8) value));
}

void ControlSurface::pushLeds (bool force)
{
    if (suspended || intro || (! connected() && ! sendHook)) return;
    if (! force && --fullRefresh <= 0) { fullRefresh = 150; force = true; }   // ogni 5 s tutto da capo
    auto& p = proc;
    const auto& pt = p.editPattern();
    const bool running = p.isRunning();
    const long long k = p.currentStep();
    const int dLen = p.drumLen(), bLen = p.bassLen();
    const int di = running && k >= 0 ? Engine::wrap (k, dLen) : -1;
    const int bi = running && k >= 0 ? Engine::wrap (k, bLen) : -1;
    const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
    if (p.follow && running)
    {
        p.drumView = juce::jlimit (0, 48, (di / 16) * 16);
        p.bassView = juce::jlimit (0, 48, (bi / 16) * 16);
    }
    // colpi recenti delle voci (lampo bianco sulla riga in basso)
    const uint32_t hits = p.engine.voiceHits.exchange (0);
    const uint32_t now = juce::Time::getMillisecondCounter();
    for (int v = 0; v < NumVoices; ++v) if (hits & (1u << v)) hitFlash[v] = now + 90;

    for (int col = 0; col < 8; ++col)
    {
        // riga 0: comandi
        int c0 = dimWhite;
        switch (col)
        {
            case 0: c0 = running ? green : dimGreen; break;
            case 1: c0 = dimAmber; break;
            case 2: c0 = dimWhite; break;
            case 3: c0 = p.hasClipboard() ? white : dimWhite; break;
            case 4: c0 = dimRed; break;
            case 5: c0 = dimAmber; break;
            case 6: c0 = p.accentMode ? amber : dimAmber; break;
            case 7: c0 = p.slideMode ? blue : dimBlue; break;
            default: break;
        }
        setLed (push2::padNote (0, col), c0, force);
        // righe 1-2: passi della voce scelta
        for (int r = 1; r <= 2; ++r)
        {
            const int s = p.drumView + (r - 1) * 8 + col;
            int c = black;
            if (s < dLen)
            {
                const int val = pt.drum[p.selectedVoice][s].load();
                c = val == 2 ? amber : val == 1 ? blue : dimBlue;
                if (s == di) c = white;
            }
            setLed (push2::padNote (r, col), c, force);
        }
        // righe 3-4: passi del basso
        for (int r = 3; r <= 4; ++r)
        {
            const int s = p.bassView + (r - 3) * 8 + col;
            int c = black;
            if (s < bLen)
            {
                if (pt.bassOn[s].load()) c = pt.bassAcc[s].load() ? amber : pt.bassSlide[s].load() ? blue : green;
                else c = dimGreen;
                if (s == p.selectedBassStep && ! running) c = blink ? red : c;
                if (s == bi) c = white;
            }
            setLed (push2::padNote (r, col), c, force);
        }
        // riga 5: mute delle voci
        const bool muted = p.param (pmid::voice (col, "mute")) > 0.5f;
        const bool soloOut = p.soloVoice >= 0 && p.soloVoice != col;
        setLed (push2::padNote (5, col), muted ? red : soloOut ? dimRed : (p.soloVoice == col ? green : dimGreen), force);
        // riga 6: tastiera del basso (gradi della scala)
        const int deg = col + (shift ? 7 : 0);
        const int selDeg = pt.bassDeg[juce::jlimit (0, MaxSteps - 1, p.selectedBassStep)].load();
        const int sz = scaleSize (juce::roundToInt (p.param ("scale")));
        setLed (push2::padNote (6, col), deg == selDeg ? green : (deg % sz == 0 ? blue : dimWhite), force);
        // riga 7: voci (suonano e si scelgono)
        int c7 = col == p.selectedVoice ? blue : dimBlue;
        if (now < hitFlash[col]) c7 = white;
        setLed (push2::padNote (7, col), c7, force);
    }

    // tasti sopra il display
    for (int i = 0; i < 8; ++i)
    {
        int c = dimWhite;
        if (i < NumPages) c = page == i ? white : dimWhite;
        if (i == 7) c = p.follow ? green : dimWhite;
        setLed (1000 + 102 + i, c, force);
    }
    // tasti sotto il display: pattern
    for (int i = 0; i < 8; ++i)
    {
        int c = dimWhite;
        if (i == p.pattern()) c = green;
        if (i == p.queuedPattern()) c = blink ? amber : dimAmber;
        setLed (1000 + 20 + i, c, force);
    }
    // colonna a destra (43 in alto)
    setLed (1000 + 43, p.param ("b_mute") > 0.5f ? red : dimGreen, force);
    bool allMuted = true;
    for (int v = 0; v < NumVoices; ++v) allMuted = allMuted && p.param (pmid::voice (v, "mute")) > 0.5f;
    setLed (1000 + 42, allMuted ? red : dimGreen, force);
    setLed (1000 + 41, dimAmber, force);
    for (int i = 0; i < 4; ++i) setLed (1000 + 40 - i, bLen == sideLoops[i] * 4 ? green : dimBlue, force);
    setLed (1000 + 36, red, force);

    // altri tasti
    auto w = [&] (int cc, bool on) { setLed (1000 + cc, on ? wOn : wDim, force); };
    setLed (1000 + 85, running ? green : dimGreen, force);
    setLed (1000 + 29, dimRed, force);
    setLed (1000 + 86, p.recordArmed ? red : dimRed, force);
    setLed (1000 + 60, p.param (pmid::voice (p.selectedVoice, "mute")) > 0.5f ? red : dimRed, force);
    setLed (1000 + 61, p.soloVoice == p.selectedVoice ? blue : dimBlue, force);
    setLed (1000 + 89, black, force);
    w (3, false); w (9, p.param ("metro") > 0.5f); w (49, shift); w (48, select); w (118, deleteHeld); w (119, false);
    w (88, false); w (87, false); w (117, false); w (116, false); w (90, false); w (57, p.accentMode); w (58, false);
    w (51, page == Drums); w (50, page == Bass); w (110, page == Loop); w (112, page == Mix); w (28, page == Help);
    w (44, false); w (45, false); w (46, false); w (47, false); w (54, false); w (55, false); w (62, false); w (63, false); w (59, false);
    // senza un lavoro in PoliMetro: spenti
    for (int cc : { 30, 31, 35, 52, 53, 56, 111, 113 }) setLed (1000 + cc, wOff, force);
}

//==============================================================================
juce::Image ControlSurface::renderPage() const
{
    juce::Image img (juce::Image::RGB, push2::displayWidth, push2::displayHeight, true);
    juce::Graphics g (img);
    g.fillAll (ui::colours::recess);
    const int colW = push2::displayWidth / 8;
    auto chip = [&] (juce::Rectangle<int> r, const juce::String& t, bool lit, juce::Colour litCol, float fh)
    {
        if (lit) { g.setColour (litCol); g.fillRect (r); g.setColour (ui::colours::chipText); }
        else { g.setColour (ui::colours::recessEdge); g.drawRect (r); g.setColour (ui::colours::print); }
        g.setFont (ui::Fonts::bold (fh));
        g.drawFittedText (t, r.reduced (3, 0), juce::Justification::centred, 1, 0.7f);
    };
    auto& p = proc;
    const bool running = p.isRunning();
    const long long k = p.currentStep();
    const int dLen = p.drumLen(), bLen = p.bassLen();

    // in alto: pagine e viste
    static const char* top[8] = { "BATTERIA", "BASSO", "LOOP", "MIX", "AIUTO", "< PASSI", "PASSI >", "SEGUI" };
    for (int i = 0; i < 8; ++i)
        chip ({ i * colW + 4, 2, colW - 8, 18 }, top[i], i == page || (i == 7 && p.follow), i == 7 ? ui::colours::ledGreen : ui::colours::chip, 14.f);

    // stato: pattern, riallineo, tempo
    const double nowS = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    g.setFont (ui::Fonts::display (24.f));
    if (nowS < flashUntil && flashText.isNotEmpty())
    {
        g.setColour (ui::colours::ledGreen);
        g.drawFittedText (flashText, 10, 24, 760, 28, juce::Justification::centredLeft, 1, 0.7f);
    }
    else
    {
        g.setColour (ui::colours::print);
        g.drawFittedText ("P" + juce::String (p.pattern() + 1) + "  " + ui::upper (p.patternName (p.pattern())), 10, 24, 420, 28, juce::Justification::centredLeft, 1, 0.7f);
        const int cyc = p.cycleSteps();
        g.setFont (ui::Fonts::label (15.f));
        g.setColour (ui::colours::printDim);
        juce::String rt = "STESSO ALLINEAMENTO OGNI " + lenText (cyc);
        if (running) rt += "   RIALLINEO TRA " + lenText (p.stepsToRealign());
        g.drawFittedText (rt, 430, 28, 360, 20, juce::Justification::centredLeft, 1, 0.7f);
    }
    g.setColour (running ? ui::colours::ledGreen : ui::colours::print);
    g.setFont (ui::Fonts::thin (32.f));
    const float bpm = p.param ("tempo");
    g.drawText (juce::String (bpm, std::abs (bpm - std::round (bpm)) < 0.05f ? 0 : 1), 790, 22, 120, 32, juce::Justification::centredRight, false);
    g.setColour (ui::colours::printDim);
    g.setFont (ui::Fonts::label (13.f));
    g.drawText ("BPM", 914, 34, 40, 16, juce::Justification::centredLeft, false);

    // contatori: battiti della batteria e del loop del basso, come due ruote che girano
    auto counter = [&] (int x, const juce::String& label, int beats, int current, juce::Colour col)
    {
        g.setColour (col);
        g.setFont (ui::Fonts::bold (14.f));
        g.drawText (label, x, 56, 78, 16, juce::Justification::centredLeft, false);
        x += 80;
        const int bw = juce::jmin (22, 340 / juce::jmax (1, beats));
        for (int b = 0; b < beats; ++b)
        {
            const juce::Rectangle<int> r (x + b * bw, 56, bw - 3, 16);
            if (b == current) { g.setColour (col); g.fillRect (r); }
            else { g.setColour (ui::colours::recessEdge); g.drawRect (r); }
        }
    };
    const int dBeats = (dLen + 3) / 4, bBeats = (bLen + 3) / 4;
    counter (10, dLen == 16 ? "4/4" : "BATT. " + juce::String (dBeats), dBeats, running && k >= 0 ? Engine::wrap (k, dLen) / 4 : -1, ui::colours::ledBlue);
    counter (480, "LOOP " + juce::String (bBeats), bBeats, running && k >= 0 ? Engine::wrap (k, bLen) / 4 : -1, ui::colours::ledGreen);

    if (page == Help)
    {
        const juce::String lines[] = {
            U ("PAD: RIGA 1 COMANDI   RIGHE 2-3 PASSI DELLA VOCE   RIGHE 4-5 PASSI DEL BASSO   RIGA 6 MUTE   RIGA 7 NOTE DEL BASSO   RIGA 8 VOCI"),
            U ("SOTTO IL DISPLAY: PATTERN 1-8   COLONNA A DESTRA: MUTE BASSO, MUTE BATTERIA, RIPARTI, LOOP 3 4 5 7 BATTITI, PANIC"),
            U ("PAGE < >: SPOSTA IL BASSO   DOUBLE LOOP: RADDOPPIA IL BASSO   QUANTIZE: BASSO LUNGO COME LA BATTERIA   SCALE: SCALA"),
            U ("DELETE TENUTO + PAD: CANCELLA   SHIFT + PASSO DEL BASSO: LO SCEGLIE   SHIFT + NOTE: OTTAVA SOPRA   REC: SCRIVE MENTRE SUONA"),
            U ("SELECT O SHIFT + ROTATIVO: PIANO   ACCENT: PASSI CON ACCENTO   USER: PUSH AD ABLETON LIVE (DI NUOVO USER: TORNA)") };
        g.setColour (ui::colours::print);
        g.setFont (ui::Fonts::label (13.f));
        for (int i = 0; i < 5; ++i) g.drawFittedText (lines[i], 10, 76 + i * 12, 940, 12, juce::Justification::centredLeft, 1, 0.6f);
    }
    else
    {
        for (int i = 0; i < 8; ++i)
        {
            const auto id = encoderParam (i);
            if (id.isEmpty()) continue;
            juce::String value;
            float norm = 0;
            if (id == "*druml") { value = lenText (dLen); norm = (float) (dLen - 1) / 63.f; }
            else if (id == "*bassl") { value = lenText (bLen); norm = (float) (bLen - 1) / 63.f; }
            else if (id == "*rotate") { value = "< GIRA >"; norm = -1; }
            else if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (p.params.getParameter (id)))
            {
                value = ui::upper (prm->getCurrentValueAsText());
                norm = prm->getValue();
            }
            const int x = i * colW;
            g.setColour (ui::colours::printDim);
            g.setFont (ui::Fonts::label (13.f));
            g.drawFittedText (encoderLabel (i), x + 4, 78, colW - 8, 14, juce::Justification::centred, 1, 0.7f);
            g.setColour (ui::colours::print);
            g.setFont (ui::Fonts::bold (16.f));
            g.drawFittedText (value, x + 4, 93, colW - 8, 18, juce::Justification::centred, 1, 0.6f);
            if (norm >= 0)
            {
                const juce::Rectangle<float> bar ((float) x + 12.f, 114.f, (float) colW - 24.f, 4.f);
                g.setColour (ui::colours::ledOff);
                g.fillRect (bar);
                g.setColour (page == Bass || id == "*bassl" ? ui::colours::ledGreen : ui::colours::ledBlue);
                g.fillRect (bar.withWidth (bar.getWidth() * norm));
            }
        }
        // riga di informazioni: voce scelta, modi, vista dei passi
        juce::String info = "VOCE " + U (voiceName (p.selectedVoice)) + "   PASSI " + juce::String (p.drumView + 1) + "-" + juce::String (p.drumView + 16)
                            + "   BASSO " + juce::String (p.bassView + 1) + "-" + juce::String (p.bassView + 16)
                            + "   SCALA " + U (noteName (juce::roundToInt (p.param ("root")))) + " " + U (scaleName (juce::roundToInt (p.param ("scale")))) ;
        if (p.accentMode) info += "   ACCENTO";
        if (p.slideMode) info += "   SLIDE";
        if (p.recordArmed) info += "   REC";
        if (p.soloVoice >= 0) info += "   SOLO " + U (voiceName (p.soloVoice));
        g.setColour (ui::colours::printDim);
        g.setFont (ui::Fonts::label (13.f));
        g.drawFittedText (info, 10, 121, 940, 14, juce::Justification::centredLeft, 1, 0.7f);
    }

    // in basso: i pattern (tasti sotto il display)
    const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
    for (int i = 0; i < 8; ++i)
    {
        const bool queued = i == p.queuedPattern();
        const auto label = juce::String (i + 1) + " " + ui::upper (p.patternName (i)).upToFirstOccurrenceOf (" ", false, false);
        chip ({ i * colW + 4, 138, colW - 8, 20 }, label, i == p.pattern() || (queued && blink), queued ? ui::colours::ledAmber : ui::colours::ledGreen, 15.f);
    }
    return img;
}

//==============================================================================
void ControlSurface::excludeFromHost()
{
    // Nello standalone le porte del Push non devono arrivare al synth come tastiera, né riceverne le note
   #if defined (JucePlugin_Build_Standalone) && JucePlugin_Build_Standalone
    if (proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone) return;
    auto* holder = juce::StandalonePluginHolder::getInstance();
    if (holder == nullptr) return;
    auto& dm = holder->deviceManager;
    auto isController = [] (const juce::String& n) { const auto s = n.toLowerCase(); return s.contains ("push 2") || s.contains ("push2"); };
    for (auto& d : juce::MidiInput::getAvailableDevices())
        if (isController (d.name) && dm.isMidiInputDeviceEnabled (d.identifier))
        {
            dm.setMidiInputDeviceEnabled (d.identifier, false);
            log ("standalone: tolto l'ingresso MIDI " + d.name + " (lo usa il pannello Push)");
        }
    const auto outId = dm.getDefaultMidiOutputIdentifier();
    if (outId.isNotEmpty())
        for (auto& d : juce::MidiOutput::getAvailableDevices())
            if (d.identifier == outId && isController (d.name)) dm.setDefaultMidiOutputDevice ({});
   #endif
}
