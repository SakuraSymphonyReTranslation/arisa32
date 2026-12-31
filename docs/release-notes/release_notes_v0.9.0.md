**Bahasa Indonesia** | [English](https://github.com/SakuraSymphonyReTranslation/arisa32/blob/main/docs/releases/v0.9.0/en.md)

# Arisa32 v0.9.0 (Update Tahun Baru / New Year Update)

Selamat Tahun Baru! Arisa32 0.9.0 menambahkan dukungan D.C. After Seasons, pengelolaan Cloud Save untuk Remote Play, serta perbaikan impor progres PC dan antarmuka fandisk D.C.1. APK release dan debug juga mendapat optimasi ukuran.

## Dukungan baru

- **D.C. After Seasons** mendapat profil khusus untuk skrip, video pembuka, suara, menu musiman, partikel, textbox, dan save native PC. Galeri CG serta menu tambahan mengikuti progres yang diperiksa skrip game.
- Katalog mengenali **D.C. Onsen Hen**, **D.C. II Featuring Yun2!**, **C.D. Christmas Days \~Circus Disc Christmas Days\~**, **Circus Disk Christmas Days 2**, dan **T.P. Sakura \~Time Paladin Sakura\~**. Kelimanya masih memakai jalur Generic Circus ketika tidak cocok dengan profil khusus. Pengenalan katalog belum menjamin seluruh fitur atau save PC berfungsi.

## Impor save PC dan manifest

- Jalur impor bersama untuk 18 profil khusus menerima ZIP PC tanpa manifest berdasarkan profil tujuan dan nama slot native. Jika arsip hanya berisi berkas sistem, aplikasi memeriksa nama, ukuran, dan struktur data sistem yang didukung.
- Setelah bermain di PC, penambahan atau pengurangan jumlah berkas tidak lagi menggagalkan impor hanya karena hitungan manifest lama berbeda. Metadata impor mengikuti jumlah berkas yang diterima, dan ekspor berikutnya menulis manifest terbaru. ZIP sumber tetap utuh.
- Pemeriksaan identitas game dan edisi tetap berlaku. Beberapa edisi berbagi struktur sistem sehingga berkas `system.dat` saja tidak selalu menentukan edisi secara unik. Pilih game dan edisi tujuan yang sesuai.
- Pemulihan progres **D.C.P.C.**, **Summer Vacation**, dan **After Seasons** membaca flag clear yang sebelumnya belum dipulihkan lengkap. Menu D.C., Interview, Another Scene, CG, dan replay mengikuti persyaratan masing-masing skrip. Impor tidak membuka konten yang belum diperoleh pemain.
- **White Season** dan **Summer Vacation** mengenali data sistem native `system01.dat` pada edisi yang memakai nama tersebut.

## Cloud Save untuk lokal dan Remote Play

- Menu **Simpanan Remote Play** kini menyediakan **Cloud Save** dan **Hapus simpanan di HP ini**. Penghapusan meminta konfirmasi dan hanya menyasar data tujuan tersebut di perangkat. Save koleksi lokal, save PC, dan cadangan Drive tetap terpisah.
- Remote Play mendukung unggah, unduh, sinkronisasi dua arah, serta antrean percobaan ulang. Pengaturan sinkronisasi otomatis tetap berlaku.
- **Sinkronkan semua game** mencakup koleksi lokal dan simpanan Remote Play yang sudah tercatat untuk akun aktif, termasuk saat Bridge terputus. Perintah manual ini juga mencakup game yang sinkronisasi otomatisnya dimatikan.
- Saat mengambil cadangan dari koleksi lokal ke Remote Play atau sebaliknya, aplikasi menampilkan asal dan tujuan serta meminta persetujuan. Perbedaan judul tampilan tetap diperiksa melalui identitas game dan profil yang kompatibel.
- Jika folder game dihapus manual atau penyimpanan dilepas, aplikasi menghindari pembuatan ulang folder game lama sebagai folder save kosong. Metadata game dipertahankan untuk penyambungan ulang. Data yang sudah terhapus tetap memerlukan cadangan.

## Perbaikan antarmuka D.C.1

- Popup konfirmasi Config memakai panel, tombol, posisi, dan area sentuh dari skrip serta artwork game. Slider dan latar pengaturan tetap terlihat saat popup terbuka.
- **After Seasons** menampilkan judul skenario Jepang pada slot Save/Load sesuai tabel asli, termasuk saat bermain melalui Remote Play. Label otomatis/terbaru dan format waktunya mengikuti versi PC.
- **White Season** mempertahankan penanda `○` pada pilihan. CG preview Stories kini mengikuti progres kosong, sebagian, hingga penuh, dengan navigasi, sembunyikan/tampilkan toolbar, dan Return.
- Scene Replay membersihkan judul dan tanggal halaman sebelumnya sesuai perintah skrip. Halaman terakhir tidak lagi menampilkan tanggal sisa di luar jumlah skenario yang tersedia.
- **Summer Vacation** memulihkan seluruh flag clear yang diperlukan pemicu Interview. Skrip asli menentukan persyaratannya tanpa pemeriksaan persentase CG tambahan dari Arisa32.
- Tombol Escape kini mengikuti perilaku Back pada dialog aplikasi yang dapat dibatalkan.

## Ukuran APK

APK release dan debug memakai pengecilan kode dan resource, beserta optimasi ukuran native. Kedua arsitektur **ARM64 dan ARMv7** tetap tersedia. Pekerjaan ini tidak menghapus codec, font bawaan, profil game, atau save pengguna.

## Sebelum memperbarui

- Pengguna APK rilis resmi **v0.8.6 sampai v0.8.9** dapat memasang **Arisa32-v0.9.0.apk** langsung tanpa menghapus aplikasi. Cadangkan simpanan sebelum memperbarui.
- Untuk **v0.8.5 atau lebih lama**, atau saat beralih dari debug ke release dengan tanda tangan berbeda, ekspor simpanan ke luar folder aplikasi sebelum menghapus versi lama.
- Sebelum memulihkan ZIP atau mengunduh save cloud, ekspor progres saat ini. Pemulihan dapat mengganti slot dan data sistem yang sama.

## Batas dukungan dan pengujian

- Dukungan impor tidak berarti seluruh save asli setiap game telah diuji. Pemeriksaan awal slot memakai nama native, sedangkan mesin membaca isi slot saat Load. Generic Circus belum memiliki validasi sistem khusus setara 18 profil tersebut.
- Lima judul katalog baru di atas sudah memiliki ID di Bridge, tetapi ID tersebut belum terdaftar sebagai profil khusus pada Android. Validasi Android masih menolak kelimanya untuk Remote Play.
- Pengujian Cloud Save pada perubahan ini memakai transport tiruan. Login dan sinkronisasi terhadap akun Google Drive nyata belum diuji ulang. Sebagian alur popup Config dan Interview di HP masih memerlukan verifikasi lanjutan.
- Arisa32 Bridge adalah aplikasi PC terpisah. Rilis ini memperbarui aplikasi Android. Game dan patch terjemahan tidak disertakan.

## Unduhan Android

Kedua APK memakai **versionCode 38** untuk **Android 5.0 ke atas**, dengan ARM64 dan ARMv7.

| Berkas | Kegunaan |
| --- | --- |
| [Arisa32-v0.9.0.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.9.0/Arisa32-v0.9.0.apk) | Untuk bermain dan memperbarui aplikasi dengan kunci rilis resmi |
| [Arisa32-v0.9.0-debug.apk](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.9.0/Arisa32-v0.9.0-debug.apk) | Build debug untuk pengujian dan diagnosis |
| [SHA256SUMS.txt](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/download/v0.9.0/SHA256SUMS.txt) | Checksum SHA-256 kedua APK |

[Panduan Arisa32](https://github.com/SakuraSymphonyReTranslation/arisa32#mulai-bermain) · [Halaman rilis v0.9.0](https://github.com/SakuraSymphonyReTranslation/arisa32/releases/tag/v0.9.0)
