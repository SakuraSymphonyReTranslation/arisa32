**Bahasa Indonesia** | [English](en.md)

# Arisa32 v0.8.6 - Kunci Tanda Tangan Rilis Resmi, Ending Credits Lintas Judul & Klasifikasi 3 Edisi Dal Segno

> [!IMPORTANT]
> **WAJIB UNINSTALL DULU UNTUK PENGGUNA v0.8.5 KE BAWAH:**
> Mulai **v0.8.6**, APK rilis resmi Arisa32 memakai **kunci tanda tangan rilis khusus** (*clean release signing key*, bukan lagi kunci debug) agar pembaruan lebih aman dan tidak dicurigai sebagai APK debug oleh Google Play Protect.
> - Jika Anda saat ini memasang **v0.8.5 atau versi lebih lama**, tombol *Perbarui* langsung akan ditolak oleh Android karena sertifikat baru berbeda. Silakan **cadangkan save terlebih dahulu** (melalui **Cloud Save** atau **Export Saves**; folder `AdvData` di penyimpanan eksternal/MicroSD tetap aman), **uninstall Arisa32 lama**, lalu ketuk **Lihat Rilis** untuk mengunduh dan memasang **Arisa32 v0.8.6**.
> - Setelah berpindah ke **v0.8.6**, pembaruan otomatis (*in-app updater*) ke versi di atasnya akan kembali berjalan normal dan aman tanpa perlu uninstall lagi.

Arisa32 v0.8.6 menghadirkan dukungan penuh **Ending Credits / Staff Roll** untuk seluruh profil game yang didukung, klasifikasi **3 edisi `D.S. -Dal Segno-`** (MangaGamer Store 18+, Steam 18+ Adult Version, dan Steam All Age), migrasi ke **kunci tanda tangan rilis resmi**, serta berbagai perbaikan kualitas visual, Config, Music Mode, Scenario Replay, dan Cloud Save.

### Kunci Tanda Tangan Rilis Resmi & Pembaruan Aplikasi

- **Clean Release Signing Key (RSA-4096)**: build rilis resmi tidak lagi menggunakan `debug.keystore`. Konfigurasi signing rilis dibaca dari berkas lokal terpisah (`android/keystore.properties`) yang tidak disimpan di repositori publik.
- **Pesan pembaruan lebih jelas**: dialog pembaruan menampilkan panduan pencadangan dan uninstall satu kali saat sertifikat instalasi lama berbeda.

### Dukungan Ending Credits & Staff Roll Lintas Profil

- **Perbaikan bug universal `var(99, 250)` (status BGM selesai)**: `SceneRunner` dan `MesVm` kini melaporkan status BGM channel 0 secara dinamis sehingga ending slideshow ber-skrip pada **`D.C.4 ～Da Capo 4～`**, **`D.C.4 ～Da Capo 4～ Plus Harmony`**, **`D.C. III P.P. ～Da Capo III Platinum Partner～`**, **`D.C. II P.C. ～Da Capo II Plus Communication～`**, **`D.C. II To You ～Da Capo II To You～`**, dan **`D.C.P.C. ～Da Capo Plus Communication～`** langsung lanjut ke akhir skrip saat lagu selesai tanpa macet.
- **Skip ending & timer klasik**: memetakan opcode `INPUT_SKIP_TARGET` untuk `dc3pp` (`0x32`), `dcpc` (`0x3D`), dan seri klasik `dc2pc`/`dc2ty`/`dc2fl`/`dc2sc` (`0x3C`), serta mendukung armed-timer `WAIT 12 <n>, 4` pada `D.C.P.C.`.
- **Renderer Ending Credits PCK native**: menambahkan renderer native untuk Grand Ending & Route Ending **`D.C. III P.P.`** (`ED\GED.PCK`), **`D.S. -Dal Segno-`** (Grand & 5 rute heroine), **`D.S. i.F. -Dal Segno- in Future`** (Grand & 5 rute heroine), **`D.C. III With You`** (`ED.PCK` + montage heroine), dan **`D.C. III Dream Days`** (`EDxxx.PCK` + montage heroine).
- **Renderer Ending Credits CRX klasik (4:3 pillarbox)**: menambahkan dukungan Grand Ending 31 halaman **`D.C. II P.C.`** (`1C 11, 1..4`), Grand Ending & slideshow rute **`D.C. II Fall in Love`** (`1C 11, 0/1`), serta Staff Roll 12 halaman **`D.C.P.C.`** (`STAFF.mes`, `1D 11, 0`).

### Klasifikasi 3 Edisi `D.S. -Dal Segno-` & Penyatuan Save

- **Deteksi otomatis 3 edisi terpisah**:
  - **`D.S. -Dal Segno-`** (MangaGamer Store 18+ / `DSAO`, versi `0x9F9A`).
  - **`D.S. -Dal Segno- (Steam 18+)`** (Steam Adult Version / `DST`, versi `0xA29A`, terdeteksi lewat penanda `"T Adult Version"` pada `start.mes` atau aset CG dewasa `ev_am11c.crx`).
  - **`D.S. -Dal Segno- (All Age)`** (Steam All Age / `DST`, versi `0xA29A`).
- **Penyatuan folder save & judul skenario adaptif**: seluruh edisi Dal Segno menyimpan di `AdvData/savedata` dengan isolasi edisi yang aman dan judul skenario mengikuti bahasa patch aktif.

### Perbaikan UI, Config, Replay, Font & Cloud Save

- **Ukuran font dialog live (`18`–`22`)**: kini berlaku untuk seluruh judul non-D.C.1 dan langsung diterapkan tanpa perlu restart game.
- **Render penuh saat Skip**: baris dialog langsung tampil penuh selama mode Skip aktif di Android maupun desktop.
- **Fallback glyph `PretendardJP-Bold.ttf`**: menambahkan fallback aman untuk karakter garis dan simbol (`─`/`━` → `―`/`—`, `〇`/`◎` → `○`, `♫` → `♪`).
- **`D.C.P.C. ～Da Capo Plus Communication～`**: menghilangkan kedip teks JP→EN saat fade-in Config dan memperbaiki bar oranye slider `Screen Fade Speed`.
- **`D.C. III P.P. ～Da Capo III Platinum Partner～`**: memperbaiki suara Config yang sempat terpotong, presisi slider, overlay fade-in, serta scroll & seleksi di Music Mode.
- **Scenario Replay (`dc2dm`, `dc3pp`, `dc3wy`, `dc3dd`)**: menambahkan transisi break `EFF.CRX`/`EFFBREAK.CRX`, memperbaiki UI macet saat memilih skenario di DC3DD/DC3WY, serta memperbaiki Skip dan tombol Config (`:option`) saat Scenario Replay DC2DM.
- **`D.C. II To You ～Da Capo II To You～`**: memperbaiki pemuatan `system.dat` dan latar layar judul.
- **Cloud Save lebih tangguh**: pemulihan kini tidak bergantung pada nama folder lama (*folder-agnostic restore*) dan mendukung fallback lintas bahasa dengan aman.

### Unduhan Android

Kedua APK memakai **versionCode 34** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.6.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.6/Arisa32-v0.8.6.apk) | Untuk bermain dan memperbarui aplikasi (kunci rilis resmi) |
| [Arisa32-v0.8.6-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.6/Arisa32-v0.8.6-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.6/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

**Pengguna v0.8.5 atau lebih lama wajib uninstall terlebih dahulu** (setelah mencadangkan save) sebelum memasang `Arisa32-v0.8.6.apk`. Mulai v0.8.6 ke atas, pembaruan dapat dipasang langsung tanpa uninstall. [Halaman rilis v0.8.6](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.6)
