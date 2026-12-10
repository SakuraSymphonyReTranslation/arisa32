**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/v0.8.1/docs/releases/v0.8.1/en.md)

# Arisa32 v0.8.1 - Dukungan Da Capo Plus Communication (D.C.P.C.)

Rilis 10 Desember 2026 menambahkan profil khusus **Da Capo Plus Communication (D.C.P.C.)**. Arisa32 mengenali data game PC dan menjalankan video pembuka, menu, serta skrip cerita D.C.P.C. pada Android dan Windows.

### Dukungan baru

- **Antarmuka game** memakai aset asli untuk Title, Config, pilihan dialog, menu dalam cerita, dan layar Save/Load. Slot menampilkan tanggal dalam cerita dan waktu penyimpanan.
- **Extras** mencakup Scenario Replay, galeri CG, Music, dan Interview. Daftar replay dan varian CG mengikuti progres cerita. Keluar dari replay meminta konfirmasi dan kembali ke kategori yang sedang dibuka.
- **Save PC** dapat dimuat dari `AdvData/SaveData`. Autosave, salinan save terakhir, dan slot manual ditulis dalam format D.C.P.C. PC pada titik simpan yang didukung. Berkas pendamping `.dat.arisa` menyimpan detail adegan tambahan untuk Arisa32, dan save lama `.dc4sav` tetap bisa dimuat.
- **Efek visual** mencakup transisi dari menu dan saat memuat save, getaran layar, serta animasi kelopak sakura. Riwayat dialog bisa ditelusuri dan kembali ke baris aktif.

### Perbaikan D.C.P.C.

- **System Voice** menggunakan karakter pilihan untuk suara logo, sapaan Title, dan tombol yang memiliki klip suara. Pratinjau karakter dan slider Voice berfungsi. Pilihan karakter atau **Off** tetap tersimpan setelah membuka ulang game atau memuat save.
- **Skip** berhenti pada pilihan dialog dan melanjutkan setelah pemain memilih jawaban.
- **Exit** menampilkan popup **End Game?** seperti versi PC. **No** atau tombol **Back** menutup popup. Di Android, **Yes** kembali ke daftar game Arisa32 tanpa mencoba membuat checkpoint jeda.

### Unduhan Android

Kedua APK memakai **versionCode 29** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.1.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.1/Arisa32-v0.8.1.apk) | Untuk bermain dan memperbarui aplikasi |
| [Arisa32-v0.8.1-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.1/Arisa32-v0.8.1-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.1/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pasang APK rilis di atas instalasi Arisa32 yang ada untuk mempertahankan data aplikasi. [Halaman rilis v0.8.1](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.1)
