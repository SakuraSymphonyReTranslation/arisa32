# Handoff Proyek Arisa32 (Profil DC2FL & Deteksi 21 Game JP/EXE) · 6 Desember 2026

Dokumen ini disusun agar pekerjaan pada Arisa32 dapat langsung dilanjutkan di sesi berikutnya memakai model AI atau IDE AI apa pun (Antigravity, OpenAI Codex, Claude Code, Cursor, Windsurf, atau Copilot).

## 1. Status cepat & lokasi kerja

- **Checkout aktif**: `E:\Games\Adv32roid`
- **Branch & remote**: `main` -> `SakuraSymphonyReTranslation/arisa32`
- **Status rilis**: **Belum dibuat rilis baru** (tag/rilis publik terbaru di GitHub masih `v0.7.8`, `versionCode 26`). Perubahan sesi ini sudah di-commit & push ke `main` dan APK debug terpasang di perangkat uji.
- **Aset referensi lokal (PC & HP)**:
  - PC: `E:\Games\DC2FL` (`AdvData/`, `id_Data/`, `eng_data/`, `DC2FL.EXE`)
  - HP (`10DF1N05QN000H8`, iQOO Z9x 5G, Android 16 / API 36): `/sdcard/Gamehub/D.C. II Fall in Love ~Da Capo II Fall in Love~`
  - Video referensi gameplay (di luar repo): `C:\Users\adamb\Downloads\da capo 2 fall in love test.mp4`
- **Peringatan path**: `C:\Users\adamb\OneDrive\Documents\ChatGPT\Adv32roid` adalah repo Git kosong. Selalu set direktori kerja ke `E:\Games\Adv32roid`.
- **Aturan lokal (`AGENTS.md`)**: `E:\Games\Adv32roid\AGENTS.md` ada di lokal (diabaikan Git). Jika agent/IDE tidak membacanya otomatis, baca file tersebut terlebih dahulu.

## 2. Aturan kerja proyek (wajib dipatuhi)

1. **Isolasi profil game**: Perubahan khusus suatu game (mis. `dc2fl`) tidak boleh mengubah perilaku profil game lain (`dc4`, `dc4ph`, `dc2pc`, `dc2ty`, `dc2dm`, `dal_segno`).
2. **Percabangan datar**: Maksimal kedalaman blok kondisi 2 sampai 3 tingkat di Java Android, JNI C++, dan inti C++ (gunakan guard clause, `switch`, tabel data, dan helper bersama).
3. **Ukuran proyek & file sementara**:
   - Gunakan kembali `build/desktop` dan direktori output standar Gradle (`android/app/build/outputs/apk/...`).
   - Simpan frame video, screenshot pengujian, log sementara, dan fixture sekali pakai di `%TEMP%` Windows lalu hapus setelah selesai.
4. **Berkas lokal tak terlacak yang harus dijaga (jangan dihapus atau di-commit)**:
   - `save-screen-test-data/`
   - `docs/dalsegno-iqoo-backlog-ame.png`
   - `docs/dalsegno-iqoo-dialog-ame-fixed.png`
   - `docs/dalsegno-iqoo-dialog-ame.png`
   - `docs/dalsegno-patch-id-2026-11-28.md`
5. **Catatan PowerShell Windows**:
   - Kompilasi CMake MSVC wajib lewat `cmd /c '"C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat" >nul && ...'`.
   - Jangan alihkan stdout biner seperti `adb exec-out screencap -p > file.png` langsung di PowerShell; selalu bungkus dengan `cmd /c`.

## 3. Ringkasan perubahan yang sudah di-commit di sesi ini

### A. Profil khusus `D.C. II Fall in Love ~Da Capo II Fall in Love~` (`dc2fl`)

1. **Dialek MES `0x9C69` / `0x6C69` & perbaikan crash `unknown MES label 'VOICE\system\otm_sys3'`**
   - Menambahkan `MesProfileId::DC2FL` di [mesopcode.h](../core/include/arisa32/mesopcode.h), [mesopcode.cpp](../core/src/mesopcode.cpp), [mesfile.cpp](../core/src/mesfile.cpp), dan [messtream.cpp](../core/src/messtream.cpp).
   - Memetakan opcode `0x3D` ke voice tombol/sistem dan `0x3B` ke `Opcode::ENTRY` (diuji terhadap seluruh 390 `.mes` DC2FL: 389 × `0x9C69` + 1 × `0x6C69` `cg_etc.mes`).
   - Menambahkan `is_dc2fl_game()` di [resource.h](../core/include/arisa32/resource.h) dan [resource.cpp](../core/src/resource.cpp), serta mengizinkan tulis `99[20]` (Screen Effect) untuk `0x9C69` di [mesvm.cpp](../core/src/mesvm.cpp).

2. **Audio `VOICE.DAT` & 16 Karakter System Voice**
   - Memverifikasi `VOICE.DAT` (21.611 entri `XPCM 0x303` CircusVq 44.1 kHz mono 16-bit) termasuk pengaman argumen voice diam `"-"` dan tabel 16 aktor DC2FL (`otm, yme, mnt, kko, nnk, anz, akn, mya, myk, erk, ais, mhr, wtr, sgn, skr, hrm`) di [scene_audio.cpp](../core/src/scene_audio.cpp).
   - Suara judul utama setelah pan vertikal langit -> sekolah (`event_id == 1`) dipetakan ke `VOICE/system/<actor>_sys2` ("D.C. II Fall in Love", sesuai `main.mes` label `roll`), bukan `*_sys1` ("Circus" di `start.mes`).

3. **Menu Sistem (`SystemMenu`) & Music Mode Scrollbar**
   - Menambahkan `DC2FLMenu` di [system_menu.cpp](../core/src/system_menu.cpp):
     - Opening `fl_gop_mov.mpg` + pan vertikal `title_back00..03` (`title_back01` 800×1200).
     - Pemilih Start 2-tingkat: `sce_sel` (3 kategori) -> `sce_sel01` (6 *After Stories*), `sce_sel02` (4 *Drama Club*), `sce_sel03` (5 *Ultimate Battle*).
     - Config (`option.mes`), popup 4×4 *System Voice* 16 karakter (`100[56]`), dan mute karakter 16 aktor (`100[60..75]`).
     - Impor `SaveData/system.dat` (`0x7F0` byte: setting `0x00..0x6F`, bank 100 `0x70..0xD3`, 597 CG `0xD8..0x32C`, 360 scene `0x358..0x4BF`).
     - Extra: CG Mode (`cg_akn`, 7 tab, 3×3), Scene Replay (`sce_akn`, 7 tab, 2×4, paginasi `next`/`back`), Music Mode (`music.mes`, 72 judul dari `DC2FL.EXE` di [dc2fl_music.h](../core/src/dc2fl_music.h)).
     - **Music Mode Scrollbar**: merender thumb kuning `16×16` dari `music_chip.CRX` di track kanan (`x=742..758, y=162..482`) yang dapat di-drag / disentuh langsung dengan sinkronisasi penuh ke `3[25]` dan `99[246]`.

4. **Side Menu / Back in-game (`advmenu.mes` + `quickoption_chip00.CRX`)**
   - Mengaktifkan `hasNativeSidebar()`, margin kiri 4:3 untuk tombol mengambang **Back / Sidemenu**, presisi menit save, dan ikon karakter untuk `dc2fl` di [Arisa32Activity.java](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java) serta [FloatingNavigationChecks.java](../android/app/src/androidTest/java/org/dc4engine/FloatingNavigationChecks.java).
   - Mode bermain normal (`9[7] == 0`): menampilkan panel biru kepingan salju DC2FL dengan `WIN/FULL`, `SAVE`, `LOAD`, `CONFIG`, `TITLE`, `CLOSE`.
   - Mode Scene Replay (`9[7] == 1`): otomatis memakai layout `kaiso_menu` dari `advmenu.mes` (`WIN/FULL`, `CONFIG`, `TITLE`, `CLOSE`, tanpa `SAVE`/`LOAD`), dan memilih `TITLE` kembali ke halaman **Scene Replay** (`Page::Scenes`) di [arisa32_jni.cpp](../android/app/src/main/cpp/arisa32_jni.cpp) sesuai alur `advmenu.mes` -> `sc_end.mes`.

5. **Save/Load & Profil Android + Auto-Upgrade Entri Lama**
   - Dukungan `SaveData/DC2FL01..30.dat` (`0x2944` byte, 10 halaman, `DC2FL01.dat` latest-copy, `DC2FL00.dat` quick save) di [save_paths.h](../core/include/arisa32/save_paths.h), [save_screen.cpp](../core/src/save_screen.cpp), [scene_state.cpp](../core/src/scene_state.cpp), [Dc2FallInLoveProfile.java](../android/app/src/main/java/org/dc4engine/profile/Dc2FallInLoveProfile.java), [GameProfileRegistry.java](../android/app/src/main/java/org/dc4engine/profile/GameProfileRegistry.java), [NativeSaveFiles.java](../android/app/src/main/java/org/dc4engine/profile/NativeSaveFiles.java), dan [SaveArchive.java](../android/app/src/main/java/org/dc4engine/SaveArchive.java).
   - Di [GameLibrary.java](../android/app/src/main/java/org/dc4engine/GameLibrary.java), menambahkan `upgradeGenericProfile()` agar entri pustaka lama yang tersimpan dengan `profile=circus_generic` (mis. `titleId=dc2fl` sebelum profil baru ada) otomatis naik ke profil khusus saat dimuat.

### B. Deteksi Judul Resmi Bahasa Jepang, Normalisasi Unicode, & `.exe` Asli untuk 21 Game

- Di [GameTitle.java](../android/app/src/main/java/org/dc4engine/profile/GameTitle.java):
  - Menambahkan `normalizeQuery()` berbasis `Normalizer.Form.NFKC` untuk menormalisasi karakter full-width (`Ｄ．Ｃ．`, `４`, `３`, `２`, `～`), angka Romawi Unicode (`Ⅱ`, `Ⅲ`), katakana half-width, dan spasi ganda.
  - Menyimpan judul resmi Jepang (`japaneseTitle`), alias bahasa Jepang, dan varian tanpa spasi (`D.C.II`, `D.C.III`, `DreamDays`, `D.C.III R ～ダ・カーポIIIアール～`, dll.) untuk seluruh 21 game agar folder resmi Jepang tidak lagi salah jatuh ke `D.C. ~Da Capo~`.
  - Menambahkan `detectFromExecutable()` untuk mengenali `.exe` asli tiap game (`DC4PHDL.exe`, `DC4.exe`, `DC3PP.exe`, `DC3WY.exe`, `DC3DD.exe`, `DC3R.exe`, `DC3RX.exe`, `DC3.exe`, `DC2SC.exe`, `DC2PC.exe`, `DC2TY.exe`, `DC2FL.exe`, `DC2DM.exe`, `DC2.exe`, `DCWS.exe`, `DCSV.exe`, `DCAS.exe`, `DCDX.exe`, `DCPC.exe`, `DC.exe`, `DSIF.exe`, `DSAO.exe`) secara case-insensitive, tanpa menabrak aturan `DS.exe` ambigu milik Dal Segno dan tetap mendahulukan sidik jari biner `MES`.

## 4. Hasil verifikasi terakhir

- **Desktop CTest (`build/desktop`)**: **46/47 lulus, 0 gagal** (1 dilewati: `dc2ty_voice_test` karena `DC2TY_DATA` tidak ada di PC ini), termasuk:
  - [dc2fl_menu_test.cpp](../tests/dc2fl_menu_test.cpp) (Title, Start 3 kategori, Config/16-char System Voice, suara startup `*_sys2`, CG/Scene/Music + piksel render & drag scrollbar, Side Menu normal vs Scene Replay, load `DC2FL01.dat` + `system.dat`, dan `VOICE.DAT` di skrip cerita).
  - [dc2pc_flow_test.cpp](../tests/dc2pc_flow_test.cpp) (diperbarui agar `0x9C69` memverifikasi `MesProfileId::DC2FL` + `Opcode::ENTRY`, sementara `0x3B69` tetap menguji fallback `ClassicDC2`).
- **Host Java checks**:
  - `ProfileChecks`: **760/760 lulus** (termasuk upgrade `circus_generic -> dc2fl`, 26 skenario folder Jepang/Unicode, dan 22 skenario `.exe` asli).
  - `ExportChecks`: **356/356 lulus**.
- **Android Debug APK**: `assembleDebug`, `compileDebugAndroidTestJavaWithJavac`, `apksigner verify`, dan `adb install -r` ke `10DF1N05QN000H8` semuanya sukses.

## 5. Daftar tindak lanjut untuk sesi berikutnya

1. **Uji langsung di perangkat Android (`10DF1N05QN000H8`)**:
   - Cek tombol mengambang **Back / Sidemenu** di margin kiri 4:3 pada DC2FL (mode normal vs Scene Replay vs CG preview).
   - Cek suara panggilan judul `*_sys2` ("D.C. II Fall in Love") setelah pan langit -> sekolah, interaksi Music Mode scrollbar di layar sentuh, Save/Load, dan patch `id_Data`.
2. **Opsional: Dekoder `XPCM 0x101` untuk 11 berkas SE DC2FL (`AdvData/SE/261.pcm..271.pcm`)**:
   - 288 dari 299 SE DC2FL sudah memakai format yang didukung `xpcm.cpp`; 11 berkas (`261..271.pcm`) memakai header `XPCM f8=0x101` (22.05 kHz mono 16-bit terkompresi non-zlib; dispatch `DC2FL.EXE` di `0x2769c` -> `0x27902`). Tambahkan hanya jika ditemukan efek suara yang terasa hilang saat bermain.
3. **Persiapan rilis berikutnya (mis. `v0.7.9`) jika pengguna sudah mengonfirmasi hasil uji HP**:
   - Naikkan `versionCode` / `versionName` di `android/app/build.gradle`.
   - Buat catatan rilis multi-bahasa (`docs/releases/v0.7.9/id.md`, `en.md`, `release_notes_v0.7.9.md`), perbarui `docs/releases/README.md`, `CHANGELOG.md`, `README.md`, `README.en.md`, jalankan `ReleaseNotesChecks`, bangun release + debug APK, lalu terbitkan rilis GitHub.

## 6. Perintah cepat

```powershell
# 1. Uji C++ desktop (build/desktop)
cmd /c '"C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake --build build/desktop --parallel && ctest --test-dir build/desktop --output-on-failure -j4'

# 2. Uji host Java (ProfileChecks + ExportChecks)
$env:JAVA_HOME = 'C:/Program Files/Android/Android Studio/jbr'
$out = Join-Path $env:TEMP ('arisa-checks-' + [guid]::NewGuid())
New-Item -ItemType Directory -Path $out | Out-Null
$sdkJar = "$env:LOCALAPPDATA/Android/Sdk/platforms/android-36/android.jar"
$profileSources = Get-ChildItem android/app/src/main/java/org/dc4engine/profile/*.java | ForEach-Object FullName
& "$env:JAVA_HOME/bin/javac.exe" -encoding UTF-8 -cp $sdkJar -d $out $profileSources android/app/src/main/java/org/dc4engine/GameLibrary.java android/app/src/main/java/org/dc4engine/SaveArchive.java tests/android/ProfileChecks.java tests/android/ExportChecks.java
& "$env:JAVA_HOME/bin/java.exe" -cp $out org.dc4engine.ProfileChecks
& "$env:JAVA_HOME/bin/java.exe" -cp $out org.dc4engine.ExportChecks
Remove-Item -Recurse -Force $out

# 3. Bangun, verifikasi, dan pasang APK debug
$env:JAVA_HOME = 'C:/Program Files/Android/Android Studio/jbr'
$sdk = "$env:LOCALAPPDATA/Android/Sdk"
Push-Location android
.\gradlew.bat --offline :app:assembleDebug :app:compileDebugAndroidTestJavaWithJavac
& "$sdk/build-tools/36.1.0/apksigner.bat" verify --verbose app/build/outputs/apk/debug/app-debug.apk
adb install -r app/build/outputs/apk/debug/app-debug.apk
Pop-Location
```
