# Regresi instrumentasi HP, 2 Januari 2027

## Hasil

Keenam suite HP yang sebelumnya gagal sudah lulus pada pasangan APK QA terakhir. Empat suite regresi tambahan juga lulus. Seluruh suite mengembalikan `INSTRUMENTATION_CODE: -1`.

| Suite | Pemeriksaan lulus | Durasi detik | Kode instrumentasi |
| --- | ---: | ---: | ---: |
| Display settings | 1.012 | 149,79 | -1 |
| Gallery preview | 982 | 103,94 | -1 |
| Floating navigation | 2.423 | 158,12 | -1 |
| Screen mode | 440 | 31,34 | -1 |
| Cursor mode | 213 | 80,69 | -1 |
| Sidebar navigation | 95 | 29,05 | -1 |
| Cloud Save dan penghapusan folder game | 143 | 52,08 | -1 |
| Save import SAF | 167 | 6,31 | -1 |
| Game data | 64 | 5,35 | -1 |
| Update dialog | 164 | 22,38 | -1 |

Angka pemeriksaan merupakan hasil putaran terakhir. Sebagian penghitung bertambah saat menunggu kondisi UI, sehingga angkanya dapat berbeda antarputaran. Runner menerima hasil lulus bila proses berhasil, stream menyatakan `checks passed`, tidak mengandung `FAILED`, dan kode instrumentasi bernilai `-1`.

## Baseline dan batas pekerjaan

- Repositori Android berada di `E:/Games/Adv32roid`, branch `test/hp-instrumentation-regression`, HEAD `0a4c674cb40035935b3fd5dd58ad3ae24d300385`.
- Bridge berada di `E:/Games/Adv32roid-Bridge`, HEAD `a91311d37643a824c66d948f1cfb81e310e6d9a3`. Tidak ada perubahan Bridge.
- Pada akhir pengujian HP, perubahan masih lokal. Pengujian tersebut tidak melakukan commit, push, merge, tag, atau rilis.
- Konfigurasi produksi tetap `org.dc4engine`, versi `0.9.0` / `38`. Gradle, ProGuard, antarmuka JNI, inti C++, format save, dan workflow CI tidak diubah.
- Tidak ada aset game yang ditambahkan. Fixture pengujian berada di penyimpanan aplikasi QA.

## Akar kegagalan dan koreksi

| Area | Temuan | Koreksi |
| --- | --- | --- |
| Pengaturan tampilan | Tes masih mengharapkan efek visual boolean dan indeks daftar lama. Profil DC2DM juga diasumsikan tidak memiliki kontrol font/efek. | Tes mengikuti empat level aktual `3, 2, 1, 0`, default Normal `2`, ringkasan, persistensi, Cancel, Back, dan satu perintah pembaruan native per pilihan. Kontrol DC2DM diverifikasi terhadap kode aktual. |
| Baris pengaturan | Posisi baris berubah ketika opsi pengaturan bertambah. | `QaSettingsRows` mencari judul localized yang cocok tepat atau diikuti pemisah ringkasan. Baris hilang atau ganda menghasilkan kegagalan beserta daftar aktual. Dipakai oleh tes display, screen, dan cursor. |
| Identitas fixture | Nama tampilan tanpa berkas game asli dapat menghasilkan deteksi profil yang ambigu. | Fixture UI memasang objek profil yang dimaksud secara eksplisit. Ini membatasi tes pada perilaku UI profil tersebut. |
| Navigasi mengambang | Ekspektasi tombol belum mencakup seluruh profil dan tes membaca posisi sebelum layout selesai. | Matriks tombol mencakup 19 profil. Tes menunggu dua frame animasi, layout siap, ukuran kontrol, dan fokus jendela. Cakupan gesture, timer, resize, dan keyboard dipertahankan. |
| Sidebar | Tes menggeser posisi langsung lalu mengharapkan clamp mempertahankannya, padahal perilaku aktual mengikuti drag. Kesiapan jendela juga belum ditunggu. | Tes mengirim drag nyata dan menunggu fokus serta `ioBusy == false`. Drag kembali dibagi menjadi langkah maksimal 24 dp agar tidak memicu gesture sembunyikan ke kiri. |
| Galeri | Tes merefleksikan field `galleryFrame` yang sudah dihapus. Pemeriksaan HD setelah restart renderer juga berlangsung sebelum transisi CG selesai. | Tes membaca surface menggunakan PixelCopy, memeriksa detail native 1920 x 1080, membandingkan tampilan HD dengan referensi 720p, dan menunggu akhir transisi setelah restart. Pemeriksaan pelepasan thread/surface dipertahankan. |
| Startup QA | Library kosong dapat memicu penemuan game dari penyimpanan bersama. | Runner membuat satu entri fixture privat sebelum startup, lalu menghapusnya dari library setelah Activity siap. Opsi lanjutkan sesi dinonaktifkan untuk suite terkait. |
| Log diagnostik | Paket QA menggunakan nama log Downloads yang sama dengan produksi. | Satu perubahan kode aplikasi membatasi log Downloads bersama untuk paket `org.dc4engine`. Paket QA memakai external app files dengan fallback internal app files. |

`DiagTrailLogTest` menambahkan dua tes kebijakan lokasi log. Runner instrumentasi juga membuka sesi log dan memastikan berkasnya berada di direktori milik aplikasi QA. Perilaku lokasi log produksi dipertahankan.

Tes galeri memverifikasi dua dialek D.C.4/Plus Harmony, tiga bahasa, varian CG, CG terkunci, perpindahan CG, tombol Back, keyboard, auto-hide, penghentian/restart renderer, dan pelepasan surface. Penantian transisi diperbaiki tanpa mengubah renderer atau melonggarkan pemeriksaan detail satu piksel.

## Bukti render terpilih

Pada kedua dialek, sebelum dan sesudah restart renderer, capture surface memberikan hasil berikut. Nilai error adalah rata-rata selisih kuadrat kanal RGB pada area detail fixture.

| Kasus | Surface | Referensi HD | Error HD | Error referensi 720p |
| --- | --- | --- | ---: | ---: |
| Inggris, fit | 2196 x 1080 | 1920 x 1080 | 0,00 | 23663,14 |
| Indonesia, sempit | 1045 x 1080 | 1056 x 594 | 88,04 | 8980,11 |
| Jepang, stretch | 2408 x 1080 | 2416 x 1359 | 1376,49 | 9586,71 |

Pemeriksaan pembeda HD dengan 720p dijalankan saat viewport melebihi 1280 x 720. Kasus sempit tetap memeriksa hasil native dan sudut CG pada surface.

## Build dan unit test

Build memakai JDK Android Studio `21.0.8`, dengan source/target Java `17`. Init script sementara mengganti application ID menjadi `org.dc4engine.updateqa`, label menjadi `Arisa32 QA`, serta mengarahkan build dan staging native ke Temp. Konfigurasi repositori tidak diubah.

Perintah build yang dijalankan dari direktori `android` menggunakan init script tersebut.

```powershell
./gradlew.bat --no-daemon `
  --project-cache-dir "$env:TEMP/arisa32-prd-regression-fyuog7xk/project-cache" `
  -I "$env:TEMP/arisa32-hp-suites-f7667e38aa/qa.init.gradle" `
  testDebugUnitTest assembleDebug assembleDebugAndroidTest
```

Build berhasil dalam 2 menit 20 detik. APK aplikasi dan APK instrumentasi memakai R8. Build native mencakup ARM64 dan ARMv7. Init script dan log lengkap merupakan berkas sementara tugas.

Hasil XML JUnit berisi 16 suite dan 134 tes, dengan **131 lulus, 3 dilewati, 0 gagal, dan 0 error**. Ketiga tes `RemoteSaveArchiveTest` berikut dilewati karena environment sampel tidak disediakan.

| Tes | Environment sampel |
| --- | --- |
| `originalPcArchiveWithoutManifestWorksLocallyAndRemotely` | `ARISA_PC_SAVE_ARCHIVE` |
| `originalRemoteBackupUsesActualPayloadCount` | `ARISA_REMOTE_SAVE_SAMPLE` |
| `originalNativeSystemSamplesCanBeImportedWithoutSlots` | `ARISA_NATIVE_SYSTEM_SAMPLES` |

Seluruh 12 shared library dalam APK, masing-masing enam per ABI termasuk FFmpeg, lolos pemeriksaan alignment ELF. Sebanyak 44 segmen `PT_LOAD` memiliki alignment minimal 16384 dan offset/alamat virtual kongruen modulo 16384. `zipalign -c -P 16 -v 4` juga berhasil.

## Identitas APK dan pelaksanaan HP

HP pengujian adalah vivo I2219, Android API 36, ARM64, page size 4096. Hanya paket `org.dc4engine.updateqa` dan `org.dc4engine.updateqa.test` yang dipasang, dibersihkan datanya, dan dijalankan untuk tugas ini.

| Artefak | Ukuran byte | SHA-256 |
| --- | ---: | --- |
| APK aplikasi QA | 19606047 | `164fca40a6065ea3ae5b7a7efbb0083ddc15053282e5a4bc269d0a5ed6a67e75` |
| APK instrumentasi QA | 532336 | `b573dfe621f3c891ec524e013ec6cc8a549f0f0e8239a98209846ca7080172f7` |

Hash APK yang terpasang di HP cocok dengan kedua artefak tersebut. Sepuluh suite terakhir dijalankan berurutan pada pasangan APK yang sama.

```text
org.dc4engine.updateqa.test/org.dc4engine.UpdateDialogChecks
am instrument -w -r -e notesTag v0.9.0 -e <suite>Only true <runner>
```

Untuk suite update, argumen `<suite>Only` tidak dipakai. Sebelum setiap suite, runner menghapus data paket QA saja dan memberi app-op penyimpanan untuk QA.

Sepuluh log diagnostik putaran terakhir tidak memuat penanda `Checks failed`, fatal exception, fatal signal, atau ANR yang dicari. Build HP ini tidak memakai sanitizer.

## Perlindungan data dan pemulihan HP

- APK utama tidak dipasang ulang, tidak di-uninstall, tidak di-clear, dan tidak dijalankan sebagai target instrumentasi pada tugas perbaikan ini.
- SHA-256 APK utama tetap `a7cd91b330e2a0721e1a8a269626c85f3b15cc055a1fce262bf7ddacc80dbc3e`.
- SHA-256 `/sdcard/Download/arisa32_diag_trail.log` tetap `ab5f0fb442fbe03e21eb80dc8570eecec8aa83fbc35bdb71b44573272d241b5b` terhadap baseline awal tugas perbaikan.
- Save privat aplikasi utama tidak dibaca atau di-hash. Isolasi package dan fixture menjadi batas perlindungan pengujian.
- Waktu mati layar sempat dinaikkan menjadi 1800000 ms selama tes, lalu sudah dikembalikan dan diverifikasi menjadi 30000 ms.
- Kedua paket QA sudah di-uninstall setelah hasil diambil. Paket utama `org.dc4engine` dan paket tes lama `org.dc4engine.test` tetap terpasang.
- Pemeriksaan hash seluruh berkas lokal mencakup berkas tracked, untracked, dan ignored di kedua repositori dengan pengecualian metadata `.git`. Perubahan yang diizinkan hanya delapan source yang diedit, dua source tes baru, dan laporan ini. Tidak ditemukan berkas hilang atau perubahan lain.
  - Android diperiksa dari baseline 56323 berkas menjadi 56326 berkas. Selisihnya adalah dua source tes baru dan laporan ini.
  - Bridge tetap 73 berkas, seluruh hash cocok dengan baseline.

**Efek samping audit sebelumnya tetap dicatat.** Audit HP sebelum tugas perbaikan ini sempat menimpa log Downloads lama. Salinan awalnya tidak tersedia sehingga log tersebut tidak dapat dipulihkan. Perbaikan lokasi log QA mencegah kejadian yang sama pada putaran pengujian ini.

## Keterbatasan

- Cloud Save memakai backend simulasi/in-memory. Login, transfer, konflik, dan pemulihan Google Drive nyata belum diuji.
- Tiga tes dengan sampel save PC asli masih dilewati. Hasil fixture tidak membuktikan seluruh save PC pengguna telah diuji.
- Runtime ARMv7 dan runtime perangkat dengan page size 16 KB belum diuji. Hasil yang tersedia mencakup build kedua ABI serta pemeriksaan alignment, dengan runtime HP ARM64 4 KB.
- Fixture profil eksplisit menguji UI profil yang dipilih. Deteksi identitas dari folder game asli tidak diuji oleh fixture tersebut.
- Rangkaian pengujian HP ini belum mencakup Linux, ASan/UBSan, GitHub Actions, atau CTest. Hasil CI untuk PR berikutnya dicatat pada halaman PR.
- Peringatan Gradle tentang deprecated API/fitur tetap ada. Build berhasil.

## Berkas sementara

Direktori tugas berada di `%TEMP%/arisa32-hp-suites-f7667e38aa`. Kesimpulan dan bukti terpilih disimpan dalam laporan ini sebelum pembersihan.

Penghapusan direktori tugas ditolak oleh kebijakan otomatis dengan pesan `blocked by policy`. Perintah tidak dijalankan dan tidak dicoba ulang. Sebanyak 102 berkas dengan ukuran sekitar 9,95 MB masih tersimpan di lokasi berikut.

`C:/Users/adamb/AppData/Local/Temp/arisa32-hp-suites-f7667e38aa`

Dua direktori lama berikut pernah ditolak penghapusannya oleh kebijakan. Penghapusan keduanya tidak dicoba ulang.

- `C:/Users/adamb/AppData/Local/Temp/arisa32-prd-regression-fyuog7xk`
- `C:/Users/adamb/AppData/Local/Temp/arisa32-development-ci-6549497b4501`

## Pemeriksaan antislop

- PASS untuk komentar yang disentuh. Komentar menjelaskan isolasi storage atau pembatasan gesture, tanpa narasi perubahan dan pemisah dekoratif.
- PASS untuk klaim verifikasi. Tabel hasil berasal dari stream instrumentasi, XML JUnit, pemeriksaan artefak, dan hash perangkat. Keterbatasan dicatat.
- Tampilan, aset visual, navigasi produk, dan teks UI aplikasi tidak didesain ulang dalam pekerjaan ini. Pemeriksaan visual yang relevan memakai suite UI yang dijalankan di HP.
