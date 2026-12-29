**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/main/docs/releases/v0.8.9/en.md)

# Arisa32 v0.8.9 untuk Android

## Perbaikan Save/Load dan bahasa game

- **Save dan Quick Save** memakai slot yang sama untuk satu game dan edisi, baik saat memakai patch Indonesia, patch Inggris, maupun bahasa asli. Quick Save juga diperbaiki pada D.C. III dan Dal Segno, termasuk D.S. i.F.
- **Judul slot D.C. II Dearest Marriage dan fandisk D.C. III** mengikuti patch aktif jika terjemahan tersedia. Berganti bahasa memperbarui judul tanpa mengubah berkas save. Judul Jepang tetap ditampilkan jika belum ada terjemahan. Perubahan ini mempertahankan aturan judul D.C. I dan seri D.C. II lainnya.
- **D.C.4 Plus Harmony** membaca judul Save/Load dari katalog MES bahasa aktif, termasuk edit Anda. Buka ulang game setelah mengedit berkas MES. `scenario.ini` bersifat opsional. Aturan judul D.C.4 all-age tetap dipertahankan.
- **Deteksi patch** mengenali folder `AdvData` di dalam paket patch Indonesia atau Inggris. Jika ada beberapa paket yang cocok, Arisa32 tidak memilihnya secara otomatis.
- **Simpanan Remote Play lama** digabungkan saat pertama kali Anda membuka game atau mengelola berkas simpanannya. Jika beberapa bahasa memakai nomor slot yang sama, Arisa32 memilih progres terbaru di slot itu. Salinan asli tetap tersedia lewat **Kelola → Ekspor simpanan v0.8.9**.
- **Cloud Save** menampilkan alasan jika proses masuk ke Google gagal atau izin Drive belum diberikan, beserta kode Google jika tersedia.

Untuk Remote Play, terjemahan judul skenario dibaca dari skrip MES patch. Patch yang hanya menerjemahkan judul lewat INI atau EXE masih dapat menampilkan judul berbeda dari permainan lokal di HP.

> [!TIP]
> Saat tersambung ke PC, cadangkan progres lewat **Kelola → Simpanan Remote Play → Ekspor ZIP**. Pilih folder **Download** agar cadangan tetap ada jika aplikasi dihapus. **Pulihkan ZIP** menerima cadangan lama dari bahasa lain untuk akun dan game yang sama. Ekspor progres saat ini lebih dulu karena pemulihan mengganti slot yang sama beserta pratinjaunya.

## Sebelum memperbarui

- Jika memakai APK rilis resmi **v0.8.6 hingga v0.8.8**, langsung pasang **Arisa32-v0.8.9.apk** tanpa menghapus aplikasi.
- Jika memakai **v0.8.5 atau lebih lama**, atau beralih dari debug ke rilis, kunci tanda tangan berbeda. Gunakan **Kelola → Ekspor simpanan** dan simpan ZIP di luar folder aplikasi. Periksa cadangan sebelum menghapus versi lama, lalu pasang APK rilis dan impor kembali simpanan.

## Main dari PC dengan Arisa32 Bridge

1. Di HP, masuk ke **Cloud Save**. Sinkronisasi otomatis boleh tetap mati.
2. Buka [Arisa32 Bridge](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge) di komputer, tambahkan game, lalu masuk dengan akun Google yang sama. PC boleh memakai Ethernet dan HP memakai Wi-Fi selama keduanya bisa saling terhubung di jaringan lokal yang sama.
3. Di HP, pilih **Tambah game → Main dari PC**. Pindai QR atau ketik 16 angka dalam empat kotak. Pilih kartu **Remote Play** dan biarkan Bridge berjalan selama bermain.

Selama tersambung, Anda bisa kembali ke pustaka dan membuka game lagi tanpa memindai ulang. Saat koneksi berakhir, kartu Remote Play hilang. Progres tetap tersimpan di ruang privat Arisa32 di HP, terpisah dari simpanan game lokal dan PC. Untuk game yang sudah ada di HP, Anda bisa bermain tanpa Bridge atau akun Google.

Simpanan Remote Play terpisah per akun Google. Berganti akun atau memutus koneksi tidak menghapus progres akun sebelumnya. Cadangkan melalui **Ekspor ZIP**. Simpanan ini belum tersinkron otomatis ke Drive, dan menu Remote Play belum menyediakan tombol hapus save.

- Pilih bahasa per game di **Kelola → Bahasa game**. Pilihan mengikuti edisi dan patch yang tersedia di PC.
- Saat game disiapkan, bilah progres menunjukkan jumlah berkas dan folder yang diperiksa. Saat bermain, buka menu titik tiga untuk mengaktifkan atau menyembunyikan **Tampilkan ping** di kanan bawah.
- Arisa32 membaca sebagian data video dan musik lebih awal untuk mengurangi jeda saat memutar film atau beralih lagu di Music Replay. Kelancaran tetap bergantung pada jaringan.

Bridge mendukung 17 profil. Lihat [panduan bergambar](https://github.com/SakuraSymphonyReTranslation/Arisa32-Bridge/blob/main/docs/guide.md) untuk pemasangan, pilihan bahasa, dan bantuan koneksi.

## Simpan saat memilih jawaban atau lokasi

- Di **D.C.4** dan **D.C.4 Plus Harmony**, buka menu samping dan pilih **Save** saat pilihan atau peta sudah siap. **Load** mengembalikan tujuan yang tersedia, termasuk status rute yang masih terkunci.
- Arisa32 kini bisa menyimpan pilihan meski kotak dialog kosong. Pengujian mencakup **D.C.P.C.**, **D.C. II P.C.**, **D.C. II To You**, tiga edisi **Dal Segno** dan **D.S. i.F.**
- Gunakan slot terpisah untuk peta dan alarm **D.C. II P.C.** Slot ini memuat data khusus Arisa32. Kompatibilitas semua slot dengan game PC asli belum terverifikasi. Tunggu film atau transisi selesai sebelum menyimpan.

## Minigame White Season dan Summer Vacation

- **Jet Coaster** menampilkan lintasan dan dua gerbong. Potret saat gerbong depan masuk bingkai putih untuk mendapat 1 poin. Gunakan **Zoom** di kiri, di atas **Bantuan**, untuk bingkai merah bernilai 2 poin. Salah tombol atau waktu mengurangi 1 poin.
- **Forest Fruits** menampilkan arena yang berubah tiap ronde, musuh, dan hasil panen yang bisa menambah atau mengurangi skor. Urutan acak bisa berbeda dari versi PC.
- Petunjuk kedua minigame mengikuti bahasa game. Patch Indonesia atau Inggris menampilkan teks sesuai bahasa. Mode Jepang menampilkan layar petunjuk asli.
- Menu minigame kini memutar musik sesuai pilihan. **After Banana 1 dan 2** mendapat lima tingkat kesulitan dan papan peringkat. Pembaruan juga mencakup pemilihan rute dan kostum di **After Banana 2**, mekanisme **Pinball & Hanabi**, serta **Locked Door**.

## Unduhan Android

Kedua APK memakai **versionCode 37** untuk Android 5.0 ke atas (ARM64 dan ARMv7).

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.8.9.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.9/Arisa32-v0.8.9.apk) | Untuk bermain dan memperbarui aplikasi (kunci rilis resmi) |
| [Arisa32-v0.8.9-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.9/Arisa32-v0.8.9-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.8.9/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

[Panduan Arisa32](https://github.com/SakuraSymphonyReTranslation/arisa32#mulai-bermain) · [Halaman rilis v0.8.9](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.8.9)
