# Boom 808 – Concept Note

Stand: 29.11.2026 · Bildschirm-Entwurf: [ui-mockup.html](ui-mockup.html), online: https://claude.ai/artifact/S1GYUZ4yTKUiYamo1Mcp5G

## Ziel & Idee

Boom 808 ist ein Instrument-Plugin für die MPC: ein monophoner Synthesizer für moderne 808-Bässe, wie man sie aus Trap, Drill und aktuellem Hip-Hop kennt. Man spielt ihn über Pads oder Keyboard, jede Note hat sofort die richtige Tonhöhe, und überlappende Noten gleiten ineinander (Slides).

Mit Samples ist das auf der MPC mühsam. Ein 808-Sample muss gestimmt, geschnitten und für Slides per Pitch-Automation gebogen werden, und je tiefer man es transponiert, desto länger und dumpfer wird es. Ein Synth hat diese Probleme nicht: Länge, Punch, Verzerrung und Slide sind Regler und bleiben in jeder Tonlage gleich.

Wie bei DJ Effects gilt: wenige Regler, die sofort gut klingen. Ein **Type** wählt einen fertig abgestimmten Sound, acht Regler formen ihn nach. Die Oberfläche ist englisch, und auf dem Bildschirm stehen nur Namen und Werte, keine Erklärtexte.

## Klangaufbau

Ein fester Signalweg, keine Modulationsmatrix:

```
Oszillator ─► Pitch-Envelope ─► Drive (2× Oversampling) ─► Tone (Lowpass) ─► Amp-Envelope ─► Duck ─► Limiter ─► Out
   ▲                                     │
 Click                       Sub-Pfad (sauberer Sinus, parallel)
```

1. **Oszillator:** Sinus als Grundton. Je nach Type kommen eine zweite Harmonische und ein zweiter Oszillator (Dreieck, Rechteck oder Sägezahn, bei Reese verstimmt) dazu.
2. **Pitch-Envelope (Punch):** Beim Anschlag startet die Tonhöhe bis zu 2 Oktaven höher und fällt in 10–80 ms auf den Grundton. Das ist der „Kick“ der 808.
3. **Click:** Ein kurzer Transient (1–5 ms, gefiltertes Rauschen plus Sinus-Puls), damit der Anschlag auch im vollen Mix durchkommt.
4. **Drive:** Sättigung von warm bis zerstört. Die Kurve hängt vom Type ab (Tube, Tape, Fuzz, Hard Clip, Wavefolder, Bitcrush).
5. **Sub-Pfad:** Ein sauberer Sinus läuft parallel zum verzerrten Signal, damit der Grundton bei viel Drive nicht verloren geht. Das ist der wichtigste Trick moderner 808s: verzerrt hörbar auf kleinen Lautsprechern, sauber und tief auf der Anlage.
6. **Tone:** Lowpass nach dem Drive, zähmt die Obertöne.
7. **Amp-Envelope:** Kurzer Anstieg ohne Knacksen (1 ms), dann ein Decay, solange die Note gehalten wird, und ein Release nach dem Loslassen.
8. **Duck:** Eingebauter Sidechain-Effekt, der die 808 für die Kick kurz absenkt (siehe unten).
9. **Limiter:** Sanfter Limiter am Ausgang. Ein 808 mit viel Drive soll den Track nicht übersteuern.

## Spielweise

- **Monophon, letzte Note gewinnt.** Eine 808 spielt immer nur einen Ton. Lässt man die neue Note los, kehrt der Ton zur noch gehaltenen Note zurück (wie bei einem Mono-Synth).
- **Slide (Legato-Glide):** Überlappt eine Note die vorige, gleitet die Tonhöhe in der Glide-Zeit hinüber, ohne neuen Anschlag. Einzelne Noten werden normal angeschlagen. So entstehen die typischen 808-Slides direkt aus der Sequenz, ohne Automation.
- **Glide-Kurve:** Der Slide verläuft in Halbtönen gleichmäßig (exponentiell in Hz), so wie man Slides von Hand biegen würde.
- **Phasen-Reset:** Bei jedem neuen Anschlag startet der Sinus bei null. Jede Note hat dadurch denselben Punch. Bei Slides läuft die Phase weiter, das verhindert Knackser.
- **Pitch Bend:** ±12 Halbtöne (einstellbar) für manuelle Dives und Rises.
- **Velocity:** steuert die Lautstärke und, je nach Einstellung, zusätzlich den Drive.

## Die 12 Types

Ein Type ist ein fertig abgestimmter Sound. Er legt zwei Dinge fest:

- **Charakter** (fest, nur über den Type erreichbar): Oszillator-Mischung, Drive-Kurve, Form der Pitch-Envelope, Klang des Clicks.
- **Startwerte der Regler:** Ein Type-Wechsel setzt Drive, Tone, Punch, Click, Decay, Glide und Sub auf die Werte aus der Tabelle. Danach kann man frei weiterdrehen. Tune, Volume und die übrigen Einstellungen auf den Seiten MORE und DUCK bleiben beim Wechsel stehen.

Die Reihenfolge geht von sauber nach dreckig, damit der Q-Link beim Durchdrehen eine sinnvolle Richtung hat.

| # | Type | Charakter | Drive-Kurve | Drive | Tone | Punch | Click | Decay | Glide | Sub |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | Clean | Reiner Sinus, rund und tief | Sehr weich | 0 % | 2.0 kHz | 25 % | 5 % | Hold | 80 ms | 60 % |
| 2 | Deep | Sinus mit etwas Dreieck, langer Körper | Tape, weich | 15 % | 1.5 kHz | 30 % | 10 % | Hold | 120 ms | 70 % |
| 3 | Reese | Zwei leicht verstimmte Oszillatoren, schwebend | Tape | 25 % | 2.5 kHz | 20 % | 10 % | Hold | 120 ms | 60 % |
| 4 | Punch | Schneller, starker Pitch-Sweep | Tube | 30 % | 4.0 kHz | 70 % | 30 % | 0.8 s | 60 ms | 50 % |
| 5 | Knock | Harter Click, mittige Obertöne | Tube, asymmetrisch | 45 % | 5.0 kHz | 55 % | 60 % | 0.5 s | 40 ms | 40 % |
| 6 | Pluck | Kurz und tight, für schnelle Lines | Tape | 20 % | 5.0 kHz | 60 % | 40 % | 0.25 s | 30 ms | 40 % |
| 7 | Dirty | Sinus + 2. Harmonische, die Trap-Standard-808 | Tape, kräftig | 35 % | 4.0 kHz | 40 % | 20 % | Hold | 80 ms | 50 % |
| 8 | Square | Hohler Klang aus ungeraden Obertönen | Tube | 30 % | 3.0 kHz | 35 % | 15 % | Hold | 80 ms | 50 % |
| 9 | Drill | Heller Click, deutlicher Sweep, lange Slides | Hard Clip | 55 % | 8.0 kHz | 50 % | 45 % | Hold | 150 ms | 45 % |
| 10 | Fuzz | Dichte, raue Obertöne | Fuzz (stark asymmetrisch) | 70 % | 6.0 kHz | 40 % | 20 % | Hold | 80 ms | 55 % |
| 11 | Growl | Knurrend, fast schon Lead | Wavefolder | 60 % | 3.0 kHz | 35 % | 15 % | Hold | 90 ms | 50 % |
| 12 | Crushed | Lo-Fi, grob gerastert | Bitcrush | 50 % | 7.0 kHz | 40 % | 25 % | Hold | 70 ms | 50 % |

Neu gegenüber dem ersten Entwurf sind Reese, Pluck, Square und Crushed. Weitere Kandidaten für die Types 13–16 (ein Raster aus 4 × 4 Kacheln passt noch auf den Bildschirm):

- **Tape:** leiernd, mit Wow & Flutter, Lo-Fi
- **Saw:** Sägezahn-808, sehr hell, für Rage-Beats
- **Sub:** fast reiner Sinus eine Oktave tiefer, für Clubanlagen
- **Hollow:** Bandpass statt Lowpass, nasal und mittig, setzt sich in vollen Mixen durch

Default beim Laden: **Dirty**.

## Decay: Vorschlag

Der Decay-Regler reicht von 0,1 s bis 10 s. Am rechten Anschlag steht **Hold**: Dort klingt die Note, solange sie gehalten wird, und erst der Release beendet sie.

- **Hold ist der Standard** für alle Types, die als lange Bässe gedacht sind (Clean, Deep, Reese, Dirty, Square, Drill, Fuzz, Growl, Crushed). Bei modernen 808s kommt die Länge aus der Sequenz. Mit Hold sieht man die Notenlänge im Grid und hört sie auch so.
- **Feste Ausklingzeiten** gibt es bei den perkussiven Types: Punch 0,8 s, Knock 0,5 s, Pluck 0,25 s. Dort soll die 808 wie eine Kick ausklingen, auch wenn die Note länger gehalten wird.

Weil ein Type-Wechsel die Reglerwerte lädt, bekommt jeder Type automatisch den passenden Decay.

## Duck (Sidechain)

Eine 808 und eine Kick liegen im selben Frequenzbereich. Ohne Ducking verschmieren sie. Boom 808 senkt seine eigene Lautstärke kurz ab, wenn die Kick kommt.

Ein Instrument-Plugin hört auf der MPC keine anderen Spuren: Es hat keinen Audio-Eingang für die Kick, und es bekommt nur die MIDI-Noten seiner eigenen Spur. Deshalb gibt es zwei Quellen:

| Source | Auslöser | Wann sinnvoll |
| --- | --- | --- |
| Off | Kein Ducking | Default |
| Beat | Jede Viertelnote, über die Transport-Position der MPC | Four-to-the-floor oder schnell ohne Setup. Läuft nur, wenn die MPC spielt |
| Note | Eine bestimmte MIDI-Note auf der 808-Spur (Default C0). Sie spielt keinen Ton, sie duckt nur | Trap und Drill mit freien Kick-Mustern: Man kopiert die Kick-Noten auf die 808-Spur und legt sie auf C0 |

Seite **DUCK**:

| Parameter | Bereich | Zweck |
| --- | --- | --- |
| Source | Off / Beat / Note | Auslöser |
| Depth | 0 … 100 % | Wie tief abgesenkt wird (100 % = stumm) |
| Time | 20 … 500 ms | Wie lange es dauert, bis die 808 wieder voll da ist |
| Note | C-2 … G8 | Auslöse-Note, nur sichtbar bei Source = Note |

Die Absenkung setzt in 2 ms ein und kehrt mit einer weichen Kurve zurück. Das Ducking wirkt vor dem Limiter, damit es den Pegel nicht unvorhersehbar macht.

## Bedienkonzept

Gespielt wird über MIDI (Pads, Keyboard, Sequenz). Die Regler sind in Vierergruppen sortiert, passend zu den Q-Links der MPC (`"qlinkGroups": "rows"`). Alle Texte auf dem Bildschirm sind englisch: Type-Name, Reglernamen, Werte, kurze Reihen-Labels, keine Beschreibungen.

**Seite BOOM (Hauptseite):**

| Parameter | Bereich | Q-Link-Gruppe | Zweck |
| --- | --- | --- | --- |
| Type | 12 Types | Überschrift | Großer Type-Name, ein Tipp öffnet ein Raster aus 4 × 3 Kacheln |
| Drive | 0 … 100 % | SOUND · 1 | Sättigung, 0 % = sauber |
| Tone | 200 Hz … 12 kHz | SOUND · 2 | Helligkeit nach dem Drive |
| Punch | 0 … 100 % | SOUND · 3 | Stärke und Länge des Pitch-Sweeps |
| Click | 0 … 100 % | SOUND · 4 | Lautstärke des Anschlag-Transienten |
| Decay | 0,1 s … 10 s, Hold | PLAY · 1 | Ausklang der gehaltenen Note |
| Glide | 0 … 500 ms | PLAY · 2 | Slide-Zeit; 0 = kein Slide |
| Tune | −12 … +12 Halbtöne | PLAY · 3 | Stimmung in Halbtönen (bipolar) |
| Volume | −24 … +6 dB | PLAY · 4 | Ausgangspegel vor dem Limiter |

**Seite MORE:**

| Parameter | Bereich | Q-Link-Gruppe | Zweck |
| --- | --- | --- | --- |
| Glide Mode | Legato / Always / Off | SLIDE · 1 | Legato = nur überlappende Noten sliden; Always = jede Note gleitet von der vorigen |
| Glide Sync | Off / 1/64 … 1/4 | SLIDE · 2 | Glide-Zeit als Notenwert im Tempo der MPC |
| Bend Range | 1 … 24 Halbtöne | SLIDE · 3 | Bereich des Pitch-Bend-Rads |
| Release | 5 ms … 2 s | SLIDE · 4 | Ausklang nach dem Loslassen |
| Octave | −2 … +2 | VOICE · 1 | Oktavlage für Pads, die ab C1 spielen |
| Velocity | 0 … 100 % | VOICE · 2 | Wie stark die Anschlagsstärke Lautstärke und Drive beeinflusst |
| Sub | 0 … 100 % | VOICE · 3 | Anteil des sauberen Sub-Pfads unter dem verzerrten Signal |

**Seite DUCK:** siehe oben, eine Reihe DUCK mit Source, Depth, Time, Note.

Regeln:

- **Weiche Regler:** Alle Regler werden geglättet, ein Type-Wechsel blendet Charakter und Reglerwerte in etwa 30 ms über. Eine klingende Note knackt dabei nicht.
- **Keine Erklärtexte:** Beschreibungen der Types und Parameter gehören in die README, nicht auf den Bildschirm.

## Technik & Grenzen

Das Plugin entsteht mit dem [MPC Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) als Instrument (`kind: "instrument"`, VST 2.4, C++, 0 Eingänge, 2 Ausgänge). Es braucht mindestens MPC OS 3.10.1.

- **CPU-Budget:** Eine Stimme mit zwei Oszillatoren, Waveshaper bei 2× Oversampling, einem Filter, Duck und Limiter. Das liegt weit unter dem Budget des SDK (deutlich unter 15 % bei 128er-Blöcken auf 32-Bit-MPCs). Oversampling ist Pflicht, sonst klingt der Drive in hohen Lagen nach Aliasing.
- **MIDI:** Note On/Off, Pitch Bend und Velocity kommen sample-genau mit Offset im Block (`processEvents`). Notenwechsel, Slides und Duck-Auslöser werden auf den genauen Sample-Zeitpunkt gelegt. Die Duck-Note wird aus dem Notenstapel herausgehalten.
- **Tempo:** Glide Sync und Duck Beat lesen Tempo und Taktposition aus `ctx.transport`.
- **Type-Wechsel:** Das Plugin schreibt die neuen Reglerwerte selbst in seine Parameter, damit Bildschirm, Q-Links und Automation sie sehen. Das muss auf der MPC geprüft werden (siehe offene Fragen).
- **Tieftonbereich:** Der Grundton liegt zwischen etwa 25 und 80 Hz. Ein DC-Filter (Hochpass bei ca. 10 Hz) nach dem Drive entfernt den Gleichanteil asymmetrischer Kurven.
- **MPC Sample:** Dort laufen nur Effekte als Knob FX. Boom 808 läuft also nicht auf der MPC Sample.
- **Bildschirm:** Die MPC-Skins können ein Kachel-Raster für den Type, Bildstreifen, die dem Type folgen (Name, Wellenbild), Knöpfe und Fader aus Bildstreifen sowie Regler, die nur bei Source = Note sichtbar sind. Eine live mitlaufende Wellenform oder eine Duck-Anzeige können sie nicht.
- **Testen:** Jeder Type wird am Mac mit dem Host-Simulator gerendert. Gemessen werden Pegel, Grundton-Anteil, Aliasing und CPU. Die WAVs landen zum Anhören in `build/tests/`. Danach wird auf der MPC gespielt.
- **Risiko:** Das Plugin läuft ohne Sandbox im MPC-Prozess. Keine Allokation, Sperre oder Dateizugriffe im Audio-Thread.

## Offene Fragen & nächste Schritte

Offene Fragen:

- Übernimmt die MPC Parameterwerte, die das Plugin beim Type-Wechsel selbst setzt, auf Bildschirm und Q-Links? Falls nicht, laden die Types ihre Werte als Presets (`presets.md` im SDK).
- Reicht Duck Beat nur auf Viertelnoten, oder braucht es eine Auswahl (1/4, 1/8, 1/2)?
- Welche der Kandidaten Tape, Saw, Sub und Hollow sollen als Types 13–16 dazukommen?

Nächste Schritte:

- [ ] Instrument-Vorlage des SDK als Projekt „Boom 808“ anlegen (`new_plugin.py --kind instrument`)
- [ ] Gerüst bauen: Mono-Stimme mit Notenstapel, Legato-Glide, Pitch- und Amp-Envelope, Phasen-Reset
- [ ] Type Dirty fertigstellen (Drive mit Oversampling, Sub-Pfad, Tone, Limiter) und auf der MPC spielen
- [ ] Type-Wechsel mit Reglerwerten auf der MPC prüfen
- [ ] Duck mit Beat und Note bauen
- [ ] Übrige elf Types abstimmen
- [ ] Touchscreen-Skin nach dem Entwurf bauen
- [ ] CPU und Pegel jedes Types messen, Testrenderings mit Slides in `tests/`
