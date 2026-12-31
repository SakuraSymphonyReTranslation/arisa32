# Validasi Arisa32 v0.9.0

Pemeriksaan dilakukan pada 1 Januari 2027, waktu lokal UTC+7. Rilis ini memperbarui aplikasi Android dengan versionCode 38. Repositori Bridge tetap pada a91311d tanpa perubahan tracked.

## Build dan pengujian

| Pemeriksaan | Hasil |
| --- | --- |
| Gradle testDebugUnitTest, assembleRelease, assembleDebug | BUILD SUCCESSFUL |
| Unit Java dengan sampel PC | 92 tes terdaftar, 91 lulus, satu dilewati, nol gagal dan error |
| Build desktop | Berhasil |
| CTest desktop | 58 tes terdaftar, 56 lulus, dua dilewati, nol gagal |
| ReleaseNotesChecks | 451 pemeriksaan lulus |
| Render Markdown GitHub Indonesia dan Inggris | Tabel HTML tersedia, tanpa elemen del, s, atau strike |
| Integritas APK | CRC seluruh entri ZIP kedua APK lulus |
| Arsitektur APK | ARM64 dan ARMv7 tersedia pada kedua APK |
| Tanda tangan APK | Kedua APK valid, sertifikat release cocok dengan kunci rilis resmi |
| Perlindungan sampel PC | SHA-256 seluruh 12 berkas sistem dari 11 profil tetap identik |
| Perlindungan berkas lokal | Seluruh 54 entri untracked pada daftar awal tugas masih tersedia, termasuk sumber implementasi yang kemudian di-stage |

Unit Java yang dilewati adalah originalRemoteBackupUsesActualPayloadCount karena variabel ARISA_REMOTE_SAVE_SAMPLE tidak diberikan. Pengujian manifest dengan jumlah berkas berbeda tetap berjalan melalui fixture. ZIP native D.C.P.C. asli dan 12 berkas sistem PC asli ikut diuji pada run unit ini.

CTest melewati dc1_minigame_music_test dan dc2ty_voice_test. Hasil tersebut tidak dihitung sebagai tes lulus.

## Pemeriksaan tambahan dengan data game asli

- D.C.P.C. lulus untuk progres kosong, sebagian, lengkap, dan invalid. Seluruh 31 keadaan menu D.C. dan Interview yang diuji sesuai skrip. Mesin berhasil memulihkan sistem asli dan tiga slot native PC.
- Summer Vacation lulus untuk pemicu menu dari MAIN.mes dan area sentuh Extra.
- White Season lulus untuk 21 keadaan menu galeri, kontrol Stories pada progres 0/20/60, 169 preview CG asli, dan navigasi viewer pada progres sebagian serta penuh.

Pengujian tambahan ini membaca sumber PC dan memakai direktori keluaran sementara terpisah.

## Artefak

| Berkas | Ukuran dalam byte |
| --- | --- |
| Arisa32-v0.9.0.apk | 17370451 |
| Arisa32-v0.9.0-debug.apk | 18666602 |

```text
a7cd91b330e2a0721e1a8a269626c85f3b15cc055a1fce262bf7ddacc80dbc3e  Arisa32-v0.9.0.apk
1b6ccd22d7af0a7b534a90c1de76ba12c865cd8fa3769cad84556153ac93cae4  Arisa32-v0.9.0-debug.apk
```

Sertifikat release memiliki digest SHA-256 berikut.

```text
0ce0dbee8110e35bd58868d40fb30e78676eca1a9c8b2a06725090e9c4d8891e
```

## Batas verifikasi

- Cloud Save memakai transport tiruan pada QA perubahan ini. Login dan sinkronisasi akun Google Drive nyata belum diuji ulang.
- Sebagian alur sentuh popup Config dan Interview pada HP belum diverifikasi tuntas. APK 0.9.0 belum dipasang ke HP pada tugas publikasi ini.
- Pengenalan nama slot pada tahap impor belum membuktikan seluruh isi slot PC setiap game dapat dimuat. Cakupan sampel asli dijelaskan di atas.
- Lima judul katalog tambahan belum mempunyai ID profil khusus yang diterima Android untuk Remote Play. Generic Circus tetap mempunyai batas validasi save.

## Delivery Gate untuk catatan rilis

Cakupan gate ini adalah salinan Indonesia, Inggris, body GitHub, dan pembaruan dokumentasi rilis. Arah tampilan mengikuti tabel dua kolom serta struktur catatan rilis yang sudah dipakai proyek.

- PASS R-02. Catatan rilis baru tidak memakai em dash atau en dash. Judul game yang memakai tilde di-escape agar tidak tercoret.
- PASS R-15. Tautan unduhan menyebut nama APK atau checksum dan membedakan kegunaannya.
- PASS R-16. Deskripsi menyebut perilaku impor, Cloud Save, dan perbaikan game secara langsung tanpa klaim pemasaran.
- PASS R-17 dan R-18. Jumlah tes berasal dari XML dan log pengujian. Tidak ada testimoni atau angka pengguna.
- PASS R-24. Nama aset pada tabel sesuai dengan tiga berkas publikasi. Pemilih bahasa mengarah ke dokumen versi v0.9.0.
- PASS R-35. Kedua APK sudah dibangun. Pemeriksaan catatan rilis lulus 451 pemeriksaan dan kedua bahasa sudah dirender melalui API Markdown GitHub. Cakupan ini tidak menyatakan seluruh kontrol aplikasi sudah diuji sentuh.
- PASS R-36 dan R-38. Dukungan katalog dibedakan dari profil khusus dan batas pengujian dicantumkan dalam kedua bahasa. Perilaku menu mengacu pada pengujian skrip game asli.
- PASS R-37 dan R-31. Nada tulisan mengikuti catatan rilis Android yang sudah ada. Tabel dipertahankan untuk membandingkan APK release, debug, dan checksum.
- PASS checklist copywriting. Tidak ada angka rekaan, buzzword, kutipan dekoratif, penekanan kalimat dengan huruf kapital, atau klaim pengujian di luar bukti.

Blok visual, tema, animasi, aset grafis, dan struktur navigasi aplikasi berada di luar perubahan dokumentasi rilis ini.
