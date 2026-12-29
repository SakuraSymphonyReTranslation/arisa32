# Arisa32 development and testing

[Bahasa Indonesia](development.md) | **English** · [Android guide](../README.en.md)

Follow the [Android build instructions](../android/README.md) to build the APK. Developers use the SDL2 test application below to exercise the C++ core and reproduce issues on Windows. To access PC game files from your phone, use [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/README.en.md).

## Build and run on Windows

Install Visual Studio or Visual Studio Build Tools with **Desktop development with C++** and **C++ CMake tools for Windows**, then run these commands from the repository directory:

```bat
build.bat
build\desktop\arisa32_desktop.exe "D:\Games\DC4\AdvData"
```

`build.bat` detects Visual Studio and creates a Release x64 build in `build/desktop`. SDL2 headers and import libraries are included in `third_party/sdl2`; the build copies `SDL2.dll` beside `arisa32_desktop.exe`.

You can also set the game location through the `DC4_ADVDATA` environment variable:

```bat
set "DC4_ADVDATA=D:\Games\DC4\AdvData"
build\desktop\arisa32_desktop.exe
```

If you omit the location, the application searches for `DC4/AdvData` near the working directory and executable. For D.C.4, the default opening scene is `dc4_kyo20190204a1.mes`.

## Desktop reading controls

| Input | Action |
| --- | --- |
| Left click, Space, Enter | Finish the typewriter text, then advance the dialogue |
| Right click, H, OFF/Close button | Hide or show the message window |
| A, AUTO button | Advance automatically after text and voice finish |
| S, SKIP button; hold Ctrl | Skip dialogue |
| V, VOICE button | Replay the current voice line |
| F5, QUICK SAVE button | Create a quicksave |
| F9, QUICK LOAD button | Load the quicksave |
| SAVE / LOAD buttons | Open the 100-slot Save/Load screen |
| 1-9 / 0 in Save/Load | Select slots 1-10 on the current page |
| Left/Right, Page Up/Down in Save/Load | Change page, wrapping across 10 pages |
| Tab in Save/Load | Switch between Save and Load screens |
| B, BACKLOG button, mouse wheel up | Open the dialogue backlog |
| Mouse wheel, arrow keys, Page Up/Down | Scroll the backlog |
| Click a choice or press 1-9 | Select an option |
| F11, Alt+Enter | Toggle fullscreen |
| F1 | Show the controls dialog |
| Esc | Close the backlog, cancel auto/skip, or exit |

## Save data

Save formats vary by game.

| Game | Format |
| --- | --- |
| D.C. II P.C. and All Ages | Text choices use PC-format `.dat` and `.dat.arisa` files. Maps and alarms use an Arisa32 snapshot in a `.dat` file. |
| D.C.4, D.C.4 Plus Harmony | Native PC `.dat` files, with `.dat.arisa` companions for additional Arisa32 state |
| D.C. II Spring Celebration, D.C. II Fall in Love | Native PC `.dat` (`DC2SC00..30.dat` / `DC2FL00..30.dat`) + `.dat.arisa` files; cross-compatible between PC and Android |
| D.C. II Dearest Marriage | Native PC `.dat` + `.dat.arisa` files; existing portable saves remain loadable |
| D.C. II To You | Native PC `.dat` + `.dat.arisa` files with the compatibility limits below; existing portable saves remain loadable |
| Profiles without native PC save support | Portable `.dc4sav` files, with preview and metadata files |

When a choice or map is open, use the side menu to save. Loading that slot in Arisa32 restores the available choices. Keep separate slots for D.C. II P.C. map and alarm saves if you also play on PC. The `.dat.arisa` companion stores additional state, including BGM and looping sound-effect playback positions. The position within a dialogue voice is not saved; voice replay starts from the beginning. PC games ignore this companion. Arisa32 can still load `.dat` files without it, but music may restart and some additional state will be unavailable.

For DC2TY, quicksave uses `dc2ty00.dat`, the latest manual-save copy uses `dc2ty01.dat`, and the 48 manual slots follow PC numbering: `02` through `04` on the first page, `08` through `12` on the second, then groups with an eight-number page stride. Save/Load rows show scenario titles and character icons. Tests confirm that the original readers and loader accept the save structure in isolated emulation; full scene restoration in the PC application has not been verified. Import rejects conditional overlays, background-plane chips, and nonzero background/pan offsets. See [DC2TY save limits and validation](dc2ty-save-compatibility.md).

For DC2DM, quicksave uses `DC2DM01.dat`, autosave uses `DC2DM02.dat`, and the 100 regular slots use `DC2DM04.dat` through `DC2DM103.dat`. Arisa32 also reads the PC latest-save copy `DC2DM03.dat`, but does not refresh that separate copy; latest-save selection also considers regular slots. Save/Load rows show scenario titles, including titles from translated executables. Menu and gallery progress is imported from `system.dat`, then stored by Arisa32 in `system-profile.dat`. Exporting global progress back to `system.dat` is not available, and loading exported slots in the PC executable has not been directly verified. See the [DC2DM validation](dc2dm-save-progress-validation.md).

On Windows, Arisa32 uses an existing game save directory, then tries to create one inside `AdvData`. It falls back to `build/desktop/saves/`. Set `DC4_SAVE_DIR` to choose another location. On Android, Arisa32 uses the game save directory when it is writable, or app-specific internal storage otherwise.

Android ZIP export offers a choice with or without `.dat.arisa`. Including companions provides a more complete backup for restoration in Arisa32.

## Development and diagnostics

These examples use D.C.4. Set the `AdvData` location through `DC4_ADVDATA` as described in the Windows instructions above.

```bat
rem Jump directly to a specific scene:
build\desktop\arisa32_desktop.exe --scene dc4_kyo20190204a2

rem Capture a 1280x720 screenshot without opening a window:
build\desktop\arisa32_desktop.exe --scene dc4_kyo20190204a2 --line 0 --shot %TEMP%\scene.bmp

rem Inspect the title screen or test audio:
build\desktop\arisa32_desktop.exe --title
build\desktop\arisa32_desktop.exe --testaudio

rem Print all CLI options:
build\desktop\arisa32_desktop.exe --help
```

Run the CTest regression suites from an environment with a C++ compiler, CMake, and Ninja:

```sh
cmake -S . -B build/desktop -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/desktop --parallel
ctest --test-dir build/desktop --output-on-failure
```

The DC2DM Android probe uses the APK's JNI library and copied PC saves in a separate temporary directory. It does not install the app or write to the game directory:

```sh
python tests/android/run_dc2dm_save_probe.py --apk path/to/app-debug.apk --saves path/to/copied/SaveData --serial DEVICE_SERIAL --data "/sdcard/Gamehub/Da Capo 2 Dearest Marriage/AdvData" --exe "/sdcard/Gamehub/Da Capo 2 Dearest Marriage/DC2DM.EXE" --font path/to/msgothic.ttc
```

## Repository layout

- `core/`: C++17 script VM, MES interpreter, CRX/CRM decoders, XPCM audio, and scene rendering.
- `sdl_desktop/`: SDL2 desktop application, window management, audio playback, dialogue backlog, and screenshots.
- `android/`: Android application, JNI bridge, `ArisaUi` components, and game library.
- `tools/`: The `mesdis` disassembler, `crx_tool`, `crm_tool`, and `voicetool` asset inspectors, and other analysis tools.
- `tests/`: Unit and regression tests for VM opcodes, save data, audio, and resource loading.
- `docs/`: Reverse-engineering documentation, opcode dispatch tables, and engine findings.
