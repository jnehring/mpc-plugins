# Echo Line – Concept Note

Stand: 29.11.2026 · Online-Fassung: https://claude.ai/artifact/F7tPJJoMP4Hi9XJsgx1rm2

## Ziel & Idee

Echo Line ist ein Delay für die MPC, bei dem die Zeit eine durchgehende Linie ist: von 1 ms bis 10 s, stufenlos, auf einer logarithmischen Skala. Die tempo-synchronen Notenwerte (1/16, 1/8, 1/4 …) sind auf dieser Linie nur markiert. Man kann frei dazwischen fahren oder auf die Marken einrasten.

Die meisten Delays trennen „Sync“ und „ms“ in zwei Welten. Echo Line macht daraus eine Linie. So wird das Drehen an der Zeit selbst zum Instrument: Mit Tape oder BBD gibt das Pitch-Sweeps, Dub-Sirenen und Flanger-Fahrten (unter 20 ms), mit Digital bleibt die Tonhöhe stehen.

Sechs Maschinen geben dem Delay seinen Klang: **Digital**, **Tape**, **BBD** (Bucket Brigade), **Lo-Fi**, **Reverse** und **Shimmer**. Jede Maschine hat vier eigene Farb-Regler, zum Beispiel Wobble, Saturation und Age bei Tape.

Zwei Routings decken beide Arten ab, ein Delay zu benutzen: **Insert** (Dry/Wet-Mix) und **Send** (Dry bleibt voll, ein Send-Regler schickt Signal ins Delay). Send funktioniert auf einer einzelnen Spur, ohne Return-Track der MPC. Das ist der Kern für Dub-Throws: Send kurz aufreißen, wieder zu, die Echos laufen weiter.

## Routing

Ein Parameter **Routing** schaltet zwischen zwei Arten, das Delay in die Spur zu hängen. Beide laufen als Insert-Effekt auf einer einzelnen Spur.

| Routing | Dry-Signal | Der Mix-Regler heißt | Was er tut | Typischer Einsatz |
| --- | --- | --- | --- | --- |
| Insert (Dry/Wet) | sinkt, wenn Wet steigt | Mix | Gleichmäßige Überblendung (Equal Power) von 0 % Dry bis 100 % Wet | Delay als Klangteil eines Sounds, Slapback, Chorus/Flanger-Bereich, 100 % Wet auf einer Return-Spur |
| Send (Send/Return) | bleibt immer bei 100 % | Send | Wie viel Signal ins Delay geht (−inf … +6 dB). Der Ausgang des Delays wird zum Dry addiert | Dub-Throws: Send kurz hoch, wieder zu, die Echos laufen aus |

Regeln für beide Routings:

- **Return** regelt den Pegel der Echos (−inf … +6 dB, Standard 0 dB), unabhängig von Mix oder Send. Auf der Seite LOOP heißt derselbe Regler Level.
- **Ausklingen:** Wer Send oder Mix zudreht, schließt nur den Eingang des Delays. Was schon im Delay ist, klingt mit dem eingestellten Feedback aus.
- **Throw-Taste:** Eine momentane Touch-Taste **Throw** öffnet den Send auf 100 %, solange sie gedrückt ist. Beispiel: Throw halten, kurz ins Mikro schreien, loslassen. Nur der Schrei läuft im Delay weiter. Im Freeze nimmt Throw zusätzlich auf (Overdub). Pads gehen dafür nicht, weil Effekte kein MIDI bekommen.
- **Freeze:** Schließt den Eingang und setzt Feedback auf 100 %. Das Plugin stellt dazu den Feedback-Parameter selbst um, man sieht es am Regler. Dreht man Feedback im Freeze herunter, verklingt der Loop langsam. Schaltet man Freeze aus, kehrt der vorherige Feedback-Wert zurück. Low Cut und Damping wirken im Freeze nur auf die Ausgabe, nicht in der Schleife, sonst würde der Loop mit jeder Runde dünner.
- **Ducking:** Ein Regler **Duck** senkt die Echos, solange am Eingang Signal anliegt, und lässt sie in den Pausen aufgehen. Das hält Vocals und Leads verständlich.

## Die Zeitlinie

Der Parameter **Time** läuft von 1 ms bis 10 s auf einer abschnittsweise logarithmischen Skala. Der musikalische Bereich von 50 ms bis 4 s bekommt 68 % des Regelwegs, eine Verdopplung der Zeit ist dort etwa 11 % breit. Die Ränder sind gestaucht: 1 … 10 ms (Comb/Flanger) bekommt 8 %, 10 … 50 ms 12 % und 4 … 10 s 12 %. Innerhalb jedes Abschnitts bleibt die Skala logarithmisch. Der Q-Link wird dadurch im wichtigen Bereich feiner.

Stützpunkte (Zeit → Position): 1 ms → 0 %, 10 ms → 8 %, 50 ms → 20 %, 4 s → 88 %, 10 s → 100 %. Dazwischen logarithmisch.

### Die Bereiche auf der Linie

| Bereich | Zeit | Was man hört |
| --- | --- | --- |
| Comb / Flanger | 1 … 15 ms | Kein Echo, sondern Klangfarbe. Mit Feedback ein Kammfilter, mit Wobble ein Flanger |
| Doubler / Chorus | 15 … 50 ms | Verdopplung, Breite |
| Slapback | 50 … 150 ms | Der Rockabilly- und Dub-Slap |
| Rhythmisch | 150 ms … 2 s | Die Notenwerte von 1/16 bis 1/1 |
| Lang | 2 … 10 s | Phrasen-Loops, Frippertronics, Ambient |

Die Bereichsnamen stehen klein unter der Linie, damit man sich auf dem Touchscreen orientiert.

### Sync-Marken

Die Notenwerte 1/64 bis 4/1 sind immer alle auf der Linie markiert: gerade, punktiert (D) und triolisch (T), berechnet aus dem aktuellen Tempo der MPC. Ändert sich das Tempo, wandern die Marken mit. Gerade Notenwerte sind lange Striche mit Beschriftung, punktierte und triolische kurze Striche mit einem kleinen D oder T. Marken außerhalb von 1 ms … 10 s fallen weg.

Bei 120 BPM liegen die Marken so:

| Notenwert | Zeit bei 120 BPM | Position auf der Linie |
| --- | --- | --- |
| 1/64 | 31 ms| 17 % |
| 1/32 | 63 ms| 23 % |
| 1/16 | 125 ms| 34 % |
| 1/8 | 250 ms| 45 % |
| 1/4 | 500 ms| 56 % |
| 1/2 | 1 s| 66 % |
| 1/1 | 2 s| 77 % |
| 2/1 | 4 s| 88 % |
| 4/1 | 8 s| 97 % |

### Raster

Der Parameter **Grid** hat zwei Stellungen: **Free** (stufenlos) und **Sync** (Time rastet auf die nächste Marke ein, ob gerade, punktiert oder triolisch).

Regeln für das Raster:

- **Gleicher Regelweg:** Auch mit Sync bleibt der Regler auf derselben Skala. Er springt nur zur jeweils nächsten Marke, mit etwas Hysterese, damit die Marke an der Grenze nicht flattert.
- **Tempo folgen:** Eingerastet folgt die Zeit dem Tempo. Bei Tape und BBD gibt ein Tempowechsel deshalb einen kurzen Pitch-Bend, wie bei einem echten Gerät.
- **Umschalten ohne Sprung:** Wechselt man von Sync auf Free, bleibt die Zeit, wo sie war. Wechselt man auf Sync, geht sie zur nächsten Marke.
- **Kein Tempo:** Liefert die MPC kein gültiges Tempo, gilt 120 BPM.
- **Tap:** Eine Touch-Taste **Tap** setzt Time auf den Abstand der Taps (Mittel der letzten bis zu vier Abstände, nach 2 s Pause beginnt es neu). Tap schaltet Grid auf Free, sonst würde das Raster den getappten Wert gleich wieder verschieben.

### Anzeige

Auf der Linie steht ein Strich für die aktuelle Zeit. Darunter steht der Wert: `250 ms · 1/8`, wenn er auf einer Marke liegt, sonst `263 ms` und klein die nächste Marke, zum Beispiel `1/8 +5 %`. Unter 100 ms zeigt die Anzeige eine Nachkommastelle (`12.5 ms`), ab 1 s Sekunden (`3.20 s`).

## Die Maschinen

Der Parameter **Machine** wählt eine von sechs Delay-Maschinen. Der größte Unterschied liegt darin, was passiert, wenn man an Time dreht: Bei Digital, Reverse und Shimmer bleibt die Tonhöhe stehen, bei Tape, BBD und Lo-Fi ändert sie sich mit.

| # | Maschine | Vorbild | Klang | Wenn Time sich ändert | CPU |
| --- | --- | --- | --- | --- | --- |
| 1 | Digital | Moderne Studio-Delays | Sauber, volle Bandbreite | Tonhöhe bleibt. Zwei Leseköpfe blenden von der alten zur neuen Zeit über | niedrig |
| 2 | Tape | Bandecho mit Tonkopf und Motor | Warm, gesättigt, leiert | Bandgeschwindigkeit ändert sich, die Echos gleiten in der Tonhöhe. Der Motor hat Trägheit | mittel |
| 3 | BBD | Analoge Eimerketten-Delays | Dunkel, weich, mit Chorus | Der Takt der Eimerkette ändert sich, Tonhöhe gleitet. Längere Zeit = dunkler und körniger | mittel |
| 4 | Lo-Fi | Frühe 12-Bit-Rack-Delays und Sampler | Rau, aliasing, crunchig | Wie ein veränderter Abtasttakt: Tonhöhe gleitet, Aliasing wandert mit | niedrig |
| 5 | Reverse | Rückwärts-Modus klassischer Digital-Delays | Echos laufen rückwärts und schwellen an | Tonhöhe bleibt. Time ist die Länge der rückwärts gespielten Stücke | niedrig |
| 6 | Shimmer | Shimmer-Hall und Pitch-Delays | Jedes Echo ein Intervall höher als das vorige, flächig | Tonhöhe bleibt. Ein Pitch-Shifter in der Schleife verschiebt jede Wiederholung weiter | hoch |

### Vier Farb-Regler je Maschine

Jede Maschine hat vier Regler **Color 1 … 4**. Name und Bedeutung wechseln mit der Maschine (wie Character bei DJ Effects).

**Jede Maschine merkt sich ihre Color-Werte.** Das Plugin speichert für alle sechs Maschinen je vier Werte in seinem Zustand, der mit dem Projekt gespeichert wird. Das sind keine eigenen Parameter. Beim Maschinenwechsel schreibt es die gemerkten Werte in Color 1–4 und meldet das der MPC, so dass Q-Links und Bildschirm sofort die neuen Werte zeigen. Das ist derselbe Weg wie beim Tempo-Parameter für die Sync-Marken. Dreht man an Color 1–4, landet der Wert im Speicher der aktiven Maschine.

Automation bleibt einfach: Ein automatisierter Color-Wert gilt immer und wird in den Speicher der gerade aktiven Maschine übernommen. Jede Maschine hat eigene Standardwerte, mit denen sie sofort gut klingt.

| Maschine | Color 1 | Color 2 | Color 3 | Color 4 |
| --- | --- | --- | --- | --- |
| Digital | **Mod**: leichte Tonhöhen-Modulation der Echos (Chorus, 0 … 3 ms Tiefe) | **Diffuse**: Echos verwischen über Allpass-Filter zu einer hallähnlichen Fahne | **Drive**: weiche Sättigung in der Schleife | **Fade**: Überblendzeit bei Zeitänderung, 5 ms … 1 s |
| Tape | **Wobble**: Wow (langsames Leiern, ca. 0,5 Hz) und Flutter (schnell, ca. 6 Hz) mit zufälliger Drift | **Saturation**: Band-Kompression und Klirr, Tiefen-Buckel um 100 Hz | **Age**: Höhenverlust, Rauschen, gelegentliche Dropouts | **Motor**: Trägheit der Geschwindigkeit, 0 = folgt sofort, 100 = schweres Schwungrad (ca. 1,5 s) |
| BBD | **Chorus**: Modulation des Eimerketten-Takts (Dreieck, ca. 0,3 … 3 Hz) | **Drive**: Vorverstärker und Kompander, pumpt bei hohem Wert | **Age**: Takt-Rauschen und -Pfeifen, mehr Aliasing, weniger Bandbreite | **Glide**: wie schnell der Takt der neuen Zeit folgt |
| Lo-Fi | **Bits**: Bittiefe 16 → 4 | **Rate**: Abtastrate 44,1 → 4 kHz | **Warble**: zufälliges Driften der Tonhöhe | **Glide**: wie schnell die Zeit der neuen Einstellung folgt |
| Reverse | **Mod**: leichte Tonhöhen-Modulation | **Swell**: Hüllkurve jedes Rückwärts-Stücks, von hart bis weich anschwellend | **Forward**: Anteil normaler Echos dazu, 0 % = nur rückwärts | **Fade**: Überblendzeit bei Zeitänderung |
| Shimmer | **Interval**: −12, −5, +5, +7, +12, +19, +24 Halbtöne, rastet ein | **Amount**: wie viel der Rückkopplung verschoben wird, der Rest bleibt auf Originalhöhe | **Diffuse**: verwischt die Echos zu einer Fläche | **Fade**: Überblendzeit bei Zeitänderung |

### Gemeinsam für alle Maschinen

- **Filter in der Schleife:** **Low Cut** (20 Hz … 1 kHz) und **Damping** (20 kHz … 500 Hz) sitzen in der Rückkopplung. Jedes Echo wird dünner bzw. dunkler. Die Maschine färbt zusätzlich (BBD und Tape sind von sich aus dunkler).
- **Feedback bis 110 %:** Über 100 % schaukelt sich das Delay auf. Die Sättigung der Maschine fängt das ab (bei Digital eine weiche Begrenzung), so dass es singt und nicht explodiert.
- **Maschinenwechsel:** Der Puffer bleibt erhalten, übergeblendet wird in 50 ms. Laufende Echos klingen mit der neuen Farbe weiter.
- **BBD-Bandbreite:** Wie bei echten Eimerketten sinkt die Bandbreite mit der Zeit, etwa 12 kHz bei 20 ms, 4 kHz bei 300 ms, 1,5 kHz ab 2 s. Age verstärkt das.

## Loop

Die Seite LOOP macht aus dem Delay einen kleinen Looper: Ein kurzes Stück wird eingefangen, endlos wiederholt und live weiterbearbeitet. Time ist dabei die Loop-Länge.

### Workflow: einen Schrei einfrieren

1. **Stumm vorbereiten:** Routing auf Send, Send ganz zu (−inf). Das Dry-Signal läuft voll durch, das Delay hört nichts und ist nicht hörbar.
2. **Länge wählen:** Grid auf Sync, Time auf 1/16 (bei 120 BPM 125 ms). Dann die Seite LOOP öffnen.
3. **Scharf schalten:** Capture antippen. Die Taste blinkt, der Status zeigt ARMED.
4. **Schreien:** Sobald der Eingang laut wird, nimmt Echo Line genau eine 1/16 auf, unabhängig von Send. Status REC.
5. **Endlos:** Danach schaltet Freeze von selbst ein. Der Eingang ist zu, Feedback steht auf 100 %. Die Wiedergabe beginnt auf der nächsten 1/16 im Takt, der Schrei läuft endlos im Raster. Status LOOP.
6. **Bearbeiten:** Pitch, Voices, Speed, Length und Position auf der Seite LOOP drehen, alles live. Machine und Color färben weiter, zum Beispiel leiert der Loop mit Tape und Wobble.
7. **Lautstärke und Länge:** Level regelt die Lautstärke des Loops. Feedback unter 100 % lässt ihn langsam verklingen.
8. **Weiter oder Schluss:** Throw halten legt einen zweiten Schrei darüber. Capture erneut antippen ersetzt den Loop. Freeze ausschalten gibt den alten Feedback-Wert zurück, der Loop klingt aus.

### Die Bedienelemente

| Element | Was es tut |
| --- | --- |
| Capture (Taste) | Antippen schaltet die Aufnahme scharf. Sobald der Eingang die Schwelle (ca. −30 dBFS) überschreitet oder schon darüber liegt, nimmt Echo Line genau eine Loop-Länge auf, unabhängig von Send, und schaltet dann Freeze ein. Die Wiedergabe startet auf der nächsten Rasterstelle. Nochmal antippen ersetzt den Loop |
| Freeze (Taste) | Eingang zu, Feedback auf 100 %. Aus: alter Feedback-Wert zurück |
| Throw (Taste) | Im Freeze: nimmt zusätzlich auf, solange gedrückt (Overdub) |
| Feedback | Derselbe Regler wie auf ECHO. Im Freeze: 100 % = endlos, darunter verklingt der Loop |
| Level | Lautstärke des Loops, derselbe Parameter wie Return |
| Length | Fenster im Loop: 1/1, 1/2, 1/4, 1/8, 1/16, 1/32 der Loop-Länge. Kürzer gibt Stutter. Nur im Freeze |
| Position | Wo das Fenster im Loop liegt, 0 … 100 %. Nur im Freeze |
| Pitch | −24 … +24 Halbtöne, die Länge bleibt gleich |
| Speed | Bandgeschwindigkeit −2 … +2, rastet bei ±1/2, ±1, ±2. 1/2 = eine Oktave tiefer und doppelt so lang, negativ = rückwärts |
| Voices | Zusätzliche Stimmen: Off, Oct (+12), 5th (+7), Major (+4 +7), Minor (+3 +7), Sus (+5 +7), Oct+5 (+7 +12) |
| Voice Mix | Anteil der zusätzlichen Stimmen, 0 … 100 % |
| FX Pos | Out: Pitch, Speed und Voices wirken auf die Ausgabe, jedes Echo gleich. Loop: Sie wirken in der Rückkopplung und sammeln sich mit jeder Runde, aus +3 wird ein steigendes Arpeggio |

Pitch, Speed, Voices und FX Pos wirken auch im normalen Delay ohne Freeze. Später denkbar: Shuffle (Loop in Stücke schneiden und neu ordnen), Smear (körnige Fläche), Gate-Muster, Degrade pro Runde.

### Die Seite LOOP

- **Oben:** der Status groß (EMPTY, ARMED, REC, LOOP, OVERDUB), daneben Capture, Freeze und Throw. Den Status zeigt ein Bildstreifen am nur lesbaren Parameter Loop State (#28), den das Plugin setzt. Eine echte Wellenform und ein laufender Abspielkopf gehen im Skin nicht, die Loop-Leiste zeigt nur Fenster und Position.
- **Mitte:** die Loop-Leiste mit Loop-Länge (z. B. `1/16 · 125 ms`), dem Fenster aus Length und Position als Fader.
- **Unten:** Pitch, Speed, Voices, Voice Mix, Feedback, Level und der Schalter Out | Loop.
- **Q-Links auf LOOP:** obere Reihe Pitch, Speed, Length, Position, zweite Reihe Voices, Voice Mix, Feedback, Level.

## Parameter

Neunundzwanzig Parameter, ihre Reihenfolge steht für immer fest. Die ersten 16 liegen in dieser Reihenfolge auf den Q-Links im Program Mode und auf der Seite ECHO (vier Reihen zu vier): oben das Spielen, darunter die Farbe, dann Klang und Routing. Die Seiten TONE und LOOP haben eigene Q-Link-Belegungen. Freeze, Throw, Tap und Capture sind Touch-Tasten, Tempo und Loop State sind nur für den Bildschirm da.

| # | Name | Bereich | Standard | Q-Link |
| --- | --- | --- | --- | --- |
| 0 | Time | 1 ms … 10 s, logarithmisch | 1/8 D (375 ms bei 120 BPM) | Reihe 1, Knopf 1 |
| 1 | Feedback | 0 … 110 % | 40 % | Reihe 1, Knopf 2 |
| 2 | Mix / Send | Insert: 0 … 100 % Wet. Send: −inf … +6 dB | 30 % / 0 dB | Reihe 1, Knopf 3 |
| 3 | Machine | Digital, Tape, BBD, Lo-Fi, Reverse, Shimmer | Tape | Reihe 1, Knopf 4 |
| 4 | Color 1 | 0 … 100 % (Mod / Wobble / Chorus / Bits / Mod / Interval) | je Maschine | Reihe 2, Knopf 1 |
| 5 | Color 2 | 0 … 100 % (Diffuse / Saturation / Drive / Rate / Swell / Amount) | je Maschine | Reihe 2, Knopf 2 |
| 6 | Color 3 | 0 … 100 % (Drive / Age / Age / Warble / Forward / Diffuse) | je Maschine | Reihe 2, Knopf 3 |
| 7 | Color 4 | 0 … 100 % (Fade / Motor / Glide / Glide / Fade / Fade) | je Maschine | Reihe 2, Knopf 4 |
| 8 | Grid | Free, Sync | Sync | Reihe 3, Knopf 1 |
| 9 | Low Cut | 20 Hz … 1 kHz | 80 Hz | Reihe 3, Knopf 2 |
| 10 | Damping | 20 kHz … 500 Hz | 6 kHz | Reihe 3, Knopf 3 |
| 11 | Return | −inf … +6 dB | 0 dB | Reihe 3, Knopf 4 |
| 12 | Routing | Insert, Send | Insert | Reihe 4, Knopf 1 |
| 13 | Stereo | Mono, Stereo, Ping-Pong | Stereo | Reihe 4, Knopf 2 |
| 14 | Spread | Stereo: rechte Zeit −50 … +50 % gegen die linke. Ping-Pong: Panorama-Breite 0 … 100 % | 0 % / 100 % | Reihe 4, Knopf 3 |
| 15 | Duck | 0 … 100 % | 0 % | Reihe 4, Knopf 4 |
| 16 | Freeze | Aus, An | Aus | Touch-Taste |
| 17 | Throw | Aus, An, nur solange gedrückt | Aus | Touch-Taste |
| 18 | Tap | Aus, An, nur solange gedrückt | Aus | Touch-Taste |
| 19 | Tempo | 60 … 200 BPM, nur lesbar, vom Plugin gesetzt | – | – (schaltet die Skala der Sync-Marken) |

Neu für die Seite LOOP, angehängt:

| # | Name | Bereich | Standard | Q-Link |
| --- | --- | --- | --- | --- |
| 20 | Capture | Aus, An, Taste | Aus | Touch-Taste |
| 21 | Length | 1/1, 1/2, 1/4, 1/8, 1/16, 1/32 der Loop-Länge | 1/1 | LOOP, Reihe 1, Knopf 3 |
| 22 | Position | 0 … 100 % | 0 % | LOOP, Reihe 1, Knopf 4 |
| 23 | Pitch | −24 … +24 Halbtöne | 0 | LOOP, Reihe 1, Knopf 1 |
| 24 | Speed | −2 … +2, rastet bei ±1/2, ±1, ±2 | 1 | LOOP, Reihe 1, Knopf 2 |
| 25 | Voices | Off, Oct, 5th, Major, Minor, Sus, Oct+5 | Off | LOOP, Reihe 2, Knopf 1 |
| 26 | Voice Mix | 0 … 100 % | 50 % | LOOP, Reihe 2, Knopf 2 |
| 27 | FX Pos | Out, Loop | Out | Touch-Schalter |
| 28 | Loop State | Empty, Armed, Rec, Loop, Overdub; nur lesbar, vom Plugin gesetzt | Empty | – (schaltet die Status-Anzeige und das Blinken von Capture) |

Auf der **MPC Sample** (Knob FX, 6 Regler): Knopf 1–3 Time, Feedback, Mix; mit SHIFT Machine, Grid, Damping.

**Programme** (Vorschläge): Tape Echo 1/8 D, Dub Throw (Send, Tape, Feedback 70 %), Slapback (Tape, 110 ms), BBD Chorus Echo, Digital Ping-Pong 1/4, Lo-Fi Crunch, Flanger Line (BBD, 4 ms, Feedback 80 %), Ambient 4 s (Digital, Diffuse 70 %), Runaway (Tape, Feedback 105 %).

## Touchscreen

Drei Seiten: **ECHO** zum Spielen und **TONE** für Klang und Routing, **LOOP** für eingefangene Loops (siehe Abschnitt Loop). Die Q-Links folgen der Seite. Hauptelement ist die Zeitlinie über die ganze Breite des Bildschirms.

Seite ECHO, von oben nach unten:

1. **Kopfzeile:** links die Maschine in großen Buchstaben als Auswahlfeld, ohne Erklärtext (ein Tipp öffnet sechs große Kacheln, wie bei DJ Effects), rechts ein Schalter Insert | Send und die Tasten Freeze und Throw.
2. **Zeitwert:** groß über der Linie, z. B. `375 ms · 1/8 D`. Daneben die Taste Tap und Grid als Schalter Free | Sync.
3. **Die Zeitlinie:** ein horizontaler Fader von 1 ms bis 10 s, etwa 1200 px breit. Unten die Dekaden (1 ms, 10 ms, 100 ms, 1 s, 10 s) und die Bereichsnamen, oben die Sync-Marken, mittendrin der Strich für die aktuelle Zeit. Ziehen nach links und rechts ändert die Zeit.
4. **Regler-Reihe:** Feedback, Mix (bzw. Send) und die vier Color-Regler mit dem Namen, den sie in der aktuellen Maschine haben.

Seite TONE: Low Cut, Damping, Return, Duck, Stereo, Spread, Routing. Alle Texte auf dem Gerät sind englisch.

Farben: Die Linie und der Zeitstrich in MPC-Rot. Jede Maschine bekommt eine eigene Akzentfarbe für Kopfzeile und Color-Regler (zum Beispiel Digital Cyan, Tape Orange, BBD Violett, Lo-Fi Grün). Texte auf dem Gerät nur mit Latin-1-Zeichen (keine Pfeile), wie bei DJ Effects gelernt.

**Sync-Marken per Filmstreifen:** Die Skala ist ein Filmstreifen mit einem Bild pro BPM von 60 bis 200. Der nur lesbare Parameter Tempo (#19), den das Plugin aus dem Tempo der MPC setzt, wählt das Bild. Der Zeitwert darunter kommt als Wert-Text vom Plugin und passt deshalb immer zum Tempo.

## Technik & Grenzen

Echo Line entsteht wie DJ Effects mit dem [MPC Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) als Effekt (VST 2.4, C++, Stereo rein und raus). Es läuft auf allen MPCs ab MPC OS 3.10.1 und als Knob FX auf der MPC Sample.

- **Speicher:** Ein Puffer für 10 s Stereo bei 44,1 kHz in 32-Bit-Float braucht etwa 3,5 MB. Er wird beim Laden angelegt, nie im Audio-Thread. Spread kann die rechte Zeit nicht über 10 s schieben, dort wird begrenzt.
- **Lesen zwischen den Samples:** Tape, BBD und Lo-Fi lesen mit wandernder Position (das macht den Pitch-Effekt) und brauchen eine Interpolation (Hermite, 4 Punkte). Digital liest mit zwei Leseköpfen und blendet zwischen ihnen über.
- **Zeit glätten:** Jede Änderung von Time läuft durch eine Glättung (Motor, Glide oder Fade der Maschine, mindestens 5 ms). Sonst knackt es bei Sprüngen des Q-Links oder bei Automation.
- **BBD ohne echte Eimerkette:** Kein Modell aus Tausenden Eimern, sondern eine variable Verzögerung mit zeitabhängigem Tiefpass, Takt-Rauschen und Kompander. Das reicht für den Klang und bleibt im CPU-Budget.
- **Feedback-Sicherheit:** Die Sättigung in der Schleife hält jedes Feedback bis 110 % unter 0 dBFS. Dazu kommen ein DC-Filter in der Schleife und Schutz vor Denormals, wenn die Fahne ausklingt.
- **Tempo:** Grid liest das Tempo aus `ctx.transport`. Die Zeit folgt einem Tempowechsel geglättet.
- **CPU-Budget:** Unter 15 % auf einer 32-Bit-MPC bei 128er-Blöcken, wie vom SDK empfohlen. Shimmer ist die teuerste Maschine (Pitch-Shifter in der Schleife), danach Tape und BBD (Interpolation, Modulation, Filter).
- **Testen:** Wie bei DJ Effects: Messungen am Mac mit dem Host-Simulator (Echozeit stimmt auf das Sample, Feedback 110 % bleibt begrenzt, Freeze hält, Time-Sweeps knacken nicht, Blöcke von 7 bis 512 Frames), Hördateien je Maschine, dann am Gerät.
- **Risiko:** Kein Sandboxing auf der MPC. Keine Allokation, Sperren oder Dateizugriffe im Audio-Thread.

## Offene Fragen & nächste Schritte

Offene Fragen:

- Reicht die CPU der Live II für Shimmer und für Pitch mit zwei Voices auf der Seite LOOP? Erst messen, dann entscheiden, ob es Sparversionen braucht.
- Bleibt Shimmer eine eigene Maschine, obwohl Pitch mit FX Pos = Loop ähnlich klingt? Vorschlag: ja, Shimmer ist diffuser und flächiger.
- Soll die Capture-Schwelle fest bei ca. −30 dBFS liegen oder einstellbar sein?

Nächste Schritte:

- [ ] Concept Note abstimmen, offene Fragen klären
- [ ] UI-Mockup des Bildschirms (`spec/ui-mockup.html`) mit Zeitlinie, Maschinen-Kacheln und Reglern
- [ ] Projekt `echo-line/` aus der Effekt-Vorlage anlegen, Parameter in fester Reihenfolge
- [ ] Gerüst: Puffer, Zeitlinie mit Raster und Glättung, Insert/Send, Feedback mit Sättigung, Freeze
- [ ] Maschinen in dieser Reihenfolge: Digital, Tape, BBD, Lo-Fi, Reverse, Shimmer. Danach die Seite LOOP: Capture, Freeze mit Length und Position, Pitch, Speed, Voices
- [ ] Am Gerät testen: Filmstreifen-Marken, Throw-Taste, CPU je Maschine unter 15 %
