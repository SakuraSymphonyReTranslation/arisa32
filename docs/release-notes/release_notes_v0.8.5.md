**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/main/docs/releases/v0.8.5/en.md)

# Arisa32 v0.8.5 - Cloud Save Google Drive Terenkripsi, Manajemen Save & Optimasi Native NEON

Arisa32 v0.8.5 menghadirkan fitur **Cloud Save Google Drive terenkripsi (AES-256-GCM)** dengan login 1-tap langsung dari akun Google di HP, pengelola daftar & hapus save di cloud maupun lokal, pembersihan daftar koleksi, serta optimasi komposisi grafis native **ARM NEON** dan pemisahan bersih modul seri **D.C. III**.

### Cloud Save Google Drive (Terenkripsi & 1-Tap Login)

- **Login 1-tap ramah pengguna**: tombol **`CLOUD SAVE`** hadir tepat di sebelah **`+ ADD GAME`** dan memakai pemilih akun Google bawaan Android (*Google Account Picker*) tanpa konfigurasi OAuth Client ID manual.
- **Enkripsi AES-256-GCM di perangkat (`appDataFolder`)**: seluruh berkas save (`.dat`, `.dat.arisa`, `*.preview.bmp`, `*.preview.txt`, `*.icon`, `system.dat`, `system-profile.dat`, dan `read-lines.txt`) dikompresi lalu dienkripsi penuh di HP sebelum dikirim ke folder aplikasi tersembunyi (`appDataFolder`) di Google Drive akun pengguna sendiri.
- **Dua mode enkripsi**:
  - **Otomatis (Bawaan)**: tetap terenkripsi di Google Drive dengan pemulihan tanpa perlu menghafal password saat pindah HP atau berganti akun.
  - **Passphrase Kustom (Opsional, E2EE)**: enkripsi dengan kunci milik pengguna sendiri.
- **Sinkronisasi fleksibel & ramah paket data**: mendukung **Two-way Sync**, **Upload (`Local -> Cloud`)**, **Download (`Cloud -> Local`)** dengan pencadangan lokal otomatis (`pre-sync-backup.zip`) serta penggabungan `read-lines.txt`, jadwal sinkronisasi (**Manual**, **Saat keluar game**, **Saat buka & tutup game**), dan dukungan jaringan **Wi-Fi & Paket Data (Disarankan)** atau **Hanya Wi-Fi**.
- **Antrean offline & notifikasi gangguan**: jika koneksi internet terputus, tidak stabil, atau layanan Google Drive sedang sibuk (*HTTP 429 / 500–504*), muncul notifikasi penyebabnya dan save otomatis masuk antrean (`CLOUD (N)`) untuk dilanjutkan otomatis nanti melalui `JobScheduler`.
- **Isolasi & pindah akun aman**: keluar atau ganti akun Google tidak menghapus save lokal di HP, sehingga Anda dapat mengunduh save dari Akun A lalu mengganti akun dan mengunggahnya ke Akun B.
- **Lihat & hapus save di Cloud (`Manage cloud saves`)**: memindai seluruh cadangan yang tersimpan di Google Drive akun aktif (termasuk game yang sudah dihapus dari daftar koleksi HP), menampilkan judul resmi secara jelas — termasuk membedakan **D.S. -Dal Segno- (All Age)** vs **D.S. -Dal Segno- (Uncensored)** — serta memungkinkan mencentang beberapa game saja atau menghapus semua save di cloud tanpa menyentuh save lokal.

### Manajemen Save Lokal & Daftar Koleksi

- **Hapus bersih save lokal per game**: opsi **`MANAGE` → `Delete local saves`** untuk membersihkan seluruh save lokal game tertentu (termasuk folder internal dan checkpoint) agar dapat memulai dari awal atau mengunduh ulang dari Cloud Save dengan bersih, sambil tetap menjaga batas edisi Dal Segno serta tidak menyentuh `AdvData` maupun Cloud Save.
- **Hapus bersih semua save lokal di perangkat**: opsi **`SETTINGS` → `GAME STORAGE` → `Delete all local saves`** untuk menghapus seluruh save lokal lintas game beserta sisa folder save internal.
- **Kosongkan daftar koleksi sekaligus**: opsi **`SETTINGS` → `GAME STORAGE` → `Clear game library`** untuk menghapus semua kartu game di menu utama Arisa32 saja tanpa menghapus folder game maupun save di penyimpanan lokal (tinggal scan ulang kapan saja).
- **Menu `MANAGE` lebih rapi**: menghapus opsi `Rename game` yang sudah digantikan deteksi judul otomatis dan menyusun seluruh opsi save secara berurutan.

### Optimasi Performa Native & Struktur Kode

- **Akselerasi ARM NEON bit-exact**: mengoptimalkan jalur komposisi sprite 1:1 (`blit_row_unit`) dan transisi fade/crossfade (`blend_fade_row`) pada perangkat ARM64/ARMv7 serta `blit_subrect` / `blit_chip` *zero-allocation* tanpa mengubah tampilan maupun efek visual.
- **Pemisahan modul seri D.C. III (`scene_dc3series.cpp`)**: merapikan kode khusus seri D.C. III (`dc3pp`, `dc3wy`, `dc3dd`) ke berkas terpisah dari `scene_dalsegno.cpp`, menambahkan opsi `-DARISA32_ASAN=ON` untuk pengujian desktop, dan menambah pengujian unit untuk enkripsi/pemulihan Cloud Save serta penghapusan save lokal.
- **Kebijakan privasi resmi**: menambahkan [PRIVACY.md](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/main/PRIVACY.md) bilingual (Bahasa Indonesia & English).

### Unduhan Android

Kedua APK memakai **versionCode 33** dan mendukung ARM64 serta ARMv7 pada Android 5.0 atau lebih baru (API 21+).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.5.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.5/Arisa32-v0.8.5.apk) | Untuk bermain dan memperbarui aplikasi |
| [Arisa32-v0.8.5-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.5/Arisa32-v0.8.5-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.5/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

Pasang APK rilis di atas instalasi Arisa32 yang ada untuk mempertahankan data aplikasi. [Halaman rilis v0.8.5](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.5)
