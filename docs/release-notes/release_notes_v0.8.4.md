**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/main/docs/releases/v0.8.4/en.md)

# Arisa32 v0.8.4 - Perbaikan Seri D.C. III Fandisk, Pengaturan Font, Transisi D.C. II & Optimasi Ukuran Aplikasi

Arisa32 v0.8.4 menyempurnakan tampilan dan kompatibilitas seri fandisk **D.C. III** (**D.C. III P.P. ～Da Capo III Platinum Partner～**, **D.C. III With You ～Da Capo III With You～**, dan **D.C. III Dream Days ～Da Capo III Dream Days～**), menambahkan transisi lingkaran saat memuat save pada seri **D.C. II**, memisahkan modul Da Capo dan Dal Segno, serta memangkas ukuran terpasang aplikasi Android secara signifikan tanpa mengorbankan fitur.

### Seri D.C. III Fandisk (`dc3pp`, `dc3wy`, `dc3dd`)

- **Koordinat & ukuran sprite akurat seperti versi PC**: memperbaiki pemuatan varian sprite close-up `_B` (`preserve_variant`) untuk **DC3PP**, **DC3WY**, dan **DC3DD** beserta fallback aman, serta menyelaraskan offset koordinat sprite (`cur_x`, `cur_y`) saat membaca dan menulis save native `DC3WY*.dat` dan `DC3DD*.dat` agar posisi karakter tidak melenceng atau terpusat sendiri.
- **Perbaikan adegan layar hitam (DC3WY & DC3DD)**: membersihkan status layar hitam internal saat latar baru dimuat atau efek guncangan layar (`0E 3/4/6/17`) dijalankan setelah *fade to black* (`0E 2`), sehingga latar dan sprite karakter selalu tampil penuh.
- **Transisi bola-bola otentik (`EFFBREAK.CRX` / `EFF.CRX`)**: menerapkan transisi lingkaran mengecil saat memuat save, kembali ke layar judul, memilih skenario (`sceselect`), serta masuk dan keluar **Scenario Mode Replay** di **DC3WY** & **DC3DD**, tanpa terhambat nilai variabel lama `var(99, 10)` dan dengan urutan *fade-in* layar judul agar background dan tombol menu muncul bersamaan.
- **Pengaturan ukuran font (`18`–`22`) & gaya 3 varian font ala DC2DM**: membuka opsi **Ukuran font dialog (`18`–`22`)** secara *live* untuk **DC3PP**, **DC3WY**, dan **DC3DD** di textbox maupun backlog, serta menerapkan gaya render **MS Gothic** (`face_index = 0`, *fixed-grid* tajam + rasio Latin ramping), **Pretendard JP Bold** (*proportional* + *auto-fit*), dan **Bawaan sistem** tanpa mengubah *word-wrap* asli DC3.
- **Save/Load & Backlog D.C. III Dream Days (`dc3dd`)**:
  - Menampilkan thumbnail pratinjau adegan di kartu Save/Load, memperbaiki nomor halaman `1/10p` agar tidak bertumpuk, menambahkan tombol pintas `QLOAD` beserta posisi tepat `NEW` dan `AUTO` sesuai `LOAD.mes`, serta menyelaraskan urutan 10 slot manual per halaman dengan versi PC.
  - Memperbaiki posisi centang `サムネイルを有効にする` di Backlog agar berada rapi di dalam kotak biru, serta memungkinkan menggeser/mengetuk kotak pratinjau adegan di semua baris tanpa kembali ke bawah sendiri.
- **Judul skenario Save/Load mengikuti patch aktif**: mengekstrak judul skenario langsung dari berkas `MES/sce_*.mes` (termasuk `sce_all.mes` pada DC3DD) di folder patch aktif sehingga baris judul Save/Load otomatis berbahasa Indonesia, English, atau Jepang sesuai bahasa/patch yang dipilih.

### Seri D.C. II & Struktur Kode

- **Transisi muat save seri D.C. II (`dc2pc`, `dc2ty`, `dc2sc`, `dc2fl`)**: mengaktifkan transisi lingkaran `0D 14` (`EFF.CRX`) saat memuat save pada **D.C. II Plus Communication (`dc2pc`, `0D 14, 5`)** dan **D.C. II To You (`dc2ty`, `0D 14, 4`)**, melengkapi dukungan yang sudah ada pada **D.C. II Spring Celebration** dan **D.C. II Fall in Love** sesuai skrip `LOAD.mes` masing-masing.
- **Pemisahan modul Da Capo vs Dal Segno**: memindahkan seluruh logika khusus Da Capo III ke modul terpisah `scene_dacapo.cpp` agar terisolasi bersih dari `scene_dalsegno.cpp` tanpa memengaruhi seri Da Capo 4, Da Capo II, maupun Dal Segno.

### Optimasi Ukuran Terpasang Android

- Memuat font bawaan (`MSGOTHIC.TTC` dan `PretendardJP-Bold.ttf`) langsung dari aset APK ke memori (`FontRenderer::load_memory`) tanpa mengekstrak duplikat 12,2 MB ke penyimpanan privat aplikasi, dilengkapi pembersihan otomatis salinan lama sambil menjaga font kustom pengguna.
- Mengaktifkan kompilasi native `-Os`, `--gc-sections`, `--icf=safe`, dan `c++_static` (menghapus duplikasi `libc++_shared.so`) sehingga ukuran terpasang turun dari kisaran 40 MB menjadi sekitar 25–26 MB tanpa mengurangi fitur, codec video, maupun dukungan ABI ARM64/ARMv7.

### Unduhan Android

Kedua APK memakai **versionCode 32** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.4.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.4/Arisa32-v0.8.4.apk) | Untuk bermain dan memperbarui aplikasi |
| [Arisa32-v0.8.4-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.4/Arisa32-v0.8.4-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.4/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pasang APK rilis di atas instalasi Arisa32 yang ada untuk mempertahankan data aplikasi. [Halaman rilis v0.8.4](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.4)
