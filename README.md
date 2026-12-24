# Tapo Desktop Client

**Deutsch** · [English](README.en.md)

Ein schlanker Desktop-Viewer für **TP-Link-Tapo**-Kameras unter Linux, mit geringer
Verzögerung. Er kann die Kamera **schwenken und neigen**, findet Kameras **automatisch im
Netzwerk** und speichert Fotos und Aufnahmen lokal.

Das Programm ist **eine einzige Datei**: Es muss nichts installiert werden, und es gibt keine
Abhängigkeiten. Es läuft auf praktisch jedem aktuellen 64-Bit-Linux-Desktop, zum Beispiel
Ubuntu 20.04+, Zorin OS 16+, Linux Mint 20+, Debian 11+ und Fedora 32+.

Aktuelle Version: **0.5.0**. Neu sind die Erkennung von Menschen und Tieren, der automatische Zoom,
Ruhezeiten und der Start beim Anmelden. Alle Änderungen stehen im [Änderungsprotokoll](CHANGELOG.md).

## Schritt für Schritt: So kommst du zum Kamerabild

Du brauchst nur dein Handy mit der Tapo-App und deinen Linux-Computer. Beide müssen im
**selben WLAN bzw. Heimnetz** sein wie die Kamera.

### Schritt 1: In der Tapo-App ein Kamerakonto anlegen

Tapo-Kameras lassen andere Programme erst nach einer eigenen Anmeldung zu, dem
**Kamerakonto**. Das ist **nicht** dein normales TP-Link-Konto, mit dem du dich in der App
anmeldest.

1. Öffne die **Tapo-App** auf dem Handy.
2. Tippe auf deine **Kamera**, damit das Livebild erscheint.
3. Tippe oben rechts auf das **Zahnrad** (Einstellungen).
4. Tippe auf **Erweiterte Einstellungen**.
5. Tippe auf **Kamerakonto**.
6. Denk dir einen **Benutzernamen** und ein **Passwort** aus und trage beides ein. Das
   Passwort muss je nach App-Version mindestens 6 bis 8 Zeichen lang sein.
7. Tippe auf **Speichern** und **notiere dir beides**, denn du brauchst es gleich.

Hast du mehrere Kameras, wiederholst du das für jede Kamera. Am einfachsten nimmst du
überall dieselben Zugangsdaten.

### Schritt 2: Programm herunterladen

1. Öffne die Seite [**Releases**](https://github.com/m3rtl/tapo-desktop-client-linux/releases).
2. Lade beim neuesten Eintrag die Datei **`tapo-desktop-x86_64-linux`** herunter.
3. Lege die Datei an einen Ort deiner Wahl, zum Beispiel in einen neuen Ordner
   „Tapo“ in deinem persönlichen Ordner.

### Schritt 3: Programm startbar machen (nur einmal nötig)

1. Klicke im Dateimanager mit der **rechten Maustaste** auf die Datei und wähle
   **Eigenschaften**.
2. Schalte **„Als Programm ausführen“** ein. Je nach System steht das auf der Registerkarte
   **Zugriffsrechte**.
3. Schließe das Fenster.

Alternativ geht es im Terminal: `chmod +x tapo-desktop-x86_64-linux`

### Schritt 4: Starten und Kamera hinzufügen

1. **Doppelklicke** auf die Datei. Es öffnet sich ein Fenster, und das Fenster **„Kameras“**
   sucht sofort in deinem Netzwerk.
2. Nach ein paar Sekunden erscheint deine Kamera in der Liste, zum Beispiel „C200“. Klicke
   daneben auf **„Hinzufügen“**.
3. Trage den **Benutzer** und das **Passwort** aus Schritt 1 ein. Den Namen kannst du nach
   Belieben ändern, zum Beispiel „Wohnzimmer“.
4. Klicke auf **„Anmeldung testen“**. Bei grünem **„Anmeldung OK“** passt alles.
5. Klicke auf **„Speichern“**. Nach wenigen Sekunden siehst du das Livebild.

Beim nächsten Start musst du nichts mehr eingeben, denn das Programm merkt sich deine
Kameras.

### Schritt 5: Bedienen

- **Kamera bewegen:** Halte die **Pfeiltasten** gedrückt oder benutze das Steuerkreuz unten
  rechts im Bild. Mit gedrückter **Umschalttaste** geht es schneller.
- **Vollbild:** Doppelklick ins Bild oder Taste **F**. Mit **Esc** geht es zurück.
- **Zoomen:** Drehe das **Mausrad** über dem Bild. Den Ausschnitt verschiebst du mit gedrückter
  linker Maustaste, Taste **0** zeigt wieder das ganze Bild.
- **Lupe:** Taste **L** oder den Lupen-Knopf in der Leiste, oder halte die rechte Maustaste
  gedrückt. Das Mausrad ändert dabei die Vergrößerung.
- **Bild ausrichten und verbessern:** Taste **E** öffnet „Bild anpassen“. **Automatisch** stellt
  ein schiefes Bild gerade. Passt das nicht, wähle **Linie ziehen** und ziehe eine Linie entlang
  einer Kante, die waagerecht oder senkrecht sein soll. Darunter liegen Filter, Regler und Effekte.
- **Mehrere Kameras zugleich:** Taste **G**. Ein Klick wählt eine Kamera, ein Doppelklick öffnet
  sie groß.
- **Mini-Fenster:** Taste **T** zeigt nur das Bild in einem kleinen Fenster im Vordergrund.
- **Positionen:** Das **+** im Steuerfeld speichert die aktuelle Blickrichtung in der Kamera. Ein
  Rechtsklick auf eine Position benennt sie um, ersetzt oder löscht sie.
- **Menschen und Tiere erkennen:** Taste **K**. Mit **Z** folgt der Zoom ihnen automatisch.
- **Galerie:** Taste **B** zeigt deine Fotos und Aufnahmen.
- **Foto:** Taste **P** oder Knopf „Foto“ in der Leiste.
- **Aufnahme:** Taste **V** oder Knopf „Aufnahme“. Fotos und Videos landen in
  `Videos/Tapo Desktop` in deinem persönlichen Ordner.
- **Ton:** Taste **M**.
- **Stream-Infos:** Taste **I** blendet technische Details zum laufenden Stream ein und aus.
- **Einstellungen:** Taste **F2** oder das Zahnrad in der Leiste.
- Die schwebende Leiste am unteren Bildrand blendet sich nach ein paar Sekunden aus. Bewege
  kurz die Maus, dann erscheint sie wieder.
- **F1** zeigt alle Tastenkürzel.

### Optional: Ins Startmenü aufnehmen

Öffne ein Terminal in dem Ordner, in dem die Datei liegt, und gib ein:

```sh
./tapo-desktop-x86_64-linux --install-desktop
```

Danach findest du „Tapo Desktop“ im Startmenü. Verschiebst du die Datei später, führe den
Befehl erneut aus.

### Wenn etwas nicht klappt

| Problem | Lösung |
|---|---|
| „Keine Kameras gefunden“ | Computer und Kamera müssen im selben Netz sein, also kein Gäste-WLAN. Alternativ: „Kamera von Hand hinzufügen“ und die IP-Adresse eintragen. Du findest sie in der Tapo-App unter Kamera > Zahnrad > Geräteinfo. |
| „Anmeldung fehlgeschlagen“ | Benutzer und Passwort des **Kamerakontos** verwenden (Schritt 1), nicht die TP-Link-Anmeldung. Nach mehreren Fehlversuchen sperrt die Kamera kurz, warte dann ein paar Minuten. |
| Bild ruckelt oder bleibt hängen | Taste **H** wechselt auf die kleinere SD-Qualität. Das Programm wechselt auch selbst, wenn HD wiederholt ausfällt. |
| Pfeiltasten bewegen falsch herum | In den **Einstellungen** „Richtungen umkehren (Deckenmontage)“ einschalten. |
| Englische Oberfläche gewünscht | **Einstellungen > Sprache > English**. |

Tipp: Stelle im Router ein, dass die Kamera immer dieselbe IP-Adresse bekommt. Die
Einstellung heißt je nach Router „DHCP-Reservierung“ oder „immer die gleiche IP-Adresse
zuweisen“.

## Automatische Updates

Das Programm prüft **höchstens einmal am Tag** bei GitHub, ob es eine neue Version gibt. Ist
eine da, lädt es die Datei herunter, prüft sie anhand der Prüfsumme (SHA-256, aus der Datei
`SHA256SUMS` der Release) und ersetzt sich selbst. Danach genügt ein Klick auf
**„Jetzt neu starten“**, um die neue Version zu benutzen.

- **Abschalten:** unter **Einstellungen → Updates** (Prüfung beim Start und automatische
  Installation lassen sich getrennt ausschalten) oder mit der Option `--no-update`.
- **Voraussetzung:** `curl` oder `wget` muss installiert sein. Das Programm selbst hat keine
  eigene Verschlüsselung für Internetverbindungen und ruft eines dieser Programme auf.
- **Ordner muss beschreibbar sein:** Das Ersetzen klappt nur, wenn du in den Ordner schreiben
  darfst, in dem die Programmdatei liegt. Ist das nicht der Fall, zeigt das Programm einen
  Hinweis mit einem Link zur [Release-Seite](https://github.com/m3rtl/tapo-desktop-client-linux/releases),
  und du lädst die neue Datei von Hand herunter.

## Funktionen

- **Livebild über RTSP** mit minimaler Pufferung. Die CPU dekodiert mit FFmpeg, die GPU
  skaliert über SDL2/OpenGL.
- **Wechsel zwischen HD und SD** (`stream1` / `stream2`). Fällt ein Stream wiederholt aus,
  wechselt das Programm automatisch auf den anderen. Hängt der Stream, verbindet es sich
  selbst neu.
- **Schwenken und Neigen** über ONVIF, zum Beispiel bei C200, C210, C220 und C500: Tasten
  oder Steuerkreuz, Umschalttaste für volle Geschwindigkeit. In der Tapo-App gespeicherte
  **Positionen** rufst du mit den Tasten 1–8 auf.
- **Bild ausrichten** (neu in 0.4.0): automatisch, mit einer Linie oder von Hand bis ±45°, dazu
  Vierteldrehungen und Spiegeln. Gilt je Kamera und bleibt gespeichert.
- **Filter und Effekte** (neu in 0.4.0): Vorlagen Klar, Nacht, Dunst und Kräftig, automatischer
  Kontrast, Regler für Helligkeit, Kontrast, Schatten, lokalen Kontrast, Schärfe, Rauschminderung,
  Sättigung und Farbtemperatur. Effekte: Graustufen, Sepia, Negativ, Nachtsicht und Wärmebild
  (eine Einfärbung, keine Temperaturmessung). Fotos zeigen das bearbeitete Bild (abschaltbar),
  Aufnahmen enthalten immer das Original der Kamera.
- **Rasteransicht** (neu in 0.4.0): mehrere Kameras gleichzeitig in SD, bis 3×3 je Seite.
- **Mini-Fenster** (neu in 0.4.0), das im Vordergrund bleibt.
- **Erkennung von Menschen und Tieren** (neu in 0.5.0, ab Werk aus): Taste **K** schaltet sie für die
  angezeigte Kamera ein. Die Bilder werden nur auf deinem Computer ausgewertet. Bei ruhigem Bild kostet das
  kaum Rechenzeit, bei Bewegung auf einem schnellen Rechner bis zu einem halben Prozessorkern. Mensch,
  Katze, Hund und Vogel werden beim Namen genannt, alles andere heißt „Tier“. Kleintiere wie Kaninchen,
  Meerschweinchen und Igel zählen, sobald sie sich bewegen; dann kann auch ein anderer bewegter Gegenstand
  als Tier gelten (abschaltbar mit **Auch Kleintiere**). Bewegt sich etwas Kleines oder Entferntes, sieht das
  Programm dort vergrößert nach. Wie jede Bilderkennung irrt sie sich gelegentlich, vor allem bei
  Dunkelheit; verlass dich nicht auf sie als Alarmanlage.
- **Meldungen und Clips** (ab Werk aus): Desktop-Benachrichtigung, auf Wunsch mit Bild und mit einem Clip
  samt Vorlauf. Einschalten je Kamera unter **Einstellungen → Erkennung**. Mit eingeschalteter Erkennung
  zählen nur Menschen und Tiere (abschaltbar). Ohne sie zählt jede Bewegung, die die Kamera meldet; dafür
  muss die Bewegungserkennung in der Tapo-App an sein. Dieses Programm muss laufen, am einfachsten mit
  **Einstellungen → Allgemein → Beim Anmelden starten**. Eine Ruhezeit ohne Meldungen ist einstellbar. Ist
  das Speicherlimit erreicht (Standard 10 GB), werden die **ältesten Bewegungsclips gelöscht**; Fotos und
  eigene Aufnahmen bleiben.
- **Automatischer Zoom** (neu in 0.5.0): Taste **Z**, das Bild folgt Menschen und Tieren.
- **Galerie** (neu in 0.4.0) für Fotos, Aufnahmen und Clips. Löschen verschiebt in den Papierkorb.
- **Positionen verwalten** (neu in 0.4.0): speichern, umbenennen, ersetzen und löschen. Beim
  Umbenennen fährt die Kamera kurz zu der Position und zurück.
- **Dekodieren auf der Grafikkarte** (neu in 0.4.0, ab Werk aus) über VAAPI für Intel und AMD.
  Klappt es nicht, übernimmt der Prozessor.
- **Digitaler Zoom** (neu in 0.3.0) bis 8× an der Mausposition, mit verschiebbarem Ausschnitt.
- **Maus-Lupe** (neu in 0.3.0): eine runde Lupe am Mauszeiger, 1,5× bis 8×. Fotos und
  Aufnahmen enthalten trotz Zoom und Lupe immer das ganze Bild.
- **Automatische Suche** per ONVIF WS-Discovery. Ist Multicast blockiert, wird zusätzlich
  das lokale /24-Netz nach dem ONVIF-Port durchsucht.
- **Mehrere Kameras**, lokal gespeichert.
- **Fotos** (JPEG) und **Aufnahmen** (MKV). Die Aufnahme kopiert den Stream ohne
  Neukodierung und braucht deshalb kaum CPU.
- Kameraton (G.711), stummschaltbar.
- Vollbild, automatisch ausblendende Bedienelemente und ein portabler Modus für USB-Sticks.
- Oberfläche auf **Deutsch** (Standard) und **Englisch**.
- **Moderne Oberfläche** (neu in 0.2.0): dunkles Design, schwebende Leiste am unteren
  Bildrand, Willkommensbildschirm, solange keine Kamera eingerichtet ist, Einstellungen in Kategorien
  (Allgemein, Video & Stream, Steuerung, Updates, Über) und Kamera-Dialoge, die deine
  Eingaben direkt prüfen.
- **Stream-Infos** (Taste **I**) zeigen Details zum laufenden Stream.
- **Automatische Updates** von GitHub, siehe oben.
- **Schneller Start:** Die Codec-Daten kommen direkt aus der Ankündigung der Kamera statt
  aus einem Abtasten des Streams. Dazu kommen niedrigere Latenz, weniger CPU-Last im
  Leerlauf und ruhigeres Wiederverbinden.

## Tastenkürzel

| Taste | Aktion |
|---|---|
| Pfeiltasten / WASD | schwenken / neigen, solange gedrückt (Umschalt = schnell) |
| Leertaste | Schwenken stoppen |
| 1 – 8 | gespeicherte Position anfahren |
| H / Tab | zwischen HD und SD wechseln |
| M | Ton an / aus |
| P | Foto |
| V | Aufnahme starten / beenden |
| I | Stream-Infos ein / aus |
| F / F11 / Doppelklick | Vollbild |
| Bild↑ / Bild↓ | vorherige / nächste Kamera |
| R | neu verbinden |
| Mausrad | an der Mausposition zoomen |
| + / − / 0 | hineinzoomen / herauszoomen / ganzes Bild |
| Ziehen (gezoomt) | Bildausschnitt verschieben |
| E | Bild anpassen: ausrichten, Filter, Effekte |
| K | Menschen und Tiere erkennen ein / aus |
| Z | automatischer Zoom auf Menschen und Tiere ein / aus |
| G | Rasteransicht ein / aus |
| T | Mini-Fenster ein / aus |
| B | Galerie |
| L / rechte Maustaste halten | Lupe am Mauszeiger (Mausrad = Vergrößerung) |
| C | Kameras verwalten |
| F2 | Einstellungen |
| F1 | Hilfe |
| Esc | Dialog schließen / Vollbild verlassen |
| Q / Strg+Q | beenden |

Bei geöffnetem Dialog wirken die meisten Tasten nicht, nur Esc, F1, F11 und Strg+Q.

## Kommandozeile

```
--config DATEI     diese Konfigurationsdatei verwenden
--portable         Konfiguration neben der Programmdatei speichern (tapo-desktop.ini)
--camera N         mit Kamera N starten (1 = erste)
--grid             mit der Rasteransicht starten
--fullscreen       im Vollbild starten
--minimized        im Hintergrund starten
--lang de|en       Sprache der Oberfläche (Standard: Deutsch)
--no-update        beim Start nicht nach einer neuen Version suchen
--install-desktop  Menüeintrag für den aktuellen Benutzer anlegen
--verbose          FFmpeg-Diagnose ausgeben
--version, --help  Version bzw. Hilfe anzeigen
```

## Wo werden Daten gespeichert?

| Was | Wo |
|---|---|
| Kameras und Einstellungen | `~/.config/tapo-desktop/config.ini` (Dateirechte 0600) |
| Portabler Modus | `tapo-desktop.ini` neben der Programmdatei. Wird automatisch verwendet, wenn die Datei existiert. |
| Fotos und Aufnahmen | `~/Videos/Tapo Desktop/` (änderbar), Bewegungsclips im Unterordner `Bewegung` |
| Passwörter, wenn gewünscht | Schlüsselbund des Desktops |

Die Kamera-Passwörter stehen **im Klartext** in dieser Datei, lesbar nur für deinen
Benutzer. Hat dein Desktop einen Schlüsselbund (GNOME-Schlüsselbund, KWallet), fragt das Programm
einmal, ob es sie dorthin verschieben soll. Umschalten kannst du das jederzeit unter
**Einstellungen → Allgemein**. Version 0.3.0 und älter kann Passwörter aus dem Schlüsselbund nicht
lesen; schalte ihn also vorher aus, falls du zurückwechseln willst. Das Programm verbindet sich ausschließlich mit den Kameras, die du hinzufügst.
Es gibt keine Cloud und keine Telemetrie. Die einzige weitere Verbindung ist die
Update-Prüfung bei GitHub (höchstens einmal am Tag, abschaltbar unter **Einstellungen →
Updates** oder mit `--no-update`).

**Portabler Modus**, zum Beispiel für einen USB-Stick oder einen zweiten Rechner: Lege die
Programmdatei und eine `tapo-desktop.ini` in denselben Ordner. Dann liest und speichert das
Programm seine Einstellungen dort. Ein Beispiel findest du in
[config.example.ini](config.example.ini).

## Selbst bauen

Die Release-Datei wird mit [Zig](https://ziglang.org) als C/C++-Cross-Compiler gegen
glibc 2.31 gebaut. FFmpeg (nur RTSP, H.264/H.265, G.711, MJPEG und Matroska), ncnn, SDL2 und
Dear ImGui sind statisch gelinkt. X11, OpenGL, PulseAudio/PipeWire und ALSA lädt SDL erst zur
Laufzeit; sie sind auf jedem Desktop vorhanden.

```sh
./build.sh          # lädt alle Quellen, prüft ihre Prüfsummen, Ergebnis: dist/tapo-desktop
```

Voraussetzungen: ein Debian- oder Ubuntu-basiertes System (für `apt-get download` der
Header-Pakete), `curl`, `cmake`, `make`, `pkg-config` und ein C-Compiler für nasm. Der erste Build dauert
ein paar Minuten. Releases baut GitHub Actions automatisch bei jedem Tag `v*`.

**Neue Sprache hinzufügen:** in `src/i18n.cpp` eine Übersetzungstabelle anlegen und die
Sprache in `languages()` eintragen.

## Grenzen

- Nur Linux x86-64. Wayland-Sitzungen funktionieren über XWayland.
- Die Wiedergabe von der SD-Karte der Kamera wird nicht unterstützt, weil Tapo dafür ein
  eigenes Protokoll verwendet.
- Nur Zugriff im lokalen Netz, keine Tapo-Cloud.

## Lizenz

MIT, siehe [LICENSE](LICENSE). Die Fremdkomponenten stehen in
[THIRD_PARTY.md](THIRD_PARTY.md). FFmpeg steht unter LGPL-2.1: Mit `build.sh` lässt sich das
Programm mit jeder beliebigen FFmpeg-Version neu bauen.

*Kein Produkt von TP-Link und nicht von TP-Link unterstützt. „Tapo“ ist eine Marke von
TP-Link.*
