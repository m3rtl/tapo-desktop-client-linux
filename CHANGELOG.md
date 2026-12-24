# Änderungsprotokoll / Changelog

**Deutsch** · [English](#english)

## Deutsch

### 0.5.0

**Neu**

- Erkennung von Menschen und Tieren (Taste **K** oder Knopf in der Leiste), ab Werk aus. Sie läuft
  vollständig auf deinem Computer, ohne Cloud und ohne Zusatzprogramm. Erkanntes bekommt einen Rahmen mit
  Bezeichnung: Mensch, Katze, Hund, Vogel oder allgemein Tier.
- Auch Kleintiere wie Kaninchen, Meerschweinchen und Igel, sobald sie sich bewegen, selbst im
  Nachtsichtbild (je Kamera abschaltbar). Kleines und Entferntes wird vergrößert nachgeprüft.
- Meldungen und Clips auf Wunsch nur noch bei Menschen und Tieren, mit Bild in der Meldung. Das geht
  auch bei Kameras, die gerade nicht angezeigt werden, und bei Kameras ohne eigene Bewegungsmeldungen.
- Automatischer Zoom (Taste **Z**): Das Bild folgt Menschen und Tieren. Die Kamera bewegt sich nicht.
- Galerie: Filter „Menschen“ und „Tiere“ für Clips.
- Ruhezeit ohne Meldungen, zum Beispiel nachts.
- Beim Anmelden starten, minimiert im Hintergrund (auch als Option `--minimized`).
- Ein zweiter Start holt das laufende Fenster nach vorn, statt ein zweites Programm zu öffnen.

**Geändert**

- Die Einstellungsseite „Bewegung“ heißt jetzt „Erkennung“.
- Die Programmdatei ist mit dem eingebauten Erkennungsnetz etwa 15 MB groß (vorher 8 MB).

### 0.4.0

**Neu**

- Bild ausrichten (Taste **E**): automatisch, mit einer Linie entlang einer Kante oder von Hand
  bis ±45°, dazu Vierteldrehungen und Spiegeln. Schräge Ränder werden ausgeblendet.
- Filter und Effekte: vier Vorlagen, automatischer Kontrast, acht Regler und fünf Effekte, je
  Kamera gespeichert. Fotos zeigen das bearbeitete Bild (abschaltbar), Aufnahmen immer das Original.
- Rasteransicht (**G**, `--grid`): mehrere Kameras gleichzeitig.
- Mini-Fenster (**T**), das im Vordergrund bleibt.
- Bewegungsmeldungen und automatische Clips mit Vorlauf und Speicherlimit, ab Werk aus. Ist das
  Limit erreicht, werden die ältesten Bewegungsclips gelöscht.
- Galerie (**B**) für Fotos, Aufnahmen und Clips.
- Positionen speichern, umbenennen, ersetzen und löschen.
- Passwörter auf Wunsch im Schlüsselbund. **Achtung:** 0.3.0 und älter kann sie dort nicht lesen.
- Dekodieren auf der Grafikkarte (VAAPI), ab Werk aus. Reagiert der Treiber nicht mehr, startet das
  Programm neu und schaltet die Option ab.

**Behoben**

- Eine vorhandene, aber nicht lesbare Konfiguration wird nicht mehr überschrieben.
- Kommt der Stopp-Befehl beim Schwenken nicht an, wird er wiederholt.

### 0.3.0

**Neu**

- Digitaler Zoom: Mausrad über dem Bild zoomt an der Mausposition (bis 8×), Ziehen mit der
  linken Maustaste verschiebt den Ausschnitt, **+** / **−** zoomen, **0** zeigt wieder das ganze
  Bild. Oben links zeigt ein Chip die Zoomstufe; ein Klick darauf setzt den Zoom zurück.
- Maus-Lupe: Eine runde Lupe folgt dem Mauszeiger und vergrößert das Bild darunter. Ein- und
  ausschalten mit **L** oder dem Lupen-Knopf in der Leiste, oder nur solange die rechte
  Maustaste gedrückt ist. Das Mausrad ändert dabei die Vergrößerung (1,5× bis 8×).
- Fotos und Aufnahmen enthalten weiterhin immer das ganze Bild.

### 0.2.1

**Behoben**

- Fenstertitel: Umlaute und der Trennstrich werden jetzt richtig angezeigt (vorher z. B. „â“ mit Kästchen).
- Bewegungssteuerung: Die Richtungspfeile werden beim Darüberfahren einzeln hervorgehoben und
  bewegen die Kamera, solange man sie gedrückt hält. Der Hinweis erscheint erst verzögert neben
  dem Steuerfeld und verdeckt die Positionen nicht mehr.
- Symbole in der unteren Leiste neu gezeichnet: sauber zentriert, einheitliche Größe und Strichstärke.

### 0.2.0

**Neu**

- Neue, moderne Oberfläche: dunkles Design, schwebende Leiste am unteren Bildrand,
  Willkommensbildschirm, Einstellungen in Kategorien (Allgemein, Video & Stream, Steuerung,
  Updates, Über) und überarbeitete Kamera-Dialoge, die die Eingaben prüfen.
- Stream-Infos mit der Taste **I**. Neue Tastenkürzel: **C** (Kameras), **F2** (Einstellungen).
- Automatische Updates: Das Programm prüft höchstens einmal am Tag bei GitHub, lädt die neue
  Version, prüft sie per SHA-256 und ersetzt sich selbst. Ein Klick auf „Jetzt neu starten“
  genügt. Abschaltbar unter Einstellungen → Updates oder mit `--no-update`. Braucht `curl`
  oder `wget`. Funktioniert nur, wenn der Ordner des Programms beschreibbar ist, sonst
  erscheint ein Hinweis mit Link zur Release-Seite.

**Schneller**

- Deutlich schnellerer Start des Programms und des Streams: Die Codec-Daten kommen direkt
  aus der Ankündigung der Kamera statt aus einem Abtasten des Streams.
- Niedrigere Latenz, weniger CPU-Last im Leerlauf, ruhigeres Wiederverbinden.

**Geändert**

- Bei geöffnetem Dialog wirken die Tastenkürzel des Livebilds nicht mehr (nur Esc, F1, F11
  und Strg+Q).
- Die README-Aussage „keine Update-Abfrage“ gilt nicht mehr: Die Update-Prüfung ist die
  einzige zusätzliche Verbindung und lässt sich abschalten.

### 0.1.0

Erste Veröffentlichung: Livebild über RTSP, Schwenken und Neigen über ONVIF, automatische
Kamerasuche, mehrere Kameras, Fotos und Aufnahmen, Kameraton, Vollbild, portabler Modus,
Oberfläche auf Deutsch und Englisch. Ein einzelnes statisches Programm für Linux x86-64.

## English

### 0.5.0

**New**

- Detection of people and animals (key **K** or the toolbar button), off by default. It runs entirely on
  your computer, without a cloud or extra programs. Whatever is recognised gets a frame and a label:
  person, cat, dog, bird or simply animal.
- Small animals such as rabbits, guinea pigs and hedgehogs count as well once they move, even in the
  night-vision picture (can be switched off per camera). Small and distant things get an enlarged second look.
- Notifications and clips only for people and animals if you like, with a picture in the notification.
  This also works for cameras that are not displayed and for cameras without motion events of their own.
- Automatic zoom (key **Z**): the picture follows people and animals. The camera does not move.
- Gallery: filters "People" and "Animals" for clips.
- Quiet hours without notifications, for example at night.
- Start at login, minimised in the background (also as the option `--minimized`).
- A second start brings the running window to the front instead of opening a second program.

**Changed**

- The settings page "Motion" is now called "Detection".
- With the built-in detection network the program file is about 15 MB (previously 8 MB).

### 0.4.0

**New**

- Straightening (key **E**): automatic, by drawing a line along an edge or by hand up to ±45°, plus
  quarter turns and mirroring. Slanted borders are hidden.
- Filters and effects: four presets, automatic contrast, eight sliders and five effects, stored per
  camera. Snapshots show the edited picture (can be turned off), recordings always the original.
- Grid view (**G**, `--grid`): several cameras at once.
- Mini window (**T**) that stays on top.
- Motion notifications and automatic clips with pre-roll and a storage limit, off by default. When
  the limit is reached, the oldest motion clips are deleted.
- Gallery (**B**) for snapshots, recordings and clips.
- Save, rename, replace and delete presets.
- Passwords in the desktop keyring if you like. **Note:** 0.3.0 and older cannot read them there.
- Decoding on the graphics card (VAAPI), off by default. If the driver stops responding, the program
  restarts and turns the option off.

**Fixed**

- A configuration that exists but cannot be read is no longer overwritten.
- If the stop command does not reach the camera while panning, it is sent again.

### 0.3.0

**New**

- Digital zoom: the mouse wheel over the picture zooms at the pointer (up to 8×), dragging with
  the left button moves the view, **+** / **−** zoom, **0** shows the whole picture again. A chip
  in the top left shows the zoom level; clicking it resets the zoom.
- Mouse magnifier: a round lens follows the pointer and enlarges the picture beneath it. Toggle
  it with **L** or the magnifier button in the toolbar, or hold the right mouse button. The
  mouse wheel changes its magnification (1.5× to 8×).
- Snapshots and recordings still always contain the whole picture.

### 0.2.1

**Fixed**

- Window title: umlauts and the separator dash are shown correctly (previously garbled characters).
- Pan/tilt control: the direction arrows highlight individually on hover and move the camera while
  held. The hint appears after a delay beside the control and no longer covers the presets.
- Toolbar icons redrawn: properly centred, consistent size and stroke width.

### 0.2.0

**New**

- New, modern interface: dark theme, floating toolbar at the bottom of the picture, welcome
  screen, settings in categories (General, Video & stream, Control, Updates, About) and
  reworked camera dialogs that check your input.
- Stream info with the **I** key. New shortcuts: **C** (cameras), **F2** (settings).
- Automatic updates: the program checks GitHub at most once a day, downloads the new
  version, verifies it with SHA-256 and replaces itself. One click on "Restart now" is
  enough. Can be turned off under Settings > Updates or with `--no-update`. Needs `curl` or
  `wget`. Only works if the program's folder is writable; otherwise a note with a link to
  the releases page appears.

**Faster**

- Much faster start of the program and of the stream: codec data is taken straight from the
  camera's announcement instead of probing the stream.
- Lower latency, less CPU use when idle, calmer reconnecting.

**Changed**

- While a dialog is open, the live-view shortcuts are inactive (only Esc, F1, F11 and
  Ctrl+Q still work).
- The README no longer says "no update check": the update check is the only additional
  connection and can be turned off.

### 0.1.0

First release: live view over RTSP, pan and tilt over ONVIF, automatic camera discovery,
multiple cameras, snapshots and recordings, camera audio, fullscreen, portable mode, user
interface in German and English. A single static program for Linux x86-64.
