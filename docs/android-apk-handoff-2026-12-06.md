# Handoff Proyek Arisa32 (v0.7.8) · 6 Desember 2026

Dokumen ini disusun agar pekerjaan pada Arisa32 dapat langsung dilanjutkan di sesi berikutnya memakai model AI atau IDE AI apa pun (Antigravity, OpenAI Codex, Claude Code, Cursor, Windsurf, atau Copilot).

## 1. Status cepat & lokasi kerja

- **Checkout aktif**: `E:\Games\Adv32roid`
- **Branch & remote**: `main` -> `SakuraSymphonyReTranslation/arisa32`
- **Versi rilis**: `v0.7.8` (`versionCode 26`, Android API 21+, universal `arm64-v8a` + `armeabi-v7a`, paket `org.dc4engine`)
- **Peringatan path**: `C:\Users\adamb\OneDrive\Documents\ChatGPT\Adv32roid` adalah repo Git kosong. Selalu set direktori kerja ke `E:\Games\Adv32roid`.
- **Aturan lokal (`AGENTS.md`)**: `E:\Games\Adv32roid\AGENTS.md` ada di lokal namun diabaikan Git (`.gitignore:103`). Jika IDE/agent tidak membaca `AGENTS.md` secara otomatis, baca file tersebut di awal sesi dan ikuti ringkasan aturan di Bagian 2.

## 2. Aturan kerja proyek (wajib untuk semua model/IDE)

1. **Percabangan datar (anti-nested `if/else if`)**:
   - Jaga kedalaman blok kondisi maksimal 2 hingga 3 tingkat di seluruh basis kode (Java Android, profil game, JNI C++, dan inti C++).
   - Gunakan guard clause (`return`/`continue` awal), `switch`, tabel/map data, atau helper bersama (`GameTitle`, `MovieFiles`, `ScenarioTitles`, `GameDataFiles`) alih-alih rantai `else if` panjang atau logika berulang lintas profil.
   - Pisahkan fungsi besar yang mencampur banyak tanggung jawab sambil menjaga perilaku, urutan prioritas, dan kompatibilitas save.
2. **Ukuran proyek & keluaran sementara**:
   - Gunakan kembali `build/desktop` dan output standar Gradle (`android/app/build/outputs/apk/...`). Jangan membuat salinan folder build atau folder QA permanen baru di dalam repo.
   - Letakkan staging APK, tangkapan layar, ekstraksi sementara, dan probe di `%TEMP%` Windows lalu hapus setelah selesai.
3. **Perlindungan berkas pengguna & working tree**:
   - Jangan hapus atau commit berkas lokal tak terlacak yang sudah ada sebelum sesi ini: `save-screen-test-data/`, `docs/dalsegno-iqoo-backlog-ame.png`, `docs/dalsegno-iqoo-dialog-ame-fixed.png`, `docs/dalsegno-iqoo-dialog-ame.png`, `docs/dalsegno-patch-id-2026-11-28.md`.
   - Jangan menyentuh save pengguna (`*.preview.bmp`, `SaveData`), keystore, atau konfigurasi lokal.
   - Untuk uji instrumentasi Android, selalu gunakan paket QA terisolasi (`org.dc4engine.updateqa` lewat `tests/android/update-qa.init.gradle`), bukan menimpa data paket produksi `org.dc4engine`, dan copot paket QA setelah selesai.
4. **Konvensi rilis multi-bahasa**:
   - Setiap rilis wajib memiliki `docs/releases/<tag>/id.md`, `docs/releases/<tag>/en.md`, `release_notes_<tag>.md` (isi `id.md` dengan tautan absolut ke `en.md`), serta pembaruan `docs/releases/README.md`, `CHANGELOG.md`, `README.md`, dan `README.en.md`. Lihat [panduan rilis](releases/README.md).
   - Jalankan `ReleaseNotesChecks docs/releases` sebelum menerbitkan rilis.
5. **Fakta domain penting**:
   - **D.C. III ADV32** pada dasarnya adalah game JP (`AdvData`) yang opsional bisa diberi patch overlay `id_data` atau `eng_data`. Versi resmi Inggris D.C. III di PC memakai engine Unity, bukan ADV32.

## 3. Ringkasan perubahan yang dirilis di v0.7.8

1. **D.C. II Dearest Marriage · Music Mode**:
   - Disassembly `DC2DM.EXE` layanan `213` (`0x412df0..0x414ea0`) menunjukkan Music Mode asli mendaftar dan memutar seluruh 73 entri tabel musik tanpa memeriksa bitset bank 96 (`seen_music`) dan tanpa label `????????`.
   - Pada `core/src/system_menu.cpp`, `music_unlocked()` mengembalikan `true` khusus untuk profil `dc2dm`, dan `play_music()` tidak lagi diblokir flag playlist `100[21]` milik D.C.4. Lagu opening `068` (`112.pcm`), `069` (`113.pcm`), `070` (`114.pcm`), dan `047` (`214.pcm`) kini tampil dan dapat diputar langsung. Profil lain tidak berubah.
   - Regresi sintetis ditambahkan di [dc2dm_menu_test.cpp](../tests/dc2dm_menu_test.cpp).
2. **Keamanan impor save Android (folder langsung, SAF, dan ZIP)**:
   - `SaveArchive.replaceSave()` dipakai bersama untuk impor folder langsung, SAF, dan ZIP: tulis ke file sementara unik di folder tujuan, `fsync`, tutup, lalu `renameTo()`. Jika gagal (0-byte, tak terbaca, FUSE `EIO` tengah-aliran, CRC rusak, atau tujuan terblokir), save lama tetap utuh dan file `.tmp` dibersihkan.
   - `SaveArchive.importSubfolder()` memproses berkas lebih dulu sebelum turun ke subfolder `SaveData`/`SaveGame` agar save bersarang selalu menang atas duplikat di induk, terlepas dari urutan cursor penyedia dokumen Android.
   - Diuji lewat suite SAF terisolasi (`SaveImportChecks`, `SyntheticSaveDocumentsProvider`, `SyntheticTreePickerActivity`) pada Android 16 (API 36).
3. **Deteksi koleksi game & konsolidasi profil**:
   - `GameTitle` menyatukan jalur standar dan pencocokan judul untuk `GameLibrary.findPreset()` / `Arisa32Activity.scanForSpecificGame()`, memprioritaskan lokasi standar, menolak edisi yang berkonflik (D.C. III vs D.C. III R, D.C. I/II Plus Communication, Dal Segno vs D.S. i.F.), dan memperbaiki pencocokan folder D.C. III seperti `Da Capo 3 JP Ver`.
   - `MovieFiles` dan `ScenarioTitles.standardTitle()` di metode default `GameProfile` menggantikan duplikasi pencarian video/judul lintas profil DC4, DC4PH, DC2, dan Generic Circus, sambil mempertahankan pencari video tersendiri pada `DalSegnoProfile`. Duplikat `child()` dipindah ke `GameDataFiles`.
4. **Perataan percabangan (Audit Temuan #1 sampai #5)**:
   - Seluruh 5 temuan di [android-apk-branch-audit.md](android-apk-branch-audit.md) selesai:
     - `Arisa32Activity`: `resolveUriToDirectPath()`, `findSharedDataDir()` (kedalaman 6 -> 2), dan `onActivityResult()` (dipecah dengan `switch` + handler per operasi).
     - `arisa32_jni.cpp`: `dc4Touch()` (`dispatch_touch_tag()`, `is_java_shell_action()`, `clear_pressed()`) dan `dc4SetPaused()` (`save_pause_checkpoint()`).
     - Inti C++: `SceneRunner::dispatch_layer_command()` di `scene.cpp` (kedalaman 6 -> 2), `SystemMenu::activate_confirmed()` di `system_menu.cpp` (dipecah per profil), dan `SceneRunner::restore_state()` di `scene_state.cpp` (dipecah lewat `StateRestore`).

## 4. Artefak build & hasil verifikasi v0.7.8

| Artefak | Lokasi output Gradle | Ukuran | SHA-256 |
| --- | --- | ---: | --- |
| `Arisa32-v0.7.8.apk` | `android/app/build/outputs/apk/release/app-release.apk` | 16.474.198 byte | `87e32e3f897ddae042632085e788bffa5baba156f4610dfda026239562375b6d` |
| `Arisa32-v0.7.8-debug.apk` | `android/app/build/outputs/apk/debug/app-debug.apk` | 17.436.180 byte | `b2859f36b12dcb8d7a74fef98c394498e63605350266e3ea7f25cd2d0130e2c7` |

- `ProfileChecks`: **698** lulus.
- `ExportChecks`: **356** lulus.
- `ReleaseNotesChecks docs/releases`: **227** lulus.
- CTest desktop (`build/desktop`): **45/46** lulus, 1 dilewati (`dc2ty_voice_test` karena `DC2TY_DATA` tidak disetel), 0 gagal.
- Instrumentasi SAF terisolasi di perangkat API 36 (`10DF1N05QN000H8`, iQOO Z9x 5G): **148** lulus (`-e saveImportOnly true`); paket QA `org.dc4engine.updateqa` dan `.test` sudah dicopot kembali.
- Probe JNI arm64 (`tests/android/run_replay_probe.py`) di perangkat API 36: 9 kasus replay, normalisasi spasi CP932, 24 rute peta (termasuk save/restart), dan 4 kasus locked progression lulus.
- Verifikasi `apksigner` pada kedua APK v0.7.8: lulus v1 + v2, `versionCode 26`, `versionName 0.7.8`, `minSdk 21`, ABI `arm64-v8a` & `armeabi-v7a`.

## 5. Lingkungan lokal & perintah siap pakai

- **JDK**: `C:/Program Files/Android/Android Studio/jbr`
- **Android SDK**: `%LOCALAPPDATA%\Android\Sdk` (`platforms/android-36`, `build-tools/36.1.0`, NDK `27.3.13750724`, CMake `3.22.1`)
- **MSVC Desktop**: `C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat`
- **Perangkat uji ADB**: `10DF1N05QN000H8` (Android 16 / API 36, iQOO I2219)
- **GitHub CLI**: `gh` sudah terautentikasi untuk `SakuraSymphonyReTranslation/arisa32`

### Catatan teknis Windows / PowerShell

- Kompilasi CMake MSVC harus dijalankan melalui `cmd /c '"...\vcvars64.bat" >nul && ...'`, bukan langsung di PowerShell polos (header STL seperti `<array>` tidak ditemukan tanpa vcvars).
- Jangan alihkan output biner seperti `adb exec-out screencap -p > file.png` langsung di PowerShell (merusak byte PNG); bungkus dengan `cmd /c`.

### Jalankan uji host Java

```powershell
Set-Location -LiteralPath 'E:\Games\Adv32roid'
$env:JAVA_HOME = 'C:/Program Files/Android/Android Studio/jbr'
$sdk = "$env:LOCALAPPDATA/Android/Sdk"
$jar = "$sdk/platforms/android-36/android.jar"
$classes = (New-Item -ItemType Directory -Path (Join-Path $env:TEMP ('arisa-checks-' + [guid]::NewGuid()))).FullName
try {
    & "$env:JAVA_HOME/bin/javac.exe" -encoding UTF-8 -cp $jar -d $classes `
        android/app/src/main/java/org/dc4engine/GameLibrary.java `
        android/app/src/main/java/org/dc4engine/SaveArchive.java `
        android/app/src/main/java/org/dc4engine/ReleaseNotes.java `
        (Get-ChildItem android/app/src/main/java/org/dc4engine/profile/*.java).FullName `
        tests/android/ProfileChecks.java tests/android/ExportChecks.java tests/android/ReleaseNotesChecks.java
    if ($LASTEXITCODE -ne 0) { throw 'Javac gagal' }
    & "$env:JAVA_HOME/bin/java.exe" -cp $classes org.dc4engine.ProfileChecks
    & "$env:JAVA_HOME/bin/java.exe" -cp $classes org.dc4engine.ExportChecks
    & "$env:JAVA_HOME/bin/java.exe" -cp $classes org.dc4engine.ReleaseNotesChecks docs/releases
} finally {
    Remove-Item -Recurse -Force -LiteralPath $classes -ErrorAction SilentlyContinue
}
```

### Jalankan build & CTest desktop

```powershell
Set-Location -LiteralPath 'E:\Games\Adv32roid'
cmd /c '"C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake --build build/desktop --parallel && ctest --test-dir build/desktop --output-on-failure --parallel 4'
```

### Bangun & verifikasi APK Android

```powershell
Set-Location -LiteralPath 'E:\Games\Adv32roid\android'
$env:JAVA_HOME = 'C:/Program Files/Android/Android Studio/jbr'
$sdk = "$env:LOCALAPPDATA/Android/Sdk"
.\gradlew.bat --offline :app:assembleRelease :app:assembleDebug :app:compileDebugAndroidTestJavaWithJavac
& "$sdk/build-tools/36.1.0/apksigner.bat" verify --verbose app/build/outputs/apk/release/app-release.apk
& "$sdk/build-tools/36.1.0/apksigner.bat" verify --verbose app/build/outputs/apk/debug/app-debug.apk
```

## 6. Pekerjaan terbuka & saran sesi berikutnya

1. **Kegagalan lama `LibraryChecks`**: `tests/android/LibraryChecks.java` masih memiliki kegagalan bawaan `wrong game rejected` karena harness mengharapkan validasi identitas arsip yang ketat sementara importer saat ini melewati manifest. Lihat [tests/android/README.md](../tests/android/README.md#L224).
2. **Pemasangan v0.7.8 di perangkat uji**: Perangkat `10DF1N05QN000H8` masih memakai debug build v0.7.7 dari pengujian DC2DM sebelumnya. Pasang `Arisa32-v0.7.8.apk` (atau debug v0.7.8) jika ingin memverifikasi pembaruan di perangkat.
3. **Kandidat pemeliharaan lanjutan (opsional)**: Jika kelak menyentuh fungsi panjang lain di `core/src/scene.cpp`, `core/src/system_menu.cpp`, atau `android/app/src/main/java/org/dc4engine/Arisa32Activity.java`, lanjutkan pola perataan cabang yang sama.

## 7. Prompt siap tempel untuk model / IDE AI lain

Salin blok berikut saat memulai sesi baru di Codex, Claude Code, Cursor, atau chat Antigravity baru:

```text
Lanjutkan pengembangan proyek Arisa32 di direktori kerja E:\Games\Adv32roid (branch main).
Baca lebih dulu:
1. E:\Games\Adv32roid\AGENTS.md (aturan percabangan datar, direktori sementara %TEMP%, perlindungan berkas lokal)
2. E:\Games\Adv32roid\docs\android-apk-handoff-2026-12-06.md (status rilis v0.7.8, lingkungan build/test, dan berkas untracked yang harus dijaga)

Jangan hapus atau commit berkas lokal save-screen-test-data/ maupun docs/dalsegno-*.
Tugas baru saya adalah: <tulis tugas di sini>
```
