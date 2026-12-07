**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/v0.8.0/docs/releases/v0.8.0/en.md)

# Arisa32 v0.8.0 - Dukungan D.S.i.F. -Dal Segno- in Future, perbaikan kamera & efek Dal Segno, dan checkbox konfirmasi D.C.4

Rilis 7 Desember 2026 menambahkan profil khusus dan dukungan penuh untuk **D.S.i.F. -Dal Segno- in Future** (`dalsegno_if`, dialek MES `0xA1A1`), menyempurnakan kamera, skala/posisi sprite, transisi, getar layar, dan animasi dialog **D.S. -Dal Segno-** (`0x9F9A`) agar sesuai dengan `DSAO.exe` versi PC, serta menambahkan rendering gambar centang asli pada kotak konfirmasi **D.C.4 Da Capo 4** dan **D.C.4 Plus Harmony**.

### D.S.i.F. -Dal Segno- in Future (`dalsegno_if`)

- Menambahkan profil khusus (`MesProfileId::DalSegnoInFuture`, dialek MES `0xA1A1`, `DSIF.EXE`) yang terisolasi penuh dari profil **D.S. -Dal Segno-** (`0x9F9A`), mencakup deteksi judul, skrip, dan aset `AdvData`.
- **Antarmuka native & navigasi**: mendukung layar Title, Extra, CG Gallery dengan pembingkaian rasio aspek, Config, Save/Load dengan pratinjau thumbnail slot `64x36` dan perataan teks `x + 80`, serta tombol pilihan dialog native dari `MESWIN.CRX`.
- **Backlog & scroll**: menambahkan 4 tombol panah scroll (`⏫`, `▲`, `▼`, `⏬`), jempol roda gigi scroll yang selalu terlihat, serta navigasi ketuk langsung pada jalur scrollbar.
- **Scenario Replay**: memperbaiki keluar replay melalui `sce_end.mes`, mendukung opsi lewati konfirmasi (`bank 93`), menampilkan ikon nonaktif/redup untuk `Q.S`, `Q.L`, `Save`, dan `Load` dari `MESWIN.CRX` sheet `29` (`y = 182`), serta mengaktifkan tombol **Config** di toolbar replay yang kembali mulus ke adegan replay saat ditutup.
- **Music Mode**: mendukung 40 judul lagu, pengaturan volume, mode loop (`1ループ`, `全ループ`, `ランダム`), playlist favorit (`お気に入り`), dan menghapus garis pemisah ganda sehingga hanya memakai 1 garis bawaan `MUSICBACK`.
- **Audio, efek & kamera**: menambahkan tabel titik loop 36 lagu dari `DSIF.EXE` (`bgm_loop_for_dsif`) dengan logika loop `0x67 (mode < 2)`, zoom cepat/perlahan kamera (`0x8F`/`0x93`) yang menjaga pertukaran CG `:n`, transisi layar `0x0F` (fade hitam, wipe mask, pecah layar), getar/kilatan layar (`0x0F 3/4/6/17`), reaksi loncat/getar sprite (`0x0F 51/52`), animasi dialog (`@bt`/`@by`), cut-in (`0x82`), dan efek `PCK`.

### D.S. -Dal Segno- (`dalsegno`)

- **Kunci kamera & penempatan sprite semua karakter (`slot 0..3`)**: menerapkan flag kunci kamera `ds_camera_locked_` (`DSAO.exe [+0x15F0C]`) dan antrean flush `0x8E` per batch skrip sehingga perintah `0x7E (mode & 0x10)` tidak menimpa skala close-up maupun membesarkan sprite secara keliru setelah zoom-out, lengkap dengan penyimpanan state v16 (tetap kompatibel dengan save v13–v15).
- **Durasi zoom, transisi & efek sesuai `DSAO.exe`**: menghubungkan opcode durasi kamera `0x8A`, menjaga zoom perlahan (`8E 1`) tetap mulus melewati perpindahan baris dialog tanpa melompat, serta melengkapi efek `0x0E` (`0E 1` fade-in dari hitam, `0E 2` fade-out ke hitam, `0E 5` selesai transisi, `0E 3/4/6/17` kilatan & getar layar, `0E 51/52` reaksi sprite) dan animasi sprite saat dialog (`@bt`/`@by`).
- **Pilihan dialog & Backlog**: memakai tombol pilihan native dari `MESWIN.CRX` serta memastikan jempol roda gigi scroll Backlog selalu tampil dan merespons ketukan jalur scrollbar.

### D.C.4 Da Capo 4 & D.C.4 Plus Harmony

- **Checkbox konfirmasi "Jangan tanya lagi"**: merender sprite centang biru muda asli dari `ADVMENUCHIP.CRX` (`725, 60`, `35x29`) di atas kotak putih (`435, 180`) saat dicentang, menampilkan sorotan biru muda (`587, 180`) hanya saat disentuh/hover, mereset hover sentuhan saat jari dilepas di Android, serta menyimpan preferensi `bank 93` saat disetujui dengan **YES**.

### Cakupan pengujian

- Seluruh suite desktop CTest lulus (**47 dari 48** lulus, 1 dilewati karena `DC2TY_DATA` tidak disetel; 0 gagal), termasuk tes regresi baru untuk kunci kamera/transisi/efek Dal Segno (`dalsegno_camera_lock_and_effects`), toolbar replay & Config DSIF (`dalsegno_motion_test`), dan rendering centang checkbox DC4/DC4PH (`dc4_checkbox_rendering` di `confirm_dialog_test`).
- Validasi catatan rilis (`ReleaseNotesChecks`) lulus untuk seluruh dokumen Bahasa Indonesia dan English.
- Verifikasi langsung di perangkat Android 16 (API 36, iQOO Z9x 5G) memverifikasi D.S.i.F. -Dal Segno- in Future, D.S. -Dal Segno-, D.C.4 Da Capo 4, dan D.C.4 Plus Harmony.

### Unduhan Android

Kedua APK memakai **versionCode 28** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.0.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.0/Arisa32-v0.8.0.apk) | Untuk bermain dan memperbarui aplikasi |
| [Arisa32-v0.8.0-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.0/Arisa32-v0.8.0-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.0/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pasang APK rilis di atas instalasi Arisa32 yang ada untuk mempertahankan data aplikasi. [Halaman rilis v0.8.0](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.0)
