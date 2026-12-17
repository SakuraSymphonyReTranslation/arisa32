**Bahasa Indonesia** | [English](#english)

# Kebijakan Privasi Arisa32

Terakhir diperbarui: 17 Desember 2026

Arisa32 adalah aplikasi runtime lokal (*offline-first*) untuk menjalankan visual novel berbasis CIRCUS adv32 di Android dan Windows.

## 1. Data yang Diakses

Arisa32 **tidak** mengumpulkan data analitik, iklan, pelacakan lokasi, maupun informasi pribadi ke server pengembang.

Jika Anda secara sukarela mengaktifkan fitur **Cloud Save (Google Drive)**:
- Aplikasi meminta akses Google Drive dengan cakupan terbatas (*non-sensitive scope*) `https://www.googleapis.com/auth/drive.appdata`.
- Cakupan ini hanya mengizinkan Arisa32 membaca, menulis, dan menghapus berkas cadangan save miliknya sendiri di folder aplikasi tersembunyi (`appDataFolder`) pada akun Google Drive Anda sendiri.
- Arisa32 **tidak dapat** melihat, membaca, mengubah, atau menghapus berkas atau folder lain di `My Drive` (`Drive Saya`) milik Anda.
- Aplikasi membaca nama tampilan dan alamat email akun Google yang Anda pilih semata-mata untuk menampilkan akun aktif di antarmuka Arisa32 serta memisahkan status sinkronisasi antar akun di perangkat Anda.

## 2. Enkripsi & Penyimpanan Data

- Seluruh berkas save game (termasuk `.dat`, `.dat.arisa`, gambar pratinjau save, dan riwayat baca) dikompresi dan dienkripsi menggunakan **AES-256-GCM** langsung di perangkat Anda sebelum diunggah ke `appDataFolder` Google Drive Anda.
- Arisa32 tidak memiliki server backend pihak ketiga. Semua lalu lintas sinkronisasi berlangsung langsung antara perangkat Anda dan API resmi Google Drive (`googleapis.com`).

## 3. Kontrol Pengguna & Penghapusan Data

Anda memiliki kendali penuh atas data Anda:
- Anda dapat menonaktifkan Cloud Save, mengganti akun, atau keluar akun kapan saja melalui menu **Cloud Save** di dalam Arisa32 tanpa menghapus save lokal Anda.
- Anda dapat melihat daftar seluruh save yang tersimpan di Google Drive dan menghapus sebagian atau seluruhnya langsung melalui **Cloud Save → Manage cloud saves**, atau melalui **Google Drive → Setelan → Kelola aplikasi → arisa32**.
- Anda dapat menghapus save lokal kapan saja melalui **Manage → Delete local saves** (per game) atau **Settings → Delete all local saves** (seluruh perangkat).

## 4. Kontak

Jika Anda memiliki pertanyaan terkait kebijakan privasi ini, silakan buka *Issue* di repositori resmi:
https://github.com/SakuraSymphonyReTranslation/arisa32

---

<a id="english"></a>

[Bahasa Indonesia](#kebijakan-privasi-arisa32) | **English**

# Arisa32 Privacy Policy

Last updated: December 17, 2026

Arisa32 is an offline-first runtime for playing CIRCUS adv32 visual novels on Android and Windows.

## 1. Data Accessed

Arisa32 does **not** collect analytics, advertising identifiers, location data, or personal information on any developer-operated server.

If you optionally choose to enable **Cloud Save (Google Drive)**:
- The app requests only the limited, non-sensitive Google Drive scope `https://www.googleapis.com/auth/drive.appdata`.
- This scope restricts Arisa32 strictly to its own hidden application folder (`appDataFolder`) inside your own Google Drive account.
- Arisa32 **cannot** view, read, modify, or delete any other files or folders in your `My Drive`.
- The app reads your chosen Google account's email address and display name solely to display the signed-in account inside Arisa32 and keep per-account sync state separate on your device.

## 2. Encryption & Storage

- All save files (including `.dat`, `.dat.arisa`, save preview images, and read-line history) are compressed and encrypted on your device using **AES-256-GCM** before upload to your Google Drive `appDataFolder`.
- Arisa32 operates no third-party backend servers. All cloud sync traffic goes directly between your device and Google's official Drive API (`googleapis.com`).

## 3. User Control & Data Deletion

You remain in full control of your data at all times:
- You may disable Cloud Save, switch Google accounts, or sign out at any time from Arisa32's **Cloud Save** menu without removing your local saves.
- You may inspect all games stored in Google Drive and delete selected or all cloud backups directly from **Cloud Save → Manage cloud saves**, or revoke access and delete hidden app data via **Google Drive → Settings → Manage apps → arisa32**.
- You may cleanly erase local saves at any time via **Manage → Delete local saves** (per game) or **Settings → Delete all local saves** (device-wide).

## 4. Contact

For privacy inquiries, please open an issue on the official repository:
https://github.com/SakuraSymphonyReTranslation/arisa32
