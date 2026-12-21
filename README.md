# Arisa32

**Bahasa Indonesia** | [English](README.en.md)

Arisa32 adalah implementasi ulang runtime visual novel CIRCUS adv32 dalam C++17 untuk seri Da Capo dan Dal Segno. Arisa32 berjalan di Windows dengan SDL2 dan di Android dengan NativeActivity + JNI, serta membaca skrip MES, gambar CRX/CRM, dan audio XPCM langsung dari instalasi game.

Arisa32 **v0.8.7** memperbaiki **Skip & Auto Play** pada **D.C.4 / D.C.4 Plus Harmony**, menambahkan decoder audio video **AC-3 / E-AC-3 / DTS / AAC-LATM / PCM** pada FFmpeg Android, memperbaiki **layar hitam & toolbar terkunci** di **D.C. III P.P.**, merapikan ukuran font textbox 4–5 baris seri **D.C. III**, serta memperbaiki bug acak **Master Volume mati** di `system.dat` **D.C. III With You / Dream Days**. [Rilis terbaru](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.7) · [Catatan rilis](docs/releases/v0.8.7/id.md) · [Riwayat versi](CHANGELOG.md) · [Kebijakan privasi](PRIVACY.md)

> [!WARNING]
> **Persyaratan utama untuk pengguna v0.8.5 ke bawah:** Mulai **v0.8.6**, APK rilis memakai kunci tanda tangan rilis khusus agar pembaruan lebih aman dan tidak dicurigai oleh Google Play Protect. Jika Anda sudah memakai **v0.8.6**, pembaruan ke **v0.8.7** berjalan langsung tanpa uninstall. Jika Anda masih memakai **v0.8.5 atau lebih lama**, cadangkan save terlebih dahulu (via **Cloud Save** atau **Export Saves**), lalu **uninstall Arisa32 lama terlebih dahulu** sebelum memasang **v0.8.7**.

> [!IMPORTANT]
> Seluruh kode sumber, arsitektur sistem, rekayasa balik opcode MES adv32, dekoder aset, antarmuka Android/JNI, dan dokumentasi repositori ini dibuat oleh Large Language Model (LLM).
>
> Nama proyek ini adalah Arisa32, menggantikan nama internal `dc4engine`. Paket Android tetap memakai identifier `org.dc4engine` untuk menjaga kompatibilitas data simpan dan lokasi berkas aplikasi.

> [!NOTE]
> Repositori ini tidak menyertakan aset game. Anda harus memiliki salinan sah dari game yang didukung. Arisa32 membaca skrip, gambar, dan audio dari folder `AdvData` tanpa mengubah aset tersebut. Arisa32 dapat menulis data simpan di folder game; lihat [data simpan](#data-simpan).

## Game yang didukung

Arisa32 mengenali 21 judul resmi berbasis CIRCUS adv32 dari seri Da Capo dan Dal Segno melalui deteksi skrip dan aset:

### Seri Da Capo 4

- `D.C.4 ~Da Capo 4~`
- `D.C.4 ~Da Capo 4~ Plus Harmony` (judul terpisah dengan deteksi rute skrip khusus)

### Seri Da Capo III

- `D.C. III ~Da Capo III~`
- `D.C. III R ~Da Capo III R~`
- `D.C. III P.P. ～Da Capo III Platinum Partner～`
- `D.C. III With You ～Da Capo III With You～`
- `D.C. III Dream Days ～Da Capo III Dream Days～`

Mulai **v0.8.3**, ketiga judul fandisk **D.C. III** (`dc3pp`, `dc3wy`, `dc3dd`) memiliki profil khusus mencakup Save/Load berformat PC + `.dat.arisa` + `system.dat`, Config & System Voice, Backlog dengan facelog & scene jump, Extra (CG, Music, Scenario Mode, dan P.P. Mode), Scenario Mode Replay dengan ikon toolbar padam, kesinambungan loop BGM, serta efek cuaca dan transisi. [Catatan rilis v0.8.3](docs/releases/v0.8.3/id.md)

### Seri Da Capo II

- `D.C. II ~Da Capo II~`
- `D.C. II Spring Celebration ~Da Capo II Spring Celebration~`
- `D.C. II P.C. ~Da Capo II Plus Communication~`
- `D.C. II To You ~Da Capo II To You~`
- `D.C. II Fall in Love ~Da Capo II Fall in Love~`
- `D.C. II Dearest Marriage ~Da Capo II Dearest Marriage~`

Menurut pengujian pengguna, D.C. II Dearest Marriage sudah dapat dimainkan sampai selesai (fully playable). Dukungan mencakup save PC, impor progres, suit, Reversi, menu, pilihan, suara, dan galeri CG. Versi 0.7.1 memperbaiki transisi pemilih cerita dan minigame, mempertahankan riwayat baca saat mengimpor progres PC, serta menyesuaikan tata letak teks Pretendard JP Bold. Lihat [catatan DC2DM 0.7.1](docs/releases/v0.7.1/id.md).

Pada game asli D.C. II P.C. (DC2PC) dan D.C. II To You (DC2TY), panah atas/bawah di area textbox menampilkan dialog sebelumnya atau kembali ke dialog terbaru yang sedang muncul. Kedua game ini tidak memiliki layar atau artwork backlog khusus. D.C. II Dearest Marriage (DC2DM) memiliki layar backlog tersendiri.

### Seri Da Capo pertama

- `D.C. ~Da Capo~`
- `D.C.P.C. ~Da Capo Plus Communication~`
- `D.C. White Season ~Da Capo White Season~`
- `D.C. Summer Vacation ~Da Capo Summer Vacation~`
- `D.C.A.S. ~Da Capo After Seasons~`
- `D.C. Dream X'mas ~Da Capo Dream X'mas~`

### Seri Dal Segno

- `D.S. -Dal Segno-` (MangaGamer Store 18+, Steam 18+ Adult Version, dan Steam All Age terdeteksi otomatis)
- `D.S. i.F. -Dal Segno- in Future`

Arisa32 mendukung D.S. -Dal Segno- (mulai v0.7.5) dan **D.S.i.F. -Dal Segno- in Future** (mulai v0.8.0). Dukungan mencakup Save/Load, Backlog, Scenario Replay, CG Mode, Music Mode, transisi, efek layar, dan BGM loop. [Catatan rilis v0.8.0](docs/releases/v0.8.0/id.md)

Edisi Standard, Limited, Deluxe, dan Download dikelompokkan ke judul utamanya. Game yang memakai engine lain, seperti D.C.4 Fortunate Departures & D.C.4 Sweet Harmony, tidak didukung.

## Platform dan fitur

### Windows

- Render 1280×720 dengan letterbox untuk mempertahankan rasio gambar.
- Render teks memakai font Windows, dengan MS Gothic sebagai pilihan bawaan dan opsi font TrueType lain.
- Pemutaran BGM, efek suara, dan suara karakter dari audio XPCM.
- Sistem Save/Load dengan 100 slot, quicksave, dan riwayat dialog.
- Layar judul, pengaturan, galeri, dan pemilih adegan.

### Android

- Pustaka game yang menyimpan daftar game dan mendeteksi 21 judul di atas secara otomatis.
- Pembacaan langsung dari MicroSD dan USB OTG (`/storage/XXXX-XXXX`) tanpa harus menyalin semua berkas ke penyimpanan internal.
- Font bawaan `MSGOTHIC.TTC` untuk teks Jepang dan pilihan Pretendard JP Bold, serta font sistem atau font TTF/OTF/TTC sendiri.
- Penghapusan game dari pustaka dengan pilihan untuk menghapus berkas salinan, serta deteksi entri duplikat.
- Antarmuka `ArisaUi` bertema adv32/CIRCUS dengan ikon lambang Arisa.
- Impor dan ekspor arsip data simpan dalam format ZIP.
- Kontrol sentuh layar penuh, riwayat dialog, dan skip dialog.
- Target Android API 36 dan mendukung Android 5.0 / API 21 ke atas. APK rilis dan debug masing-masing berisi `arm64-v8a` dan `armeabi-v7a`, dengan dukungan halaman memori 16 KB pada ARM64.

## Menyiapkan folder game

Pisahkan berkas game asli dan patch terjemahan di dalam folder game:

| Isi | Folder |
| --- | --- |
| Berkas game raw / original tanpa patch | `AdvData` |
| Patch bahasa Indonesia, jika ingin digunakan | `id_data` |
| Patch bahasa Inggris, jika ingin digunakan | `eng_data` |

Untuk versi original, cukup gunakan `AdvData`. Jika memakai patch, tetap simpan berkas asli di `AdvData`. Tempatkan paket terjemahan di folder `id_data` untuk bahasa Indonesia atau `eng_data` untuk bahasa Inggris, di samping `AdvData`. Pertahankan susunan subfolder dan berkas dari paket patch.

Di Android:

1. Tambahkan folder `AdvData` ke pustaka game.
2. Untuk memakai patch, buka pengaturan game dan pilih **Impor paket bahasa**. Pilih **Bahasa Indonesia** atau **English** sesuai isi patch, pilih enkode teks sesuai petunjuk pembuat patch, lalu pilih folder `id_data` untuk bahasa Indonesia atau `eng_data` untuk bahasa Inggris.
3. Pilih bahasa yang ingin dimainkan melalui **Bahasa game**. Versi original memakai pilihan bahasa Jepang; setiap bahasa memiliki data simpan terpisah.

Arisa32 otomatis mengenali `id_data` sebagai paket bahasa Indonesia dan `eng_data` sebagai paket bahasa Inggris. Jika patch Inggris memakai nama folder `id_data`, daftarkan melalui **Impor paket bahasa** dengan pilihan **English** agar tersedia sebagai bahasa Inggris.

## Build dan jalankan di Windows

Pasang Visual Studio atau Visual Studio Build Tools dengan komponen **Desktop development with C++** dan **C++ CMake tools for Windows**, lalu jalankan dari folder repositori:

```bat
build.bat
build\desktop\arisa32_desktop.exe "D:\Games\DC4\AdvData"
```

`build.bat` mendeteksi Visual Studio dan membuat build Release x64 di `build/desktop`. Header dan pustaka impor SDL2 tersedia di `third_party/sdl2`; proses build menyalin `SDL2.dll` ke samping `arisa32_desktop.exe`.

Anda juga dapat menentukan lokasi game lewat variabel lingkungan `DC4_ADVDATA`:

```bat
set "DC4_ADVDATA=D:\Games\DC4\AdvData"
build\desktop\arisa32_desktop.exe
```

Jika Anda tidak memberikan lokasi, aplikasi mencari folder `DC4/AdvData` di sekitar direktori kerja dan executable. Untuk D.C.4, adegan pembuka bawaan adalah `dc4_kyo20190204a1.mes`.

## Build untuk Android

Untuk membuat APK debug di Linux, macOS, atau Windows melalui Git Bash / MSYS2:

```bash
bash android/build_apk.sh
```

Skrip menghasilkan `android/Arisa32-debug.apk` dari proyek Gradle yang sama dengan Android Studio. Siapkan:

- Android SDK dengan platform `android-36` dan Build Tools yang dibutuhkan Gradle.
- Android NDK `27.3.13750724`.
- CMake `3.22.1`.
- JDK 17 atau lebih baru.

Untuk membuat APK rilis, jalankan perintah berikut dari folder `android`:

```bash
./gradlew assembleRelease
```

Build menghasilkan APK universal yang berisi ARM64 dan ARMv7. Di PowerShell, gunakan `.\gradlew.bat` sebagai pengganti `./gradlew`. Lihat [panduan Android](android/README.md) untuk rincian build, pengaturan penyimpanan, dan pemasangan lewat ADB.

APK siap pasang tersedia di [GitHub Releases](https://github.com/SakuraSymphonyReTranslation/arisa32/releases):

| APK v0.8.3 | Android minimum | Kegunaan |
| --- | --- | --- |
| `Arisa32-v0.8.3.apk` | 5.0 / API 21 | Rilis untuk penggunaan biasa |
| `Arisa32-v0.8.3-debug.apk` | 5.0 / API 21 | Debug untuk pengujian dan diagnosis |

Kedua APK bersifat universal dan masing-masing berisi ARM64 serta ARMv7. `SHA256SUMS.txt` memuat checksum kedua APK.

Pembaru di dalam aplikasi mengunduh paket rilis universal. Pasang pembaruan tanpa menghapus aplikasi agar data tetap tersimpan.

## Kontrol membaca di desktop

| Input | Tindakan |
| --- | --- |
| Klik kiri, Space, Enter | Tampilkan seluruh teks yang sedang diketik, lalu lanjutkan dialog |
| Klik kanan, H, tombol OFF/Close | Sembunyikan atau tampilkan jendela pesan |
| A, tombol AUTO | Lanjutkan otomatis setelah teks dan suara selesai |
| S, tombol SKIP; tahan Ctrl | Lewati dialog |
| V, tombol VOICE | Putar ulang suara dialog saat ini |
| F5, tombol QUICK SAVE | Buat quicksave |
| F9, tombol QUICK LOAD | Muat quicksave |
| Tombol SAVE / LOAD | Buka layar Save/Load dengan 100 slot |
| 1-9 / 0 di Save/Load | Pilih slot 1-10 pada halaman saat ini |
| Kiri/Kanan, Page Up/Down di Save/Load | Ganti halaman; berputar di antara 10 halaman |
| Tab di Save/Load | Beralih antara layar Save dan Load |
| B, tombol BACKLOG, roda mouse ke atas | Buka riwayat dialog |
| Roda mouse, tombol panah, Page Up/Down | Gulir riwayat dialog |
| Klik pilihan atau tekan 1-9 | Pilih jawaban |
| F11, Alt+Enter | Beralih ke atau dari layar penuh |
| F1 | Tampilkan dialog kontrol |
| Esc | Tutup riwayat dialog, batalkan auto/skip, atau keluar |

## Data simpan

Format simpan bergantung pada game:

| Game | Format |
| --- | --- |
| D.C. II P.C., D.C.4, D.C.4 Plus Harmony | Format PC `.dat`, dengan berkas pendamping `.dat.arisa` untuk keadaan tambahan Arisa32 |
| D.C. II Spring Celebration, D.C. II Fall in Love | Format PC `.dat` (`DC2SC00..30.dat` / `DC2FL00..30.dat`) + `.dat.arisa`; kompatibel lintas PC dan Android |
| D.C. II Dearest Marriage | Format PC `.dat` + `.dat.arisa`; save portabel lama tetap dapat dimuat |
| D.C. II To You | Format PC `.dat` + `.dat.arisa` dengan batas kompatibilitas di bawah; save portabel lama tetap dapat dimuat |
| Profil tanpa dukungan format PC | Format portabel `.dc4sav`, dengan berkas pratinjau dan metadata |

Arisa32 dapat membaca dan menulis format PC untuk tujuh judul di atas. Berkas `.dat.arisa` menyimpan keadaan tambahan, termasuk posisi pemutaran BGM dan efek suara berulang. Posisi di tengah suara dialog belum disimpan; suara dialog diputar ulang dari awal. Game PC mengabaikan berkas pendamping ini. Arisa32 tetap dapat memuat `.dat` tanpa pendampingnya, tetapi musik dapat mulai dari awal dan sebagian keadaan tambahan tidak tersedia.

Untuk DC2TY, quicksave memakai `dc2ty00.dat`, salinan save manual terakhir memakai `dc2ty01.dat`, dan 48 slot manual mengikuti nomor PC: `02` sampai `04` pada halaman pertama, `08` sampai `12` pada halaman kedua, lalu berlanjut dengan jarak delapan nomor per halaman. Baris Save/Load menampilkan judul skenario dan ikon karakter. Pengujian memastikan struktur save diterima pembaca dan loader asli dalam emulasi terisolasi; pemulihan adegan penuh di aplikasi PC belum diverifikasi. Impor menolak overlay bersyarat, chip pada bidang latar, dan offset latar/pan bukan nol. Lihat [batas dan validasi save DC2TY](docs/dc2ty-save-compatibility.md).

Untuk DC2DM, quicksave memakai `DC2DM01.dat`, autosave `DC2DM02.dat`, dan 100 slot biasa `DC2DM04.dat` sampai `DC2DM103.dat`. Arisa32 juga membaca salinan save terakhir PC `DC2DM03.dat`, tetapi tidak memperbarui salinan terpisah tersebut; pemilihan save terakhir turut memeriksa slot biasa. Judul di layar Save/Load mengikuti judul skenario, termasuk judul dari executable terjemahan. Progres menu dan galeri diimpor dari `system.dat`, kemudian disimpan oleh Arisa32 dalam `system-profile.dat`. Ekspor balik progres global ke `system.dat` belum tersedia; pemuatan hasil ekspor slot dengan executable PC juga belum diverifikasi langsung. Lihat [validasi DC2DM](docs/dc2dm-save-progress-validation.md).

Di Windows, Arisa32 memakai folder simpan game jika tersedia, lalu mencoba membuat folder simpan di dalam `AdvData`. `build/desktop/saves/` menjadi lokasi cadangan. Gunakan `DC4_SAVE_DIR` untuk menentukan lokasi sendiri. Di Android, Arisa32 memakai folder simpan game jika dapat ditulisi, atau penyimpanan internal khusus aplikasi jika tidak.

Ekspor ZIP di Android menyediakan pilihan dengan atau tanpa `.dat.arisa`. Pilihan dengan pendamping menyimpan cadangan lebih lengkap untuk dipulihkan di Arisa32.

## Pengembangan dan diagnostik

Contoh berikut memakai D.C.4. Tentukan lokasi `AdvData` lewat `DC4_ADVDATA` seperti pada petunjuk Windows di atas.

```bat
rem Langsung membuka adegan tertentu:
build\desktop\arisa32_desktop.exe --scene dc4_kyo20190204a2

rem Mengambil tangkapan layar 1280x720 tanpa membuka jendela:
build\desktop\arisa32_desktop.exe --scene dc4_kyo20190204a2 --line 0 --shot work\scene.bmp

rem Memeriksa layar judul atau menguji audio:
build\desktop\arisa32_desktop.exe --title
build\desktop\arisa32_desktop.exe --testaudio

rem Menampilkan seluruh opsi CLI:
build\desktop\arisa32_desktop.exe --help
```

Jalankan pengujian regresi CTest dari lingkungan yang menyediakan compiler C++, CMake, dan Ninja:

```sh
cmake -S . -B build/desktop -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/desktop --parallel
ctest --test-dir build/desktop --output-on-failure
```

Probe Android DC2DM memakai pustaka JNI dari APK dan salinan save PC dalam folder sementara terpisah. Probe tidak memasang aplikasi atau menulis ke folder game:

```sh
python tests/android/run_dc2dm_save_probe.py --apk path/to/app-debug.apk --saves path/to/copied/SaveData --serial DEVICE_SERIAL --data "/sdcard/Gamehub/Da Capo 2 Dearest Marriage/AdvData" --exe "/sdcard/Gamehub/Da Capo 2 Dearest Marriage/DC2DM.EXE" --font path/to/msgothic.ttc
```

## Struktur repositori

- `core/`: VM skrip C++17, interpreter MES, dekoder CRX/CRM, audio XPCM, dan render adegan.
- `sdl_desktop/`: Aplikasi desktop SDL2, pengelolaan jendela, pemutaran audio, riwayat dialog, dan tangkapan layar.
- `android/`: Aplikasi Android, penghubung JNI, komponen `ArisaUi`, dan pustaka game.
- `tools/`: Disassembler `mesdis`, alat pemeriksaan aset `crx_tool`, `crm_tool`, `voicetool`, dan alat analisis lain.
- `tests/`: Pengujian unit dan regresi untuk opcode VM, data simpan, audio, dan pemuatan sumber daya.
- `docs/`: Dokumentasi rekayasa balik, tabel dispatch opcode, dan temuan tentang engine.

## Status dan batasan

- Cakupan proyek adalah skrip dan aset CIRCUS adv32 untuk seri Da Capo dan Dal Segno. Game dengan engine lain tidak didukung.
- Alur dialog, percabangan pilihan, suara karakter, transisi latar, CG, BGM, dan menu sistem sudah tersedia. Sebagian opcode dan perilaku game masih memerlukan pemeriksaan. Audit dalam [RE-HANDOFF.md](docs/RE-HANDOFF.md) bagian 12 mencatat sekitar 39% kemunculan opcode belum memiliki jalur kode eksplisit pada 13 Oktober 2026; angka historis ini bukan pengukuran cakupan rilis saat ini.
- Kompatibilitas save PC terbatas pada judul yang tercantum di [data simpan](#data-simpan).
- Arisa32 adalah proyek rekayasa balik independen dengan pendekatan clean-room untuk riset dan pelestarian, bukan produk resmi CIRCUS. Proyek ini masih dalam pengembangan.

## Hak cipta dan merek dagang

Nama **D.C. \~Da Capo\~**, **D.C. II**, **D.C. III**, **D.C.4**, **D.S. -Dal Segno-**, serta **CIRCUS / adv32** dan aset game terkait adalah kekayaan intelektual CIRCUS.

Proyek ini bertujuan untuk pendidikan, interoperabilitas, dan pelestarian. Repositori tidak menyertakan atau mendistribusikan aset game berhak cipta, termasuk skrip `.mes`, gambar `.crx`/`.crm`, dan audio `.xpcm`/`VOICE.DAT`. Pengguna harus menyediakan salinan game sah milik sendiri.
