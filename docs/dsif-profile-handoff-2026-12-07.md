# Handoff Proyek Arisa32 (Kompatibilitas D.S. i.F. -Dal Segno- in Future & Lokalisasi UI JP) · 7 Desember 2026

Dokumen ini disusun agar pekerjaan pada Arisa32 dapat langsung dilanjutkan di sesi berikutnya memakai model AI atau IDE AI apa pun (Antigravity, OpenAI Codex, Claude Code, Cursor, Windsurf, atau Copilot).

## 1. Status cepat & lokasi kerja

- **Checkout aktif**: `E:\Games\Adv32roid`
- **Branch & remote**: `main` -> `SakuraSymphonyReTranslation/arisa32`
- **Status rilis**: **Belum dibuat rilis baru** (tag/rilis publik terbaru di GitHub masih `v0.7.9`, `versionCode 27`). Perubahan sesi ini sudah di-commit & push ke `main`, dan APK debug sudah terpasang serta terverifikasi di perangkat uji.
- **Aset referensi di HP uji (`10DF1N05QN000H8`, iQOO Z9x 5G, Android 16 / API 36)**:
  - `/sdcard/Gamehub/DSIF/AdvData` + `/sdcard/Gamehub/DSIF/id_Data` + `/sdcard/Gamehub/DSIF/DSIF.EXE`
- **Peringatan path**: `C:\Users\adamb\OneDrive\Documents\ChatGPT\Adv32roid` adalah repo Git kosong. Selalu set direktori kerja ke `E:\Games\Adv32roid`.
- **Aturan lokal (`AGENTS.md`)**: `E:\Games\Adv32roid\AGENTS.md` ada di lokal (diabaikan Git). Jika agent/IDE tidak membacanya otomatis, baca file tersebut terlebih dahulu.
- **Keputusan platform**: Port iOS dibatalkan sepenuhnya atas permintaan pengguna; proyek fokus penuh pada **Android** (dan inti desktop Windows untuk pengujian).

## 2. Aturan kerja proyek (wajib dipatuhi)

1. **Isolasi profil game**: Perubahan khusus suatu game (mis. `dsif`) tidak boleh mengubah perilaku profil game lain (`dal_segno`, `dc4`, `dc4ph`, `dc2pc`, `dc2ty`, `dc2sc`, `dc2fl`, `dc2dm`). Folder DSIF (`0xA1A1`) dan Dal Segno (`0x9F9A`) saling menolak skrip satu sama lain.
2. **Percabangan datar**: Maksimal kedalaman blok kondisi 2 sampai 3 tingkat di Java Android, JNI C++, dan inti C++ (gunakan guard clause, `switch`, tabel data, dan helper bersama).
3. **Ukuran proyek & file sementara**:
   - Gunakan kembali `build/desktop` dan direktori output standar Gradle (`android/app/build/outputs/apk/...`).
   - Simpan screenshot pengujian, hasil ekstraksi, log sementara, dan fixture sekali pakai di `%TEMP%` Windows lalu hapus setelah selesai.
4. **Berkas lokal tak terlacak yang harus dijaga (jangan dihapus atau di-commit)**:
   - `save-screen-test-data/`
   - `docs/dalsegno-iqoo-backlog-ame.png`
   - `docs/dalsegno-iqoo-dialog-ame-fixed.png`
   - `docs/dalsegno-iqoo-dialog-ame.png`
   - `docs/dalsegno-patch-id-2026-11-28.md`
5. **Catatan PowerShell Windows**:
   - Kompilasi CMake MSVC wajib lewat `cmd /c '"C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat" >nul && ...'`.
   - Jangan alihkan stdout biner seperti `adb exec-out screencap -p > file.png` langsung di PowerShell; selalu bungkus dengan `cmd /c`.

## 3. Ringkasan perubahan yang di-commit di sesi ini

### A. Profil khusus `D.S. i.F. -Dal Segno- in Future` (`dsif`, MES `0xA1A1`)

1. **Dialek MES `0xA1A1` & normalisasi `raw_op` bebas bentrokan**
   - Menambahkan `MesProfileId::DalSegnoInFuture`, `is_dalsegno_version()`, dan `is_dalsegno_if_version()` di [mesopcode.h](../core/include/arisa32/mesopcode.h) dan [mesopcode.cpp](../core/src/mesopcode.cpp):
     - Header 3 byte (`0xA1 0xA1 0x00`), batas kategori: `Nop 0x00`, `Param2 0x01..0x39`, `ParamStr 0x3A..0x42`, `Str 0x43..0x60`, `Text 0x61..0x65`, `Words4 0x66..0xFF`.
     - Diverifikasi terhadap seluruh skrip sistem & skrip cerita `fd_*.mes` dari `DSIF/AdvData/MES` hingga byte EOF tanpa error.
   - Menambahkan `bool dsif` dan `canonical_ds_raw_op()` di [messtream.h](../core/include/arisa32/messtream.h) dan [messtream.cpp](../core/src/messtream.cpp).
   - **Penting**: `canonical_ds_raw_op()` memakai `default: return 0xFF` (bukan `return op`) agar opcode DSIF tidak pernah bertabrakan dengan `raw_op` Dal Segno (`0x0F` TRANSITION vs `0x0F` QUIT, `0x46` VOICE vs `0x46` VOICE_EXTRA, `0x40` FACE_LAYER vs `0x40` callback, `0x6C` CONTROL_CAPTION vs `0x6C` modal konfirmasi, dll.).

2. **Pemetaan Slot, Sheet, UI, & Alur Skrip Khusus DSIF**
   - Pemetaan slot/sheet terverifikasi dari skrip asli DSIF (`0xA1A1`) vs Dal Segno (`0x9F9A`):
     - `LOAD_SHEET` (`0x3C`): offset **`+29`** (`MESWIN` = sheet `29`, `ADVMENUCHIP` = sheet `30`, `MOUSEGES` = sheet `33`; di Dal Segno `+26`).
     - UI chip sheet sistem (`TITLECHIP`, `MUSICCHIP`, `SAVELOADCHIP`, `LOGCHIP`, `CONFIGCHIP01`): slot **`15`** (di Dal Segno `14`).
     - Karakter BST (`0x3B` + `0x3E CHARACTER_LAYER` + `0x40 FACE_LAYER`): slot **`3..10`** -> `sprites_[0..7]` (di Dal Segno `2..9`).
     - Cut-in (`0x3B` + `0x3F EFFECT_LAYER`): slot **`20`** -> `sprites_[12]` (di Dal Segno `19`).
     - Message face (`0x3B` + `0x5E`): slot **`26`** -> `sprites_[13]` (di Dal Segno `23`); koordinat face dari `0x83` (`raw_op 0x7F`).
     - Mask (`MSK\*`): slot **`17`**; efek petal (`EFFCHANGESCREEN`): slot **`18`**.
   - **Layar Input Nama**: `main.mes` DSIF memanggil `0x1D (51, 1)` sebelum layar Title dan setelah nama dikonfirmasi, sedangkan layar input nama tokoh utama hanya `0x1D (51, 0)`. Di [scene_dalsegno.cpp](../core/src/scene_dalsegno.cpp) sudah dibatasi `(!c.dsif || c.p2 == 0)`.
   - **Placeholder Nama**: `dalsegno_text()` kini mengganti `$n` (dipakai skrip Jepang DSIF) selain `&n` dengan `vm_.given_name()`.
   - **Music Mode**: 40 lagu asli DSIF (`dsif_bgm_ids`, scroll max `34`, sheet `15`), `dispatch_dalsegno_music()` dan `load_dalsegno_upper_menu()` menggunakan `mes_engine_command()` sehingga kompatibel penuh untuk `0x9F9A` maupun `0xA1A1`.
   - **Scene Replay & Progress**: `award_dalsegno_scene()` menerima prefix `fd_` untuk DSIF, dan keluar Scene Replay memuat `sce_end.mes` (bukan `sc_end.mes`).
   - **Save/Load & Profil**:
     - Prefix `DSIF` (`savedata/DSIF00.dat` latest, `DSIF01.dat` auto, `DSIF02.dat` quick, `DSIF03..99.dat` 97 slot reguler) + `system-profile.dat` di [save_paths.h](../core/include/arisa32/save_paths.h) dan [scene_state.cpp](../core/src/scene_state.cpp).
     - Untuk `0xA1A1`, `save_state()` menyimpan snapshot Arisa32 (`DC4SAVE\0`) langsung ke `DSIF*.dat` (dan salinan `DSIF00.dat`), yang dibaca kembali secara penuh oleh `load_state()` tanpa memaksa struktur PC `0x11AF8` milik Dal Segno.
     - `load_dalsegno_system()` (`0x4D18`) tetap khusus `0x9F9A` agar `system.dat` DSIF (`0x8301`) tidak salah dibaca.

3. **Profil Android, Migrasi Entri Lama, Judul Skenario, & JNI**
   - Membuat [DalSegnoInFutureProfile.java](../android/app/src/main/java/org/dc4engine/profile/DalSegnoInFutureProfile.java) (`ID = "dsif"`, `DISPLAY_NAME = "D.S. i.F. -Dal Segno- in Future"`, bahasa dasar Jepang tanpa memaksa font Inggris MangaGamer, jalur scan `Gamehub/DSIF/AdvData`, dll.) serta berbagi helper dengan [DalSegnoProfile.java](../android/app/src/main/java/org/dc4engine/profile/DalSegnoProfile.java).
   - Mendaftarkan ke [GameProfileRegistry.java](../android/app/src/main/java/org/dc4engine/profile/GameProfileRegistry.java) (total 10 profil), [NativeSaveFiles.java](../android/app/src/main/java/org/dc4engine/profile/NativeSaveFiles.java), [Arisa32Activity.java](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java) (`isDalSegno()`, `hasNativeSidebar()`, `Back / Upper menu`, `supportsVisualEffects()`), [FloatingNavigationChecks.java](../android/app/src/androidTest/java/org/dc4engine/FloatingNavigationChecks.java), dan [arisa32_jni.cpp](../android/app/src/main/cpp/arisa32_jni.cpp).
   - Menambahkan dukungan prefix `fd_` di [ScenarioTitles.java](../android/app/src/main/java/org/dc4engine/profile/ScenarioTitles.java) serta aset 103 judul skenario dari `DSIF.EXE` di [dsif.tsv](../android/app/src/main/assets/scenario-titles/dsif.tsv).
   - Menambahkan migrasi profil otomatis di [GameLibrary.java](../android/app/src/main/java/org/dc4engine/GameLibrary.java): entri `library.properties` lama dengan `titleId=dsif` dan `profile=dc4` (atau `circus_generic`) otomatis naik ke `profile=dsif` saat pustaka dimuat.

### B. Perbaikan Notifikasi Auto-Scan & Lokalisasi Judul Game UI Jepang

- **Notifikasi auto-scan penyimpanan** di [Arisa32Activity.java](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java): mengganti `rootVolume.getName()` (yang tampil `"0"` pada `/storage/emulated/0`) menjadi `loc.label` (`"Penyimpanan Internal"` / `"Internal Storage"` / `"内部ストレージ"`).
- **Lokalisasi judul game saat bahasa UI Arisa32 diubah ke Jepang**: menambahkan `GameTitle.localizedTitle()`, `GameTitle.localizedDisplayName()`, `GameTitle.byPresetId()`, `GameTitle.all()` di [GameTitle.java](../android/app/src/main/java/org/dc4engine/profile/GameTitle.java) dan menerapkannya pada kartu pustaka, daftar 21 game di *Add Game*, dialog *Manage/Rename/Delete*, overlay *Launch*, dan toast scan di [Arisa32Activity.java](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java), sambil tetap menjaga nama kustom buatan pengguna.

## 4. Hasil verifikasi terakhir

- **Desktop CTest (`build/desktop`)**: **47 lulus, 1 dilewati (`dc2ty_voice_test`), 0 gagal**, termasuk:
  - [mesopcode_test.cpp](../tests/mesopcode_test.cpp): cakupan profil `0xA1A1`, normalisasi `raw_op`, dan regression guard `0x0F` -> `raw_op == 0xFF`.
  - [scene_test.cpp](../tests/scene_test.cpp): isolasi `0xA1A1` vs `0x9F9A`, substitusi `$n`, simpan/muat `DSIF03.dat` + `DSIF00.dat` + `system-profile.dat`.
- **Java Checks**:
  - `ProfileChecks`: **863/863 lulus** (termasuk pembacaan 103 judul langsung dari `DSIF.EXE`, lokalisasi 21 judul UI Jepang, migrasi entri `profile=dc4` -> `dsif`, dan isolasi ketat `DalSegnoProfile`).
  - `ExportChecks`: **356/356 lulus**.
- **Android Build & Uji Langsung di HP (`10DF1N05QN000H8`)**:
  - `:app:assembleDebug` & `:app:compileDebugAndroidTestJavaWithJavac` sukses, `apksigner verify` lulus, terpasang via `adb install -r`.
  - Diverifikasi visual di layar HP pada DSIF nyata (`/sdcard/Gamehub/DSIF/AdvData`):
    - Title Screen (`SYSTEM/TITLEBACK03`, 6 tombol menu bawah, `Back / Upper menu`, ~61 FPS)
    - Config (`SYSTEM/TEXT/SOUND/SC/MOUSE GESTURE`, toggle & slider)
    - Extra -> Music Mode (40 lagu, scrollbar gear & volume bar sheet 15, thumbnail OP movie)
    - Start -> Layar Input Nama (`0x1D (51, 0)`) -> Opening lens flare & fairy lights
    - Dialog (`D.S.i.F.` message box sheet 29, `$n` -> `Atsuya`, toolbar bawah, wait marker)
    - Upper Menu (`SAVE/LOAD/CONFIG/SIZE/TITLE/BACK` sheet 30)
    - Save Screen (Auto Save `DSIF01.dat` otomatis menampilkan judul `あれから１年`)
    - Event CG (`EVF_NE01A`) & Standing Sprite (`BST\NE_E2_A01_B`, ~54–58 FPS)

## 5. Saran langkah berikutnya (sebelum rilis berikutnya)

1. Uji langsung mode bahasa **Indonesia (`id_Data`)** pada DSIF di HP (wrapping teks, nama karakter, backlog, serta tombol pilihan cerita).
2. Uji langsung **CG Mode** (`cg_am..ne.mes`), **Scene Replay** (`sce_am..ne.mes` -> keluar via `sce_end.mes`), dan pemutaran **OP Movie (`DSIF_OP.mpg`)** dari Music Mode.
3. Opsional jika diinginkan interoperabilitas save PC Windows DSIF: petakan offset struct `DSIF*.dat` (`0x137B4` byte) dan `system.dat` (`0x8301` byte) dari `DSIF.EXE` seperti Dal Segno (`0x11AF8` / `0x4D18`).
4. Rilis GitHub berikutnya (`v0.8.0` / `versionCode 28`) baru dibuat setelah seluruh uji lanjutan dikonfirmasi pengguna.
