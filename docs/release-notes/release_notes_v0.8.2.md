**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/main/docs/releases/v0.8.2/en.md)

# Arisa32 v0.8.2 - Edisi Dal Segno dan nama protagonis D.C.P.C.

Arisa32 mengenali All Age sebagai edisi tersendiri dari D.S. -Dal Segno-. Di Android, menu judul Da Capo Plus Communication (D.C.P.C.) kini bisa dipakai untuk mengganti nama depan protagonis.

### D.S. -Dal Segno-

- Edisi 18+ dan All Age dibedakan dari versi skrip MES masing-masing (`0x9F9A` dan `0xA29A`). Deteksi koleksi Android juga mengenali executable PC `DSAO.exe` dan `DST.exe`.
- Save 18+ memakai awalan `DSAO`, sedangkan All Age memakai `DST`. Keduanya memakai folder save yang sesuai dengan edisinya. Arisa32 memeriksa kecocokan edisi sebelum memakai skrip dari patch.

### Nama protagonis D.C.P.C.

- Di Android, buka **Name** dari menu judul untuk memasukkan nama depan hingga 10 karakter yang didukung game. **Bawaan** mengisi **純一**, dan **Junichi** mengisi nama dalam huruf Latin. Ketuk **Simpan** untuk menerapkan pilihan.
- Nama tersimpan di profil D.C.P.C. dan muncul di dialog serta riwayat percakapan. Arisa32 juga bisa membaca nama dari `system.dat` milik versi PC.

### Impor save di Android

- Impor ZIP memeriksa judul dan edisi sebelum mengganti berkas save. Arsip dari judul lain atau edisi Dal Segno yang berbeda ditolak.
- ZIP lama tanpa metadata masih bisa diimpor jika nama slot native mengidentifikasi judul dan edisi yang dipilih. Jika ZIP tanpa metadata hanya berisi `system.dat`, sertakan juga satu slot native dari judul yang sama.

### Unduhan Android

Kedua APK memakai **versionCode 30** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.2.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.2/Arisa32-v0.8.2.apk) | Untuk bermain dan memperbarui aplikasi |
| [Arisa32-v0.8.2-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.2/Arisa32-v0.8.2-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.2/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pasang APK rilis di atas instalasi Arisa32 yang ada untuk mempertahankan data aplikasi. [Halaman rilis v0.8.2](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.2)
