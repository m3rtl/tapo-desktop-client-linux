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
    {"go to preset (set up in the Tapo app)", "gespeicherte Position anfahren (in der Tapo-App angelegt)"},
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
    {"Saved positions (keys 1 to 8) are set up in the Tapo app.",
     "Gespeicherte Positionen (Tasten 1 bis 8) legst du in der Tapo-App an."},
    {"The stream reconnects briefly when you save a change here.",
     "Der Stream wird kurz neu verbunden, wenn du hier etwas änderst und speicherst."},
    {"Version", "Version"},
    {"Live view and pan/tilt control for Tapo cameras – local, without cloud.",
     "Livebild und Schwenksteuerung für Tapo-Kameras – lokal, ohne Cloud."},
    {"Keyboard shortcuts", "Tastenkürzel"},
    {"Project page", "Projektseite"},
    {"Configuration file", "Konfigurationsdatei"},
    {"Built with FFmpeg, SDL and Dear ImGui – see THIRD_PARTY.md.",
     "Gebaut mit FFmpeg, SDL und Dear ImGui – siehe THIRD_PARTY.md."},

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
    {"Usage: tapo-desktop [options]\n"
     "  --config FILE      use this configuration file\n"
     "  --portable         keep the configuration next to the executable (tapo-desktop.ini)\n"
     "  --camera N         start with camera number N (1 = first)\n"
     "  --fullscreen       start in fullscreen\n"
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
