# CCKBDScreenSaver

**Ken Burns slideshow screen saver for Windows 10 / 11**

CCKBDScreenSaver shows your photos as a smooth slideshow with the *Ken Burns effect*: every picture slowly zooms and pans, and pictures change with one of eight transitions. Rendering is done on the GPU with Direct2D, so the motion is smooth and v-synced, even on 4K displays and multi-monitor setups.

CCKBDScreenSaver is based on the ideas of the discontinued *MotionPicture Screen Saver* by Greg Stitt.

![Settings dialog](docs/settings-dialog.png)

---

## Contents

1. [Features](#1-features)
2. [Requirements](#2-requirements)
3. [Installation](#3-installation)
4. [Settings reference](#4-settings-reference)
5. [Multi-monitor behaviour](#5-multi-monitor-behaviour)
6. [Command line](#6-command-line)
7. [Building](#7-building)
8. [Architecture](#8-architecture)
9. [Troubleshooting and log file](#9-troubleshooting-and-log-file)
10. [Testing](#10-testing)
11. [License](#11-license)

---

## 1. Features

### Pictures
- JPEG and PNG pictures from one folder (`.jpg`, `.jpeg`, `.jpe`, `.jfif`, `.png`)
- Optionally including all subfolders. Hidden and system folders as well as folder links (junctions, symbolic links) are skipped, which prevents loops and duplicates.
- Order: *Sequential* (natural sort, like Explorer; with subfolders folder by folder), *Random* (never the same picture twice in a row) or *Shuffle* (every picture once per round)
- Display time per picture: 2 to 300 seconds
- *Resume*: with sequential order, the next start continues where the slideshow stopped
- EXIF orientation is applied, so photos taken in portrait orientation are shown upright
- Unreadable or damaged files are skipped automatically

### Display modes
- *Fill the screen*: the picture covers the screen and is cropped where necessary (default)
- *Whole picture, blurred background*: the full picture on a blurred, darkened copy of itself
- *Whole picture, black borders*
- *Stretch to the screen*: distorts the picture to the screen's aspect ratio

### Motion (Ken Burns effect)
- Zoom speed, maximum pan speed, maximum zoom and quality are adjustable
- *Always pan across the entire picture*: panoramas and portrait pictures travel from one end to the other
- *Prefer the upper part of the picture*: the motion focuses on the upper third, where faces usually are in portraits
- *Zoom towards areas with many details*: each picture is analysed for regions with high detail (faces, people, structures). The motion zooms towards one of them instead of a random point. This works through image analysis, without AI.
- *Smooth acceleration*: optional ease-in / ease-out of the motion
- Pictures are decoded at the resolution actually needed. This avoids shimmering when zooming and keeps memory usage low.

### Transitions
Each picture uses a transition chosen at random from the enabled ones, with an adjustable duration (0.4 to 4 s):

| Transition | Description |
|---|---|
| Crossfade | Classic dissolve |
| Dip to black | Fade out to black, fade in the next picture |
| Soft wipe | A soft edge moves across the screen (4 directions) |
| Push | The new picture pushes the old one off the screen (4 directions) |
| Zoom | "Zoom through": the old picture flies towards the viewer, the new one settles in |
| Blur | The old picture dissolves into blur, the new one comes into focus |
| Iris | A soft circle opens from a point near the center |
| Blinds | Venetian blinds open one after another |

The Ken Burns motion continues during the transitions, so movement never stops.

### Overlays
- Clock and date (in the user's regional format)
- File name, date taken (EXIF) and picture counter ("17 / 342"). Picture information fades together with the picture.
- Position (any corner), size (small / medium / large), optionally on the primary monitor only
- Text with a soft shadow, readable on bright and dark pictures

### Monitors and rendering
- *Same picture on all monitors* (synchronised), *Different picture on each monitor* or *One picture spanning all monitors*
- Every monitor can be switched off individually (it stays black)
- Per-monitor DPI aware: native resolution on every monitor, including mixed setups
- Automatic fallback to the software renderer if hardware rendering is not available. Software rendering can also be forced for troubleshooting.
- Preview in the small monitor picture of the Windows screen saver settings
- *Test* button in the settings dialog
- *Install…* button and install / uninstall scripts (see [Installation](#3-installation))
- Optional log file for troubleshooting (see [Troubleshooting](#9-troubleshooting-and-log-file))
- Every setting in the settings dialog is explained by a tooltip

---

## 2. Requirements

Two builds are provided: **x64** (64-bit) and **x86** (32-bit). Both have the same features.

| Windows version | Supported | Notes |
|---|---|---|
| Windows 11 | yes (x64) | full feature set. Windows 11 exists only as 64-bit. |
| Windows 10 | yes (x64 / x86) | full feature set, per-monitor DPI awareness from version 1703 |
| Windows 8 / 8.1 | yes (x64 / x86) | full feature set, system DPI awareness only |
| Windows 7 SP1 | yes (x64 / x86), not tested on real hardware | without the *Platform Update for Windows 7* (KB2670838): linear filtering only and no *Blur* transition. With the update: full feature set. |
| Windows Vista, XP | no | Direct2D is not available (XP) or incomplete (Vista) |

Which build to use:
- **64-bit Windows → x64 build.** It has more address space for large pictures on several monitors.
- **32-bit Windows → x86 build.** The x86 build also runs on 64-bit Windows. It is *large address aware*, so it can use up to 4 GB on 64-bit Windows and 2 GB on 32-bit Windows.

Further requirements:
- A graphics adapter with Direct3D 10 / 11 support (practically every PC since 2010). Without one, Direct2D's software renderer is used, which is noticeably slower.
- No additional runtime: the `.scr` is statically linked and only uses Windows system libraries.

---

## 3. Installation

Download the release ZIP of the matching build (x64 or x86, see [Requirements](#2-requirements)) and extract it. Then use one of the following methods.

### a) install.cmd (recommended)

Double-click `install.cmd` in the extracted folder. It
1. asks for administrator rights and copies `CCKBDScreenSaver.scr` to `C:\Windows\System32` (available for all users),
2. sets CCKBDScreenSaver as your active screen saver and opens the Windows screen saver settings.

In the settings, click **Settings…** and choose your picture folder.

### b) Install button in the settings dialog

Double-click `CCKBDScreenSaver.scr` (or right-click → **Configure**). As long as the screen saver is started from a place where it is not installed (e.g. the desktop or the download folder), the settings dialog shows an **Install…** button. It offers two options:

| Option | Location | Administrator rights |
|---|---|---|
| For all users | `C:\Windows\System32\CCKBDScreenSaver.scr` | required (UAC prompt) |
| Only for me | `%LOCALAPPDATA%\Programs\CCKBDScreenSaver\CCKBDScreenSaver.scr` | not required |

The current settings are saved first. After copying, CCKBDScreenSaver is set as your active screen saver and the Windows screen saver settings open. Afterwards, the downloaded file can be deleted.

### c) Manually

Copy `CCKBDScreenSaver.scr` to `C:\Windows\System32` (administrator rights required). Then open *Settings → Personalization → Lock screen → Screen saver* (Windows 7: *Control Panel → Personalization → Screen Saver*), or run `control desk.cpl,,@screensaver`, and select **CCKBDScreenSaver**.

> **Note on "Install" in the context menu:** Windows' own **Install** command (right-click on a `.scr` file) does **not** copy the file. It only registers the file *at its current location* as the active screen saver. The screen saver then runs from there, e.g. from the desktop, and stops working as soon as that file is moved or deleted. Use one of the methods above instead.

### Uninstall

Double-click `uninstall.cmd`. It
1. deactivates CCKBDScreenSaver if it is your active screen saver,
2. deletes the copy for the current user (`%LOCALAPPDATA%\Programs\CCKBDScreenSaver`),
3. deletes the copy in `C:\Windows\System32` (asks for administrator rights),
4. optionally deletes your settings and the log file.

Manually: delete the file(s) listed above. The settings are stored in `HKEY_CURRENT_USER\Software\CITRO Computer\CCKBDScreenSaver`.

**Code signing:** the build is not signed. For distribution, sign `CCKBDScreenSaver.scr` like any executable (e.g. with `signtool`).

---

## 4. Settings reference

All settings are stored per user under
`HKEY_CURRENT_USER\Software\CITRO Computer\CCKBDScreenSaver` (REG_DWORD unless noted).

### Pictures

| Dialog | Registry value | Range | Default |
|---|---|---|---|
| Folder | `PictureFolder` (REG_SZ) | path, environment variables allowed | `%USERPROFILE%\Pictures` |
| Include pictures from subfolders | `IncludeSubfolders` | 0 / 1 | 0 |
| Order | `Order` | 0 = Sequential, 1 = Random, 2 = Shuffle | 2 |
| Seconds per picture | `SecondsPerImage` | 2 – 300 | 8 |
| Display | `FitMode` | 0 = Fill, 1 = Blurred background, 2 = Black borders, 3 = Stretch | 0 |
| Resume sequential order | `ResumeSequence` | 0 / 1 | 1 |
| *(internal)* | `LastIndex` | next picture for *Resume* | – |

### Motion

| Dialog | Registry value | Range | Effect | Default |
|---|---|---|---|---|
| Zoom speed | `ZoomSpeed` | 1 – 10 | 0.6 % – 6 % zoom per second (logarithmic) | 5 |
| Max. pan speed | `PanSpeed` | 1 – 10 | 0.4 % – 4 % of the visible width per second | 5 |
| Max. zoom | `ZoomDistance` | 1 – 10 | 1.08× – 2.25× | 5 |
| Quality | `Quality` | 0 – 2 | decode resolution 60 / 85 / 100 % of the required size; linear / cubic / high quality cubic filtering | 2 |
| Always pan across the entire picture | `AlwaysPanEntire` | 0 / 1 | | 0 |
| Prefer the upper part of the picture | `VerticalBias` | 0 / 1 | | 0 |
| Zoom towards areas with many details | `DetailFocus` | 0 / 1 | | 1 |
| Smooth acceleration | `SmoothMotion` | 0 / 1 | | 0 |

### Transitions

| Dialog | Registry value | Range | Default |
|---|---|---|---|
| Duration | `TransitionSpeed` | 1 – 10 (0.4 s – 4.0 s) | 4 (1.6 s) |
| Enabled transitions | `Transitions` | bit set: 1 Crossfade, 2 Dip to black, 4 Soft wipe, 8 Push, 16 Zoom, 32 Blur, 64 Iris, 128 Blinds | 0x75 (Crossfade, Wipe, Zoom, Blur, Iris) |

### Overlays

| Dialog | Registry value | Range | Default |
|---|---|---|---|
| Clock / Date | `ShowClock` / `ShowDate` | 0 / 1 | 1 / 1 |
| File name / Date taken / Picture counter | `ShowFileName` / `ShowDateTaken` / `ShowCounter` | 0 / 1 | 0 / 0 / 0 |
| Position | `OverlayCorner` | 0 = bottom right, 1 = bottom left, 2 = top right, 3 = top left | 0 |
| Size | `OverlaySize` | 0 = small, 1 = medium, 2 = large | 1 |
| Primary monitor only | `OverlayPrimaryOnly` | 0 / 1 | 1 |

### Monitors

| Dialog | Registry value | Range | Default |
|---|---|---|---|
| Monitor mode | `MonitorMode` | 0 = same picture, 1 = different pictures, 2 = spanning | 0 |
| Monitor list (unchecked = off) | `DisabledMonitors` (REG_SZ) | `;`-separated device names, e.g. `\\.\DISPLAY2` | empty |
| Force software rendering | `ForceSoftware` | 0 / 1 | 0 |
| Write a log file | `LogFile` | 0 / 1 (see [Troubleshooting](#9-troubleshooting-and-log-file)) | 0 |

The **Defaults** button resets everything except the picture folder.

---

## 5. Multi-monitor behaviour

| Mode | Behaviour |
|---|---|
| Same picture on all monitors | Every monitor shows the same picture with the same motion and transition, adapted to its own aspect ratio. All monitors compute the sequence from the same random seed, so they stay in sync without exchanging data. |
| Different picture on each monitor | The picture list is distributed across the monitors (monitor 1 shows picture 1, monitor 2 picture 2, …). In *Shuffle* mode no picture appears on two monitors at the same time, provided there are at least as many pictures as monitors. |
| One picture spanning all monitors | One window covers the bounding rectangle of all enabled monitors. Areas that belong to no monitor (e.g. with different heights) are simply not visible. |

Disabled monitors stay black. If every monitor is disabled, the first monitor is used anyway. Each monitor (or the spanning window) has its own render thread and its own loader thread, so v-sync on one monitor never slows down another.

---

## 6. Command line

| Argument | Meaning |
|---|---|
| `/s` | Run the screen saver (full screen) |
| `/c` or `/c:<hwnd>` or no argument | Settings dialog |
| `/p <hwnd>` | Preview inside the given window (used by the Windows settings page) |
| `/a` | Change password (Windows 9x only, ignored) |
| `/installsystem` | Copies the file to `C:\Windows\System32` and exits (exit code 0 = success, otherwise a Windows error code). Requires administrator rights. Used by the **Install…** button; can also be used for scripted deployment. |

The screen saver ends on any key press, mouse click, mouse wheel, or mouse movement of more than 10 pixels. Only one instance runs at a time.

---

## 7. Building

### Windows, Visual Studio 2022 (CMake)

```bat
rem 64-bit
cmake -S . -B build-x64 -A x64
cmake --build build-x64 --config Release
rem 32-bit
cmake -S . -B build-x86 -A Win32
cmake --build build-x86 --config Release
```

Results: `build-x64\Release\CCKBDScreenSaver.scr` and `build-x86\Release\CCKBDScreenSaver.scr`

### Linux, cross-compiling with MinGW-w64

```sh
sudo apt install g++-mingw-w64-x86-64-posix g++-mingw-w64-i686-posix
./build.sh          # both builds; or: ./build.sh x64  /  ./build.sh x86
```

Results: `build/x64/CCKBDScreenSaver.scr` and `build/x86/CCKBDScreenSaver.scr`

### Version number

The version is defined in `src/version.h`. The file version and the product version are always identical. When releasing a new version, change the four numbers **and** the two version strings there.

### Icon

`res/app.ico` is generated by `tools/make_icon.py` (requires Pillow):

```sh
python3 tools/make_icon.py res/app.ico
```

---

## 8. Architecture

```
src/
  main.cpp         entry point, command line, windows per monitor, message loop, exit on input
  configdlg.cpp    settings dialog (Win32 dialog resource, tooltips, modern folder picker)
  settings.cpp     settings, registry storage, derived values
  monitors.cpp     monitor enumeration (+ test hook CCKBD_TEST_MONITORS)
  playlist.cpp     folder scan (optionally recursive) and deterministic picture sequence per stream
  imageloader.cpp  WIC decoding, EXIF orientation / date, downscaling,
                   detail analysis, blurred background
  motion.cpp       Ken Burns motion planning and evaluation
  renderer.cpp     Direct2D rendering, timeline, transitions, overlays
  install.cpp      self-installation (Install... button, /installsystem)
  log.cpp          optional log file
dist/
  install.cmd      installation script for the release ZIPs
  uninstall.cmd    uninstallation script for the release ZIPs
res/
  CCKBDScreenSaver.rc   dialog, version information, icon, manifest
  app.manifest          visual styles, per-monitor DPI awareness v2
tools/
  make_icon.py          icon generator
  test/                 test helpers (see Testing)
```

**Threads.** The main thread owns the windows and the message loop. Each render window has
- a **render thread**: Direct2D `ID2D1HwndRenderTarget`, v-synced presentation, timeline and drawing
- a **loader thread**: decodes the *next* picture with WIC in the background, while the current picture is still visible

**Timeline per picture.** Each picture has a fade-in, a display phase and a fade-out. The Ken Burns motion runs across the whole period. The next picture starts only when it is fully loaded, so a slow network drive delays the change instead of causing a stutter.

**Motion model.** Pictures live in "picture units" (height = 1, width = aspect ratio). A motion plan consists of two viewports with the screen's aspect ratio. Zoom is interpolated logarithmically, which gives a constant perceived zoom speed. Pan is interpolated linearly and limited by the maximum pan speed. The viewport never leaves the picture (or, in the "whole picture" modes, the area that contains it).

**Detail focus.** A 160-pixel thumbnail is analysed: Sobel gradient magnitude, local energy over about 8 % of the picture size, a slight preference for the center, and up to four peaks with non-maximum suppression. One peak is chosen per picture, weighted by its score and deterministically from the slot's random seed.

**Determinism.** Picture order, motion and transition of every slot are derived from `hash(seed, stream, slot)`. This keeps all monitors in sync in the "same picture" mode.

**Frame pacing.** Presenting a frame normally waits for the display refresh (v-sync). The render loop additionally limits itself to the refresh rate of its monitor, so it never spins, even when the driver does not wait (display off, remote session). Render and loader threads run at the same (normal) priority, so the loader always gets CPU time for the next picture.

**Occlusion.** While Windows reports the window as occluded (display switched off, session locked, window covered), frames are drawn at about 4 per second only. Drawing never stops completely: Windows updates the occlusion state only when a frame is presented.

**Late pictures.** If the next picture is not loaded in time (slow network drive, very large file), the current picture stays on screen and keeps moving (back and forth along its path) until the next one is ready.

**Device loss.** If the GPU device is lost (driver update, remote desktop), the render target is recreated and the current picture fades in again. If hardware rendering cannot be started, it is retried for about 5 seconds before the software renderer is used; after such an automatic fallback, hardware rendering is tried again once per minute.

**Shutdown.** On exit, the windows are hidden at once, all render threads are stopped in parallel, and the main thread keeps processing window messages while it waits (DXGI may send messages to the windows while a render target is released). If a thread does not end within 3 seconds (e.g. stuck in a graphics driver), the process ends immediately.

**Windows 8+ features.** If the render target supports `ID2D1DeviceContext`, the screen saver uses high-quality cubic filtering and the Gaussian blur effect. Without it, it falls back to linear filtering, and the blur transition is not offered.

---

## 9. Troubleshooting and log file

Enable **Write a log file (troubleshooting)** in the settings dialog. The **Log folder** button opens the folder in Explorer.

- File: `%LOCALAPPDATA%\CCKBDScreenSaver\CCKBDScreenSaver.log` (UTF-8). All processes append to the same file: the screen saver, the preview and the settings dialog.
- When the file is larger than 5 MB at start, it is renamed to `CCKBDScreenSaver.log.old`, so at most about 10 MB are used.
- Each line contains the time, process and thread id and the monitor (`M1`, `M2`, ...).

Contents:
- start: version, architecture, Windows version, settings, monitors, number of pictures and scan time
- per monitor: render target (size, hardware/software, available features, refresh rate)
- every loaded picture (size before/after scaling, EXIF rotation, loading time, detail focus points) and every picture change with its transition
- pictures that cannot be loaded (with error code), GPU errors, device loss, occlusion state changes, system sleep / resume, display off / on, session lock / unlock, logoff / shutdown, display changes
- once per minute: frame rate, average and maximum frame time
- **watchdog:** a render thread without progress for more than 5 seconds (with the step it is stuck in, e.g. `present (EndDraw)`), and a loader thread busy with one file for more than 20 seconds
- exit: reason (key, mouse, other application, ...), how long the shutdown took and - if the process had to be ended without waiting - which file a loader thread was still busy with

Leave the log file switched off during normal use.

---

## 10. Testing

Both builds (x64 and x86) were tested under Wine 11 (Xvfb) with synthetic test pictures. The tests covered the settings dialog, full-screen mode, preview mode, all monitor modes (with simulated monitors), resume, EXIF orientation, skipping of damaged files, and exit on key press and mouse movement.

**Limitations under Wine:** Wine's Direct2D does not implement layers and effect drawing. Under Wine, *Soft wipe*, *Iris* and *Blinds* therefore appear as hard cuts, *Blur* shows no picture during the transition, and fades in the "whole picture" modes are not smooth. These transitions use standard Direct2D features of Windows and must be checked on real Windows.

**Simulated monitors** (developer test hook): the environment variable `CCKBD_TEST_MONITORS` replaces the real monitor list, e.g.

```bat
set CCKBD_TEST_MONITORS=0,0,960,540;960,0,960,540;0,540,960,540
CCKBDScreenSaver.scr /s
```

(x, y, width, height per monitor; the first one is the primary monitor.)

**Test helpers** in `tools/test/`:
- `make_testimages.py <folder>`: creates test pictures (several aspect ratios, PNG, EXIF date, EXIF-rotated picture, damaged file)
- `previewhost.cpp`: emulates the Windows settings page. It starts `CCKBD.exe /p <hwnd>`, closes the host window after 9 s and writes to `C:\preview_result.txt` whether the preview process ended by itself.

---

## 11. License

Copyright (c) 2026 Markus Debus, CITRO Computer

CCKBDScreenSaver is free software, licensed under the **GNU General Public License v3.0 or later** (`GPL-3.0-or-later`), with an additional attribution requirement according to section 7(b). See [LICENSE](LICENSE) and [NOTICE](NOTICE).
