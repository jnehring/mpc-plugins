# DJ Effects – Concept Note

Stand: 29.11.2026 · Online-Fassung: https://claude.ai/artifact/9WoubdHDAL3u1fVQRvrV8f

## Ziel & Idee

DJ Effects ist ein Insert-Effekt für die MPC Live II: ein großer Makro-Knopf, elf Modi. Jeder Modus ist ein fertig abgestimmter Effekt-Mix aus Filter, Delay, Hall, Gate oder Verzerrung, der mit einer einzigen Drehung von neutral bis extrem läuft.

Vorbild sind die One-Knob-Effekte von DJ-Mixern und DJ-Software (Pioneer DJM Sound Color FX und Beat FX, Traktor Mixer FX und Macro FX). Die Effekte dort sind live sofort spielbar, weil es keine Parameter zu suchen gibt. Genau das fehlt beim Performen mit der MPC: Die eingebauten Effekte haben viele Regler, aber keinen schnellen Effekt-Knopf für Übergänge, Breaks und Drops.

Der DJ Filter ist der erste Modus und der Referenzfall: Mitte = neutral, links Lowpass, rechts Highpass.

## Bedienkonzept

Gespielt wird nur ein Knopf, der Makro-Knopf. Alles andere stellt man vor dem Auftritt ein.

| Parameter | Bereich | Q-Link | Zweck |
| --- | --- | --- | --- |
| Makro | −100 … 0 … +100 % | 1 | Der Effekt. 0 = neutral, links und rechts zwei Richtungen des Modus |
| Modus | 11 Modi | 2 | Welcher Effekt auf dem Makro liegt |
| Character | 0 … 100 % | 3 | Ein Modus-spezifischer Feinregler (z. B. Resonanz, Feedback, Hall-Größe) |
| Takt | 1/1 … 1/32 | 4 | Notenwert für die tempo-synchronen Modi (Echo, Gate, Roll) |

Regeln für alle Modi:

- **Neutrale Mitte:** Um 0 % liegt eine Totzone von etwa ±3 %. Dort läuft das Signal unverändert durch, damit ein leicht verdrehter Knopf nichts färbt.
- **Bipolar:** Links und rechts sind jeweils eine eigene Klangrichtung (z. B. dunkel/hell, langsam/schnell). Hat ein Modus nur eine Richtung, wirken beide Seiten gleich.
- **Ausklingen statt Abschneiden:** Dreht man in die Mitte zurück, klingen Echo- und Hallfahnen natürlich aus.
- **Weiche Übergänge:** Der Makro wird geglättet (keine Zipper-Geräusche). Ein Moduswechsel blendet in etwa 50 ms über.
- **Touchscreen:** Eine Seite mit einem großen Makro-Regler in der Mitte, Modus-Auswahl als Liste, Character und Takt klein daneben.

## Die 11 Modi

Zehn neue Modi kommen zum DJ Filter dazu. Jeder ist an einen bekannten One-Knob-Effekt angelehnt, bekommt aber einen eigenen Namen und Klang. Die Spalte CPU schätzt die Last auf der Live II (32-Bit): niedrig, mittel, hoch.

| # | Modus | Inspiriert von | Links (−) | Rechts (+) | Character | CPU |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | DJ Filter | Pioneer Sound Color FX „Filter“, Traktor Mixer FX „Filter“ | Lowpass schließt bis ca. 80 Hz | Highpass öffnet bis ca. 8 kHz | Resonanz | niedrig |
| 2 | Space | Pioneer Sound Color FX „Space“ | Lowpass + Hall, dunkle Weite | Highpass + Hall, Signal löst sich nach oben auf | Hall-Größe | hoch |
| 3 | Dub Echo | Pioneer Sound Color FX „Dub Echo“, Traktor „Delay“ | Echo mit Lowpass in der Rückkopplung, warm | Echo mit Highpass, dünn und blechern; Feedback steigt mit dem Knopf | Feedback-Maximum | niedrig |
| 4 | Noise | Pioneer Sound Color FX „Noise“, Traktor Mixer FX „Noise“ | Gefiltertes Rauschen sinkt ab, Signal wird dunkler | Rauschen steigt als Riser auf, Signal wird heller | Rausch-Anteil | niedrig |
| 5 | Crush | Pioneer Sound Color FX „Crush“, Traktor Mixer FX „Crush“ | Samplerate sinkt (Aliasing, dunkler) | Bittiefe sinkt (Kratzen, heller) | Drive | niedrig |
| 6 | Gate | Pioneer Beat FX „Trans“, Traktor „Gater“ | Weiches Tremolo, langsame Notenwerte | Hartes Gate, schnelle Notenwerte bis 1/32 | Pulsbreite | niedrig |
| 7 | Roll | Pioneer Beat FX „Roll“, Traktor „Beatmasher“ | Loop wird kürzer und dunkler (1/4 → 1/32) | Loop wird kürzer und heller (1/4 → 1/32) | Mischung Loop/Original | niedrig |
| 8 | Jet | Pioneer Beat FX „Flanger“, Sound Color FX „Jet“ | Langsamer, weicher Flanger | Schneller Jet-Flanger mit hohem Feedback | LFO-Rate | niedrig |
| 9 | Barber Pole | Traktor Macro FX „Barber Pole“ | Endlos fallender Phaser (Shepard-Effekt) | Endlos steigender Phaser, Riser für Builds | Tiefe | mittel |
| 10 | Wash Out | Pioneer Beat FX „Reverb“, Traktor „Reverb“ / „Freeze“ | Dunkler Hall, trockenes Signal blendet aus | Heller Hall; am Anschlag wird die Fahne eingefroren | Dämpfung | hoch |
| 11 | Tape Stop | Bandbremse und Vinyl-Stopp (Traktor „Tape Delay“, DJ-Brake) | Abspielgeschwindigkeit sinkt bis zum Stillstand | Wow & Flutter, leiernde Kassette | Bremszeit | mittel |

Gedacht sind die Modi für drei Situationen im Set:

- **Übergänge und Breaks:** DJ Filter, Space, Wash Out, Tape Stop
- **Builds und Riser:** Noise, Barber Pole, Roll
- **Rhythmische Akzente:** Dub Echo, Gate, Jet, Crush

## Technik & Grenzen

Das Plugin entsteht mit dem [MPC Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) als Effekt (VST 2.4, C++, Stereo rein und raus). Die Live II gehört zur 32-Bit-Gruppe (arm32) und braucht mindestens MPC OS 3.10.1.

- **CPU-Budget:** Das SDK empfiehlt auf 32-Bit-MPCs deutlich unter 15 % CPU bei 128er-Blöcken. Nur der aktive Modus rechnet. Beim Wechsel läuft der alte Modus höchstens noch die Überblendung und seine Fahne zu Ende.
- **Teure Modi:** Space und Wash Out teilen sich einen schlanken Hall (wenige Allpass- und Kammfilter, keine Faltung). Tape Stop und Roll brauchen einen Audiopuffer von etwa 2 s, der beim Laden angelegt wird, nie im Audio-Thread.
- **Tempo-Sync:** Dub Echo, Gate und Roll lesen Tempo und Taktposition aus `ctx.transport` des Hosts. Roll startet auf der nächsten Zählzeit.
- **Feste Rahmenbedingungen:** 44,1 kHz, Blockgrößen von 32 bis 512 Frames, kein MIDI-Eingang für Effekte. Gesteuert wird nur über Parameter, Q-Links und Automation.
- **Parameter:** Die Zahl der Parameter steht beim Laden fest. Die vier Parameter aus dem Bedienkonzept bleiben in allen Modi gleich, nur ihre Bedeutung wechselt.
- **Testen:** Jeder Modus wird am Mac mit dem Host-Simulator des SDK gerendert und gemessen (Lautstärke, CPU) und erst dann auf der Live II gespielt.
- **Risiko:** Ein Plugin läuft ohne Sandbox im MPC-Prozess. Ein Absturz kann die MPC neu starten, deshalb gibt es keine Allokation, Sperre oder Dateizugriffe im Audio-Thread.

## Offene Fragen & nächste Schritte

Offene Fragen:

- Bleibt es bei elf Modi, oder fallen welche weg, die sich zu ähnlich anfühlen (z. B. Space und Wash Out)?
- Soll Character pro Modus gespeichert werden, damit jeder Modus beim Wechsel seine eigene Einstellung behält?
- Soll es zusätzlich eine Version für die MPC Sample geben? Dort läuft das Plugin als Knob FX mit 6 Parametern, das passt zu einem One-Knob-Effekt.
- Wie heißt das Plugin auf dem Gerät (Hersteller- und Plugin-Name im Ordnernamen)?

Nächste Schritte:

- [ ] SDK einrichten und die Effekt-Vorlage als Projekt „DJ Effects“ anlegen
- [ ] Gerüst bauen: Makro mit Totzone und Glättung, Modus-Umschaltung mit Überblendung, Q-Links und Touchscreen-Seite
- [ ] Modus 1 DJ Filter fertigstellen und auf der Live II testen
- [ ] Weitere Modi nach CPU-Kosten: erst die niedrigen, dann Barber Pole und Tape Stop, zuletzt Space und Wash Out
- [ ] CPU jedes Modus auf der Live II messen und unter 15 % halten
