# Tapo Desktop Client

[Deutsch](README.md) · **English**

A lightweight, low-latency desktop viewer for **TP-Link Tapo** cameras on Linux. It can
**pan and tilt** the camera, finds cameras **automatically on your network**, and saves
snapshots and recordings locally.

It ships as a **single file**: there is nothing to install and no dependencies. It runs on
practically any current 64-bit Linux desktop, for example Ubuntu 20.04+, Zorin OS 16+,
Linux Mint 20+, Debian 11+ and Fedora 32+.

Current version: **0.5.0**. New in this version: detection of people and animals, automatic zoom,
quiet hours and start at login. See the [changelog](CHANGELOG.md#english) for all changes.

The user interface is in German by default. Switch it under **Einstellungen > Sprache >
English**, or start the program with `--lang en`.

## Step by step: getting your camera picture

All you need is your phone with the Tapo app and your Linux computer. Both must be on the
**same Wi-Fi / home network** as the camera.

### Step 1: Create a camera account in the Tapo app

Tapo cameras only let other programs in with a separate login, the **Camera Account**. This
is **not** your regular TP-Link account that you use to sign in to the app.

1. Open the **Tapo app** on your phone.
2. Tap your **camera** so that the live view appears.
3. Tap the **gear icon** (settings) in the top right corner.
4. Tap **Advanced Settings**.
5. Tap **Camera Account**.
6. Choose a **user name** and a **password** and enter both. Depending on the app version,
   the password must be at least 6 to 8 characters long.
7. Tap **Save** and **write both down**, because you will need them in a moment.

If you have several cameras, repeat this for each one. Using the same credentials
everywhere is the easiest option.

### Step 2: Download the program

1. Open the [**Releases**](https://github.com/m3rtl/tapo-desktop-client-linux/releases) page.
2. Under the newest entry, download the file **`tapo-desktop-x86_64-linux`**.
3. Put the file wherever you like, for example in a new folder "Tapo" in your home folder.

### Step 3: Make the program executable (only once)

1. In the file manager, **right-click** the file and choose **Properties**.
2. Turn on **"Executable as Program"** (or "Allow executing file as program"). Depending on
   your system, it is on the **Permissions** tab.
3. Close the window.

You can also do this in a terminal: `chmod +x tapo-desktop-x86_64-linux`

### Step 4: Start the program and add your camera

1. **Double-click** the file. A window opens, and the camera manager (**"Kameras"** in
   German, **"Cameras"** in English) starts scanning your network right away.
2. After a few seconds your camera appears in the list, for example "C200". Click **Add**
   next to it.
3. Enter the **user** and **password** from step 1. You can change the name to anything you
   like, for example "Living room".
4. Click **Test login**. A green **"Login OK"** means everything is fine.
5. Click **Save**. After a few seconds you see the live picture.

Next time there is nothing to enter, because the program remembers your cameras.

### Step 5: Using it

- **Move the camera:** hold the **arrow keys** or use the pad in the bottom right corner.
  Hold **Shift** to move faster.
- **Fullscreen:** double-click the picture or press **F**. **Esc** brings you back.
- **Zoom:** turn the **mouse wheel** over the picture. Drag with the left mouse button to move
  the view; key **0** shows the whole picture again.
- **Magnifier:** key **L** or the magnifier button in the toolbar, or hold the right mouse
  button. The mouse wheel then changes the magnification.
- **Snapshot:** press **P** or use the snapshot button in the toolbar.
- **Recording:** press **V**. Snapshots and videos are saved in `Videos/Tapo Desktop` in
  your home folder.
- **Straighten and improve the picture:** press **E** to open "Adjust picture". **Automatic**
  levels a tilted picture. If that does not fit, choose **Draw line** and drag along an edge
  that should be horizontal or vertical. Filters, sliders and effects are below.
- **Several cameras at once:** press **G**. Click to select a camera, double-click to open it large.
- **Mini window:** press **T** for a small always-on-top window with just the picture.
- **Presets:** the **+** in the control pad stores the current view in the camera. Right-click a
  preset to rename, replace or delete it.
- **Detect people and animals:** key **K**. With **Z** the zoom follows them automatically.
- **Gallery:** press **B** to see your snapshots and recordings.
- **Sound:** press **M**.
- **Stream info:** press **I** to show or hide technical details about the running stream.
- **Settings:** press **F2** or use the gear icon in the toolbar.
- The floating toolbar at the bottom of the picture fades out after a few seconds. Move the
  mouse briefly and it comes back.
- **F1** shows all keyboard shortcuts.

### Optional: add it to your application menu

Open a terminal in the folder that contains the file and run:

```sh
./tapo-desktop-x86_64-linux --install-desktop
```

"Tapo Desktop" now appears in your application menu. If you move the file later, run the
command again.

### If something doesn't work

| Problem | Solution |
|---|---|
| "No cameras found" | The computer and the camera must be on the same network, so not a guest Wi-Fi. Alternatively, use "Add camera manually" and enter the IP address. You can find it in the Tapo app under camera > gear icon > Device Info. |
| "Login failed" | Use the user name and password of the **Camera Account** (step 1), not your TP-Link login. After several failed attempts the camera locks you out briefly, so wait a few minutes. |
| Picture stutters or freezes | Press **H** to switch to the smaller SD stream. The program also switches on its own when HD keeps failing. |
| Arrow keys move the wrong way | Enable "Invert directions (ceiling mount)" in the **Settings**. |

Tip: Set up your router so that the camera always gets the same IP address. Depending on
the router, this is called "DHCP reservation" or "always assign the same IP address".

## Automatic updates

The program checks GitHub **at most once a day** for a new version. If there is one, it
downloads the file, verifies it against its checksum (SHA-256, from the release's
`SHA256SUMS` file) and replaces itself. After that, one click on **"Restart now"** is all it
takes to use the new version.

- **Turn it off:** under **Settings > Updates** (the startup check and the automatic
  installation can be switched off separately) or with the `--no-update` option.
- **Requirement:** `curl` or `wget` must be installed. The program has no encryption for
  internet connections of its own and calls one of these tools.
- **The folder must be writable:** replacing the file only works if you may write to the
  folder that contains the program. If not, the program shows a note with a link to the
  [releases page](https://github.com/m3rtl/tapo-desktop-client-linux/releases), and you
  download the new file by hand.

## Features

- **Live view over RTSP** with minimal buffering. Decoding is done on the CPU with FFmpeg,
  scaling on the GPU through SDL2/OpenGL.
- **HD / SD switching** (`stream1` / `stream2`). If a stream fails repeatedly, the app
  automatically falls back to the other one. Stalled streams reconnect on their own.
- **Pan / tilt** over ONVIF, for example on the C200, C210, C220 and C500: use the keys or
  the on-screen pad, with Shift for full speed. **Presets** you saved in the Tapo app are
  recalled with keys 1–8.
- **Straightening** (new in 0.4.0): automatic, by drawing a line or by hand up to ±45°, plus
  quarter turns and mirroring. Stored per camera.
- **Filters and effects** (new in 0.4.0): presets Clear, Night, Haze and Vivid, automatic
  contrast, sliders for brightness, contrast, shadows, local contrast, sharpness, noise reduction,
  saturation and color temperature. Effects: grayscale, sepia, negative, night vision and heat map
  (a coloring, not a temperature measurement). Snapshots show the edited picture (can be turned
  off); recordings always contain the camera's original.
- **Grid view** (new in 0.4.0): several cameras at once in SD, up to 3×3 per page.
- **Mini window** (new in 0.4.0) that stays on top.
- **Detection of people and animals** (new in 0.5.0, off by default): key **K** switches it on for the
  displayed camera. Pictures are examined on your computer only. With a still picture this takes hardly any
  processor time, with movement up to half of one core on a fast machine. Person, cat, dog and bird are
  named, anything else is called "animal". Small animals such as rabbits, guinea pigs and hedgehogs count once
  they move; another moving object may then be taken for an animal (switch off with **Small animals too**).
  When something small or distant moves, the program takes an enlarged second look there. Like all image
  recognition it is wrong now and then, above all in the dark; do not rely on it as an alarm system.
- **Notifications and clips** (off by default): a desktop notification, optionally with a picture and with a
  clip including pre-roll. Enable them per camera under **Settings > Detection**. With detection on, only
  people and animals count (can be changed). Without it, any motion that the camera reports counts; motion
  detection must then be enabled in the Tapo app. This program must be running, most easily with **Settings >
  General > Start at login**. Quiet hours without notifications can be set. When the storage limit is reached
  (10 GB by default), the **oldest motion clips are deleted**; snapshots and your own recordings stay.
- **Automatic zoom** (new in 0.5.0): key **Z**, the picture follows people and animals.
- **Gallery** (new in 0.4.0) for snapshots, recordings and clips. Deleting moves files to the trash.
- **Managing presets** (new in 0.4.0): save, rename, replace and delete. Renaming makes the camera
  move to the preset and back.
- **Decoding on the graphics card** (new in 0.4.0, off by default) through VAAPI for Intel and AMD.
  The CPU takes over if it fails.
- **Digital zoom** (new in 0.3.0) up to 8× at the mouse pointer; drag to move the view.
- **Mouse magnifier** (new in 0.3.0): a round lens at the pointer, 1.5× to 8×. Snapshots and
  recordings always contain the whole picture, regardless of zoom and magnifier.
- **Auto-discovery** through ONVIF WS-Discovery. When multicast is blocked, the app also
  scans the local /24 network for the ONVIF port.
- **Multiple cameras**, stored locally.
- **Snapshots** (JPEG) and **recording** (MKV). Recording copies the stream without
  re-encoding, so it costs almost no CPU.
- Camera audio (G.711) with mute.
- Fullscreen, auto-hiding controls, and a portable mode for USB sticks.
- User interface in **German** (default) and **English**.
- **Modern interface** (new in 0.2.0): dark theme, floating toolbar at the bottom of the
  picture, a welcome screen while no camera is set up, settings in categories (General, Video &
  stream, Control, Updates, About) and camera dialogs that check your input as you type.
- **Stream info** (key **I**) shows details about the running stream.
- **Automatic updates** from GitHub, see above.
- **Faster start:** codec data is taken straight from the camera's announcement instead of
  probing the stream. Also lower latency, less CPU use when idle and calmer reconnecting.

## Keyboard shortcuts

| Key | Action |
|---|---|
| Arrow keys / WASD | pan / tilt while held (Shift = fast) |
| Space | stop pan / tilt |
| 1 – 8 | go to preset |
| H / Tab | switch HD / SD |
| M | sound on / off |
| P | snapshot |
| V | start / stop recording |
| I | stream info on / off |
| F / F11 / double-click | fullscreen |
| PgUp / PgDn | previous / next camera |
| R | reconnect |
| Mouse wheel | zoom at the mouse pointer |
| + / − / 0 | zoom in / out / whole picture |
| Drag (zoomed in) | move the picture |
| E | adjust picture: straighten, filters, effects |
| K | detect people and animals on / off |
| Z | automatic zoom to people and animals on / off |
| G | grid view on / off |
| T | mini window on / off |
| B | gallery |
| L / hold right mouse button | magnifier at the mouse pointer (mouse wheel = magnification) |
| C | manage cameras |
| F2 | settings |
| F1 | help |
| Esc | close dialog / leave fullscreen |
| Q / Ctrl+Q | quit |

While a dialog is open, most keys are inactive; only Esc, F1, F11 and Ctrl+Q still work.

## Command line

```
--config FILE      use this configuration file
--portable         keep the configuration next to the executable (tapo-desktop.ini)
--camera N         start with camera N (1 = first)
--grid             start with the grid view
--fullscreen       start in fullscreen
--minimized        start in the background
--lang de|en       user interface language (default: German)
--no-update        do not look for a new version at startup
--install-desktop  add a menu entry for the current user
--verbose          print FFmpeg diagnostics
--version, --help  show the version or the help
```

## Where data is stored

| What | Where |
|---|---|
| Cameras and settings | `~/.config/tapo-desktop/config.ini` (file mode 0600) |
| Portable mode | `tapo-desktop.ini` next to the executable. It is used automatically if it exists. |
| Snapshots and recordings | `~/Videos/Tapo Desktop/` (configurable), motion clips in the subfolder `Bewegung` |
| Passwords, if you like | your desktop's keyring |

Camera passwords are stored **in plain text** in that file, readable only by your user. If your
desktop has a keyring (GNOME Keyring, KWallet), the app asks once whether to move them there. You
can change that at any time under **Settings > General**. Version 0.3.0 and older cannot read
passwords from the keyring, so turn it off first if you want to go back. The
app never connects to anything except the cameras you add. There is no cloud and no telemetry. The
only other connection is the update check at GitHub (at most once a day; turn it off under
**Settings > Updates** or with `--no-update`).

**Portable mode**, for example for a USB stick or a second computer: put the executable and
a `tapo-desktop.ini` in the same folder. The program then reads and saves its settings
there. See [config.example.ini](config.example.ini) for an example.

## Building

The release binary is built with [Zig](https://ziglang.org) as a C/C++ cross-compiler
targeting glibc 2.31. FFmpeg (only RTSP, H.264/H.265, G.711, MJPEG and Matroska), ncnn, SDL2 and
Dear ImGui are linked statically. SDL loads X11, OpenGL, PulseAudio/PipeWire and ALSA at
runtime, as every desktop provides them.

```sh
./build.sh          # downloads and checksum-verifies all sources, result: dist/tapo-desktop
```

Requirements: a Debian/Ubuntu-based host (it uses `apt-get download` to fetch header
packages), `curl`, `cmake`, `make`, `pkg-config` and a C compiler for building nasm. The first build takes
a few minutes. GitHub Actions builds a release automatically for every `v*` tag.

**Adding a language:** add a translation table to `src/i18n.cpp` and register the
language in `languages()`.

## Limitations

- Linux x86-64 only. Wayland sessions work through XWayland.
- SD-card playback from the camera is not supported, because Tapo uses a proprietary
  protocol for it.
- Only local network access, no Tapo cloud.

## License

MIT, see [LICENSE](LICENSE). Third-party components are listed in
[THIRD_PARTY.md](THIRD_PARTY.md). FFmpeg is LGPL-2.1: `build.sh` rebuilds the program from
source with any FFmpeg version you like.

*Not affiliated with or endorsed by TP-Link. "Tapo" is a trademark of TP-Link.*
