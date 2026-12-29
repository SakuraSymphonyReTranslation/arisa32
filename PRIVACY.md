**Bahasa Indonesia** | [English](#english)

# Kebijakan Privasi Arisa32

Diperbarui 29 Desember 2026

Arisa32 dapat menjalankan game di Android secara offline. Untuk bermain dengan berkas lokal, Anda cukup memberikan akses ke folder game. Arisa32 tidak mengirim analitik, pengenal iklan, lokasi, atau data pribadi ke server pengembang.

## Akun Google dan Cloud Save

Saat Anda masuk ke Cloud Save, Arisa32 meminta alamat email, token identitas Google dan izin Drive `drive.appdata`. Aplikasi menyimpan nama tampilan, email, dan pengenal akun di perangkat untuk menampilkan akun yang aktif, memisahkan status sinkronisasi, dan memeriksa akun saat Anda memilih Main dari PC.

Izin Drive terbatas pada folder aplikasi tersembunyi `appDataFolder` di Google Drive Anda. Arisa32 dapat membaca, menulis, dan menghapus cadangannya sendiri di sana. Izin ini tidak memberi akses ke berkas lain di Drive Saya.

Saat mencadangkan ke cloud, aplikasi memampatkan berkas simpanan, gambar pratinjau, dan riwayat baca, lalu mengenkripsinya dengan AES-256-GCM di perangkat. Aplikasi mengirim cadangan langsung ke Google Drive. Simpan berkas ZIP yang Anda ekspor sendiri di tempat aman.

## Main dari PC

Jika Anda memilih [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge), Arisa32 menggunakan akun Cloud Save yang aktif. Saat memasangkan perangkat, HP mengirim token identitas Google yang dienkripsi ke Bridge di komputer pilihan Anda. Bridge memeriksa apakah kedua perangkat menggunakan akun Google yang sama. HP tidak memberikan token akses Google Drive ke Bridge.

Perangkat menggunakan jaringan lokal untuk menemukan PC, meminta daftar game dan membaca berkas yang dibagikan. Pemindaian QR menggunakan pemindai kode Google. Anda juga dapat mengetik kode secara manual. Simpanan Remote Play berada di HP, terpisah dari simpanan lokal dan PC. Mengakhiri koneksi menghapus kartu Remote Play dari pustaka dan mempertahankan simpanannya.

## Kontrol dan penghapusan data

- Di **Cloud Save**, Anda dapat mematikan sinkronisasi, mengganti akun, atau keluar tanpa menghapus simpanan lokal.
- Pilih **Cloud Save → Lihat & hapus save di Cloud** untuk menghapus cadangan. Anda juga dapat mengelola data aplikasi tersembunyi dari setelan Google Drive.
- Gunakan **Kelola → Hapus save lokal** untuk satu game atau **Pengaturan → Hapus semua save lokal** untuk semua game lokal.
- Pilih **Akhiri koneksi** di Bridge untuk menghentikan akses dari HP.

Untuk pertanyaan privasi, [buka laporan](https://github.com/SakuraSymphonyReTranslation/arisa32/issues) tanpa mencantumkan email, kode penyambungan, token, atau berkas simpanan pribadi.

---

<a id="english"></a>

[Bahasa Indonesia](#kebijakan-privasi-arisa32) | **English**

## Arisa32 Privacy Policy

Updated December 29, 2026

Arisa32 can play games offline on Android. To play locally, grant access to the game folder. Arisa32 does not send analytics, advertising identifiers, location or personal information to a developer-operated server.

### Google account and Cloud Save

When you sign in to Cloud Save, Arisa32 requests your email address, a Google ID token and the `drive.appdata` Drive permission. The app stores your display name, email and account identifier on your device to show your active account, separate sync settings by account and verify your account when you choose Play from PC.

Drive access is limited to Arisa32's hidden `appDataFolder` in your Google Drive. Arisa32 can read, write and delete its own backups there. This permission does not grant access to other files in My Drive.

For cloud backups, the app compresses save files, previews and reading history and encrypts them with AES-256-GCM on your device. The app sends backups directly to Google Drive. Store any ZIP files you export yourself in a safe location.

### Play from PC

If you choose [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/README.en.md), Arisa32 uses your active Cloud Save account. During pairing, the phone sends an encrypted Google ID token to Bridge on the computer you select. Bridge checks that the devices use the same Google account. The phone does not share your Google Drive access token with Bridge.

The devices use the local network to discover the PC, request the game list and read shared files. QR scanning uses Google's code scanner. You can also enter the code manually. Your phone keeps Remote Play saves separate from local and PC saves. Disconnecting removes Remote Play cards from your library and keeps your saves.

### Control and deletion

- In **Cloud Save**, disable sync, switch accounts or sign out without deleting local saves.
- Use **Cloud Save → Manage cloud saves** to delete backups. You can also manage hidden app data from Google Drive settings.
- Use **Manage → Delete local saves** for one game or **Settings → Delete all local saves** for all local games.
- End the connection in Bridge to stop access from your phone.

For privacy questions, [open an issue](https://github.com/SakuraSymphonyReTranslation/arisa32/issues). Keep email addresses, pairing codes, tokens and personal saves out of public reports.
