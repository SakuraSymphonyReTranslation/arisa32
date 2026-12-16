**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/main/docs/releases/v0.8.3/en.md)

# Arisa32 v0.8.3 - Dukungan Seri D.C. III Fandisk & Optimasi Efek Visual

Arisa32 menambahkan dukungan profil khusus untuk tiga judul fandisk seri Da Capo III — **D.C. III P.P. ～Da Capo III Platinum Partner～**, **D.C. III With You ～Da Capo III With You～**, dan **D.C. III Dream Days ～Da Capo III Dream Days～** — serta memperluas efek visual partikel dan transisi untuk seri **Da Capo II** beserta pengaturan intensitas ramah perangkat spek rendah.

### Seri D.C. III Fandisk (`dc3pp`, `dc3wy`, `dc3dd`)

- **D.C. III P.P. ～Da Capo III Platinum Partner～ (`dc3pp`, `0xA09A`)**: dukungan penuh judul utama, video pembuka, Config (slider transparansi, pilihan System Voice karakter, dan penyimpanan pengaturan), Save/Load berformat PC (`DC3PP01..80.dat` + `.dat.arisa` + `system.dat`) dengan judul skenario sesuai bahasa/patch aktif, pilihan rute (`CHOICE`), Backlog jernih dengan facelog & replay suara, Extra (CG Mode, Music Mode, Scenario Mode, dan P.P. Mode dengan interaksi sentuh & video yang terbuka sesuai progres tamat rute), serta efek transisi lingkaran, getar layar, dan kelopak sakura.
- **D.C. III With You ～Da Capo III With You～ (`dc3wy`, `0xA09F`)** & **D.C. III Dream Days ～Da Capo III Dream Days～ (`dc3dd`, `0xA0A3`)**: dukungan video pembuka (`gop.mpg` sesuai bahasa/patch), transisi langit ke layar judul, pemilih skenario, penempatan tanggal dan sprite karakter beserta facelog, Backlog dengan tombol replay suara & konfirmasi scene jump (serta pratinjau adegan di DC3DD), Extra (CG Mode, Scenario Mode, dan Music Mode), kesinambungan loop BGM di menu dan adegan, serta save PC lintas-patch (`DC3WY00..80.dat` / `DC3DD00..80.dat` + `.dat.arisa` + `system.dat`).
- **Scenario Mode Replay & Toolbar**: saat replay skenario di DC3PP, DC3WY, dan DC3DD, tombol Side Menu dinonaktifkan dan tombol Back menampilkan dialog konfirmasi keluar replay; ikon `QS`, `QL`, `Save`, dan `Load` pada toolbar textbox tetap tampil dalam mode padam dan tidak bisa ditekan, sementara kontrol lain (`Voice`, `Auto`, `Skip`, `Backlog`, `Config`, `OFF`) tetap aktif.
- **Perbaikan dialog & skip**: memperbaiki suara karakter yang sempat terulang pada baris monolog tanpa suara, memastikan fitur fast-skip dapat dipakai berulang kali serta merender baris penuh sebelum berpindah, dan mengaktifkan Scene Jump saat replay.

### Efek Visual Seri Da Capo II & Da Capo III + Optimasi HP Spek Rendah

- **Efek partikel & transisi Da Capo II (`dc2pc`, `dc2ty`, `dc2sc`, `dc2fl`, `dc2dm`)**: mendukung kelopak sakura, salju, campuran sakura + salju, intensitas hujan (rintik, sedang, deras), serta transisi layar putih (`0x0D` mode `13` dan `20`), lengkap dengan pemulihan efek saat memuat save PC.
- **Efek cuaca Da Capo III**: mendukung bola cahaya salju putih (`EFFYUKI`), hujan berdasarkan intensitas (`EFFRAIN`), dan kelopak sakura.
- **Optimasi performa seperti D.C. 4 / D.C. 4 Plus Harmony**: caching frame latar dan sprite (`scene_frame_`) agar tidak dirender ulang tiap frame partikel, serta renderer partikel dan hujan berbasis integer murni untuk mengurangi beban CPU pada chipset kelas bawah (seperti Helio P35 / P81 dan Snapdragon 435).
- **Pengaturan intensitas `Visual effect`**: kini tersedia pilihan **Tinggi**, **Normal (Optimal)**, **Rendah (Ringan)**, dan **Mati** — berlaku untuk seri Da Capo 4, Da Capo III, Da Capo II, D.C.P.C., dan Dal Segno.

### Unduhan Android

Kedua APK memakai **versionCode 31** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.3.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.3/Arisa32-v0.8.3.apk) | Untuk bermain dan memperbarui aplikasi |
| [Arisa32-v0.8.3-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.3/Arisa32-v0.8.3-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.3/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pasang APK rilis di atas instalasi Arisa32 yang ada untuk mempertahankan data aplikasi. [Halaman rilis v0.8.3](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.3)
