# Pengembangan dan pengujian Arisa32

**Bahasa Indonesia** | [English](development.en.md) · [Panduan Android](../README.md)

Untuk membuat APK, ikuti [petunjuk build Android](../android/README.md). Program SDL2 di bawah membantu pengembang menguji kode C++ dan mereproduksi masalah pada komputer Windows. Untuk menghubungkan HP ke folder game di PC, gunakan [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge).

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

Format simpan bergantung pada game.

| Game | Format |
| --- | --- |
| D.C.4, D.C.4 Plus Harmony | Format PC `.dat` + `.dat.arisa`, termasuk saat pilihan cerita atau peta terbuka |
| D.C. II P.C. dan edisi All Age | Dialog dan pilihan teks memakai format PC `.dat` + `.dat.arisa`. Slot peta dan alarm memakai format Arisa32 di dalam `.dat` |
| D.C. II Spring Celebration, D.C. II Fall in Love | Format PC `.dat` (`DC2SC00..30.dat` / `DC2FL00..30.dat`) + `.dat.arisa`; kompatibel lintas PC dan Android |
| D.C. II Dearest Marriage | Format PC `.dat` + `.dat.arisa`; save portabel lama tetap dapat dimuat |
| D.C. II To You | Format PC `.dat` + `.dat.arisa` dengan batas kompatibilitas di bawah; save portabel lama tetap dapat dimuat |
| Profil tanpa dukungan format PC | Format portabel `.dc4sav`, dengan berkas pratinjau dan metadata |

**Saat memilih cabang atau lokasi**, buka menu samping dan pilih **Save**. Setelah **Load**, pilihannya tetap terbuka. Untuk peta dan alarm D.C. II P.C., gunakan slot terpisah jika Anda juga bermain di PC. Muat slot khusus ini di Arisa32.

Untuk slot berformat PC, berkas `.dat.arisa` menyimpan keadaan tambahan, termasuk posisi pemutaran BGM dan efek suara berulang. Suara dialog diputar ulang dari awal. Game PC mengabaikan berkas pendamping ini. Arisa32 tetap dapat memuat `.dat` tanpa pendampingnya, tetapi musik dapat mulai dari awal dan sebagian keadaan tambahan tidak tersedia.

Untuk DC2TY, quicksave memakai `dc2ty00.dat`, salinan save manual terakhir memakai `dc2ty01.dat`, dan 48 slot manual mengikuti nomor PC: `02` sampai `04` pada halaman pertama, `08` sampai `12` pada halaman kedua, lalu berlanjut dengan jarak delapan nomor per halaman. Baris Save/Load menampilkan judul skenario dan ikon karakter. Pengujian memastikan struktur save diterima pembaca dan loader asli dalam emulasi terisolasi; pemulihan adegan penuh di aplikasi PC belum diverifikasi. Impor menolak overlay bersyarat, chip pada bidang latar, dan offset latar/pan bukan nol. Lihat [batas dan validasi save DC2TY](dc2ty-save-compatibility.md).

Untuk DC2DM, quicksave memakai `DC2DM01.dat`, autosave `DC2DM02.dat`, dan 100 slot biasa `DC2DM04.dat` sampai `DC2DM103.dat`. Arisa32 juga membaca salinan save terakhir PC `DC2DM03.dat`, tetapi tidak memperbarui salinan terpisah tersebut; pemilihan save terakhir turut memeriksa slot biasa. Judul di layar Save/Load mengikuti judul skenario, termasuk judul dari executable terjemahan. Progres menu dan galeri diimpor dari `system.dat`, kemudian disimpan oleh Arisa32 dalam `system-profile.dat`. Ekspor balik progres global ke `system.dat` belum tersedia; pemuatan hasil ekspor slot dengan executable PC juga belum diverifikasi langsung. Lihat [validasi DC2DM](dc2dm-save-progress-validation.md).

Di Windows, Arisa32 memakai folder simpan game jika tersedia, lalu mencoba membuat folder simpan di dalam `AdvData`. `build/desktop/saves/` menjadi lokasi cadangan. Gunakan `DC4_SAVE_DIR` untuk menentukan lokasi sendiri. Di Android, Arisa32 memakai folder simpan game jika dapat ditulisi, atau penyimpanan internal khusus aplikasi jika tidak.

Ekspor ZIP di Android menyediakan pilihan dengan atau tanpa `.dat.arisa`. Pilihan dengan pendamping menyimpan cadangan lebih lengkap untuk dipulihkan di Arisa32.

## Pengembangan dan diagnostik

Contoh berikut memakai D.C.4. Tentukan lokasi `AdvData` lewat `DC4_ADVDATA` seperti pada petunjuk Windows di atas.

```bat
rem Langsung membuka adegan tertentu:
build\desktop\arisa32_desktop.exe --scene dc4_kyo20190204a2

rem Mengambil tangkapan layar 1280x720 tanpa membuka jendela:
build\desktop\arisa32_desktop.exe --scene dc4_kyo20190204a2 --line 0 --shot %TEMP%\scene.bmp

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
