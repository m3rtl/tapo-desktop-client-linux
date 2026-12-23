# Plan für Version 0.4.0

Stand: 22.12.2026 · Ausgangsversion: 0.3.0 · Status: **umgesetzt am 23.12.2026**

Zusätzlich umgesetzt: Bild ausrichten, Filter und Effekte.

**Ergebnisse an einer Tapo C200:** Zwei HD-Verbindungen gleichzeitig, die dritte lehnt die Kamera
ab. PullPoint funktioniert, die Adresse liegt auf einem eigenen Port; ein echtes Bewegungsereignis
wurde noch nicht beobachtet. `SetPreset` und `RemovePreset` funktionieren, höchstens acht
Positionen. `SetPreset` mit vorhandenem Token überschreibt die Position.

**Abweichung vom Plan:** Die Hardware-Dekodierung ist ab Werk aus, weil sie auf Intel und AMD noch
nicht getestet ist.

0.4.0 fasst die ursprünglich für 0.4.0 und 0.5.0 vorgesehenen Funktionen in einer Version
zusammen und ergänzt Galerie, Schlüsselbund und Hardware-Dekodierung.

## Umfang

| Nr. | Funktion | Ergebnis für den Nutzer |
|---|---|---|
| 1 | Rasteransicht | Mehrere Kameras gleichzeitig sehen |
| 2 | Positionen verwalten | Positionen in der App speichern, umbenennen, löschen |
| 3 | Mini-Fenster | Kleines Livebild, das im Vordergrund bleibt |
| 4 | Bewegungsmeldungen | Desktop-Benachrichtigung, wenn die Kamera Bewegung meldet |
| 5 | Aufnahme bei Bewegung | Automatische Clips mit Vorlauf und Speicherlimit |
| 6 | Galerie | Fotos und Aufnahmen in der App ansehen und löschen |
| 7 | Schlüsselbund | Passwörter nicht mehr im Klartext in der Konfiguration |
| 8 | Hardware-Dekodierung | Weniger CPU-Last, vor allem im Raster |

**Nicht in 0.4.0:** Patrouille (Positionen automatisch abfahren), Gegensprechen,
SD-Karten-Wiedergabe, Privatsphäre-Modus, Sirene.

## Rahmenbedingungen

- Es bleibt bei einer einzigen Programmdatei für glibc 2.31. Die CI lässt nur `libc`, `libm`,
  `libpthread`, `libdl` und `librt` als gelinkte Bibliotheken zu. Neue Systembibliotheken
  werden deshalb zur Laufzeit per `dlopen` geladen. Fehlen sie, entfällt nur die jeweilige
  Funktion.
- Mit einer Kamera und ohne neue Einstellungen verhält sich die App wie 0.3.0. Startzeit und
  Latenz dürfen nicht schlechter werden.
- Bewegungsmeldungen und Aufnahme bei Bewegung sind ab Werk **aus**.
- Alle neuen Texte gibt es auf Deutsch und Englisch.

## Vorab an echten Kameras klären

Diese Punkte entscheiden über das Design und kommen deshalb vor der Umsetzung:

1. Wie viele RTSP-Verbindungen erlaubt die Kamera gleichzeitig, auch neben der Tapo-App?
2. Liefert sie ONVIF-Ereignisse über PullPoint, und mit welchen Topics? Wie groß ist die
   Verzögerung?
3. Funktionieren `SetPreset` und `RemovePreset`? Erscheinen die Änderungen in der Tapo-App?
4. Was passiert bei `SetPreset` mit einem vorhandenen Token (siehe Funktion 2)?

## Funktionen im Einzelnen

### Grundlage: mehrere Kameras gleichzeitig

`App` in `src/main.cpp` hält heute genau einen `Player`, eine Textur, ein letztes Bild und
eine `Ptz`-Verbindung. Diese Daten wandern in eine Struktur je Kamera. `main.cpp` hat
bereits 2350 Zeilen, neue Oberflächen kommen daher in eigene Dateien.

- `Player::session()` öffnet bei jeder Kamera mit Ton ein Audiogerät. Künftig darf das nur die
  ausgewählte Kamera.
- `SDL_SetYUVConversionMode` gilt global. Bei Kameras mit unterschiedlichem Farbbereich muss
  der Modus je Bild stimmen.
- `Player::close()` und `Ptz::close()` warten auf ihren Thread. Das Schließen mehrerer Kameras
  darf die Oberfläche nicht blockieren.
- Jede Kamera bekommt in der Konfiguration eine feste `id`. Schlüsselbund, Galerie und
  Bewegungseinstellungen beziehen sich darauf, nicht auf Name oder Listenplatz.

### 1. Rasteransicht

- Taste **G** und ein Knopf in der Leiste schalten zwischen Einzelbild und Raster um.
- Das Raster passt sich an: 1×2, 2×2 oder 3×3. Ab zehn Kameras gibt es Seiten.
- Alle Kacheln laufen in SD. Ein Klick wählt eine Kachel aus, ein Doppelklick öffnet sie groß in
  HD. **Esc** führt zurück ins Raster.
- Ton, Foto, Aufnahme und Schwenken wirken auf die ausgewählte Kachel.
- Jede Kachel zeigt Name, Verbindungsstatus, laufende Aufnahme und Bewegung.
- Im Raster bleibt der Stream bei SD. Der automatische Wechsel auf HD bei Ausfällen ist dort
  abgeschaltet.

**Fertig, wenn** vier Kameras flüssig laufen und der Ausfall einer Kamera die anderen nicht stört.

### 2. Positionen verwalten

- Im Steuerfeld: „Aktuelle Position speichern“. Umbenennen, überschreiben und löschen über das
  Kontextmenü der Position. Löschen und Überschreiben fragen nach.
- `Ptz` hat nur einen Platz für einen Befehl, ein neuer verdrängt den alten. Speichern und
  Löschen brauchen eine Warteschlange, damit sie nicht verloren gehen.
- Nach jeder Änderung wird die Liste neu von der Kamera geladen. Heute geschieht das nur beim
  Verbinden.
- **Achtung beim Umbenennen:** `SetPreset` mit vorhandenem Token überschreibt laut ONVIF auch die
  gespeicherte Position mit der aktuellen. Umbenennen muss die Position also zuerst anfahren und
  dann speichern. Alternativ gilt der neue Name nur lokal in der App.

**Fertig, wenn** Umbenennen die gespeicherte Position nachweislich nicht verändert.

### 3. Mini-Fenster

- Taste **T** und ein Knopf in der Leiste: rahmenlos, immer im Vordergrund, im
  Seitenverhältnis des Bildes.
- Verschieben durch Ziehen, Größe an den Ecken ändern. Doppelklick oder **Esc** führt zurück.
  Position und Größe werden gemerkt.
- Es ist dasselbe Fenster in einem anderen Modus, kein zweites. Die Mindestgröße von 480×320
  wird dafür gesenkt.
- Ob „immer im Vordergrund“ greift, entscheidet der Fenstermanager. Das ist auch unter XWayland
  zu testen.

**Fertig, wenn** der Wechsel in beide Richtungen den Stream nicht unterbricht.

### 4. Bewegungsmeldungen

- Ein Thread je aktivierter Kamera fragt ONVIF-Ereignisse per PullPoint ab, auch wenn die Kamera
  gerade nicht angezeigt wird. Das Abonnement wird rechtzeitig verlängert und nach Abbrüchen neu
  angelegt.
- `soap_post()` sendet immer an `/onvif/service`. Für Ereignisse muss der Pfad wählbar sein, denn
  die Kamera nennt für das Abonnement eine eigene Adresse. Diese wird nur akzeptiert, wenn sie
  auf dieselbe Kamera zeigt.
- Benachrichtigungen laufen über D-Bus (`libdbus-1` per `dlopen`). Ein Klick öffnet die Kamera.
- Einstellungen: je Kamera ein/aus, Mindestabstand zwischen Meldungen (Vorschlag: 60 s).
- Unterstützt eine Kamera keine Ereignisse, sagt die App das in den Einstellungen deutlich.
- Meldungen gibt es nur, solange die App läuft. Ein Tray-Symbol oder Hintergrunddienst gehört
  nicht zu 0.4.0.

**Fertig, wenn** Meldungen nach Netzausfall und Kamera-Neustart von selbst wieder ankommen.

### 5. Aufnahme bei Bewegung

- Voraussetzung ist Funktion 4. Vorschlag: 5 s Vorlauf, 15 s Nachlauf. Neue Bewegung verlängert
  den Clip.
- Der Vorlauf ist ein Puffer aus komprimierten Paketen, der immer mit einem Schlüsselbild
  beginnt. Er kostet Arbeitsspeicher, aber keine Neukodierung.
- **Vorschlag:** eine eigene HD-Verbindung nur für die Aufnahme, ohne laufende Dekodierung.
  Heute endet eine Aufnahmedatei, sobald der Player zwischen HD und SD wechselt oder neu
  verbindet. Lässt die Kamera zu wenige Verbindungen zu, wird der angezeigte Stream
  aufgezeichnet.
- `rec_open()` wartet heute auf das erste dekodierte Bild, um die Bildgröße zu kennen. Die
  Aufnahmeverbindung muss sie anders ermitteln, etwa aus dem ersten Schlüsselbild.
- Clips liegen in einem Unterordner `Bewegung`. Das Speicherlimit (Vorschlag: 10 GB) löscht dort
  die ältesten Clips. **Fotos und manuelle Aufnahmen löscht es nie.**
- Bei fast voller Festplatte pausiert die automatische Aufnahme mit einem Hinweis.

**Fertig, wenn** der Vorlauf im Clip zu sehen ist und das Limit nur Bewegungsclips löscht.

### 6. Galerie

- Taste **B** und ein Knopf in der Leiste. Vorschaubilder nach Datum, Filter nach Kamera und Art
  (Foto, Aufnahme, Bewegung).
- Fotos werden in der App angezeigt, Videos im Standardplayer des Systems geöffnet.
- „Im Ordner anzeigen“ und „In den Papierkorb“ mit Nachfrage.
- FFmpeg wird ohne JPEG-Decoder und ohne Matroska-Demuxer gebaut. Beides kommt in `build.sh`
  dazu, damit Vorschaubilder auch für ältere Dateien entstehen.
- Vorschaubilder entstehen im Hintergrund und liegen in `~/.cache/tapo-desktop`, im portablen
  Modus neben der Programmdatei.

**Fertig, wenn** ein Ordner mit 1000 Dateien ohne Hänger scrollt.

### 7. Passwörter im Schlüsselbund

- Zugriff über die Secret-Service-Schnittstelle (`libsecret` per `dlopen`). Damit gelten GNOME
  und andere Desktops, deren Schlüsselbund diese Schnittstelle anbietet.
- In der Konfiguration steht dann nur noch ein Verweis statt des Passworts.
- **Umzug bestehender Passwörter:** erst im Schlüsselbund speichern, dann zurücklesen und
  vergleichen, erst danach aus der Datei entfernen. Schlägt ein Schritt fehl, bleibt alles, wie
  es ist.
- Im portablen Modus, mit `--config` und ohne Schlüsselbund bleibt es bei der Datei. Die
  Einstellungen zeigen, welcher Speicher aktiv ist, und bieten den Weg zurück an.
- Ein gesperrter Schlüsselbund kann beim Start nach dem Passwort fragen. Die Abfrage läuft daher
  im Hintergrund. Das Fenster erscheint sofort, die Kamera verbindet sich danach.
- Beim Entfernen einer Kamera wird auch ihr Eintrag gelöscht.
- Nach dem Umzug findet 0.3.0 die Passwörter nicht mehr. Das gehört ins Änderungsprotokoll.

**Fertig, wenn** kein Fehlerfall ein Passwort verliert.

### 8. Hardware-Dekodierung

- VAAPI für H.264 und H.265 mit den Einstellungen „Automatisch“ und „Aus“. Scheitert VAAPI beim
  Start oder im Betrieb, übernimmt sofort die CPU.
- `upload()` nimmt NV12-Bilder bereits an. Der erste Schritt kopiert das Bild aus dem
  Grafikspeicher zurück. Eine Übergabe ohne Kopie ist nicht Teil von 0.4.0.
- FFmpeg erwartet `libva` beim Linken. Damit die CI-Regel hält, braucht es eine kleine
  Zwischenschicht, die `libva` und `libva-drm` erst zur Laufzeit lädt. Das ist das größte
  technische Risiko im Build und wird als Erstes ausprobiert.
- Die Stream-Infos (Taste **I**) zeigen, ob GPU oder CPU dekodiert.
- Bei kleinen SD-Bildern kann die Kopie den Vorteil aufzehren. „Automatisch“ richtet sich nach
  Messungen auf Intel und AMD. NVIDIA nutzt ohne passenden VAAPI-Treiber weiter die CPU.

**Fertig, wenn** die CPU-Last in HD messbar sinkt und die Latenz nicht steigt.

## Reihenfolge

| Schritt | Inhalt | Hängt ab von |
|---|---|---|
| 0 | Fragen an echten Kameras klären, `libva`-Versuch im Build | – |
| 1 | Grundlage: Struktur je Kamera, feste `id` | 0 |
| 2 | Rasteransicht | 1 |
| 3 | Mini-Fenster | 1 |
| 4 | Positionen verwalten | 0, 1 |
| 5 | Schlüsselbund | 1 |
| 6 | Hardware-Dekodierung | 0, 1 |
| 7 | Bewegungsmeldungen | 0, 1 |
| 8 | Aufnahme bei Bewegung | 7 |
| 9 | Galerie | 1, für den Bewegungsfilter 8 |
| 10 | Gesamttest, Doku, Release | alle |

Jeder Schritt soll für sich lauffähig sein und einzeln committet werden. Scheitert der
`libva`-Versuch, wird die Hardware-Dekodierung verschoben und hält den Rest nicht auf.

## Test und Release

- Testläufe immer ohne Ton: `SDL_AUDIODRIVER=dummy` und `audio = off`.
- Testen mit einer und mehreren Kameras, mit und ohne Schwenkfunktion, unter X11 und XWayland,
  auf Deutsch und Englisch.
- Fehlerfälle: Kamera aus, WLAN weg, falsches Passwort, Festplatte voll, Schlüsselbund gesperrt
  oder nicht vorhanden, keine GPU-Unterstützung.
- Update von 0.3.0 mit vorhandener Konfiguration, auch im portablen Modus.
- Vor dem Release anpassen: `APP_VERSION`, `CHANGELOG.md`, beide READMEs (samt Tastenkürzeln
  und Abschnitt zu den Passwörtern), `config.example.ini`, F1-Hilfe und bei Bedarf
  `THIRD_PARTY.md`.

## Noch zu entscheiden

1. **Umbenennen von Positionen:** auf der Kamera (sie fährt die Position dabei an) oder nur lokal?
   Vorschlag: auf der Kamera, falls der Test in Schritt 0 klappt.
2. **Schlüsselbund:** beim ersten Start von 0.4.0 fragen oder automatisch umziehen? Vorschlag:
   einmal fragen.
3. **Vorgabewerte** für Vorlauf, Nachlauf, Meldeabstand und Speicherlimit bestätigen.
