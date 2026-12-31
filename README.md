# Arisa32

**Bahasa Indonesia** | [English](README.en.md)

<img align="right" src="android/launcher-icon.png" width="80" alt="Ikon Arisa32 di Android">

Mainkan **Da Capo** dan **Dal Segno** di HP Android dengan berkas game milik Anda. Jika game sudah ada di HP, Anda bisa langsung bermain tanpa PC, akun Google, atau koneksi internet.

[Unduh APK Android](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/latest) · [Update Tahun Baru v0.9.0](docs/releases/v0.9.0/id.md) · [Riwayat versi](CHANGELOG.md)

## Daftar isi

- [Mulai bermain](#mulai-bermain)
- [Game yang didukung](#game-yang-didukung)
- [Pilih bahasa game](#pilih-bahasa-game)
- [Simpan dan pulihkan progres](#simpan-dan-pulihkan-progres)
- [Main dari PC](#main-dari-pc)
- [Tentang proyek](#tentang-proyek)

## Mulai bermain

Anda perlu HP Android 5.0 atau lebih baru (ARM64 atau ARMv7) dan salinan sah game yang didukung. APK tidak berisi game atau patch terjemahan.

1. Di [halaman rilis](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/latest), buka **Assets**. Unduh dan pasang **Arisa32-v0.9.0.apk**. Berkas dengan akhiran `-debug.apk` hanya untuk pengujian.
2. Salin folder game lengkap ke HP. Jika game sudah ada di kartu microSD atau drive USB OTG, pilih **Penyimpanan Eksternal** pada langkah berikutnya.
3. Buka Arisa32. Ketuk **+ Pilih Folder Game**. Jika sudah ada game di pustaka, ketuk **+ Tambah game**.
4. Pilih judul dan edisi game, lalu **Pilih folder (Pengelola Berkas / SAF)**. Buka folder `AdvData` dan izinkan Arisa32 mengaksesnya.
5. Setelah kartu game muncul di pustaka, ketuk **Jalankan**.

> [!IMPORTANT]
> **Update Tahun Baru 0.9.0** menambahkan D.C. After Seasons, Cloud Save untuk Remote Play, impor save PC tanpa manifest, dan perbaikan galeri serta menu D.C.1. Baca [catatan rilis](docs/releases/v0.9.0/id.md) untuk rincian dan batas dukungan.

APK rilis resmi v0.8.6 hingga v0.8.9 bisa diperbarui langsung tanpa menghapus aplikasi. Jika masih memakai v0.8.5 atau lebih lama, atau beralih dari debug ke rilis, [cadangkan simpanan](#simpan-dan-pulihkan-progres) di luar folder aplikasi sebelum menghapus versi lama.

## Game yang didukung

Arisa32 mengenali 26 judul di HP. Pilih edisi yang sesuai agar aplikasi membaca skrip dan simpanan yang tepat.

| Seri | Judul dan edisi |
| --- | --- |
| D.C. | Da Capo, Plus Communication, White Season, Summer Vacation, After Seasons, Dream X'mas, Onsen Hen |
| D.C. II | Da Capo II, Spring Celebration, Plus Communication, To You, Fall in Love, Dearest Marriage, Featuring Yun2! |
| D.C. III | Da Capo III, Da Capo III R, P.P. (Platinum Partner), With You, Dream Days |
| D.C.4 | Da Capo 4, Plus Harmony |
| D.S. | Dal Segno (MangaGamer 18+, Steam 18+ atau Steam All Ages), Dal Segno in Future (D.S. i.F.) |
| Collab / Alt | C.D. Christmas Days \~Circus Disc Christmas Days\~, Circus Disk Christmas Days 2, T.P. Sakura \~Time Paladin Sakura\~ |

Dukungan tiap fitur bisa berbeda antarjudul. Judul dalam katalog yang memakai fallback Generic Circus belum mendapat pemeriksaan save khusus setara profil lainnya. **D.C.4 Fortunate Departures** dan **D.C.4 Sweet Harmony** memakai mesin game lain dan belum didukung.

## Pilih bahasa game

Untuk bermain dalam bahasa asli edisi Anda, cukup gunakan `AdvData`. Jika punya patch, simpan terpisah agar berkas asli tetap utuh. Berikut contoh folder D.C. II Plus Communication dengan patch Indonesia dan Inggris.

```text
DC2PC/
├── AdvData/
├── id_data/
└── eng_data/
```

1. Di kartu game, ketuk **Kelola → Impor paket bahasa**.
2. Pilih bahasa dan pengodean teks sesuai petunjuk pembuat patch. Pilih folder `id_data` untuk Indonesia atau `eng_data` untuk Inggris.
3. Buka **Kelola → Bahasa game** untuk beralih bahasa. Untuk game dan edisi yang sama, Anda bisa melanjutkan dari slot yang sama setelah mengganti atau menonaktifkan patch. Judul slot mengikuti bahasa game jika terjemahan tersedia.

## Simpan dan pulihkan progres

Saat pilihan cerita atau peta muncul, buka menu samping dan pilih **Save**. Pada layar yang didukung, **Load** membuka kembali pilihan tersebut. Untuk peta dan alarm **D.C. II P.C.**, sediakan slot khusus Arisa32 jika Anda juga bermain di PC.

- **Buat cadangan** lewat **Kelola → Ekspor simpanan**. Simpan ZIP di luar folder aplikasi. Sertakan `.dat.arisa` jika tersedia agar cadangan menyimpan lebih banyak informasi adegan.
- **Pulihkan cadangan** lewat **Kelola → Impor simpanan** pada game dan edisi yang sama.
- ZIP PC tanpa manifest dapat dikenali melalui profil tujuan dan berkas native yang didukung. Jumlah berkas yang berubah setelah bermain di PC mengikuti isi impor aktual. Data sistem saja tetap memerlukan struktur yang sesuai.
- **Cloud Save** bersifat opsional dan mencakup koleksi lokal serta simpanan Remote Play yang tercatat untuk akun aktif. Perpindahan cadangan antara keduanya meminta persetujuan. Baca [kebijakan privasi](PRIVACY.md).

## Main dari PC

Jika ruang di HP terbatas, [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge) bisa membagikan berkas game dari komputer Windows, Linux, atau Mac. Game tetap berjalan di HP. **Bridge membutuhkan Arisa32 di Android**. Lihat [daftar profil Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge#game-yang-bisa-dibagikan). Onsen Hen, Featuring Yun2!, Christmas Days 1 dan 2, serta T.P. Sakura belum dapat diterima sebagai profil Remote Play oleh Android.

1. Hubungkan kedua perangkat ke jaringan rumah yang sama. PC boleh memakai kabel Ethernet dan HP memakai Wi-Fi.
2. Di HP, masuk ke **Cloud Save**. Di Bridge, tambahkan game dan masuk dengan akun Google yang sama.
3. Di Arisa32, pilih **Tambah game → Main dari PC → Pindai QR**. Jika pustaka masih kosong, mulai dari **Pilih Folder Game**.
4. Pilih kartu **Remote Play**. Biarkan PC menyala dan Bridge berjalan selama bermain.

Kartu tetap ada setelah Anda keluar dari game selama koneksi masih aktif. Jika koneksi terputus, hubungkan lagi dengan akun dan game yang sama untuk membuka simpanan Anda.

**Di mana progres saya?** Arisa32 menyimpan Save dan Quick Save Remote Play di ruang privat aplikasi di HP, terpisah dari simpanan game lokal dan PC. Semua bahasa berbagi slot yang sama. Saat terhubung, pilih **Kelola → Simpanan Remote Play → Ekspor ZIP** dan simpan di folder **Download** sebelum menghapus aplikasi atau membersihkan datanya.

Menu tersebut juga menyediakan **Cloud Save** dan **Hapus simpanan di HP ini**. **Sinkronkan semua game** mencakup save lokal serta Remote Play yang tercatat untuk akun aktif meskipun Bridge terputus.

Jika beberapa bahasa memakai nomor slot yang sama di v0.8.9 lama, Arisa32 memilih simpanan terbaru untuk tiap slot. Gunakan **Kelola → Ekspor simpanan v0.8.9** untuk mengambil salinan asli per bahasa. Cadangkan progres saat ini sebelum memilih **Pulihkan ZIP** karena slot yang sama beserta pratinjaunya akan diganti.

[Panduan bergambar untuk menghubungkan PC, memilih patch, dan memeriksa koneksi](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/docs/guide.md)

## Tentang proyek

Arisa32 adalah proyek independen untuk mempelajari dan melestarikan game CIRCUS adv32. Hak atas merek dan aset game tetap milik pemegang hak masing-masing. CIRCUS tidak menerbitkan aplikasi ini.

Aplikasi Android memakai **Java dan C++** yang terhubung melalui JNI. Kode dan dokumentasi proyek ini dibuat dengan bantuan model bahasa besar (LLM). Nama paket `org.dc4engine` dipertahankan agar pembaruan tetap mengenali data aplikasi.

[Panduan build Android](android/README.md) · [Pengembangan dan pengujian](docs/development.md) · [Laporkan masalah](https://github.com/SakuraSymphonyReTranslation/arisa32/issues)
