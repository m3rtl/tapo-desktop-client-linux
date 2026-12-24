// Tapo Desktop Client – translations
//
// The English text in the source code is the key. To add a language, add an entry to
// languages() and a table like kGerman below.
#include "i18n.h"

#include <atomic>
#include <string_view>
#include <unordered_map>

namespace {

using Table = std::unordered_map<std::string_view, const char*>;

const Table kGerman = {
    // toolbar
    {"No camera", "Keine Kamera"},
    {"Manage cameras...", "Kameras verwalten …"},
    {"Sound on", "Ton an"},
    {"Sound off", "Ton aus"},
    {"Cameras", "Kameras"},
    {"Settings", "Einstellungen"},
    {"F / F11 / double-click", "F / F11 / Doppelklick"},

    // status / toasts
    {"No picture yet", "Noch kein Bild"},
    {"Snapshot saved: ", "Foto gespeichert: "},
    {"Snapshot failed: ", "Foto fehlgeschlagen: "},
    {"Recording to ", "Aufnahme läuft nach "},
    {"Recording stopped", "Aufnahme beendet"},
    {"Could not save ", "Konnte nicht speichern: "},
    {"Connecting…", "Verbinde …"},
    {"Connecting to ", "Verbinde mit "},
    {"login failed – check the camera account", "Anmeldung fehlgeschlagen – Kamerakonto prüfen"},
    {"no answer from camera", "keine Antwort von der Kamera"},
    {"no supported video stream", "kein unterstützter Videostream"},
    {"video decoder: ", "Video-Decoder: "},
    {"stream stalled", "Stream hängt"},
    {"stream ended", "Stream beendet"},
    {" – switching to ", " – wechsle zu "},
    {" – retrying in ", " – neuer Versuch in "},
    {"Recording: cannot create ", "Aufnahme: kann Ordner nicht anlegen: "},
    {"Recording failed: cannot write ", "Aufnahme fehlgeschlagen: kann nicht schreiben: "},
    {"Recording stopped: ", "Aufnahme abgebrochen: "},
    {"JPEG encoder missing", "JPEG-Encoder fehlt"},
    {"out of memory", "zu wenig Speicher"},
    {"unsupported pixel format", "nicht unterstütztes Pixelformat"},
    {"cannot open JPEG encoder", "JPEG-Encoder lässt sich nicht öffnen"},
    {"JPEG encoding failed", "JPEG-Kodierung fehlgeschlagen"},
    {"cannot write ", "kann nicht schreiben: "},
    {"write error", "Schreibfehler"},

    // pan / tilt (ONVIF)
    {"Pan/tilt not available", "Schwenken nicht verfügbar"},
    {"Pan/tilt: connecting…", "Schwenken: verbinde …"},
    {"Pan/tilt: ", "Schwenken: "},
    {"Pan/tilt: no media profile found", "Schwenken: kein Medienprofil gefunden"},
    {"This camera has no pan/tilt", "Diese Kamera kann nicht schwenken"},
    {"camera not reachable", "Kamera nicht erreichbar"},
    {"login failed – check the camera account (user/password)",
     "Anmeldung fehlgeschlagen – Kamerakonto prüfen (Benutzer/Passwort)"},
    {"camera answered with HTTP ", "Kamera antwortete mit HTTP "},
    {"Login OK", "Anmeldung OK"},
    {" – pan/tilt supported", " – Schwenken unterstützt"},
    {" – no pan/tilt", " – ohne Schwenken"},
    {"Preset ", "Position "},

    // camera manager
    {"Name", "Name"},
    {"Show", "Anzeigen"},
    {"Edit", "Bearbeiten"},
    {"Remove", "Entfernen"},
    {"Add camera manually", "Kamera manuell hinzufügen"},
    {"Find cameras in your network", "Kameras im Netzwerk finden"},
    {"No cameras found. Make sure the camera is in the same network as this computer and that a Camera Account "
     "is set up in the Tapo app.",
     "Keine Kameras gefunden. Die Kamera muss im selben Netzwerk wie dieser Computer sein, und in der Tapo-App "
     "muss ein Kamerakonto eingerichtet sein."},
    {"ONVIF camera", "ONVIF-Kamera"},
    {"Add", "Hinzufügen"},
    {"Camera ", "Kamera "},
    {"Tapo cameras need a Camera Account for access from other apps: Tapo app > camera > Settings > Advanced "
     "Settings > Camera Account. Use those credentials here – not your TP-Link ID.",
     "Für den Zugriff aus anderen Programmen brauchen Tapo-Kameras ein Kamerakonto: Tapo-App > Kamera > "
     "Einstellungen > Erweiterte Einstellungen > Kamerakonto. Diese Zugangsdaten hier eintragen – nicht die "
     "TP-Link-ID."},

    // camera dialog
    {"Edit camera", "Kamera bearbeiten"},
    {"Add camera", "Kamera hinzufügen"},
    {"Password", "Passwort"},
    {"Advanced", "Erweitert"},
    {"HD stream path", "HD-Streampfad"},
    {"SD stream path", "SD-Streampfad"},
    {"Testing...", "Teste …"},
    {"Save", "Speichern"},
    {"Cancel", "Abbrechen"},

    // settings
    {"Language", "Sprache"},
    {"Decoder threads", "Decoder-Threads"},
    {"Switch HD/SD after errors", "HD/SD wechseln nach Fehlern"},
    {"If a stream fails this many times in a row, switch to the other one (0 = never).",
     "Schlägt ein Stream so oft hintereinander fehl, auf den anderen wechseln (0 = nie)."},
    {"Sound on at start", "Ton beim Start an"},
    {" (portable)", " (portabel)"},

    // help
    {"Arrow keys / WASD", "Pfeiltasten / WASD"},
    {"pan / tilt while held (Shift = fast)", "schwenken / neigen, solange gedrückt (Umschalt = schnell)"},
    {"Space", "Leertaste"},
    {"stop pan / tilt", "Schwenken stoppen"},
    {"switch HD / SD stream", "zwischen HD und SD wechseln"},
    {"sound on / off", "Ton an / aus"},
    {"snapshot (JPEG)", "Foto (JPEG)"},
    {"start / stop recording (MKV)", "Aufnahme starten / beenden (MKV)"},
    {"fullscreen", "Vollbild"},
    {"PgUp / PgDn", "Bild auf / Bild ab"},
    {"previous / next camera", "vorherige / nächste Kamera"},
    {"reconnect", "neu verbinden"},
    {"close dialog / leave fullscreen", "Dialog schließen / Vollbild verlassen"},
    {"Q / Ctrl+Q", "Q / Strg+Q"},
    {"quit", "beenden"},
    {"Not affiliated with TP-Link. Tapo is a trademark of TP-Link.",
     "Kein Produkt von TP-Link. Tapo ist eine Marke von TP-Link."},

    // toolbar and overlays (0.2.0)
    {"Switch camera (PgUp/PgDn)", "Kamera wechseln (Bild auf / Bild ab)"},
    {"Picture quality: HD = sharp, SD = saves bandwidth (H)", "Bildqualität: HD = scharf, SD = spart Bandbreite (H)"},
    {"Sound is off – click to turn on (M)", "Ton ist aus – klicken zum Einschalten (M)"},
    {"Sound is on – click to mute (M)", "Ton ist an – klicken zum Stummschalten (M)"},
    {"Save a photo of the current picture (P)", "Foto vom aktuellen Bild speichern (P)"},
    {"Stop recording (V)", "Aufnahme beenden (V)"},
    {"Record video to a local MKV file (V)", "Video lokal als MKV aufnehmen (V)"},
    {"Show pan/tilt control – or use the arrow keys / WASD (Shift = fast)",
     "Schwenksteuerung anzeigen – oder Pfeiltasten / WASD benutzen (Umschalt = schnell)"},
    {"Stream details (I)", "Stream-Details (I)"},
    {"Settings (F2)", "Einstellungen (F2)"},
    {"Leave fullscreen (F / F11 / double-click)", "Vollbild verlassen (F / F11 / Doppelklick)"},
    {"Fullscreen (F / F11 / double-click)", "Vollbild (F / F11 / Doppelklick)"},
    {"Keyboard shortcuts (F1)", "Tastenkürzel (F1)"},
    {"Resolution", "Auflösung"},
    {"Frame rate", "Bildrate"},
    {"Bit rate", "Datenrate"},
    {"Codec", "Codec"},
    {"Connected in", "Verbunden nach"},
    {"No picture", "Kein Bild"},
    {"Try again", "Erneut versuchen"},
    {"Drag the knob or hold an arrow", "Knopf ziehen oder Pfeil gedrückt halten"},

    // welcome screen
    {"Welcome to Tapo Desktop", "Willkommen bei Tapo Desktop"},
    {"Watch your Tapo cameras live on this computer. Let's set up your first camera.",
     "Sieh dir deine Tapo-Kameras live an diesem Computer an. Richten wir deine erste Kamera ein."},
    {"Find cameras", "Kameras suchen"},
    {"You need the Camera Account that you set up in the Tapo app.",
     "Du brauchst dafür das Kamerakonto, das du in der Tapo-App angelegt hast."},

    // camera manager (0.2.0)
    {"Your cameras", "Deine Kameras"},
    {"None yet – search your network or add a camera manually.",
     "Noch keine – durchsuche dein Netzwerk oder füge eine Kamera manuell hinzu."},
    {"Really remove this camera?", "Diese Kamera wirklich entfernen?"},
    {"Keep", "Behalten"},
    {"Open", "Öffnen"},
    {"on screen", "wird angezeigt"},
    {"Search network", "Netzwerk durchsuchen"},
    {"Searching...", "Suche läuft …"},
    {"Looking for cameras, this takes a few seconds...", "Suche nach Kameras, das dauert ein paar Sekunden …"},
    {"already added", "bereits hinzugefügt"},
    {"Close", "Schließen"},

    // camera dialog (0.2.0)
    {"Connection", "Verbindung"},
    {"e.g. Living room", "z. B. Wohnzimmer"},
    {"IP address or host name", "IP-Adresse oder Hostname"},
    {"Enter the IP address or host name of the camera.", "Trage die IP-Adresse oder den Hostnamen der Kamera ein."},
    {"Only the address, please – no spaces, no rtsp:// and no path.",
     "Bitte nur die Adresse – ohne Leerzeichen, ohne rtsp:// und ohne Pfad."},
    {"Only the address, please – the port is set under \"Advanced\".",
     "Bitte nur die Adresse – den Port stellst du unter „Erweitert“ ein."},
    {"That is not a valid IP address (example: 192.0.2.10).", "Das ist keine gültige IP-Adresse (Beispiel: 192.0.2.10)."},
    {"Camera Account", "Kamerakonto"},
    {"Not your TP-Link ID: create a Camera Account in the Tapo app under camera > Settings > Advanced Settings > "
     "Camera Account and enter it here.",
     "Nicht deine TP-Link-ID: Lege in der Tapo-App unter Kamera > Einstellungen > Erweiterte Einstellungen > "
     "Kamerakonto ein Kamerakonto an und trage es hier ein."},
    {"User name", "Benutzername"},
    {"Hide", "Verbergen"},
    {"The defaults fit all Tapo cameras. Change them only if you know you have to.",
     "Die Vorgaben passen für alle Tapo-Kameras. Ändere sie nur, wenn du weißt, dass es nötig ist."},
    {"RTSP port (video)", "RTSP-Port (Video)"},
    {"ONVIF port (pan/tilt)", "ONVIF-Port (Schwenken)"},
    {"Ports must be between 1 and 65535.", "Ports müssen zwischen 1 und 65535 liegen."},
    {"Test connection", "Verbindung testen"},

    // settings (0.2.0)
    {"General", "Allgemein"},
    {"Video & stream", "Video & Stream"},
    {"Control", "Steuerung"},
    {"Updates", "Updates"},
    {"About", "Über"},
    {"Language of the user interface.", "Sprache der Oberfläche."},
    {"Folder for photos and recordings", "Ordner für Fotos und Aufnahmen"},
    {"Photos (JPEG) and recordings (MKV) are saved here. Leave empty for the default folder.",
     "Hier landen Fotos (JPEG) und Aufnahmen (MKV). Leer lassen für den Standardordner."},
    {"Quality at start", "Qualität beim Start"},
    {"HD is sharper, SD needs less bandwidth and CPU.", "HD ist schärfer, SD braucht weniger Bandbreite und Rechenleistung."},
    {"Play the camera's microphone right away.", "Das Mikrofon der Kamera sofort wiedergeben."},
    {"Transport", "Übertragung"},
    {"TCP is robust. UDP has the lowest delay but needs good Wi-Fi.",
     "TCP ist robust. UDP hat die geringste Verzögerung, braucht aber gutes WLAN."},
    {"1 = lowest delay. 2 or more spreads the work on slow CPUs (about 1 frame more delay).",
     "1 = geringste Verzögerung. Ab 2 wird die Arbeit auf langsamen CPUs verteilt (ca. 1 Bild mehr Verzögerung)."},
    {"Connect timeout", "Wartezeit beim Verbinden"},
    {"How long to wait for the first picture.", "So lange wird auf das erste Bild gewartet."},
    {"Stall timeout", "Wartezeit bei Hängern"},
    {"Reconnect when no data arrived for this long.", "Neu verbinden, wenn so lange keine Daten ankommen."},
    {"Pan/tilt speed", "Schwenkgeschwindigkeit"},
    {"Speed for the arrow keys and the on-screen control. Hold Shift for full speed.",
     "Tempo für Pfeiltasten und Steuerung im Bild. Umschalt gedrückt halten für volles Tempo."},
    {"Invert directions", "Richtungen umkehren"},
    {"For cameras mounted upside down on the ceiling.", "Für Kameras, die kopfüber an der Decke hängen."},
    {"The stream reconnects briefly when you save a change here.",
     "Der Stream wird kurz neu verbunden, wenn du hier etwas änderst und speicherst."},
    {"Version", "Version"},
    {"Live view and pan/tilt control for Tapo cameras – local, without cloud.",
     "Livebild und Schwenksteuerung für Tapo-Kameras – lokal, ohne Cloud."},
    {"Keyboard shortcuts", "Tastenkürzel"},
    {"Project page", "Projektseite"},
    {"Configuration file", "Konfigurationsdatei"},
    {"Built with FFmpeg, SDL, Dear ImGui, ncnn and NanoDet – see THIRD_PARTY.md.",
     "Gebaut mit FFmpeg, SDL, Dear ImGui, ncnn und NanoDet – siehe THIRD_PARTY.md."},

    // updates
    {"Check for updates at startup", "Beim Start nach Updates suchen"},
    {"Asks GitHub once a day whether a new version exists.",
     "Fragt einmal am Tag bei GitHub nach, ob es eine neue Version gibt."},
    {"Install updates automatically", "Updates automatisch installieren"},
    {"New versions are downloaded in the background and used after the next restart.",
     "Neue Versionen werden im Hintergrund geladen und nach dem nächsten Neustart verwendet."},
    {"Installed version:", "Installierte Version:"},
    {"Check now", "Jetzt suchen"},
    {"Last checked: ", "Zuletzt gesucht: "},
    {"Not checked yet.", "Noch nicht gesucht."},
    {"Checking for updates...", "Suche nach Updates …"},
    {"You have the latest version.", "Du hast die neueste Version."},
    {"Version %s is available.", "Version %s ist verfügbar."},
    {"Version %s is available (skipped).", "Version %s ist verfügbar (übersprungen)."},
    {"Install", "Installieren"},
    {"Skip this version", "Diese Version überspringen"},
    {"Downloading version %s...", "Version %s wird heruntergeladen …"},
    {"Version %s is installed. Restart to use it.", "Version %s ist installiert. Starte neu, um sie zu verwenden."},
    {"Restart now", "Jetzt neu starten"},
    {"The update did not work. Please try again later.", "Das Update hat nicht geklappt. Versuch es später noch einmal."},
    {"Version %s is available, but it cannot be installed automatically here (the program folder is read-only). "
     "Please download it from the release page.",
     "Version %s ist verfügbar, lässt sich hier aber nicht automatisch installieren (der Programmordner ist "
     "schreibgeschützt). Lade sie bitte von der Release-Seite herunter."},
    {"Open page", "Seite öffnen"},
    {"Version %s is ready", "Version %s ist bereit"},
    {"Version %s is available", "Version %s ist verfügbar"},
    {"Restart", "Neu starten"},
    {"Details", "Details"},
    {"Later", "Später"},
    {"Restart failed – please start the program again yourself.",
     "Neustart fehlgeschlagen – bitte starte das Programm selbst neu."},
    {"Restart failed: ", "Neustart fehlgeschlagen: "},

    // help (0.2.0)
    {"Picture and sound", "Bild und Ton"},
    {"show / hide stream details", "Stream-Details ein- / ausblenden"},
    {"Pan and tilt", "Schwenken und Neigen"},
    {"Program", "Programm"},
    {"manage cameras", "Kameras verwalten"},
    {"settings", "Einstellungen"},
    {"this help", "diese Hilfe"},

    // zoom and magnifier (0.3.0)
    {"Zoom", "Zoom"},
    {"Mouse wheel", "Mausrad"},
    {"zoom in / out at the mouse pointer", "an der Mausposition hinein- / herauszoomen"},
    {"zoom in / out / show the whole picture", "hineinzoomen / herauszoomen / ganzes Bild zeigen"},
    {"Drag (zoomed in)", "Ziehen (gezoomt)"},
    {"move the picture", "Bildausschnitt verschieben"},
    {"L / hold right mouse button", "L / rechte Maustaste halten"},
    {"magnifier at the mouse pointer (mouse wheel = magnification)", "Lupe am Mauszeiger (Mausrad = Vergrößerung)"},
    {"Magnifier: enlarges the picture around the mouse pointer (L, or hold the right mouse button; mouse wheel = magnification)",
     "Lupe: vergrößert das Bild rund um den Mauszeiger (L oder rechte Maustaste halten; Mausrad = Vergrößerung)"},
    {"Show the whole picture (0)", "Ganzes Bild zeigen (0)"},

    // command line
    {"Menu entry installed: ", "Menüeintrag angelegt: "},
    {"unknown option: ", "unbekannte Option: "},
    {"live view and pan/tilt control for Tapo cameras", "Livebild und Schwenksteuerung für Tapo-Kameras"},

    // display modes, gallery
    {"All cameras", "Alle Kameras"},
    {"No video player found.", "Kein Videoplayer gefunden."},
    {"Could not move the file to the trash.", "Die Datei ließ sich nicht in den Papierkorb verschieben."},
    {"Moved to the trash", "In den Papierkorb verschoben"},
    {"Play", "Abspielen"},
    {"Show in folder", "Im Ordner anzeigen"},
    {"Move to trash…", "In den Papierkorb …"},
    {"Move this file to the trash?", "Diese Datei in den Papierkorb verschieben?"},
    {"Move to trash", "In den Papierkorb"},
    {"Back", "Zurück"},
    {"This photo cannot be displayed.", "Dieses Foto lässt sich nicht anzeigen."},
    {"All", "Alle"},
    {"Photos", "Fotos"},
    {"Recordings", "Aufnahmen"},
    {"Motion", "Bewegung"},
    {"%d files, %s", "%d Dateien, %s"},
    {"Nothing here yet. Photos (P) and recordings (V) appear in this list.", "Noch nichts vorhanden. Fotos (P) und Aufnahmen (V) erscheinen hier."},
    {"Open folder", "Ordner öffnen"},
    {"Gallery", "Galerie"},
    {"The grid always uses SD. Double-click a camera to see it in HD.", "Das Raster nutzt immer SD. Ein Doppelklick zeigt eine Kamera in HD."},
    {"Sound", "Ton"},
    {"Photo", "Foto"},
    {"Record", "Aufnahme"},
    {"Magnifier", "Lupe"},
    {"Show one camera (G)", "Eine Kamera zeigen (G)"},
    {"Show all cameras side by side (G)", "Alle Kameras nebeneinander zeigen (G)"},
    {"Grid", "Raster"},
    {"Mini window: small picture that stays in front (T)", "Mini-Fenster: kleines Bild, das im Vordergrund bleibt (T)"},
    {"Mini window", "Mini-Fenster"},
    {"Gallery: photos and recordings (B)", "Galerie: Fotos und Aufnahmen (B)"},
    {"Stream details", "Stream-Infos"},
    {"More", "Mehr"},
    {"Graphics card (VAAPI)", "Grafikkarte (VAAPI)"},
    {"Processor", "Prozessor"},
    {"off", "aus"},
    {"Decoded by", "Dekodiert von"},
    {"Page", "Seite"},
    {"The grid needs at least two cameras.", "Das Raster braucht mindestens zwei Kameras."},
    {"Back to the normal window (Esc, T or double-click)", "Zurück zum normalen Fenster (Esc, T oder Doppelklick)"},
    {"Display", "Anzeige"},
    {"adjust picture: straighten, filters, effects", "Bild anpassen: ausrichten, Filter, Effekte"},
    {"grid: all cameras side by side (double-click = one camera)", "Raster: alle Kameras nebeneinander (Doppelklick = eine Kamera)"},
    {"mini window (drag to move, corners to resize)", "Mini-Fenster (ziehen = verschieben, Ecken = Größe)"},
    {"gallery: photos and recordings", "Galerie: Fotos und Aufnahmen"},

    // picture panel
    {"Adjust picture: straighten, filters and effects (E)", "Bild anpassen: ausrichten, Filter und Effekte (E)"},
    {"Adjust picture", "Bild anpassen"},
    {"Close (E)", "Schließen (E)"},
    {"Straighten", "Ausrichten"},
    {"Automatic", "Automatisch"},
    {"Finds long edges in the picture and makes them level or upright", "Findet lange Kanten im Bild und stellt sie waagerecht oder senkrecht"},
    {"Draw line", "Linie ziehen"},
    {"Draw a line along something that should be level or upright, such as a shelf or a door frame",
     "Ziehe eine Linie entlang einer Kante, die waagerecht oder senkrecht sein soll, zum Beispiel an einem Regal oder Türrahmen"},
    {"Draw along an edge that should be level or upright. Right-click cancels.",
     "Ziehe entlang einer Kante, die waagerecht oder senkrecht sein soll. Rechtsklick bricht ab."},
    {"Double-click = 0°, Ctrl+click = type a number", "Doppelklick = 0°, Strg+Klick = Zahl eingeben"},
    {"Hide slanted edges", "Schräge Ränder ausblenden"},
    {"Enlarges the picture a little, so that no black corners are visible", "Vergrößert das Bild etwas, damit keine schwarzen Ecken zu sehen sind"},
    {"Turn left by 90°", "Um 90° nach links drehen"},
    {"Turn right by 90°", "Um 90° nach rechts drehen"},
    {"Mirror left and right", "Links und rechts spiegeln"},
    {"Mirror top and bottom", "Oben und unten spiegeln"},
    {"No clear edges found. Use \"Draw line\" or the slider instead.",
     "Keine deutlichen Kanten gefunden. Nutze stattdessen „Linie ziehen“ oder den Regler."},
    {"Straightened by %.1f°", "Um %.1f° ausgerichtet"},
    {"Filters", "Filter"},
    {"Original", "Original"},
    {"Clear", "Klar"},
    {"Night", "Nacht"},
    {"Haze", "Dunst"},
    {"Vivid", "Kräftig"},
    {"Automatic contrast", "Automatischer Kontrast"},
    {"Uses the full range from black to white, e.g. in fog or at dusk",
     "Nutzt den ganzen Bereich von Schwarz bis Weiß, zum Beispiel bei Nebel oder Dämmerung"},
    {"Brightness", "Helligkeit"},
    {"Contrast", "Kontrast"},
    {"Shadows", "Schatten"},
    {"Local contrast", "Lokaler Kontrast"},
    {"Sharpness", "Schärfe"},
    {"Noise reduction", "Rauschminderung"},
    {"Saturation", "Sättigung"},
    {"Colour temperature", "Farbtemperatur"},
    {"Effect", "Effekt"},
    {"None", "Keiner"},
    {"Black and white", "Schwarz-Weiß"},
    {"Sepia", "Sepia"},
    {"Negative", "Negativ"},
    {"Night vision green", "Nachtsicht-Grün"},
    {"False colours", "Falschfarben"},
    {"Hold: original", "Halten: Original"},
    {"Shows the camera's own picture while the button is held", "Zeigt das unveränderte Kamerabild, solange der Knopf gedrückt ist"},
    {"Reset all", "Alles zurücksetzen"},
    {"Applies to this camera only. Recordings always contain the camera's original picture.",
     "Gilt nur für diese Kamera. Aufnahmen enthalten immer das Originalbild der Kamera."},

    // saved positions
    {"Right-click: rename, update, delete", "Rechtsklick: umbenennen, ersetzen, löschen"},
    {"Rename…", "Umbenennen …"},
    {"Replace with current position…", "Durch aktuelle Position ersetzen …"},
    {"Delete…", "Löschen …"},
    {"Position", "Position"},
    {"Save the current position", "Aktuelle Position speichern"},
    {"Saves where the camera is looking right now. The camera itself keeps the position.",
     "Speichert, wohin die Kamera gerade blickt. Die Position liegt in der Kamera selbst."},
    {"The camera briefly moves to this position and back, because it can only store the name together with the position.",
     "Die Kamera fährt kurz zu dieser Position und zurück, denn sie kann den Namen nur zusammen mit der Position speichern."},
    {"The position is deleted on the camera, so other apps lose it as well.",
     "Die Position wird in der Kamera gelöscht und fehlt danach auch in anderen Apps."},
    {"The saved position is replaced with where the camera is looking right now.",
     "Die gespeicherte Position wird durch die aktuelle Blickrichtung ersetzt."},
    {"Delete", "Löschen"},
    {"Replace", "Ersetzen"},
    {"Save position", "Position speichern"},
    {"Rename position", "Position umbenennen"},
    {"Replace position", "Position ersetzen"},
    {"Delete position", "Position löschen"},
    {"Position renamed", "Position umbenannt"},
    {"Position saved", "Position gespeichert"},
    {"Position updated", "Position ersetzt"},
    {"Position deleted", "Position gelöscht"},
    {"The camera refused the change.", "Die Kamera hat die Änderung abgelehnt."},
    {"Not renamed: the camera does not report the saved position, so it could not be protected.",
     "Nicht umbenannt: Die Kamera meldet die gespeicherte Position nicht, sie wäre daher nicht geschützt."},
    {"Not renamed: the camera did not reach the position.", "Nicht umbenannt: Die Kamera hat die Position nicht erreicht."},
    {"Renamed, but the saved position could not be confirmed. Please check it.",
     "Umbenannt, aber die gespeicherte Position ließ sich nicht bestätigen. Bitte prüfen."},
    {"Save positions with + in the control pad and recall them with keys 1 to 8. Right-click a position to rename or delete it.",
     "Speichere Positionen im Steuerfeld mit + und rufe sie mit den Tasten 1 bis 8 auf. Ein Rechtsklick auf eine Position benennt sie um oder löscht sie."},
    {"go to saved position (right-click in the control pad to edit)", "gespeicherte Position anfahren (bearbeiten: Rechtsklick im Steuerfeld)"},

    // keyring
    {"Waiting for the keyring…", "Warte auf den Schlüsselbund …"},
    {"stored in the keyring", "im Schlüsselbund gespeichert"},
    {"Passwords in the keyring", "Passwörter im Schlüsselbund"},
    {"Stores camera passwords encrypted in the desktop's keyring instead of the configuration file.",
     "Speichert Kamera-Passwörter verschlüsselt im Schlüsselbund des Desktops statt in der Konfigurationsdatei."},
    {"Not available in portable mode or with --config: passwords stay in the configuration file.",
     "Im portablen Modus und mit --config nicht verfügbar: Passwörter bleiben in der Konfigurationsdatei."},
    {"No keyring found (libsecret): passwords stay in the configuration file.",
     "Kein Schlüsselbund gefunden (libsecret): Passwörter bleiben in der Konfigurationsdatei."},
    {"Store passwords safely?", "Passwörter sicher speichern?"},
    {"Your camera passwords are in the configuration file as plain text. They can move to the encrypted keyring of your desktop. You can change this in the settings at any time.",
     "Deine Kamera-Passwörter stehen im Klartext in der Konfigurationsdatei. Sie können in den verschlüsselten Schlüsselbund deines Desktops umziehen. In den Einstellungen lässt sich das jederzeit ändern."},
    {"Use keyring", "Schlüsselbund nutzen"},
    {"No, thanks", "Nein, danke"},
    {"Not all passwords could be read from the keyring. Nothing was changed.",
     "Nicht alle Passwörter ließen sich aus dem Schlüsselbund lesen. Es wurde nichts geändert."},
    {"The password is missing in the keyring. Please enter it again under \"Edit camera\".",
     "Das Passwort fehlt im Schlüsselbund. Bitte gib es unter „Kamera bearbeiten“ neu ein."},
    {"The keyring is locked or not available.", "Der Schlüsselbund ist gesperrt oder nicht verfügbar."},
    {"The keyring did not accept the password. It stays in the configuration file.",
     "Der Schlüsselbund hat das Passwort nicht angenommen. Es bleibt in der Konfigurationsdatei."},

    // video settings
    {"Photos as displayed", "Fotos wie angezeigt"},
    {"Photos include straightening, filters and effects. Off: the camera's original picture.",
     "Fotos enthalten Ausrichtung, Filter und Effekte. Aus: das Originalbild der Kamera."},
    {"Cannot read the configuration, changes will not be saved: ",
     "Die Konfiguration ist nicht lesbar, Änderungen werden nicht gespeichert: "},
    {"The graphics driver stopped responding. Decoding on the graphics card is now off.",
     "Der Grafiktreiber reagierte nicht mehr. Das Dekodieren auf der Grafikkarte ist jetzt aus."},
    {"Decode on the graphics card", "Auf der Grafikkarte dekodieren"},
    {"Lowers the processor load in HD (VAAPI, Intel and AMD). If it does not work, the processor takes over.",
     "Entlastet den Prozessor bei HD (VAAPI, Intel und AMD). Klappt es nicht, übernimmt der Prozessor."},

    // motion
    {"Motion detected at ", "Bewegung erkannt um "},
    {"Notification", "Benachrichtigung"},
    {"Record clip", "Clip aufnehmen"},
    {"Connected, waiting for motion", "Verbunden, wartet auf Bewegung"},
    {"Detection", "Erkennung"},
    {"Person", "Mensch"},
    {"Cat", "Katze"},
    {"Dog", "Hund"},
    {"Bird", "Vogel"},
    {"Animal", "Tier"},
    {"People", "Menschen"},
    {"Animals", "Tiere"},
    {" detected at ", " erkannt um "},
    {"Detection off", "Erkennung aus"},
    {"Detection on: people and animals get a frame", "Erkennung an: Menschen und Tiere bekommen einen Rahmen"},
    {"Detection on – notifications and clips now only for people and animals",
     "Erkennung an – Meldungen und Clips jetzt nur noch bei Menschen und Tieren"},
    {"Detection is on – click to turn off (K)", "Erkennung ist an – Klick schaltet sie aus (K)"},
    {"Detect people and animals in the picture (K)", "Menschen und Tiere im Bild erkennen (K)"},
    {"Detect people and animals", "Menschen und Tiere erkennen"},
    {"detect people and animals", "Menschen und Tiere erkennen"},
    {"automatic zoom: follows people and animals", "Automatischer Zoom: folgt Menschen und Tieren"},
    {"Automatic zoom on: the picture follows people and animals", "Automatischer Zoom an: Das Bild folgt Menschen und Tieren"},
    {"Automatic zoom off", "Automatischer Zoom aus"},
    {"This program has to be running for notifications and clips. Pictures are examined on this computer only.",
     "Für Meldungen und Clips muss dieses Programm laufen. Die Bilder werden nur auf diesem Computer ausgewertet."},
    {"Looks for them in the camera picture. Needs some processor time.", "Sucht sie im Kamerabild. Braucht etwas Rechenzeit."},
    {"Looks for", "Sucht nach"},
    {"Small animals too", "Auch Kleintiere"},
    {"Rabbits, guinea pigs, hedgehogs and the like, once they move. Other moving things may be taken for an animal.",
     "Kaninchen, Meerschweinchen, Igel und Ähnliches, sobald sie sich bewegen. Auch andere bewegte Dinge können dann als Tier gelten."},
    {"Only for people and animals", "Nur bei Menschen und Tieren"},
    {"Off: any motion that the camera reports counts as well.", "Aus: Auch jede Bewegung zählt, die die Kamera meldet."},
    {"Detection is running", "Erkennung läuft"},
    {"Here the camera itself detects motion; switch that on in the Tapo app.",
     "Hier erkennt die Kamera selbst die Bewegung. Schalte das in der Tapo-App ein."},
    {"The detection could not be started.", "Die Erkennung ließ sich nicht starten."},
    {"Frames in the picture", "Rahmen im Bild"},
    {"Marks people and animals. Photos and recordings stay without frames.",
     "Markiert Menschen und Tiere. Fotos und Aufnahmen bleiben ohne Rahmen."},
    {"Sensitivity", "Empfindlichkeit"},
    {"High also finds small and hidden things, but is wrong more often.",
     "Hoch findet auch Kleines und Verdecktes, irrt sich aber öfter."},
    {"Low", "Niedrig"},
    {"Normal", "Normal"},
    {"High", "Hoch"},
    {"Picture in notifications", "Bild in Meldungen"},
    {"Shows who or what was recognised.", "Zeigt, wer oder was erkannt wurde."},
    {"Quiet hours", "Ruhezeit"},
    {"No notifications in this time. Clips are still recorded.", "In dieser Zeit keine Meldungen. Clips werden weiter aufgenommen."},
    {"From", "Von"},
    {"To", "Bis"},
    {"Start at login", "Beim Anmelden starten"},
    {"Starts in the background, minimised. Messages and clips then work without opening the program.",
     "Startet minimiert im Hintergrund. Meldungen und Clips funktionieren dann, ohne dass du das Programm öffnest."},
    {"The program is already running.", "Das Programm läuft bereits."},
    {"Could not change the start at login.", "Der Start beim Anmelden ließ sich nicht ändern."},
    {"This camera does not report motion to other programs (no ONVIF events).",
     "Diese Kamera meldet anderen Programmen keine Bewegung (keine ONVIF-Ereignisse)."},
    {"No connection: ", "Keine Verbindung: "},
    {"The camera has no free connection. Clips are only possible while it is displayed.",
     "Die Kamera hat keine freie Verbindung. Clips sind nur möglich, solange sie angezeigt wird."},
    {"The desktop does not accept notifications.", "Der Desktop nimmt keine Benachrichtigungen an."},
    {"Pause between notifications", "Abstand zwischen Meldungen"},
    {"At most one notification per camera in this time.", "Höchstens eine Meldung je Kamera in dieser Zeit."},
    {"Clip starts before the motion", "Vorlauf vor der Bewegung"},
    {"Clip ends after the motion", "Nachlauf nach der Bewegung"},
    {"Storage for clips", "Speicher für Clips"},
    {"The oldest motion clips are deleted when the limit is reached. Photos and your own recordings are never deleted.",
     "Ist die Grenze erreicht, werden die ältesten Bewegungsclips gelöscht. Fotos und eigene Aufnahmen werden nie gelöscht."},
    {"no limit", "unbegrenzt"},
    {"Test notification", "Testmeldung senden"},
    {"Notifications work.", "Benachrichtigungen funktionieren."},
    {"the camera named a foreign address for events", "die Kamera nennt für Ereignisse eine fremde Adresse"},
    {"Motion clips are paused: less than 1 GB of disk space left", "Bewegungsclips pausieren: weniger als 1 GB Speicherplatz frei"},

    // command line
    {"Usage: tapo-desktop [options]\n"
     "  --config FILE      use this configuration file\n"
     "  --portable         keep the configuration next to the executable (tapo-desktop.ini)\n"
     "  --camera N         start with camera number N (1 = first)\n"
     "  --fullscreen       start in fullscreen\n"
     "  --grid             start with all cameras side by side\n"
     "  --minimized        start in the background\n"
     "  --lang de|en       user interface language (default: German)\n"
     "  --no-update        do not look for a new version at startup\n"
     "  --install-desktop  add a menu entry for the current user\n"
     "  --verbose          print FFmpeg diagnostics\n"
     "  --version, --help\n\n"
     "Configuration is stored in ~/.config/tapo-desktop/config.ini (or tapo-desktop.ini\n"
     "next to the executable in portable mode). Press F1 in the app for keyboard shortcuts.\n",
     "Aufruf: tapo-desktop [Optionen]\n"
     "  --config DATEI     diese Konfigurationsdatei verwenden\n"
     "  --portable         Konfiguration neben der Programmdatei speichern (tapo-desktop.ini)\n"
     "  --camera N         mit Kamera Nummer N starten (1 = erste)\n"
     "  --fullscreen       im Vollbild starten\n"
     "  --grid             mit allen Kameras nebeneinander starten\n"
     "  --minimized        im Hintergrund starten\n"
     "  --lang de|en       Sprache der Oberfläche (Standard: Deutsch)\n"
     "  --no-update        beim Start nicht nach einer neuen Version suchen\n"
     "  --install-desktop  Menüeintrag für den aktuellen Benutzer anlegen\n"
     "  --verbose          FFmpeg-Diagnose ausgeben\n"
     "  --version, --help\n\n"
     "Die Konfiguration liegt in ~/.config/tapo-desktop/config.ini (im portablen Modus in\n"
     "tapo-desktop.ini neben der Programmdatei). F1 in der App zeigt die Tastenkürzel.\n"},
};

std::atomic<int> g_lang{0};  // index into languages()

}  // namespace

const std::vector<Language>& languages() {
    static const std::vector<Language> l = {{"de", "Deutsch"}, {"en", "English"}};
    return l;
}

void set_language(const std::string& code) {
    const auto& l = languages();
    for (size_t i = 0; i < l.size(); i++)
        if (code == l[i].code) {
            g_lang = (int)i;
            return;
        }
    g_lang = 0;
}

std::string language() { return languages()[g_lang].code; }

const char* tr(const char* en) {
    if (g_lang != 0) return en;  // English = source language
    auto it = kGerman.find(en);
    return it == kGerman.end() ? en : it->second;
}
