# MBStudio91 PoliMetro

Batteria e basso per la techno, con il basso che gira su un loop di lunghezza libera sopra una batteria in 4/4. Con il basso su 5 battiti le due parti si ritrovano allineate ogni 20 battiti (il minimo comune multiplo di 16 e 20 sedicesimi). Il pannello mostra le due corsie, i contatori dei battiti e quanto manca al prossimo riallineo.

Si suona dal pannello e dall'Ableton Push 2, che diventa il pannello di controllo completo: pad, rotativi, tasti e display.

Formati: VST3, AU (Mac) e app autonoma per Mac, Windows e Linux. I file pronti stanno nella pagina [Releases](https://github.com/mircobi-lab/polimetro/releases): GitHub li compila a ogni aggiornamento.

## Suoni

Batteria a 8 voci sintetizzate da zero (nessun campione): cassa, clap, rim, hat chiuso, hat aperto, ride, tom e perc. Ogni voce ha intonazione, decadimento, tono, livello e panorama. L'hat chiuso ferma quello aperto.

Basso monofonico: sega o quadra, sub un'ottava sotto, filtro passa basso risonante a 24 dB con inviluppo, accento e slide sui passi, drive. Le note dei passi sono gradi della scala: cambiando tonica, scala o ottava il giro si sposta tutto insieme.

## Pattern

Otto pattern, ognuno con la sua batteria, il suo basso e le due lunghezze (da 1 a 64 sedicesimi). Mentre suona, il cambio di pattern parte all'inizio della battuta.

| Pattern | Basso |
|---|---|
| 1 Cinque su quattro | 5 battiti |
| 2 Rolling su tre | 3 battiti |
| 3 Acido su sette | 7 battiti |
| 4 Dub su tre | 3 battiti |
| 5 Spezzato su sei | 6 battiti |
| 6 Minimale | 5 battiti |
| 7 Solo cassa, 8 Vuoto | 4 battiti |

Nel DAW PoliMetro segue il trasporto: il passo dipende dalla posizione nella canzone, quindi batteria e basso partono allineati dalla battuta 1. Nell'app autonoma ha il suo PLAY e il suo tempo.

## Pannello

- Griglia: clic accende e spegne un passo, Shift+clic mette l'accento, Alt+clic sul basso mette lo slide. Sul basso si trascina su e giù (o si usa la rotella) per cambiare nota; il clic destro apre il menu della nota.
- Lunghezze: i tasti + e - cambiano di un battito, con Shift di un sedicesimo. X2 raddoppia il loop del basso copiando i passi. SPOSTA gira il basso di un sedicesimo dentro il suo loop.
- PANIC, LEARN e CONTROLLER come negli altri plugin MBStudio91 (MIDI Learn con clic destro su un controllo).

## MIDI in ingresso

- Canale 10: batteria General MIDI (36 cassa, 39 clap, 37 rim, 42 hat chiuso, 46 hat aperto, 51 ride, 45 tom, 56 perc e simili).
- Altri canali: il basso dal vivo, con slide se le note si sovrappongono.

## Uscite

Mix stereo sempre attivo. Nel DAW si possono attivare due uscite in più, Batteria e Basso, per mixarle su tracce separate.

## Push 2

Il Push si trova da solo e passa in modalità User. All'avvio c'è l'animazione MBStudio91: un pad la chiude. Il tasto User restituisce il Push ad Ableton Live, premuto di nuovo lo riprende. Se Live sta usando il display, il pannello scrive DISPLAY OCCUPATO.

Pad, dall'alto verso il basso:

| Riga | Funzione |
|---|---|
| 1 | PLAY, RIPARTI, COPIA, INCOLLA, CANCELLA, CASUALE, ACCENTO, SLIDE |
| 2-3 | 16 passi della voce scelta (blu acceso, ambra con accento, bianco la testina) |
| 4-5 | 16 passi del basso (verde acceso, ambra accento, blu slide) |
| 6 | mute delle 8 voci |
| 7 | note del basso (gradi della scala, con Shift un'ottava sopra) sul passo scelto |
| 8 | le 8 voci: suonano e si scelgono |

Tasti:

| Tasto | Funzione |
|---|---|
| Sopra il display | BATTERIA, BASSO, LOOP, MIX, AIUTO, < PASSI, PASSI >, SEGUI |
| Sotto il display | pattern 1-8 |
| Colonna a destra | mute basso, mute batteria, riparti, loop del basso a 3, 4, 5, 7 battiti, PANIC |
| Play, Stop, Record | avvio, stop (Shift: PANIC), scrittura dal vivo dai pad |
| Tap Tempo, Metronome | tempo battuto, metronomo |
| Mute, Solo | voce scelta muta o in solo |
| Page < > | sposta il basso di un sedicesimo |
| Double Loop, Quantize, Fixed Length | raddoppia il basso, basso lungo come la batteria, batteria su 16 passi |
| Undo, Duplicate, New, Delete | annulla, copia nel pattern dopo, pattern vuoto, Delete tenuto + pad cancella |
| Accent, Scale | modo accento, scala successiva (Shift: precedente) |
| Octave, frecce | ottava del basso, viste dei passi e pattern |

Rotativi: nella pagina BATTERIA i suoni della voce scelta, lunghezza della batteria, swing e volume; in BASSO taglio, risonanza, inviluppo, decadimento, accento, slide, drive e livello; in LOOP lunghezza del basso e della batteria, tonica, scala, ottava, rotazione del basso, forma e sub; in MIX i livelli delle 8 voci. Tempo, Swing e Master fanno quello che dicono. Shift o Select rendono i rotativi più fini.

Senza un lavoro in PoliMetro, e quindi spenti: Setup, Layout, Convert, Add Device, Add Track, Repeat, Browse, Clip, Automate.

Il registro del Push sta in `~/Library/Logs/MBStudio91/PoliMetro-Push2.log` (Mac).

## Compilare

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target PoliMetro_VST3 PoliMetro_Standalone
./build/engine_test check
```

JUCE 9.0.5 e libusb vengono scaricati da CMake. Con `-DPM_SNAPSHOT=ON` si compila `PmSnapshot`, che salva le foto del pannello e del display e prova il Push finto.

## Licenze

- PoliMetro: GPL 3 (file LICENSE), come JUCE in versione open source.
- libusb: LGPL 2.1, collegata in modo statico solo per il display del Push 2.
- Font Bebas Neue e Antonio: SIL Open Font License 1.1 (file in MBStudioUI/fonts).
- Protocollo del Push 2 dalla documentazione pubblica di Ableton (github.com/Ableton/push-interface). Push e Ableton sono marchi di Ableton AG: qui compaiono solo come nome del controller.
