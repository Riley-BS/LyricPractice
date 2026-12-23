# LyricPractice

A Beat Saber **Quest** mod that brings synced lyrics and a song preview waveform to the Practice Mode setup screen.

Target: Beat Saber `1.40.8_7379` (Quest standalone, Scotland2 mod loader).

## Features

- **Lyrics panel in Practice Mode** — a floating panel beside the Practice menu shows the synced lyrics of the song. Tap a lyric line to set the practice start time to that line.
- **Download lyrics** — one button searches [LRCLIB](https://lrclib.net) for synced lyrics and saves them as `lyrics.lrc` in the song folder.
- **Song preview waveform** — a neon waveform bar for the whole song:
  - Hold the trigger and drag freely to pick the start time.
  - Connected to the base Practice menu: dragging the bar moves the game's time slider, and moving the game's slider moves the bar.
  - **Play / Stop** plays the song preview from the selected time.
  - **Practice** starts Practice Mode from the selected time.
- **Moveable panel** — grab the panel background to move or rotate it. The pose is saved. You can also change the panel size and turn the panel on or off in **Mod Settings → LyricPractice**.
- **Lyrics files** — reads `lyrics.lrc`, `lyrics.srt` (SubRip) and `lyrics.json` (BeatSinger format) from these folders:
  - `/sdcard/ModData/com.beatgames.beatsaber/Mods/SongCore/CustomLevels`
  - `/sdcard/ModData/com.beatgames.beatsaber/Mods/SongCore/CustomWIPLevels`
  - `/sdcard/CustomLevels`
- **Remembers the last played song** — saved to `/sdcard/ModData/com.beatgames.beatsaber/Mods/LyricPractice/recent.txt`.

The waveform is decoded from the song file (`song.egg` / `.ogg`) in the custom level folder with [stb_vorbis](https://github.com/nothings/stb) (public domain). Built-in songs have no audio file on the headset, so they show "No preview.".

## Install

Install `LyricPractice.qmod` with [ModsBeforeFriday](https://mbf.tools) or [QuestPatcher](https://questpatcher.com).

The mod needs these mods too (the QMOD lists them as dependencies):

- `beatsaber-hook` 6.4.2
- `paper2_scotland2` 4.8.0 or newer
- `custom-types` 0.18.4 or newer
- `bsml` 0.4.55 or newer

## Build

Requirements: QPM, Android NDK r27d, CMake, Ninja and PowerShell 7 (for the QPM scripts).

```bash
qpm restore
qpm s build
qpm s qmod
```

Or with CMake directly:

```bash
cmake -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -B build
cmake --build build
qpm qmod manifest
qpm qmod zip --skip_build --offline -i ./build ./LyricPractice.qmod
```

The only third-party code in this repo is `third_party/stb_vorbis.c` (used by `src/preview_audio.c`).

## Project layout

| Path | What it does |
| --- | --- |
| `src/main.cpp` | Mod setup, hooks for the Practice menu, gameplay session and recent song |
| `src/panel.cpp` | Lyrics panel, waveform bar, preview playback, drag handling, settings tab |
| `src/preview_audio.c` | Waveform peak decode from `.egg` / `.ogg` files (stb_vorbis) |
| `src/lyrics.cpp` | LRC / SRT / JSON parsers and LRCLIB search / response parsing |
| `src/recent_song.cpp` | Recently played song record |
| `include/` | Headers |
| `third_party/` | `stb_vorbis.c` |

## Debug

Copy the library to the headset while the game is closed, then read the log:

```bash
adb push build/liblyricpractice.so /sdcard/ModData/com.beatgames.beatsaber/Modloader/mods/
adb shell cat /sdcard/ModData/com.beatgames.beatsaber/logs2/lyricpractice.log
```

## Credits

- Lyrics from [LRCLIB](https://lrclib.net).
- Audio decode with [stb_vorbis](https://github.com/nothings/stb) by Sean Barrett (public domain).
