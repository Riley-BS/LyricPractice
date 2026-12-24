# LyricPractice

A Beat Saber mod that brings synced lyrics and a song preview waveform to the Practice Mode setup screen. There are two builds: **Quest** (C++ / Scotland2) and **PC** (C# / BSIPA).

Targets: Beat Saber `1.40.8_7379` on Quest, and Beat Saber `1.40.8` on PC with BSIPA 4.3.6 and BSML 1.14.0.

## Features

- **Lyrics panel in Practice Mode** — a floating panel beside the Practice menu shows the synced lyrics of the song. Tap a lyric line to set the practice start time to that line.
- **Download lyrics** — one button searches [LRCLIB](https://lrclib.net) for synced lyrics and saves them as `lyrics.lrc` in the song folder.
- **Song preview waveform** — a neon waveform bar for the whole song:
  - Hold the trigger and drag freely to pick the start time.
  - Connected to the base Practice menu: dragging the bar moves the game's time slider, and moving the game's slider moves the bar.
  - **Play / Stop** plays the song preview from the selected time.
  - **Practice** starts Practice Mode from the selected time.
- **Beat map preview** — the top strip of the preview bar shows the notes in the next preview window (the Preview window length setting). Notes are red and blue blocks; bombs are yellow blocks. It uses the current difficulty. It reads old maps (v2 and v3) and newer maps (v4). Missing or bad map files are skipped safely, so the waveform still works. Use **Show beat map notes** in the settings tab to turn it on or off.
- **Detailed beat map screen** — a second small screen opens beside the lyrics panel and moves with it. Above the 3D view is a full-song overview strip: all notes of the song from start to end, with walls and a playhead. Below it is a clean Beat Saber style 3D view of the next 3.6 seconds: 4 lanes, 3 rows, red and blue notes with cut direction arrows, yellow bombs, purple walls, a cyan playhead line, and soft beat lines. The header shows `BEAT MAP`, the current time and song length. Under it is the current BPM and NJS (note jump speed). Near notes are big and far notes are small, and extra lines and glows are removed, so the map is easy to read. Use **Show detailed beat map screen** in the settings tab to turn it on or off.
- **Moveable panel** — grab the panel background to move or rotate it. The pose is saved. The **Closer** and **Farther** buttons in the bottom button row move the panel toward or away from you, like a scroll wheel (0.15 m per tap, 0.6 m to 8.0 m).
- **Settings in the Gameplay Setup menu (Quest)** — the **LyricPractice** tab is in the Gameplay Setup menu (the Modifiers / Total Multiplier menu, like ReeSabers). It has many options that save automatically: panel on/off, size, brightness, background opacity, frame, glow lines, title, song name, status line, auto placement side/height/distance, lyric font size, line spacing, time stamps, centered lyrics, bold lyrics, auto-download, custom colors for lyrics, selected line, time stamps, song name, accent A/B and background top/bottom, preview bar on/off, waveform theme (Fire, Ocean, Matrix, Candy, Mono), waveform height, waveform animation, preview window length, beat map notes on/off, detailed beat map screen on/off, lyric timing offset, lead-in before a tapped line, follow preview playhead in the list, reset panel position and reset all settings to defaults.
- **Base Practice menu timing repair (Quest)** — on some songs the base Practice menu opens before the song audio is ready and shows `-- s`. The mod passes the song length from the preview waveform to the base menu, so its start time and slider work again.
- **Bloom and graphics mods** — the panel colors stay below the bloom threshold, so bloom post-processing (including bloom from graphics mods such as AnyTweaks, GraphicsTweaks and BloomMod) does not make the panel too bright or blurry. Use **Panel dimmer / Panel brighter** in the settings tab if your bloom setting is very strong. The default brightness is 0.75 (40% to 100% range).
- **Lyrics files** — reads `lyrics.lrc`, `lyrics.srt` (SubRip) and `lyrics.json` (BeatSinger format) from these folders:
  - `/sdcard/ModData/com.beatgames.beatsaber/Mods/SongCore/CustomLevels`
  - `/sdcard/ModData/com.beatgames.beatsaber/Mods/SongCore/CustomWIPLevels`
  - `/sdcard/CustomLevels`
- **Remembers the last played song** — saved to `/sdcard/ModData/com.beatgames.beatsaber/Mods/LyricPractice/recent.txt`.

The waveform is decoded from the song file (`song.egg` / `.ogg`) in the custom level folder (stb_vorbis on Quest, [NVorbis](https://github.com/ioctlLR/NVorbis) on PC). Built-in songs have no audio file on disk, so they show "No preview.".

## Install (PC)

1. Install BSIPA and BSML 1.14.0+bs.1.40.9 for Beat Saber 1.40.8.
2. Unpack `LyricPractice-0.1.15-bs1.40.8.zip` into the Beat Saber folder. It adds:
   - `Plugins/LyricPractice.dll`
   - `Libs/NVorbis.dll`
3. Start Beat Saber. The panel opens beside the Practice menu.

On PC the mod looks for custom levels in `Beat Saber_Data/CustomLevels` and `Beat Saber_Data/CustomWIPLevels`. Settings are saved to `UserData/LyricPractice/settings.txt`. The settings tab is **Options → Mod Settings → LyricPractice**.

## Install (Quest)

Install `LyricPractice.qmod` with [ModsBeforeFriday](https://mbf.tools) or [QuestPatcher](https://questpatcher.com).

The mod needs these mods too (the QMOD lists them as dependencies):

- `beatsaber-hook` 6.4.2
- `paper2_scotland2` 4.8.0 or newer
- `custom-types` 0.18.4 or newer
- `bsml` 0.4.55 or newer

## Build (Quest)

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

## Build (PC)

Requirements: .NET SDK (6 or newer), a BSIPA-patched Beat Saber 1.40.8 install with BSML 1.14.x in `Plugins/BSML.dll`.

```bash
dotnet build pc/LyricPractice.csproj -c Release -p:BeatSaberDir="C:/Program Files (x86)/Steam/steamapps/common/Beat Saber"
```

This makes `pc/bin/Release/LyricPractice.dll` and the zip `pc/bin/Release/zip/LyricPractice-0.1.15-bs1.40.8.zip`. Add `-p:CopyToPlugins=true` to also copy the DLL into the game's `Plugins` folder. The build needs NuGet packages `Microsoft.NETFramework.ReferenceAssemblies`, `BepInEx.AssemblyPublicizer.MSBuild` and `NVorbis`.

## Project layout

| Path | What it does |
| --- | --- |
| `src/main.cpp` | Quest mod setup, hooks for the Practice menu, gameplay session and recent song |
| `src/panel.cpp` | Quest lyrics panel, waveform bar, preview playback, drag handling, settings tab |
| `src/preview_audio.c` | Quest waveform peak decode from `.egg` / `.ogg` files (stb_vorbis) |
| `src/lyrics.cpp` | Quest LRC / SRT / JSON parsers and LRCLIB search / response parsing |
| `src/recent_song.cpp` | Quest recently played song record |
| `include/` | Quest headers |
| `third_party/` | `stb_vorbis.c` |
| `pc/Plugin.cs` | PC BSIPA plugin, Harmony patches for the Practice menu |
| `pc/Panel.cs` | PC lyrics panel, waveform bar, preview playback, drag handling |
| `pc/Waveform.cs` | PC waveform textures and NVorbis decode |
| `pc/Lyrics.cs` | PC LRC / SRT / JSON parsers, LRCLIB and custom level lookup |
| `pc/Settings.cs`, `pc/SettingsHost.cs`, `pc/UI/settings.bsml` | PC settings storage and Mod Settings tab |
| `pc/LyricPractice.csproj`, `pc/manifest.json` | PC project and BSIPA manifest |

## Debug (Quest)

Copy the library to the headset while the game is closed, then read the log:

```bash
adb push build/liblyricpractice.so /sdcard/ModData/com.beatgames.beatsaber/Modloader/mods/
adb shell cat /sdcard/ModData/com.beatgames.beatsaber/logs2/lyricpractice.log
```

## Credits

- Lyrics from [LRCLIB](https://lrclib.net).
- Audio decode with [stb_vorbis](https://github.com/nothings/stb) by Sean Barrett (public domain) on Quest and [NVorbis](https://github.com/ioctlLR/NVorbis) on PC.
