**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/v0.7.8/docs/releases/v0.7.8/en.md)

# Arisa32 v0.7.8 - Music Mode DC2DM, impor save lebih aman, dan deteksi koleksi

Rilis 6 Desember 2026 memperbaiki tampilan judul dan pemutaran lagu pada Music Mode **D.C. II Dearest Marriage**, memperkuat keamanan impor save di Android (folder langsung, SAF, dan ZIP), serta menyatukan deteksi preset koleksi game dan meratakan percabangan kode inti.

### D.C. II Dearest Marriage · Music Mode

- Lagu **068** (*センチメンタルパレット*, `112.pcm`), **069** (*Happy Sensation*, `113.pcm`), **070** (*キセキの足跡*, `114.pcm`), dan **047** (*ｈａｐｐｙ　ａｓ　ａ　ｌａｒｋ*, `214.pcm`) kini menampilkan judul aslinya dan dapat langsung diputar tanpa terkunci sebagai `????????`.
- Pada game PC asli, ketiga lagu opening tersebut diputar lewat video (`DC2DM_OP01` sampai `DC2DM_OP03`), bukan perintah BGM, sehingga berkas progres `system.dat` tidak menandai bit-nya di bank 96. Hasil pemeriksaan `DC2DM.EXE` layanan `213` memastikan Music Mode asli menampilkan dan memutar seluruh 73 entri tabel musik tanpa memeriksa bank 96.
- Flag playlist `100[21]` milik D.C.4 kini tidak lagi menghalangi pemutaran BGM pada Music Mode D.C. II Dearest Marriage. Aturan buka kunci pada profil game lain tetap sama.

### Impor save Android (folder langsung, SAF, dan ZIP)

- Jalur impor dari folder langsung, pemilih folder Android (SAF), dan arsip ZIP kini memakai satu mekanisme penggantian berkas yang atomik. Data ditulis ke berkas sementara unik di folder tujuan, disinkronkan ke disk, ditutup, lalu dipindahkan lewat `renameTo()`.
- Jika berkas sumber kosong, tidak bisa dibaca, gagal di tengah aliran baca, atau tujuan terblokir, berkas save lama tetap utuh dan berkas sementara langsung dibersihkan.
- Pada jalur SAF, berkas di folder saat ini diproses lebih dulu sebelum masuk ke subfolder `SaveData` atau `SaveGame`. Dengan demikian, save di subfolder bersarang tetap diprioritaskan atas berkas duplikat di folder induk tanpa bergantung pada urutan cursor penyedia dokumen Android.

### Deteksi koleksi game dan profil

- Pemindaian preset koleksi kini menggunakan tabel `GameTitle` tunggal untuk jalur standar dan pencocokan judul, memprioritaskan lokasi standar, serta menolak edisi yang berkonflik (seperti D.C. III dengan D.C. III R, D.C. I/II Plus Communication, dan Dal Segno dengan D.S. i.F.).
- Memperbaiki pencocokan folder D.C. III yang namanya mengandung huruf `r` (misalnya `Da Capo 3 JP Ver`) sambil tetap mempertahankan D.C. III ADV32 sebagai game dasar Jepang dengan dukungan paket patch opsional `id_data` atau `eng_data`.
- Pencarian berkas video (`MovieFiles`) dan resolusi judul skenario standar disatukan pada profil D.C.4, D.C.4 Plus Harmony, D.C. II, dan profil umum CIRCUS, sambil mempertahankan pencari video tersendiri milik Dal Segno.

### Pemeliharaan kode inti

- Meratakan percabangan bersarang panjang pada `Arisa32Activity`, penanganan sentuh dan jeda di jembatan JNI, serta inti C++ (`SceneRunner::dispatch_layer_command`, `SceneRunner::restore_state`, dan `SystemMenu::activate_confirmed`) tanpa mengubah kompatibilitas save maupun perilaku runtime.

### Cakupan pengujian

- Pengujian host Java meluluskan **698** pemeriksaan profil (`ProfileChecks`), **356** pemeriksaan ekspor/impor (`ExportChecks`), dan validasi catatan rilis (`ReleaseNotesChecks`).
- Pengujian instrumentasi SAF terisolasi pada Android 16 (API 36, iQOO Z9x 5G) meluluskan **148** pemeriksaan, termasuk isolasi izin URI, presedensi subfolder saat urutan cursor terbalik, berkas 0-byte, error baca tengah-aliran FUSE `EIO`, tujuan terblokir, dan pembersihan berkas `.tmp`.
- CTest desktop meluluskan **45 dari 46** suite (1 dilewati karena `DC2TY_DATA` tidak disetel; 0 gagal), termasuk regresi katalog Music Mode D.C. II Dearest Marriage.
- Probe JNI arm64 langsung di perangkat API 36 meluluskan 9 kasus replay, normalisasi spasi CP932, 24 rute peta (termasuk simpan dan mulai ulang), serta 4 kasus progres terkunci.

### Unduhan Android

Kedua APK memakai **versionCode 26** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.7.8.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.8/Arisa32-v0.7.8.apk) | Untuk bermain dan memperbarui aplikasi |
| [Arisa32-v0.7.8-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.8/Arisa32-v0.7.8-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.8/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pasang APK rilis di atas instalasi Arisa32 yang ada untuk mempertahankan data aplikasi. [Halaman rilis v0.7.8](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.7.8)
