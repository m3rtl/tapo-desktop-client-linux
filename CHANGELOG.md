# Änderungsprotokoll / Changelog

**Deutsch** · [English](#english)

## Deutsch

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
