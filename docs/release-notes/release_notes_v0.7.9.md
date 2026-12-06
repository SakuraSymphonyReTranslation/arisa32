**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/v0.7.9/docs/releases/v0.7.9/en.md)

# Arisa32 v0.7.9 - Kompatibilitas D.C. II Spring Celebration & Fall in Love, deteksi 21 game, dan optimasi transisi

Rilis 6 Desember 2026 menambahkan profil khusus dan kompatibilitas lengkap untuk **D.C. II Spring Celebration \~Da Capo II Spring Celebration\~** dan **D.C. II Fall in Love \~Da Capo II Fall in Love\~**, menghadirkan deteksi judul resmi Jepang serta `.exe` asli untuk seluruh 21 game CIRCUS adv32, mengoptimalkan kelancaran transisi layar dan load save di Android ARM64, menghapus label beta pada **D.C. II To You \~Da Capo II To You\~**, serta merapikan arsip catatan rilis repositori.

### D.C. II Spring Celebration \~Da Capo II Spring Celebration\~ (`dc2sc`)

- Menambahkan profil khusus (`MesProfileId::DC2SC`, dialek MES `0x3B69`) yang terisolasi penuh dari profil game lain, termasuk pengenalan judul, skrip, dan pembaruan otomatis entri pustaka lama.
- **Menu utama & pemilih cerita (`story_select.mes`)**: mendukung layar pemilih 3 kategori utama beserta sub-menu masing-masing, pemuatan sheet tombol sebelum label, serta alur BGM yang sesuai versi PC (hening di menu 3 kategori, memutar BGM sub-menu tanpa mengulang dari awal saat menekan kotak heroine, berhenti saat kembali, dan memutar ulang BGM judul utama saat kembali ke Title).
- **Visual & antarmuka**: memperbaiki penempatan sprite close-up `1260x1080` agar sejajar dengan versi PC, menampilkan judul kartu pada Scene Replay (`0x51 + 0x45`), menampilkan judul lagu aktif di Music Mode tanpa tumpang tindih atau bocor ke menu Extra, dan memakai panel konfirmasi bersih `yn_chip00.CRX`.
- **Save lintas PC & Android**: mendukung format save PC `SaveData/DC2SC00..30.dat` bersama berkas pendamping `.dat.arisa` (termasuk impor `system.dat`, Save/Load 10 halaman, dan ekspor/impor ZIP).
- **Percabangan rute & transisi**: percabangan pilihan cerita serta efek transisi layar `0x0D` diverifikasi mengikuti perilaku skrip asli PC.

### D.C. II Fall in Love \~Da Capo II Fall in Love\~ (`dc2fl`)

- Menambahkan profil khusus (`MesProfileId::DC2FL`, dialek MES `0x9C69` dan `0x6C69`) yang menyelesaikan crash label voice sistem dan mendukung seluruh 390 berkas skrip `.mes`, `VOICE.DAT`, serta tabel 16 karakter System Voice (`100[56]` dan mute `100[60..75]`).
- **Menu, Extra & Side Menu**: mendukung opening movie `fl_gop_mov.mpg` dan pan vertikal layar judul, suara panggilan judul `*_sys2`, pemilih Start 3 kategori (*After Stories*, *Drama Club*, *Ultimate Battle*), Config 16 karakter, CG Mode, Scene Replay, Music Mode 72 judul dengan scrollbar yang dapat diseret langsung, serta Side Menu in-game (`advmenu.mes` untuk mode normal dan `kaiso_menu` untuk Scene Replay).
- **Transisi & audio in-game**: menambahkan efek transisi layar native `0x0D` (`13`/`14`/`20`), opcode audio in-game `0x11` (Stop BGM) dan `0x5B` (Play SE), serta verifikasi percabangan pilihan cerita sesuai skrip PC.
- **Save lintas PC & Android**: mendukung format save PC `SaveData/DC2FL00..30.dat` (`0x2944` byte) + `.dat.arisa` dan impor progres `SaveData/system.dat`.

### Optimasi kelancaran transisi layar & load save di Android

- Menghilangkan jeda freeze ~1,2 detik di awal transisi load save pada **D.C. II Fall in Love** dan **D.C. II Spring Celebration** dengan memutar suara konfirmasi sebelum batas transisi partikel dimulai tanpa menahan animasi.
- Mereset clock animasi pasca-pemuatan aset sinkron (BG, sprite, mask) dan membatasi langkah waktu per frame saat transisi aktif agar tidak terjadi frame skip atau lompatan beberapa frame sekaligus.
- Mengoptimalkan renderer partikel lingkaran (`0x0D` mode `14`) dan feather wipe (`mode 13`) untuk CPU ARM64 melalui cache render per tick 40 ms, upscale integer LUT 1,2x tanpa bilinear floating-point berlebih, cache atlas `system\eff.CRX`, serta penghapusan salinan buffer frame penuh yang mubazir.

### Deteksi 21 game, status D.C. II To You, dan perapian repositori

- Menambahkan normalisasi Unicode NFKC untuk judul resmi Jepang (full-width, angka Romawi Unicode, varian tanpa spasi) dan deteksi berkas `.exe` asli pada seluruh 21 game CIRCUS adv32, sekaligus auto-upgrade entri pustaka lama dari profil umum ke profil khusus.
- Menghapus label `(beta)` pada **D.C. II To You \~Da Capo II To You\~** di dokumentasi game yang didukung.
- Memindahkan arsip berkas `RELEASE_NOTES_v0.x.x.md` dan `release_notes_v0.x.x.md` dari root repositori ke folder khusus `docs/release-notes/` agar halaman utama repositori GitHub lebih rapi namun seluruh arsip tetap mudah dibaca.

### Cakupan pengujian

- Pengujian host Java meluluskan **773** pemeriksaan profil (`ProfileChecks`), **356** pemeriksaan ekspor/impor (`ExportChecks`), dan seluruh validasi catatan rilis (`ReleaseNotesChecks`).
- CTest desktop meluluskan **47 dari 48** suite (1 dilewati karena `DC2TY_DATA` tidak disetel; 0 gagal), termasuk suite khusus `dc2sc_menu_test`, `dc2fl_menu_test`, `dc2ty_transition_test`, `dc2pc_menu_transition_test`, dan `dc2pc_flow_test`.
- Pengujian visual dan fungsional langsung di perangkat Android 16 (API 36, iQOO Z9x 5G) memverifikasi pemilih cerita, BGM, posisi sprite, Scene Replay, Music Mode, konfirmasi dialog, Save/Load, dan kelancaran transisi pada D.C. II Spring Celebration dan D.C. II Fall in Love.

### Unduhan Android

Kedua APK memakai **versionCode 27** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.7.9.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.9/Arisa32-v0.7.9.apk) | Untuk bermain dan memperbarui aplikasi |
| [Arisa32-v0.7.9-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.9/Arisa32-v0.7.9-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.7.9/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pasang APK rilis di atas instalasi Arisa32 yang ada untuk mempertahankan data aplikasi. [Halaman rilis v0.7.9](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.7.9)
