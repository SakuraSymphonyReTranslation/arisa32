# Changelog

## 0.9.0 - 2027-01-01

[Bahasa Indonesia](docs/releases/v0.9.0/id.md) | [English](docs/releases/v0.9.0/en.md)

### Bahasa Indonesia

Update Tahun Baru / New Year Update.

- Menambahkan profil khusus D.C. After Seasons serta lima judul katalog CIRCUS dengan batas dukungan Generic Circus.
- Memperbaiki impor ZIP PC tanpa manifest, hitungan berkas yang berubah, data sistem tanpa slot, dan pemulihan progres D.C.P.C., Summer Vacation, serta After Seasons.
- Menambahkan Cloud Save dan penghapusan save Remote Play di HP, Sync All lintas koleksi, dan persetujuan perpindahan cadangan lokal/Remote Play.
- Memperbaiki popup Config, judul slot After Seasons, penanda pilihan serta CG preview White Season, dan tanggal sisa halaman Scene Replay D.C.1.
- Mengecilkan APK release serta debug dengan tetap menyertakan ARM64 dan ARMv7. Versi Android 0.9.0 memakai versionCode 38.

### English

New Year Update / Update Tahun Baru.

- Added a dedicated D.C. After Seasons profile and five CIRCUS catalog titles with Generic Circus support limits.
- Fixed PC ZIP imports without manifests, changed file counts, system-only saves, and progress restoration for D.C.P.C., Summer Vacation, and After Seasons.
- Added Remote Play Cloud Save and on-phone save deletion, Sync All across collections, and approval for local/Remote Play backup transfers.
- Fixed Config popups, After Seasons slot titles, White Season choice markers and CG previews, and leftover D.C.1 Scene Replay dates.
- Reduced release and debug APK sizes while retaining ARM64 and ARMv7. Android version 0.9.0 uses versionCode 38.

## 0.8.9 - 2026-12-29

[Bahasa Indonesia](docs/releases/v0.8.9/id.md) | [English](docs/releases/v0.8.9/en.md)

### Bahasa Indonesia

- **Simpanan lintas bahasa** memakai slot yang sama saat berganti patch atau kembali ke bahasa asli. Remote Play mengambil progres terbaru per slot dan menyimpan salinan lama per bahasa. Judul slot mengikuti aturan tiap game. Quick Save diperbaiki untuk D.C. III dan Dal Segno, termasuk D.S. i.F.
- **Judul Save/Load** D.C. II Dearest Marriage dan fandisk D.C. III memakai terjemahan patch aktif dan memperbarui judul saat berganti bahasa tanpa menulis ulang save. Judul yang belum diterjemahkan tetap memakai bahasa Jepang. Aturan judul D.C. I dan seri D.C. II lainnya dipertahankan.
- **D.C.4 Plus Harmony** membaca judul slot dari katalog MES bahasa aktif, termasuk edit pengguna, dengan INI/EXE sebagai cadangan opsional. Buka ulang game setelah mengedit MES. Aturan judul D.C.4 all-age tidak berubah.
- **Paket patch bertingkat** dikenali jika folder MES ada di dalam `AdvData` paket bahasa. Paket yang ambigu tidak dipilih otomatis. Remote Play membutuhkan terjemahan judul di MES, sementara permainan lokal juga dapat membaca tabel INI dan EXE.
- **Cloud Save** menjelaskan kegagalan masuk atau izin Google Drive dan menampilkan kode dari Google jika tersedia.
- **Main dari PC** lewat [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge) kini tersedia sebagai pilihan. Masuk dengan akun Cloud Save yang sama, pindai QR atau ketik kode, lalu pilih game dan bahasa dari pustaka. Simpanan Remote Play tetap di HP dan bisa dicadangkan ke ZIP.
- **Koneksi dan media** mendapat bilah progres pemeriksaan berkas, indikator ping yang bisa disembunyikan, serta pembacaan awal untuk video dan Music Replay.
- **Save dan Load** memulihkan pilihan meski kotak dialog kosong, termasuk peta dan rute terkunci D.C.4 serta Plus Harmony. Pakai slot khusus Arisa32 untuk peta dan alarm D.C. II P.C.
- **White Season dan Summer Vacation** mendapat pembaruan Jet Coaster, Forest Fruits, After Banana 1 dan 2, Pinball & Hanabi, Locked Door, musik menu, serta petunjuk bermain.

### English

- **Shared saves** keep the same slots when you switch patches or use the original language. Remote Play picks the newest save per slot and keeps the original files by language. Slot titles follow each game's rules. This update also fixes Quick Save in D.C. III and Dal Segno, including D.S. i.F.
- **Save/Load titles** in D.C. II Dearest Marriage and the D.C. III fandisks use active patch captions and refresh when you switch languages without rewriting saves. Missing translations keep their Japanese titles. D.C. I and the other D.C. II games retain their title rules.
- **D.C.4 Plus Harmony** reads slot titles from the active language's MES catalogue, including user edits, with optional INI/EXE fallbacks. Reopen the game after editing MES files. D.C.4 all-age title rules remain unchanged.
- **Nested patch packages** are recognized when their MES folder is inside the language package's `AdvData`. Ambiguous packages remain unselected. Remote Play needs MES title translations, while local playback can also read INI and EXE tables.
- **Cloud Save** explains Google sign-in and Drive permission failures and shows the Google error code when available.
- **Play from PC** is available through the optional [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/README.en.md). Sign in with your Cloud Save account, scan a QR code or enter a code, then choose a game and language in your library. Remote Play saves stay on your phone and support ZIP backups.
- **Connection and media** updates include file check progress, an optional ping indicator and read-ahead buffering for movies and Music Replay.
- **Save and Load** restore choices even when the dialogue box is empty, including maps and locked routes in D.C.4 and Plus Harmony. Use separate Arisa32 slots for D.C. II P.C. maps and alarms.
- **White Season and Summer Vacation** updates cover Jet Coaster, Forest Fruits, After Banana 1 and 2, Pinball & Hanabi, Locked Door, menu music and instructions.

## 0.8.8 - 2026-12-24 (Christmas Update / Update Natal)

[Bahasa Indonesia](docs/releases/v0.8.8/id.md) | [English](docs/releases/v0.8.8/en.md)

- **Dukungan `D.C. White Season` (`dcws`) & `D.C. Summer Vacation` (`dcsv`)**: profil game lengkap, format save native `0x292C` (`.dat` & `.dat.arisa`) beserta stempel chibi & judul tanggal, perbaikan *side menu*, custom name karakter utama, transisi judul, pembersihan sprite saat kembali ke judul, perbaikan UI Config / CG Mode / Scene Replay, dan sinkronisasi audio sebelum video.
- **Minigame Fandisk D.C.1 (Tahap M1–M3)**: implementasi playable untuk **After Banana 1 & 2** (`Dc1ShootMinigame`), **Pinball & Hanabi** (`DcsvPinballMinigame`), dan **Circus Party `/1`, `/2`, `/3`** (`DcsvCircusPartyMinigame` dengan dekoder native `DATA.TCD` / `SPD8` / PCM dan status `0x1C (12, 0..5)`), dilengkapi dukungan sentuh 2 jari dan UI skor/pause/ranking universal.
- **Perbaikan `D.C.4` & `D.C.4 Plus Harmony`**: tombol toolbar (`Backlog`, `Save`, `Load`, `Config`, `OFF`, dan *side menu*) kini tetap dapat disentuh ketika layar pilihan (*choice*) sedang tampil.

## 0.8.7 - 2026-12-21

[Bahasa Indonesia](docs/releases/v0.8.7/id.md) | [English](docs/releases/v0.8.7/en.md)

- **D.C.4 & D.C.4 Plus Harmony (Skip & Auto Play)**: memperbaiki polaritas `Pengaturan Skip` (`var(99, 30)`: `1` = Terbaca, `0` = Semua), menghubungkan `Kecepatan Skip` (`var(99, 191)`: `1` = Normal `100 ms`, `0` = Percepat `30 ms`) di Android & desktop, menghapus pemblokiran partikel latar (`particles_active()`) agar Auto tidak macet, menyalakan indikator tombol toolbar `AUTO`/`SKIP` saat aktif, dan menampilkan notifikasi saat Skip berhenti di baris belum dibaca.
- **Audio video FFmpeg Android**: menambahkan decoder `aac_latm`, `ac3`, `eac3`, `dca`, `pcm_s24le`, `pcm_f32le` serta parser `aac_latm`, `ac3`, `dca` pada build `arm64-v8a` & `armeabi-v7a` agar audio video MKV/MP4 AC-3/DTS seperti pada `D.C. III P.P.` dapat diputar.
- **Seri D.C. III (`dc3pp`, `dc3wy`, `dc3dd`)**: memperbaiki layar hitam macet (`0x0E (17, 1)`) dan toolbar terkunci saat monolog layar hitam di `D.C. III P.P.`, mencegah penyusutan font berlebih pada textbox 4–5 baris seri D.C. III, serta memperbaiki offset `system.dat` `+0x78` (dan pemetaan `var(99, 225)` / `var(99, 190)`) yang memicu bug acak Master Volume OFF di `D.C. III With You` & `D.C. III Dream Days`.

## 0.8.6 - 2026-12-19

[Bahasa Indonesia](docs/releases/v0.8.6/id.md) | [English](docs/releases/v0.8.6/en.md)

- **Kunci tanda tangan rilis resmi (RSA-4096)**: APK rilis resmi tidak lagi memakai kunci debug (`debug.keystore`). **Pengguna v0.8.5 ke bawah wajib mencadangkan save dan uninstall versi lama terlebih dahulu** sebelum memasang v0.8.6; mulai v0.8.6 ke atas pembaruan otomatis berjalan normal tanpa uninstall.
- **Dukungan Ending Credits & Staff Roll lintas profil**: memperbaiki bug universal `var(99, 250)` (status BGM selesai) di `SceneRunner`/`MesVm`, memetakan `INPUT_SKIP_TARGET` (`dc3pp` `0x32`, `dcpc` `0x3D`, `dc2pc`/`dc2ty`/`dc2fl`/`dc2sc` `0x3C`) dan armed-timer `WAIT 12 <n>, 4` pada `D.C.P.C.`, serta menambahkan renderer native PCK/CRX untuk **`D.C. III P.P.`**, **`D.S. -Dal Segno-`**, **`D.S. i.F. -Dal Segno- in Future`**, **`D.C. III With You`**, **`D.C. III Dream Days`**, **`D.C. II P.C.`**, **`D.C. II Fall in Love`**, dan **`D.C.P.C.`**.
- **Klasifikasi 3 edisi `D.S. -Dal Segno-`**: memisahkan deteksi otomatis untuk **MangaGamer Store 18+ (`DSAO`)**, **Steam 18+ Adult Version (`DST`)**, dan **Steam All Age (`DST`)**, dengan penyimpanan terpadu `AdvData/savedata` dan judul skenario adaptif bahasa.
- **Perbaikan UI, Config, Replay, Font & Cloud Save**: ukuran font live `18`–`22` untuk semua judul non-D.C.1, teks penuh saat Skip aktif, fallback glyph `PretendardJP-Bold.ttf`, perbaikan fade/slider Config `D.C.P.C.`, perbaikan Config & Music Mode `D.C. III P.P.`, transisi break & tombol Config/Skip pada Scenario Replay (`dc2dm`/`dc3pp`/`dc3wy`/`dc3dd`), perbaikan `system.dat` `D.C. II To You`, serta pemulihan Cloud Save *folder-agnostic* & fallback lintas bahasa.

## 0.8.5 - 2026-12-17

[Bahasa Indonesia](docs/releases/v0.8.5/id.md) | [English](docs/releases/v0.8.5/en.md)

- **Cloud Save Google Drive terenkripsi (AES-256-GCM, login 1-tap)**: sinkronisasi dua arah, upload/download manual dengan pencadangan lokal otomatis, dua mode enkripsi (**Otomatis** bawaan & **Passphrase Kustom** E2EE), pilihan jaringan **Wi-Fi & Paket Data** atau **Hanya Wi-Fi**, antrean offline otomatis (`JobScheduler`) disertai notifikasi jelas saat internet bermasalah atau layanan sibuk, pindah akun tanpa menghapus save lokal, serta **`Manage cloud saves`** untuk melihat dan menghapus sebagian/semua save di Google Drive (membedakan **D.S. -Dal Segno- (All Age)** vs **D.S. -Dal Segno- (Uncensored)**).
- **Manajemen save lokal & daftar koleksi**: menambahkan **`MANAGE` → `Delete local saves`**, **`SETTINGS` → `Delete all local saves`**, dan **`SETTINGS` → `Clear game library`** (hanya mengosongkan daftar di Arisa32 tanpa menyentuh file game & save di penyimpanan), merapikan menu `MANAGE` tanpa opsi `Rename game`, serta menambahkan kebijakan privasi bilingual [PRIVACY.md](PRIVACY.md).
- **Optimasi native ARM NEON & struktur modul C++**: akselerasi ARM NEON bit-exact pada `blit_row_unit()` dan `blend_fade_row()`, `blit_subrect()`/`blit_chip()` *zero-allocation*, pemisahan modul `scene_dc3series.cpp`, serta opsi desktop `-DARISA32_ASAN=ON`.

## 0.8.4 - 2026-12-16

[Bahasa Indonesia](docs/releases/v0.8.4/id.md) | [English](docs/releases/v0.8.4/en.md)

- **Seri D.C. III Fandisk (`dc3pp`, `dc3wy`, `dc3dd`)**: perbaikan koordinat/varian sprite `_B` pada save native, pembersihan status layar hitam, transisi bola-bola `EFFBREAK.CRX`/`EFF.CRX`, pengaturan ukuran font live (`18`–`22`) dengan 3 varian font ala DC2DM, perbaikan Save/Load & Backlog DC3DD, dan judul skenario sesuai patch aktif.
- **Seri D.C. II & optimasi ukuran aplikasi**: transisi lingkaran `0D 14` saat muat save untuk DC2PC dan DC2TY, pemisahan modul Da Capo dari Dal Segno, pemuatan font bawaan langsung dari aset APK ke memori, serta kompilasi native `-Os` + `c++_static`.

## 0.8.3 - 2026-12-16

[Bahasa Indonesia](docs/releases/v0.8.3/id.md) | [English](docs/releases/v0.8.3/en.md)

- **D.C. III P.P. ～Da Capo III Platinum Partner～ (`dc3pp`, `0xA09A`)**: dukungan profil khusus mencakup judul utama, Config, Save/Load berformat PC (`DC3PP*.dat` + `.dat.arisa` + `system.dat`) dengan judul skenario sesuai bahasa/patch, pilihan rute, Backlog dengan facelog & audio replay, Extra (CG, Music, Scenario, dan P.P. Mode), serta efek transisi, getar layar, dan kelopak sakura.
- **D.C. III With You ～Da Capo III With You～ (`dc3wy`, `0xA09F`)** & **D.C. III Dream Days ～Da Capo III Dream Days～ (`dc3dd`, `0xA0A3`)**: dukungan video pembuka `gop.mpg`, intro langit layar judul, pemilih skenario, tanggal & sprite/facelog, Backlog dengan scene jump & pratinjau adegan, Extra (CG, Scenario, Music Mode), kesinambungan loop BGM, save PC lintas-patch (`DC3WY*.dat`/`DC3DD*.dat` + `system.dat`), dan tombol padam toolbar saat Scenario Mode Replay.
- **Efek visual Da Capo II & Da Capo III + optimasi spek rendah**: menambahkan partikel sakura, salju, campuran sakura+salju, bola cahaya putih (`EFFYUKI`), hujan berintensitas, dan transisi putih untuk seri Da Capo II (`dc2pc`, `dc2ty`, `dc2sc`, `dc2fl`, `dc2dm`) & Da Capo III; caching `scene_frame_` + renderer integer penuh + pilihan intensitas `Visual effect` (**Tinggi / Normal (Optimal) / Rendah (Ringan) / Mati**) ramah perangkat spek rendah.

## 0.8.2 - 2026-12-11

[Bahasa Indonesia](docs/releases/v0.8.2/id.md) | [English](docs/releases/v0.8.2/en.md)

- D.S. -Dal Segno- 18+ dan All Age memakai profil dan folder save terpisah. Skrip MES dan executable PC membantu mengenali edisi. Slot native memakai awalan `DSAO` dan `DST`.
- Menu **Name** D.C.P.C. di Android mendukung nama depan kustom, dengan pilihan **Bawaan** (純一) dan **Junichi**.
- Impor ZIP di Android memeriksa judul dan edisi sebelum mengganti berkas save. ZIP lama tetap bisa diimpor jika metadata atau nama slot native mengidentifikasi judul dan edisi yang dipilih.

## 0.8.1 - 2026-12-10

[Bahasa Indonesia](docs/releases/v0.8.1/id.md) | [English](docs/releases/v0.8.1/en.md)

- **Da Capo Plus Communication (D.C.P.C.)** mendapat profil khusus untuk data PC, video pembuka, antarmuka asli, dan Extras (Scenario Replay, CG, Music, dan Interview).
- **Save/Load** mendukung slot D.C.P.C. berformat PC dan save lama Arisa32. Layar slot menampilkan tanggal cerita dan waktu penyimpanan.
- **System Voice** mempertahankan pilihan karakter atau Off setelah membuka ulang game dan memuat save. Efek visual, riwayat dialog, dan Skip setelah pilihan dialog mengikuti alur D.C.P.C.
- **Exit** meminta konfirmasi **End Game?** sebelum kembali ke daftar game.

## 0.8.0 - 2026-12-07

[Bahasa Indonesia](docs/releases/v0.8.0/id.md) | [English](docs/releases/v0.8.0/en.md)

- **D.S.i.F. -Dal Segno- in Future (`dalsegno_if`, `0xA1A1`)**: profil khusus lengkap mencakup Title, Extra, CG Gallery, Config, Save/Load dengan pratinjau thumbnail `64x36`, Backlog 4 tombol panah & jempol scroll, Scenario Replay (`sce_end.mes`, tombol Config aktif, ikon redup `Q.S`/`Q.L`/`Save`/`Load` dari sheet `29`), Music Mode 40 lagu tanpa garis ganda, pilihan dialog native `MESWIN.CRX`, tabel loop BGM 36 lagu `DSIF.EXE`, zoom kamera cepat/lambat (`0x8F`/`0x93`), transisi/getar layar `0x0F`, reaksi sprite, dan efek `PCK`.
- **D.S. -Dal Segno- (`dalsegno`, `0x9F9A`)**: kunci kamera `ds_camera_locked_` (`DSAO.exe [+0x15F0C]`) dan antrean flush `0x8E` untuk semua slot karakter (save state v16, kompatibel v13–v15), durasi zoom `0x8A`, zoom lambat mulus antar baris dialog, transisi/getar/reaksi sprite `0x0E` (`1/2/3/4/5/6/17/51/52`), animasi dialog `@bt`/`@by`, pilihan dialog native `MESWIN.CRX`, dan jempol scroll Backlog selalu terlihat.
- **D.C.4 Da Capo 4 & D.C.4 Plus Harmony**: merender gambar centang biru muda asli `ADVMENUCHIP.CRX` (`725, 60`) pada checkbox konfirmasi "Jangan tanya lagi", sorotan biru muda saat disentuh/hover, reset hover sentuhan di Android, dan penyimpanan preferensi `bank 93` saat dikonfirmasi dengan YES.

## 0.7.9 - 2026-12-06

[Bahasa Indonesia](docs/releases/v0.7.9/id.md) | [English](docs/releases/v0.7.9/en.md)

- **D.C. II Spring Celebration \~Da Capo II Spring Celebration\~** kini memiliki profil khusus (`dc2sc`, dialek MES `0x3B69`): pemilih cerita 3 kategori beserta sub-menu dan perilaku BGM asli PC, penempatan sprite `1260x1080` yang akurat, Scene Replay dengan judul kartu, Music Mode dengan judul lagu aktif, konfirmasi `yn_chip00.CRX`, efek transisi `0x0D`, serta save PC `DC2SC00..30.dat` + `.dat.arisa` lintas PC dan Android.
- **D.C. II Fall in Love \~Da Capo II Fall in Love\~** kini memiliki profil khusus (`dc2fl`, dialek MES `0x9C69`/`0x6C69`): opening movie dan pan latar judul, pemilih Start 3 kategori, Config 16 karakter System Voice, CG Mode, Scene Replay, Music Mode dengan scrollbar drag, Side Menu (`advmenu.mes` normal dan Scene Replay), efek transisi `0x0D` (`13`/`14`/`20`), opcode audio `0x11`/`0x5B`, serta save PC `DC2FL00..30.dat` + `.dat.arisa`.
- **Optimasi transisi & load save** menghilangkan jeda awal dan frame skip pada transisi partikel/layar DC2FL dan DC2SC di Android ARM64 melalui cache per-tick 40 ms, upscale integer LUT, cache atlas `system\eff.CRX`, reset clock pasca-pemuatan aset, dan pembatasan langkah frame transisi.
- **Deteksi 21 game & status D.C. II To You**: menambahkan normalisasi NFKC judul resmi Jepang dan deteksi `.exe` asli untuk seluruh 21 judul CIRCUS adv32, menghapus label `(beta)` pada **D.C. II To You \~Da Capo II To You\~**, serta merapikan arsip `RELEASE_NOTES_v0.x.x.md` dari root repositori ke `docs/release-notes/`.

## 0.7.8 - 2026-12-06

[Bahasa Indonesia](docs/releases/v0.7.8/id.md) | [English](docs/releases/v0.7.8/en.md)

- **D.C. II Dearest Marriage** menampilkan judul asli dan memutar langsung seluruh 73 lagu di Music Mode, termasuk lagu opening 068, 069, 070, dan lagu 047, sesuai layanan 213 pada `DC2DM.EXE`.
- **Impor save Android** pada folder langsung, pemilih folder SAF, dan ZIP memakai penggantian berkas atomik sehingga save lama tetap utuh jika penyalinan gagal, serta menjaga prioritas subfolder `SaveData`/`SaveGame` di SAF.
- **Deteksi koleksi dan profil** menyatukan pencocokan preset (`GameTitle`), pencarian video (`MovieFiles`), dan judul skenario, serta memperbaiki deteksi folder D.C. III sambil tetap memperlakukannya sebagai dasar JP dengan patch ID/EN opsional.
- **Struktur kode** meratakan percabangan bersarang panjang pada `Arisa32Activity`, JNI, dan inti C++ (`scene.cpp`, `scene_state.cpp`, `system_menu.cpp`).

## 0.7.7 - 2026-11-28

[Bahasa Indonesia](docs/releases/v0.7.7/id.md) | [English](docs/releases/v0.7.7/en.md)

- **Dal Segno** dapat melanjutkan save di checkpoint dialog yang didukung setelah berganti antara Inggris resmi dan patch Indonesia. Dialog tiga baris atau lebih menyesuaikan posisi di textbox.
- **Galeri CG** menampilkan satu tombol untuk kembali ke galeri. Pada layar Save dan Load **D.C.4** dan **D.C.4 Plus Harmony**, slot dari segmen D.C. menampilkan judul skenarionya.
- **Koleksi Android** mengenali game KiriKiri saat memilih folder dan melewatinya saat memindai penyimpanan, termasuk D.C.4 Sweet Harmony dan Fortunate Departures.
- **Waktu mulai** berkurang pada enam game yang diuji di iQOO Z9x 5G. Median D.C. II Plus Communication turun dari 2,66 ke 1,99 detik hingga frame pertama.

## 0.7.6 - 2026-11-27

### Bahasa Indonesia

- **Dal Segno (MangaGamer)**. Di pembuka, pantulan cahaya bergerak melintasi langit sebelum dialog pertama. Perpindahan dari bandara ke pantai dan pergantian gambar di galeri CG kini mengikuti arah dan durasi sapuan dari skrip game.
- **Dal Segno (MangaGamer)**. Kelopak putih kembali berputar saat adegan berganti, termasuk ketika pemain meninggalkan pantai menuju asrama. Kelopak kecil tetap terlihat hingga animasinya selesai.
- **Dal Segno (MangaGamer)**. Scenario Replay menampilkan judul adegan yang sedang disorot atau ditekan. Thumbnail dan panah galeri menghilang saat replay dimulai, sehingga satu ketukan pada kartu tanggal bisa melanjutkan cerita.
- **Dal Segno (MangaGamer)**. Suara ombak dan efek berulang lain berhenti saat pemain keluar dari replay atau kembali ke judul. Saat memuat save, Arisa32 memulihkan efek suara yang tersimpan di slot tersebut.
- **D.C. II P.C. (Da Capo II Plus Communication)**. Pilihan waktu alarm pada 20–23 Desember kini membawa pemain ke adegan pagi yang sesuai. Tombol Kembali membuka menu samping, dan menutupnya mengembalikan pemain ke pilihan alarm. Panel alarm tetap utuh setelah tombol dilepas.
- **D.C. II Dearest Marriage**. Di menu Start, suara “Graduation Days”, “Married Life”, dan “Dear to” kini selesai diputar sebelum layar memudar. Film pembuka juga menunggu ucapan selesai.

### English

- **Dal Segno (MangaGamer)**. In the opening, the lens flare sweeps across the sky before the first line of dialogue. The airport-to-beach transition and CG gallery wipes now follow the direction and timing in the game scripts.
- **Dal Segno (MangaGamer)**. White petals spin across the screen during scene changes, including the walk from the beach to the dorms. The smaller petals stay visible until their animation finishes.
- **Dal Segno (MangaGamer)**. Scenario Replay shows the title of the scene you hover over or press. Gallery thumbnails and arrows disappear when replay starts, so a single tap on the date card can advance the story.
- **Dal Segno (MangaGamer)**. Waves and other looping sounds stop when you end a replay or return to the title screen. Loading a save restores the sound effects recorded in that slot.
- **D.C. II P.C. (Da Capo II Plus Communication)**. Each December 20–23 alarm choice now leads to the corresponding morning scene. Back opens the sidebar, and closing it returns you to the alarm choices. The alarm panel stays intact after you release a button.
- **D.C. II Dearest Marriage**. The Start menu now lets the “Graduation Days”, “Married Life”, and “Dear to” voice lines finish before the screen fades. Opening movies also wait for the voice line to finish.

[Catatan rilis lengkap](docs/releases/v0.7.6/id.md) | [Full release notes](docs/releases/v0.7.6/en.md)

## 0.7.5 - 2026-11-26

### Bahasa Indonesia

- Menetapkan Dal Segno MangaGamer dengan terjemahan Inggris resmi sebagai profil yang didukung, dengan deteksi folder berdasarkan skrip, pengisian nama, konfirmasi asli, dan penyimpanan nama.
- Memperbaiki toolbar, Upper Menu, Backlog dengan replay suara dan lompat dialog, Load dari judul, Return to Title, serta input pada layar tanggal setelah Auto Load.
- Menambahkan 10 halaman save, 97 slot biasa di samping Latest/Auto/Quick, dan tabel 280 judul skenario. Mendukung impor/ekspor slot PC pada checkpoint yang didukung serta companion lama dan baru.
- Mengaktifkan EXTRA dengan Scenario Replay, pratinjau CG dan variannya, serta Music Mode dengan 42 lagu, playlist, repeat, dan shuffle. Tile Scenario dan CG mengikuti progres.
- Menyambungkan pengaturan lima tab CONFIG ke teks, Auto, Skip, efek, transparansi textbox, serta volume dan mute, termasuk volume movie dan per karakter.
- Mengoreksi posisi sprite dan aksesori, pan/zoom, potret dialog, angka animasi, palet layar tanggal, dan gambar inline. Menambahkan transisi lingkaran menyusut serta efek pembuka.
- Seluruh rute, ending, unlock, dan kesamaan visual Dal Segno dengan PC masih perlu divalidasi.

### English

- Adds the MangaGamer edition of Dal Segno with the official English translation to the supported profiles, with script-based folder detection, original name entry and confirmation, and name persistence.
- Fixes the dialogue toolbar, Upper Menu, Backlog voice replay and line jumps, title Load, Return to Title, and date-screen input after Auto Load.
- Adds 10 save pages, 97 regular slots alongside Latest/Auto/Quick, and a table of 280 scenario titles. Supports PC slot import/export at supported checkpoints and current and legacy companions.
- Enables EXTRA with Scenario Replay, CG previews and variants, and Music Mode with 42 tracks, playlists, repeat, and shuffle. Scenario and CG tiles follow player progress.
- Connects the five CONFIG tabs to text, Auto, Skip, effects, textbox transparency, and volume and mute, including movie and individual character volume.
- Corrects sprite and accessory placement, pan/zoom, dialogue portraits, animated numbers, the date palette, and inline images. Adds shrinking-circle transitions and opening effects.
- Full Dal Segno routes, endings, unlocks, and visual parity with PC still require validation.

Catatan rilis lengkap / Full release notes: [Bahasa Indonesia](docs/releases/v0.7.5/id.md) | [English](docs/releases/v0.7.5/en.md).

## 0.7.4 - 2026-11-19

### Bahasa Indonesia

- Memvalidasi delapan ending dan unlock dari skrip D.C.4/D.C.4 Plus Harmony secara terpisah dari flag slot impor agar D.C. tidak terbuka terlalu dini.
- Menganalisis dan memigrasikan profil lama secara otomatis dengan backup, mempertahankan progres yang terkonfirmasi, dan menerima fingerprint snapshot save Arisa32 lama. Ending tanpa bukti pada profil yang terkena bug lama perlu diselesaikan kembali.
- Menambahkan profil dan pembacaan skrip Dal Segno MangaGamer dengan terjemahan English resmi, startup menuju title, kelanjutan perpindahan skrip, slider CONFIG, penanganan END, serta penyesuaian textbox dan toolbar.
- Memperbaiki pemetaan perintah berhenti voice/SE Dal Segno dan mempertahankan mute volume karakter bernilai nol pada audio bersama.
- Dal Segno masih experimental: sprite karakter belum muncul, respons tombol lambat, EXTRA dan beberapa tombol/fungsi menu belum bekerja. Seluruh rute dan baca/tulis save native belum diverifikasi.

### English

- Validates the eight endings and authored unlocks in D.C.4/D.C.4 Plus Harmony separately from imported slot flags, preventing premature D.C. access.
- Automatically analyzes and migrates legacy profiles with a backup, preserves confirmed progress, and accepts older Arisa32 snapshot fingerprints. Endings without evidence in profiles affected by the old bug need to be completed again.
- Adds a profile and script handling for MangaGamer Dal Segno with its official English translation, title startup, script-transfer advancement, CONFIG sliders, END handling, and textbox/toolbar adjustments.
- Fixes Dal Segno voice/SE stop-command mapping and preserves zero character-volume mute in shared audio.
- Dal Segno remains experimental: character sprites are missing, button responses are slow, and EXTRA and some buttons/menu functions do not work yet. Full routes and native save read/write remain unverified.

Catatan rilis lengkap / Full release notes: [Bahasa Indonesia](docs/releases/v0.7.4/id.md) | [English](docs/releases/v0.7.4/en.md).

## 0.7.3 - 2026-11-14

### Bahasa Indonesia

- Memperbaiki Music Mode DC2PC: kotak atas menampilkan salah satu dari 74 judul lagu asli, judul bertahan saat hover/scroll/Stop, dan pegangan scrollbar putih/krem dapat diseret sampai lagu terakhir.
- Mempertahankan sorotan kuning saat baris lagu DC2PC ditekan serta tanggal dan sorotan hijau muda saat kartu Scene Replay disorot atau ditekan, termasuk lewat sentuhan langsung.
- Mengubah konfirmasi Scene Replay Indonesia menjadi `Putar Scenario ini?`. Bahasa dialog mengikuti konten/patch game yang dipilih; konten Jepang tetap memakai `このシーンを再生しますか？`, terpisah dari bahasa antarmuka aplikasi.
- Mengoreksi README kedua bahasa dan catatan v0.7.2: DC2PC/DC2TY memakai panah atas/bawah pada textbox untuk membaca dialog sebelumnya atau kembali ke dialog terbaru, tanpa layar/artwork backlog tersendiri. DC2DM memiliki antarmuka backlog tersendiri.
- Memperbaiki penulisan judul game agar tanda tilde tidak membuat teks dicoret di GitHub.

### English

- Fixes DC2PC Music Mode: the top box displays one of the 74 original song titles, the title persists through hover/scroll/Stop, and the white/cream scrollbar thumb can be dragged to the last song.
- Retains the yellow highlight while a DC2PC song row is pressed, and the dates and pale green highlight while Scene Replay cards are hovered or pressed, including direct touch.
- Changes the Indonesian Scene Replay confirmation to `Putar Scenario ini?`. The dialog follows the selected game content/patch; Japanese content retains `このシーンを再生しますか？`, independently of the app interface language.
- Corrects both READMEs and the v0.7.2 notes: DC2PC/DC2TY use textbox up/down arrows to read earlier dialogue or return to the latest dialogue, without a separate backlog screen/artwork. DC2DM has a dedicated backlog interface.
- Corrects game title formatting so tildes do not turn text into strikethrough on GitHub.

Catatan rilis lengkap / Full release notes: [Bahasa Indonesia](docs/releases/v0.7.3/id.md) | [English](docs/releases/v0.7.3/en.md).

## 0.7.2 - 2026-11-11

### Bahasa Indonesia

- Menambahkan dukungan awal DC2TY: opening, Title sesuai progres, pemilih empat cerita, menu asli, galeri CG, dan impor progres serta konfigurasi awal dari `system.dat`.
- Menambahkan decoder voice DC2TY untuk dialog dan pengumuman menu, dengan volume serta mute per karakter.
- Memperbaiki judul dan kontrol Music Mode, tanggal serta bingkai Scene Replay, teks dan keadaan tekan pilihan, serta konfirmasi reset Config DC2TY.
- Memperbaiki posisi sprite close-up, mask/dissolve/efek pecahan layar, dan gambar pergantian tanggal DC2TY dengan keempat variasi artwork asli.
- Menambahkan baca/tulis `dc2tyxx.dat` dengan companion `.dat.arisa`, judul skenario, tanggal, ikon, quicksave `00`, salinan save manual terakhir `01`, dan 48 slot manual sesuai penomoran PC. Save `.dc4sav` lama tetap dapat dimuat; backup ZIP menyertakan companion.
- Memverifikasi penerimaan struktur save ekspor oleh reader dan loader executable PC asli. Pemulihan adegan penuh di PC belum diverifikasi; companion memulihkan posisi BGM/SE berulang, tetapi voice dialog diputar ulang dari awal.
- Memperjelas MS Gothic dan memperbaiki ukuran serta lebar proporsional Pretendard JP Bold pada preview CONFIG dan backlog DC2DM.
- Memperbaiki pemilihan baris backlog DC2DM melalui ketukan cepat, gerakan jari, scroll, dan pergantian mode cursor.

### English

- Adds initial DC2TY support: opening, progress-dependent Title, four-story selection, original menus, CG gallery, and progress and initial-settings import from `system.dat`.
- Adds DC2TY voice decoding for dialogue and menu announcements, with per-character volume and mute.
- Fixes DC2TY Music Mode titles and controls, Scene Replay dates and borders, choice text and pressed states, and the Config reset confirmation.
- Fixes close-up sprite positioning, masks/dissolves/screen-breakup effects, and DC2TY date-change cards with all four original artwork variants.
- Adds `dc2tyxx.dat` reading and writing with `.dat.arisa` companions, scenario titles, dates, icons, quicksave `00`, latest manual-save copy `01`, and 48 manual slots following PC numbering. Existing `.dc4sav` saves remain loadable; ZIP backups include companions.
- Verifies that the original PC executable's reader and loader accept the exported save structure. Full scene restoration on PC remains unverified; companions restore BGM and looping sound-effect positions, while dialogue voice replays from the beginning.
- Improves MS Gothic clarity and Pretendard JP Bold sizes and proportional widths in the DC2DM CONFIG preview and backlog.
- Fixes DC2DM backlog row selection for quick taps, finger movement, scrolling, and cursor-mode changes.

Catatan rilis lengkap / Full release notes: [Bahasa Indonesia](docs/releases/v0.7.2/id.md) | [English](docs/releases/v0.7.2/en.md).

## 0.7.1 - 2026-11-08

### Bahasa Indonesia

- Menetapkan D.C. II Dearest Marriage sebagai fully playable setelah konfirmasi permainan sampai selesai oleh pengguna.
- Memperbaiki perpindahan Title dan pilihan cerita DC2DM tanpa jeda hitam tambahan, mempertahankan BGM, meredupkan seluruh label bersama latar, serta membersihkan kontrol saat opening dimulai atau dibatalkan.
- Menghapus jeda aplikasi saat masuk ke minigame DC2DM dan mempertahankan transisi dari skrip asli.
- Memuat riwayat baca DC2DM sebelum impor progres PC agar startup tidak menimpanya dengan riwayat kosong.
- Menambahkan Pretendard JP Bold ke pemilih font Android, beserta lisensinya, dan memperbaiki ukuran serta jarak hurufnya pada dialog, nama pembicara, dan pilihan DC2DM.
- Memperbaiki lebar huruf Pretendard pada pesan COMU DC4/DC4PH yang memakai spasi padding, dengan ukuran teks dan susunan dua baris tetap. Tata letak Sakuramusubi dan font lain dipertahankan.
- Memperbaiki urutan CG DC2PC antarkelompok thumbnail, potongan dan gerakan gambar tinggi, serta pratinjau dari gambar sumber. Cache sampel mengurangi pekerjaan render saat gambar bergerak.
- Memperbarui README Indonesia dan Inggris dengan petunjuk folder data asli, patch terjemahan, dan pemilihan bahasa.
- Menyediakan APK rilis dan debug universal, masing-masing berisi ARM64 dan ARMv7 untuk Android 5.0+. Pembaru di dalam aplikasi mengunduh paket rilis universal.

### English

- Marks D.C. II Dearest Marriage as fully playable following the user's confirmation of completed play.
- Fixes DC2DM Title and story-selection transitions without an extra black gap, preserves BGM, fades labels with the background, and clears controls when an opening begins or is canceled.
- Removes the app delay when entering DC2DM minigames and retains the original scripted transitions.
- Loads DC2DM read history before importing PC progress so startup cannot overwrite it with an empty history.
- Adds Pretendard JP Bold and its license to Android's font picker, and corrects its glyph size and spacing in DC2DM dialogue, speaker names, and choices.
- Corrects Pretendard letter widths in DC4/DC4PH COMU messages that use padding spaces while preserving text size and the two-line layout. Sakuramusubi layouts and other fonts remain unchanged.
- Fixes DC2PC CG order between thumbnail groups, tall-image crops and movement, and previews rendered from source images. Cached samples reduce rendering work during movement.
- Updates the Indonesian and English READMEs with original-data and translation-patch folder instructions and language selection.
- Provides universal release and debug APKs, each containing ARM64 and ARMv7 for Android 5.0+. The in-app updater downloads the universal release package.

Catatan rilis lengkap / Full release notes: [Bahasa Indonesia](docs/releases/v0.7.1/id.md) | [English](docs/releases/v0.7.1/en.md).

## 0.7.0 - 2026-11-08

### Bahasa Indonesia

- Menambahkan pembacaan dan penulisan slot PC DC2DM dalam pasangan `.dat` dan `.dat.arisa`, termasuk pemulihan dialog, pilihan, gambar, dan audio. Save portabel lama tetap dapat dimuat.
- Mengimpor progres DC2DM dari `system.dat` agar latar judul, segmen cerita, dan galeri mengikuti progres game serta bertahan setelah aplikasi dimulai ulang atau slot lama dimuat.
- Memperbaiki penomoran quicksave, autosave, save terakhir, dan slot biasa DC2DM. Autosave dibuat pada checkpoint skrip; replay galeri tidak menulis autosave.
- Menampilkan judul skenario pada baris Save/Load, termasuk 279 judul MAR/SIN/SUC dan judul executable terjemahan. Tanggal dibaca dari isi save PC.
- Memperbaiki pengumuman suara menu dan tiga gaya suara Otome, termasuk suara setelah Save/Load dikonfirmasi. CONFIG tidak lagi memutar seluruh suara tombol saat digambar ulang.
- Memperbaiki pratinjau CG dari gambar sumber, urutan varian dalam setiap kategori, pergantian dengan fade, serta halaman thumbnail saat kembali dari pratinjau.
- Memulihkan tampilan pilihan cerita dari aset PC, termasuk posisi, teks, latar redup, dan keadaan normal/hover/pressed. Replay suara hanya aktif untuk rekaman milik dialog saat ini; narasi dan dialog Yoshiyuki tanpa suara tidak memutar rekaman sebelumnya.
- Menambahkan minigame suit dan Reversi dari menu asli, dengan aturan menang/kalah/seri, tingkat kesulitan Reversi, giliran, reaksi Otome, serta jumlah kemenangan dan kekalahan dari skrip game.
- Memperbaiki kembali paksa ke judul dari minigame: sesi dibatalkan tanpa menyimpan hasilnya, skor sesi terdahulu tetap ada, dan menu Load dapat digunakan kembali.
- Menghapus konfirmasi Start jika pilihan cerita sudah terbuka: dua cerita setelah Graduation Days selesai, tiga setelah Married Life selesai. Konfirmasi tetap tersedia sebelum Graduation Days selesai.
- Menambahkan transisi lingkaran saat kembali ke judul dan memperbaiki dissolve, fade, serta mask pergantian adegan, termasuk transisi putih kelas, pause, penantian skrip, dan pembersihan saat kembali paksa ke judul.

### English

- Adds DC2DM PC slot reading and writing with paired `.dat` and `.dat.arisa` files, including dialogue, choices, artwork, and audio restoration. Existing portable saves remain loadable.
- Imports DC2DM progress from `system.dat` so title backgrounds, story segments, and galleries follow game progress and survive restarts or loading an older slot.
- Corrects DC2DM quicksave, autosave, latest-save, and regular-slot numbering. Script checkpoints create autosaves; gallery replay does not overwrite them.
- Shows scenario titles in Save/Load rows, including 279 MAR/SIN/SUC titles and titles from translated executables. Dates are read from the PC save contents.
- Corrects menu announcements and Otome's three voice styles, including accepted Save/Load voices. Redrawing CONFIG no longer plays every button's attached voice.
- Improves CG previews from the source images, variant order within each category, fade transitions, and the thumbnail page restored when leaving a preview.
- Restores story-choice presentation from PC assets, including placement, captions, dimmed backgrounds, and normal/hover/pressed states. Voice replay is available only for the current line's recording; unvoiced narration and Yoshiyuki lines do not replay a previous voice.
- Adds rock-paper-scissors and Reversi through the original menu, with win/loss/draw rules, Reversi difficulty levels, turns, Otome reactions, and script-driven win/loss totals.
- Fixes forced returns to Title from a minigame: the active session is discarded without saving its results, earlier completed-session totals remain, and Load becomes available again.
- Removes the Start confirmation once story selection is unlocked: two stories after Graduation Days, three after Married Life. Confirmation remains before Graduation Days is completed.
- Adds the circular return-to-Title transition and improves scene dissolves, fades, and masks, including the classroom's white transition, pause, script waits, and cleanup after a forced return to Title.

Perubahan perilaku game di atas khusus profil DC2DM. Dukungan tetap beta; sebagian efek native dan crossfade langsung dari Title ke pilihan cerita belum sesuai PC. / The game-specific behavior above applies only to DC2DM. Support remains beta; some native effects and the direct Title-to-selector crossfade still differ from PC.

Catatan rilis lengkap / Full release notes: [Bahasa Indonesia](docs/releases/v0.7.0/id.md) | [English](docs/releases/v0.7.0/en.md).

## 0.6.9 - 2026-11-06

### Bahasa Indonesia

- Memperbaiki gerakan, antrean animasi, waktu kemunculan/penghilangan, dan pemulihan sprite DC4/DC4PH melalui sistem bersama yang berlaku untuk karakter lain, termasuk Nino dan Sorane.
- Memperketat pembukaan menu D.C. pada kedua game: penanda D.C. harus disertai delapan ending heroine. Pemeriksaan juga berlaku pada profil lama, impor PC, pemuatan slot, dan konfirmasi masuk.
- Memulihkan portrait kotak dialog dari aset FACE asli, termasuk posisi, aksesori, pembersihan saat pergantian adegan, dan save baru.
- Memperbaiki galeri CG dengan gambar utuh, pratinjau sesuai resolusi layar, urutan gambar terbuka, mask transisi asli, dan kontrol kembali ke galeri.
- Menambahkan mode kursor Android per game dengan geser relatif, ketuk untuk klik, tahan lalu geser, serta sembunyi otomatis setelah empat detik.
- Mendeteksi folder dasar DC4/DC4PH yang tidak lengkap tanpa menolak overlay terjemahan parsial, dan menampilkan `??????` untuk judul musik terkunci.
- Memperluas regresi sprite, portrait, galeri, progres, dan kompatibilitas save. Seluruh perbaikan 0.6.8 tetap disertakan; dukungan DC2DM tetap beta.

### English

- Fixes DC4/DC4PH movement, animation queues, entrance/exit timing, and sprite restoration through the shared system used by other characters, including Nino and Sorane.
- Tightens D.C. menu requirements in both games: the D.C. marker must be accompanied by all eight heroine endings. Checks also cover older profiles, PC imports, slot loading, and entry confirmation.
- Restores textbox portraits from the original FACE assets, including positioning, accessories, scene-change cleanup, and new saves.
- Improves the CG gallery with whole-image fitting, previews sized for the display, unlocked image order, original transition masks, and controls to return to the gallery.
- Adds a per-game Android cursor mode with relative movement, tap to click, hold then drag, and four-second auto-hide.
- Detects incomplete DC4/DC4PH base folders while allowing partial translation overlays, and shows `??????` for locked music titles.
- Extends sprite, portrait, gallery, progression, and save compatibility regressions. All 0.6.8 fixes remain included; DC2DM support remains beta.

Catatan rilis lengkap / Full release notes: [Bahasa Indonesia](docs/releases/v0.6.9/id.md) | [English](docs/releases/v0.6.9/en.md).

## 0.6.8 - 2026-11-05

### Bahasa Indonesia

- Menambahkan toggle Layar penuh per game untuk menyembunyikan navigation bar Android, dengan Fit to Screen / Stretch, koordinat sentuhan, kontrol mengambang, dan video mengikuti area layar.
- Memperbaiki kotak HP dan riwayat COMU DC4/DC4PH yang tertinggal setelah background berganti. Gambar transisi keluar mempertahankan HP hingga adegan berikutnya terlihat; preload dan narasi biasa tidak menutup COMU lebih awal.
- Memulihkan transisi gear membesar dan mengecil sesuai skrip dan aset asli DC4/DC4PH, termasuk durasi, skip, penantian skrip, dan pemulihan save.
- Memperluas pengujian dengan 440 pemeriksaan layar pada Android 16, 20 pemeriksaan preferensi host, dan regresi COMU, efek, serta scene. Seluruh perbaikan 0.6.7 tetap disertakan.

### English

- Adds a per-game Full screen toggle to hide Android navigation, with Fit to Screen / Stretch, touch coordinates, floating controls, and video following the display area.
- Fixes the DC4/DC4PH phone frame and COMU history remaining after background changes. The outgoing transition image retains the phone until the next scene appears; preloading and ordinary narration do not dismiss COMU early.
- Restores expanding and shrinking gear transitions from DC4/DC4PH scripts and original assets, including timing, skipping, script waits, and save restoration.
- Extends testing with 440 screen checks on Android 16, 20 host preference checks, and COMU, effect, and scene regressions. All 0.6.7 fixes remain included.

Catatan rilis lengkap / Full release notes: [Bahasa Indonesia](docs/releases/v0.6.8/id.md) | [English](docs/releases/v0.6.8/en.md).

## 0.6.7 - 2026-11-05

### Bahasa Indonesia

- Memperbaiki COMU DC4/DC4PH: spasi manual patch dipertahankan, format Sakuramusubi dan nama pengirim Latin dikenali, serta font proporsional memakai teks lebih besar dan maksimal tiga baris.
- Menyediakan FXAA Android 5 sampai 12 melalui OpenGL ES 2.0, dengan Bilinear sebagai cadangan; Android 13+ tetap memakai RuntimeShader.
- Menambahkan Fit to Screen / Stretch per game dan ukuran dialog DC4/DC4PH 18 sampai 22 untuk MS Gothic, font sistem, dan font kustom.
- Memulihkan sakura dan cahaya melayang sesuai skrip/aset asli, menambahkan Visual effect On/Off, serta mempertahankan keadaan efek dalam save yang didukung.
- Memperbaiki referensi replay suara pada narasi/dialog tanpa suara dan prioritas sprite, termasuk Gen di belakang Mitsumi.
- Menambah pemeriksaan progres ending dan kompatibilitas save. Syarat Sorane Ending 2 dan menu D.C. tetap mengikuti progres asli; data tamat tidak direset otomatis.

### English

- Fixes DC4/DC4PH COMU: preserves manual patch spacing, recognizes Sakuramusubi formatting and romanized senders, and uses larger proportional-font text with up to three lines.
- Adds FXAA on Android 5 through 12 using OpenGL ES 2.0 with Bilinear fallback; Android 13+ retains RuntimeShader.
- Adds per-game Fit to Screen / Stretch and DC4/DC4PH dialogue sizes from 18 to 22 for MS Gothic, system fonts, and custom fonts.
- Restores script-driven sakura and floating lights using original assets, adds Visual effect On/Off, and retains supported effect state in saves.
- Fixes voice replay references on narration/unvoiced dialogue and sprite priority, including Gen behind Mitsumi.
- Extends ending progression and save compatibility checks. Sorane Ending 2 and D.C. menu requirements retain original progression; completion data is not automatically reset.

Catatan rilis lengkap / Full release notes: [Bahasa Indonesia](docs/releases/v0.6.7/id.md) | [English](docs/releases/v0.6.7/en.md).

## 0.6.6 - 2026-11-03

- Memperbesar ukuran bawaan dialog Latin DC4/DC4PH dari 20 menjadi 22 piksel dan nama karakter dari 18 menjadi 22 piksel pada kanvas game. Jendela dialog Android memakai MS Gothic agar bentuk dan jarak huruf lebih mendekati versi PC.
- Memisahkan font jendela dialog dari font menu. Pemenggalan baris, tampilan teks bertahap, dan pemulihan teks dari save tetap menggunakan ukuran dan jarak huruf yang sesuai.
- Mengurangi opasitas penanda biru pembuka kontrol menjadi 40% saat tidak digunakan. Penanda kembali penuh saat disentuh atau mendapat fokus keyboard, dengan area sentuh dan gerakan navigasi yang sama.

Perbaikan progres rute dan peta dari 0.6.5 tetap tersedia. Dukungan DC2DM tetap beta.

Catatan rilis lengkap: [Bahasa Indonesia](docs/releases/v0.6.6/id.md) | [English](docs/releases/v0.6.6/en.md).

## 0.6.5 - 2026-11-02

- Memperbaiki profil baru DC4/DC4PH yang sebelumnya dianggap sudah menamatkan rute. Pembukaan rute Arisu/Arisa, pilihan tambahan Sorane, dan menu D.C. kini mengikuti syarat skrip asli.
- Menyembunyikan karakter, penanda lokasi, dan pilihan tambahan pada empat peta sampai syaratnya terpenuhi. Menu D.C. yang terkunci juga menolak aktivasi langsung.
- Mempertahankan progres tamat setelah memuat save lama, mengulang dari backlog, atau mereset konfigurasi. Skor pilihan peta tetap mengikuti save yang dimuat.
- Mempertahankan progres impor PC saat profil Android yang lebih lama dimuat. Profil 100% tetap terbuka seluruhnya.

Flag profil lama yang telanjur terbuka akibat bug tidak direset otomatis karena tidak dapat dibedakan dengan progres tamat asli. Perbaikan ini khusus DC4/DC4PH; perbaikan sebelumnya tetap tersedia.

Catatan rilis lengkap: [Bahasa Indonesia](docs/releases/v0.6.5/id.md) | [English](docs/releases/v0.6.5/en.md).

## 0.6.4 - 2026-11-02

- Memperbaiki pemilihan kelompok rute DC4/DC4PH berdasarkan skor pilihan peta, termasuk aturan skor seri dan pemulihan dari save sebelum percabangan.
- Memulihkan kelopak sakura dan transisi dari aset asli, termasuk bagian putih, mask, durasi skrip, serta penyimpanan keadaan efek pada save baru.
- Memperbaiki dua zoom Nino dan kemunculan sprite jam tangan DC4/DC4PH tanpa bergantung pada teks terjemahan. Delapan frame kontrol zoom lain tetap identik dalam pengujian.
- Menambahkan unduhan pembaruan di dalam aplikasi dengan progress bar, pemeriksaan APK, dan pemasangan melalui konfirmasi Android. APK sementara dibersihkan; sesi siap pasang dapat dilanjutkan setelah proses aplikasi berhenti.
- Mempertahankan perbaikan DC2DM, konfirmasi, penghalusan gambar, dan navigasi dari 0.6.3.

Untuk rute yang telanjur salah, muat save sebelum percabangan kelompok rute. Izin instal aplikasi tidak dikenal dan konfirmasi pemasangan tetap dikelola Android.

Catatan rilis lengkap: [Bahasa Indonesia](docs/releases/v0.6.4/id.md) | [English](docs/releases/v0.6.4/en.md).

## 0.6.3 - 2026-11-02

Versi 0.6.3 membawa perbaikan D.C. II Dearest Marriage, konfirmasi D.C.4 dan Plus Harmony, penghalusan gambar, serta kontrol game yang bisa disembunyikan dan dipindahkan.

### D.C. II Dearest Marriage

- Popup konfirmasi memakai tulisan dari gambar asli game, sehingga bentuk dan warna caption mengikuti aset PC, termasuk saat bahasa aplikasi diganti.
- Pratinjau teks CONFIG memakai ukuran dan jarak teks yang sesuai, tampil bertahap mengikuti pengaturan kecepatan teks, dan menampilkan spasi patch terjemahan dengan benar tanpa underscore pengganti spasi. Arah pengaturan transparansi pratinjau dan jendela dialog juga diperbaiki.
- Perbaikan ukuran glyph, jarak huruf dialog, penempatan nama pembicara, serta posisi dan reset gambar tanggal.
- Backlog mengikuti empat baris, warna, area tombol, dan atlas portrait asli game. Facelog Yuto kini memakai portrait yang sesuai; lingkaran merah muda kosong adalah Yoshiyuki.
- Portrait pada jendela dialog dimuat dari arsip FACE yang benar, termasuk Yuto dan ekspresi Maya berkacamata. Posisi, pemotongan gambar, pembersihan portrait, serta pemulihannya pada save baru diperbaiki.
- Perintah preload suara tidak lagi memutar suara lebih awal. Dialog tanpa suara juga tidak mewarisi rekaman suara baris sebelumnya untuk diputar ulang dari backlog.
- Back / Sidemenu tersedia saat cerita normal. Pembatasan sidemenu dan Save/Load pada Scene Replay tetap berlaku.

Perbaikan kompatibilitas di atas khusus untuk profil DC2DM. Status dukungannya tetap beta.

### Konfirmasi D.C.4 dan D.C.4 Plus Harmony

- Pengaturan Confirmations On/Off di CONFIG kini digunakan oleh dialog terkait, termasuk Save/Load, quick save/load, kembali ke judul, replay, dan keluar.
- Pilihan untuk tidak menanyakan lagi tersimpan langsung. Mengaktifkan kembali konfirmasi dari CONFIG membuat dialog muncul lagi; All On, All Off, dan reset tetap mengikuti pengaturan asli game.

### Kontrol mengambang dan auto-hide

1. Titik tiga dan Back / Sidemenu mulai di pojok kiri atas saat game dibuka, mengikuti batas aman layar dan kamera/cutout. Posisi lama yang terlalu ke tengah tidak dipulihkan lagi.
2. Opsi **Sembunyikan otomatis tombol game** menyembunyikan kontrol setelah empat detik. Geser titik tiga atau Back / Sidemenu ke kiri untuk menyembunyikannya secara manual.
3. Penanda di tepi kiri saat kontrol tersembunyi bisa ditarik ke atas atau bawah, misalnya untuk menjauhkannya dari tombol Game Booster. Posisi penanda tersimpan dan menyesuaikan tinggi layar.
4. Ketuk atau geser penanda ke kanan untuk memunculkan kontrol kembali. Tarikan vertikal hanya memindahkan penanda, tanpa membuka kontrol atau meneruskan sentuhan ke game.
5. Pada DC4/DC4PH, titik tiga ikut bersembunyi dan muncul kembali. Pada DC2 Plus Communication/DC2 Dearest Marriage, titik tiga dan Back / Sidemenu bersembunyi dan muncul bersama. Tombol yang terlihat masih bisa dipindahkan selama sesi bermain.

### Penghalusan gambar dan FPS Meter

- Pengaturan penghalusan gambar berlaku untuk semua profil game: **Off**, **Bilinear** sebagai bawaan, dan **FXAA** pada Android 13 atau lebih baru. Pilihan tersimpan dan dapat diubah saat bermain.
- Filter diterapkan ke hasil render game, termasuk backlog, popup, menu, dan cerita. FXAA kembali ke Bilinear jika dukungan GPU yang dibutuhkan tidak tersedia. Video MediaPlayer dan kontrol antarmuka Android memakai jalur render masing-masing.
- FXAA menghaluskan sebagian tepi gambar; filter ini tidak mengubah file tekstur, menambah detail, atau menjamin hasil yang sama pada setiap gambar. Teks tertentu dapat terlihat lebih lembut. Dampak FPS dan baterai belum diukur.
- Duplikasi FPS Meter di pengaturan dihapus sehingga hanya satu entri yang tampil.

### Batasan

- DC2DM tetap beta. Pengujian mencakup adegan dan kasus yang tercatat, bukan seluruh rute, perangkat, atau patch terjemahan. Raster font Android masih dapat berbeda dari PC.
- Save lama yang belum menyimpan portrait tidak dapat memulihkan gambar yang tidak tercatat; masuk kembali ke adegan untuk memuatnya. Save baru menyimpan portrait tersebut.
- Impor save native PC DC2DM belum didukung; gunakan format portable Arisa32. Backend video desktop masih MPEG-1, sedangkan patch berisi MP4/H.264 memerlukan FFmpeg Android.
- Pemindahan penanda dilakukan manual; Arisa32 tidak mengatur posisi overlay Game Booster.

Catatan rilis lengkap: [Bahasa Indonesia](docs/releases/v0.6.3/id.md) | [English](docs/releases/v0.6.3/en.md).

## 0.6.2 - 2026-10-30

### D.C. II Dearest Marriage: compatibility beta

Dukungan D.C. II Dearest Marriage (DC2DM) masih dalam tahap penambahan kompatibilitas dan beta test. Menurut pengujian pengguna, game sudah playable penuh, tetapi dukungannya belum sepenuhnya stabil.

- Arisa32 kini mengenali profil dan skrip DC2DM, dengan dukungan menu asli, dialog, pilihan, backlog, serta Save/Load portable Arisa32.
- Perbaikan posisi sprite, pergantian pose, urutan layer, dan trigger muncul/hilang. Aksesori seperti topi mengikuti posisi dan zoom karakter; penghapusan karakter ikut membersihkan aksesori.
- Scenario Mode / Scene Replay memblokir sidemenu, Save/Load, dan Quick Save/Load, termasuk pintasan dan dialog konfirmasi. Tombol QS/QL memakai tampilan nonaktif; cerita normal tetap dapat mengakses fitur tersebut.
- Opening memprioritaskan `.mpg` di folder MOVIE, dengan `.mp5` sebagai fallback. Backend FFmpeg Android mengenali isi file, termasuk patch `.mpg` yang sebenarnya berisi MP4/H.264 dan AAC.
- Ending native DC2DM menampilkan credits dan montase dari aset PCK, termasuk alur selesai normal dan replay. Sidemenu tidak dapat dibuka selama ending.

### Bug DC2DM yang masih diketahui

- Ukuran font pada menu masih terlalu besar atau tampak ter-zoom.
- Warna teks pada popup notifikasi masih belum sesuai.
- Suara karakter sering berulang.
- Masih ada bug UI dan kompatibilitas lain selama beta test. Status playable penuh tidak berarti seluruh bug telah selesai diperbaiki.

### D.C.4, Plus Harmony, dan pemutaran video

- Patch Inggris Sakuramusubi untuk D.C.4 Plus Harmony tetap memakai CP932. Arisa32 kini menangani penanda spasi khususnya agar tidak tampil sebagai kotak dan agar tanda kutip pembuka Jepang tetap bersama awal kalimat. Tidak perlu memilih encoding baru.
- Ending setelah segmen D.C. pada D.C.4 Plus Harmony kini menerima halaman credits `GRP/ED/ED.PCK` setinggi 721 piksel, lalu melanjutkan scrolling dan kembali ke menu utama.
- Perbaikan penyelesaian video Android agar decoder memproses frame dan audio yang masih tersisa sebelum melaporkan selesai, termasuk setelah pause mendekati akhir.
- `KotoRI_uta02.mpg` dan `dc4_mv001.mpg` dari D.C.4 / Plus Harmony telah diputar sampai selesai dengan audio pada pengujian Android.

### Validasi dan batasan

- Pemeriksaan ulang untuk 0.6.2: 22/22 suite CTest desktop, 317 pemeriksaan profil game Android, dan 253 pemeriksaan ekspor save lulus.
- Library APK release 0.6.2 juga lulus sembilan kasus replay, pemeriksaan spasi CP932, serta probe video dan audio di Android. Kedua APK lulus pemeriksaan versi, arsitektur, dan tanda tangan. Lihat [verifikasi rilis 0.6.2](docs/release-qa-0.6.2.md).
- Pengujian sprite, credits, ending, dan kompatibilitas sebelumnya tercatat di [laporan kompatibilitas](docs/dc2dm-dc4-compatibility-validation.md), beserta batas pengujiannya.
- Probe Android tersebut tidak mencakup seluruh siklus Activity atau seluruh rute permainan. Impor save native PC DC2DM belum didukung; Save/Load memakai format portable Arisa32. Pemetaan seluruh portrait backlog belum terverifikasi.
- Backend video desktop masih mendukung MPEG-1. Patch DC2DM berisi MP4/H.264 memerlukan backend FFmpeg Android.
- APK mendukung Android 5.0+ dengan `arm64-v8a` dan `armeabi-v7a`. File game dan patch terjemahan disediakan terpisah.

### Unduhan

- `Arisa32-v0.6.2.apk`: paket release untuk penggunaan biasa.
- `Arisa32-v0.6.2-debug.apk`: paket debug untuk pengujian dan diagnosis.
- `SHA256SUMS.txt`: checksum kedua APK.

## 0.6.1 — 2026-10-28

### Fitur baru dan peningkatan UI

- **Pemeriksaan pembaruan otomatis (Auto Check Update)**:
  - Arisa32 kini secara otomatis memeriksa ketersediaan rilis terbaru dari repositori GitHub saat aplikasi diluncurkan (apabila opsi aktif).
  - Notifikasi rilis baru disajikan melalui status bar Android (system notification), notifikasi toast, dan dialog interaktif lengkap dengan ringkasan catatan rilis (changelog) serta tombol langsung untuk mengunduh APK rilis terbaru.
  - Opsi pengaturan On / Off tersedia pada menu Pengaturan (Settings), lengkap dengan tombol untuk memeriksa pembaruan secara manual sewaktu-waktu.
- **FPS Meter dinamis di pojok frame layar**:
  - Penambahan penghitung frame rate real-time yang diperbarui setiap 500 ms dengan pembacaan delta render yang akurat dan stabil.
  - Posisi FPS meter mengikuti batas kotak frame aktif visual novel secara dinamis:
    - Pada game berasio 4:3 seperti D.C. II P.C. (`dc2pc`), indikator menempel tepat di pojok kanan atas bidang permainan ($X = 1120$), tidak lagi keluar ke area pilar hitam.
    - Pada game berasio 16:9 seperti D.C.4 dan D.C.4 Plus Harmony (`dc4` / `dc4ph`), indikator menempel di pojok kanan atas layar penuh ($X = 1280$).
    - Otomatis beradaptasi secara mulus saat pemutaran video / movie cutscene dengan rasio khusus dan saat perubahan mode windowed/fullscreen.
  - Tombol sakelar On / Off tersedia di menu Pengaturan aplikasi dan menu gelembung (in-game Extra menu).

### Backend Video FFmpeg & Optimasi Ukuran File APK

- **Migrasi backend pemutaran video dari LibVLC ke FFmpeg**:
  - Menggantikan ketergantungan LibVLC dengan build FFmpeg kustom yang ramping, dikonfigurasi khusus hanya untuk menyertakan komponen, demuxer, dan codec video/audio yang benar-benar dibutuhkan oleh engine visual novel (MPEG-1/2, H.264, WMV, AAC, MP3, Vorbis, WMA).
  - Mengurangi ukuran file APK (filesize) secara signifikan karena membuang modul-modul eksternal yang tidak diperlukan.
  - Integrasi rendering langsung ke pipeline grafis native Arisa32 dengan sinkronisasi frame audio-video yang presisi serta pemakaian memori yang lebih efisien.

### Pembatasan Save / Load pada Scene Replay & Scenario Mode (Akurasi Native PC)

- **Penonaktifan Save, Load, QuickSave, dan QuickLoad saat Replay/Scenario Mode**:
  - Mengikuti perilaku asli engine Circus di versi PC (native Windows), fitur persistence (Save, Load, QuickSave, QuickLoad) kini otomatis dinonaktifkan (`disabled`) saat user berada dalam mode Scene Replay atau Scenario Replay.
  - Tombol QuickSave/QuickLoad dan tombol aksi terkait di taskbar/sidebar disembunyikan atau dinonaktifkan agar tidak dapat dieksekusi, mencegah rusaknya save data atau state flag cerita saat memutar ulang adegan/scene.
  - Menolak operasi `save_state` dan `load_state` ketika flag replay terdeteksi aktif, menjaga integritas alur permainan persis seperti game aslinya di PC.

### Penyempurnaan Engine & Stabilitas

- Pemeliharaan stabilitas rendering kamera, Event CG, background, dan penempatan sprite karakter pada seluruh profile game yang didukung.
- Seluruh 18 suite unit test desktop (`ctest`) lulus 100%.

### Unduhan

- `Arisa32-v0.6.1.apk`: paket instalasi release untuk penggunaan biasa.
- `Arisa32-v0.6.1-debug.apk`: paket debug untuk pengujian dan diagnosis.
- `SHA256SUMS.txt`: checksum kedua APK.

## 0.6.0 — 2026-10-26

### Dukungan D.C. II P.C. (Plus Communication)

- **D.C. II P.C. \~Da Capo II Plus Communication\~ resmi didukung.** Dukungan mencakup skrip dan teks, dialog/pilihan, gambar karakter dan ekspresi, musik/suara, title screen, sidebar, Save/Load, backlog, config, dan menu Extra/replay.
- Perbaikan navigasi menu Extra, scrolling replay, pemulihan snapshot lama, dan tombol Back/sidebar Android.
- Progres serta flag rute yang tersimpan dipulihkan tanpa mengubah flag nol menjadi unlock.

### Save dan pemulihan

- DC2PC, D.C.4, dan D.C.4 Plus Harmony menyimpan slot dalam format PC `.dat`, dengan pendamping `.dat.arisa` untuk keadaan tambahan Arisa32.
- Penomoran save mengikuti format setiap game. DC2PC memakai penomoran halaman asli dan mempertahankan `DC2PC01.dat` sebagai salinan Latest, terpisah dari slot reguler.
- Folder SaveData yang sudah tersedia digunakan kembali; save `.dc4sav` lama tetap menjadi fallback dan dimigrasikan tanpa menimpa slot yang sudah ada.
- Judul skenario dan thumbnail ditampilkan pada slot. Tabel judul bawaan mempercepat pembukaan menu Load pertama.
- Perbaikan posisi, skala, pivot, cropping, dan kamera karakter saat memuat save native D.C.4/Plus Harmony.
- Perbaikan suara pengumuman Save/Load yang sebelumnya dapat dimulai dua kali, serta waktu transisi saat aplikasi dijeda/dilanjutkan.

### Ekspor simpanan

- Popup ekspor menyediakan dua pilihan: **Dengan .dat.arisa** untuk backup lengkap Arisa32 dan **Tanpa .dat.arisa** untuk arsip yang lebih kecil.
- Tanpa pendamping, save `.dat` pada game yang didukung tetap bisa di-Load. Posisi audio dan sebagian keadaan tambahan Arisa32 tidak dipulihkan; musik dapat mulai ulang. Game PC mengabaikan `.dat.arisa`.
- Kedua pilihan tetap menyertakan simpanan lain, preview, pengaturan, unlock, dan riwayat baca jika tersedia.
- Popup proses menampilkan mode ekspor, nama berkas, persentase/jumlah berkas, dan konfirmasi selesai. Nama ZIP membedakan mode `with_arisa` dan `without_arisa`.

### Tampilan aplikasi

- Ikon default aplikasi memakai artwork karakter baru, dengan ikon adaptive dan ukuran untuk berbagai kepadatan layar Android.
- Ikon di kiri judul Arisa32 pada Game Library memakai ikon yang sama, dengan ukuran dan posisi sejajar dengan judul.

### Validasi dan catatan

- Validasi: **15/15 tes core C++, 288 pemeriksaan profil Android, dan 217 pemeriksaan ekspor ZIP lulus**. APK debug dan release berhasil dibangun. Sampel save native DC2PC/D.C.4/Plus Harmony juga telah dimuat dan dilanjutkan pada pengujian perangkat/PC.
- Beberapa keadaan animasi/renderer dan riwayat native masih memiliki batasan; hasil sampel tidak menjamin semua checkpoint. Pemulihan film setelah proses aplikasi berakhir masih belum didukung.
- APK mendukung Android 5.0+ (`arm64-v8a` dan `armeabi-v7a`). File game dan paket terjemahan disediakan terpisah.

### Unduhan

- `Arisa32-v0.6.0.apk`: paket instalasi release untuk penggunaan biasa.
- `Arisa32-v0.6.0-debug.apk`: paket debug untuk pengujian dan diagnosis.
- `SHA256SUMS.txt`: checksum kedua APK.
