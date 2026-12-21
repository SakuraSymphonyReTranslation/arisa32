**Bahasa Indonesia** | [English](en.md)

# Arisa32 v0.8.7 - Perbaikan Skip/Auto D.C.4, Audio Video AC-3/DTS, Layar Hitam & Font D.C. III, serta Master Volume D.C. III WY/DD

> [!IMPORTANT]
> **Pengguna v0.8.5 ke bawah tetap wajib uninstall dulu:** Mulai **v0.8.6**, APK rilis resmi Arisa32 memakai kunci tanda tangan rilis khusus (RSA-4096). Jika Anda sudah memakai **v0.8.6**, pembaruan ke **v0.8.7** dapat dipasang langsung tanpa uninstall. Jika Anda masih memakai **v0.8.5 atau lebih lama**, cadangkan save terlebih dahulu (via **Cloud Save** atau **Export Saves**), uninstall versi lama, lalu pasang **Arisa32 v0.8.7**.

Arisa32 v0.8.7 memperbaiki pengaturan **Skip** dan **Auto** pada **D.C.4** / **D.C.4 Plus Harmony**, menambahkan decoder audio video **AC-3 / E-AC-3 / DTS / AAC-LATM / PCM** di FFmpeg Android, memperbaiki **layar hitam & toolbar terkunci** pada **D.C. III P.P.**, merapikan **ukuran font textbox 4–5 baris** pada seri **D.C. III**, serta memperbaiki bug acak **Master Volume mati** di `system.dat` **D.C. III With You** & **D.C. III Dream Days**.

### D.C.4 & D.C.4 Plus Harmony: Skip & Auto Play

- **Polaritas `Pengaturan Skip` (`var(99, 30)`)**: diperbaiki agar cocok dengan `CONFIG.mes` D.C.4 (`1` = **Terbaca**, `0` = **Semua**). Sebelumnya nilai terbaca terbalik sehingga mode **Semua** berhenti di baris belum dibaca. Default profil baru disetel ke **Terbaca**.
- **Dukungan `Kecepatan Skip` (`var(99, 191)`)**: menghubungkan opsi **Normal** (`100 ms`, default `1`) dan **Percepat** (`30 ms`, nilai `0`) pada Android maupun desktop.
- **Auto Play tidak lagi macet oleh partikel latar**: menghapus `particles_active()` dari status pemblokiran Auto (`stAnim`) di JNI Android sehingga adegan berpartikel (sakura/debu/kilau) tetap lanjut otomatis.
- **Indikator tombol aktif & notifikasi jelas**: tombol toolbar `AUTO` dan `SKIP` kini menyala saat mode aktif seperti di PC, dan saat Skip berhenti karena baris belum dibaca pada mode **Terbaca**, muncul notifikasi singkat.

### Audio Video Android (FFmpeg)

- **Decoder & parser audio tambahan**: menambahkan `aac_latm`, `ac3`, `eac3`, `dca` (DTS), `pcm_s24le`, dan `pcm_f32le` (beserta parser `aac_latm`, `ac3`, `dca`) pada build FFmpeg `arm64-v8a` dan `armeabi-v7a` agar audio video seperti `DC3PP_OP01.mpg` / `DC3PP_OP02.mpg` (MKV/MP4 H.264 + AC-3) dapat diputar dengan benar.

### Seri D.C. III (`dc3pp`, `dc3wy`, `dc3dd`)

- **Layar hitam & toolbar terkunci pada `D.C. III P.P.`**: memperbaiki wipe `0x0E (17, 1)` agar menghapus status layar hitam, mereset status hitam pada transisi terkait, dan menjaga toolbar serta side menu tetap dapat disentuh saat layar hitam selama dialog/monolog berlangsung.
- **Ukuran font textbox seri `D.C. III`**: menghapus kelebihan tinggi baris dan padding pada perhitungan tinggi teks serta merapatkan spasi baris/baseline monolog 4–5 baris sehingga font (`MS Gothic`, `System Default`, `Pretendard JP Bold`) tidak mengecil berlebihan padahal kotak teks masih lega.
- **Bug acak Master Volume OFF pada `D.C. III With You` & `D.C. III Dream Days`**: memperbaiki pergeseran offset `+4` byte pada `system.dat` mulai `+0x78` (akibat penyisipan `var(99, 190)`) serta menambahkan pemetaan `var(99, 225)` (Master Volume) dan `var(99, 190)` agar penulisan pengaturan tidak menimpa volume utama.

### Unduhan Android

Kedua APK memakai **versionCode 35** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.7.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.7/Arisa32-v0.8.7.apk) | Untuk bermain dan memperbarui aplikasi (kunci rilis resmi) |
| [Arisa32-v0.8.7-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.7/Arisa32-v0.8.7-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.7/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pengguna **v0.8.6** dapat memperbarui langsung tanpa uninstall. Pengguna **v0.8.5 atau lebih lama** wajib mencadangkan save dan uninstall terlebih dahulu sebelum memasang `Arisa32-v0.8.7.apk`. [Halaman rilis v0.8.7](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.7)
