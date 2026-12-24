**Bahasa Indonesia** | [English](en.md)

# Arisa32 v0.8.8 (Update Natal) - Dukungan D.C. White Season & D.C. Summer Vacation, Minigame Fandisk D.C.1, dan Perbaikan Pilihan D.C.4 / Plus Harmony

> [!IMPORTANT]
> **Pengguna v0.8.5 ke bawah tetap wajib uninstall dulu:** Mulai **v0.8.6**, APK rilis resmi Arisa32 memakai kunci tanda tangan rilis khusus (RSA-4096). Jika Anda sudah memakai **v0.8.6** atau **v0.8.7**, pembaruan ke **v0.8.8** dapat dipasang langsung tanpa uninstall. Jika Anda masih memakai **v0.8.5 atau lebih lama**, cadangkan save terlebih dahulu (via **Cloud Save** atau **Export Saves**), uninstall versi lama, lalu pasang **Arisa32 v0.8.8**.

Selamat Malam Natal! Arisa32 **v0.8.8 (Update Natal)** menghadirkan dukungan untuk **`D.C. White Season`** (`dcws`) dan **`D.C. Summer Vacation`** (`dcsv`), implementasi awal seluruh minigame fandisk seri D.C.1 (**After Banana 1 & 2**, **Pinball & Hanabi**, dan **Circus Party**), serta perbaikan tombol toolbar & side menu saat layar pilihan di **`D.C.4`** dan **`D.C.4 Plus Harmony`**.

### Dukungan Baru: D.C. White Season (`dcws`) & D.C. Summer Vacation (`dcsv`)

- **Profil, deteksi & format save native `0x292C`**: mengenali `D.C. White Season` dan `D.C. Summer Vacation` secara otomatis dengan penamaan berkas save bawaan PC (`.dat` & `.dat.arisa`), tampilan stempel chibi, serta format tanggal/judul skenario yang sesuai.
- **Perbaikan gameplay & antarmuka D.C.1 Fandisk**: perbaikan *side menu* saat bermain biasa maupun *Scene Replay*, input nama kustom karakter utama, transisi judul utama `D.C. Summer Vacation`, pembersihan sprite karakter saat kembali ke judul utama, perbaikan UI Config / CG Mode / Scene Replay, dan sinkronisasi penuh audio pembuka *voice* sebelum video.
- **Minigame Fandisk D.C.1 (Tahap M1–M3, akan terus disempurnakan)**:
  - **After Banana 1 (`dcws`) & After Banana 2 (`dcsv`)**: kontrol sentuh 2 jari, tembak manual (`FIRE`), mode transformasi perisai (`BANANA` / `ONIGIRI` / `CAT` Suit), serta layar skor, Pause, dan Ranking yang bersih dan mudah dibaca.
  - **Pinball & Hanabi (`dcsv`)**: meja dua tingkat (`stage_01` / `stage_02`), peluncur bertenaga, kontrol 2 jari (`L-FLIP` + `R-FLIP`), dan bonus kembang api interaktif **Hanabi**.
  - **Circus Party (`/1`, `/2`, `/3` di `dcsv`)**: pembacaan arsip `DATA.TCD` (`TCD2`), gambar `SPD8`, dan audio PCM native untuk **Circus Coaster (`/1`)**, **Forest Fruits (`/2`)**, dan **Haunted Doors (`/3`)** beserta sinkronisasi status *clear* `0x1C (12, 0..5)`.

### Perbaikan D.C.4 & D.C.4 Plus Harmony

- **Toolbar, Backlog & Pengaturan aktif saat pilihan muncul**: memperbaiki `SceneRunner` dan JNI Android agar tombol toolbar (`Backlog`, `Save`, `Load`, `Config`, `OFF`, dan *side menu*) tetap dapat ditekan ketika layar pilihan (*choice*) sedang tampil, bukan hanya tombol pilihannya saja.

### Unduhan Android

Kedua APK memakai **versionCode 36** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.8.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.8/Arisa32-v0.8.8.apk) | Untuk bermain dan memperbarui aplikasi (kunci rilis resmi) |
| [Arisa32-v0.8.8-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.8/Arisa32-v0.8.8-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.8/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pengguna **v0.8.6 / v0.8.7** dapat memperbarui langsung tanpa uninstall. Pengguna **v0.8.5 atau lebih lama** wajib mencadangkan save dan uninstall terlebih dahulu sebelum memasang `Arisa32-v0.8.8.apk`. [Halaman rilis v0.8.8](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.8)
