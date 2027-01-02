# Diagnostik opcode ketat

`arisa32_desktop` menerima opsi `--strict-opcodes`. Default opsi ini nonaktif.
Android tidak mengaktifkannya.

Saat opsi aktif, `SceneRunner` menghentikan eksekusi pada perintah yang tidak
ditangani oleh VM maupun dispatch profil, termasuk selector dispatch yang tidak
didukung. CLI mengembalikan exit code `1` dan mencetak nama skrip `.mes`, PC dalam
heksadesimal, byte opcode asli, serta operand selector jika tersedia. Opcode
yang dikenali sebagai no-op tetap diterima.

PC adalah offset di `MesFile::code`, termasuk header versi MES dan tanpa tabel
label berkas. Byte opcode diambil dari skrip sebelum pemetaan alias dialek.
Pemeriksaan hanya berlaku pada perintah yang dieksekusi. Pemindaian label,
pemuatan tata letak UI, dan cabang yang dilewati tidak menjalankan pemeriksaan
dispatch ini.

## Pemakaian CLI

Untuk pengujian tanpa jendela, gunakan mode capture `--shot` yang sudah tersedia.
Contoh PowerShell berikut memakai direktori save khusus pengujian. Sesuaikan
jalur data, font, dan skrip dengan koleksi game yang sah.

```powershell
$env:DC4_SAVE_DIR = Join-Path $env:TEMP 'arisa32-strict-saves'
$env:SDL_VIDEODRIVER = 'dummy'
$env:SDL_AUDIODRIVER = 'dummy'
./build/desktop/arisa32_desktop.exe 'D:/Games/Game/AdvData' `
    --scene example.mes --line 0 --no-audio `
    --font ./android/app/src/main/assets/fonts/MSGOTHIC.TTC `
    --shot (Join-Path $env:TEMP 'arisa32-strict.bmp') --strict-opcodes
$LASTEXITCODE
```

Opsi ini tidak menjadikan CLI read-only. Pisahkan direktori save dan gunakan
salinan data bila skrip yang diuji dapat menulis progress ke folder game.
Capture yang berhasil hanya membuktikan jalur sampai titik capture tersebut.
Hasil itu belum mencakup seluruh route, pilihan, galeri, atau akhir game.

## API C++ dan save

Panggil `SceneRunner::set_strict_opcodes(true)` sebelum memuat dan menjalankan
skrip. Periksa `last_error()` ketika `advance_to_next_text()` mengembalikan
`false`, karena pilihan, wait, dan akhir normal juga mengembalikan `false`.
Kesalahan strict menandai scene selesai dan mempertahankan pesannya pada
pemanggilan advance berikutnya.

`MesVm::set_strict_opcodes(true)` memperinci diagnostik operator VM yang tidak
didukung. VM tetap menyerahkan perintah grafis, audio, dan layanan profil ke
host. Gunakan `SceneRunner` untuk pemeriksaan gabungan VM dan host.

Flag merupakan konfigurasi runtime. Flag bertahan saat reset, bind skrip,
transfer, dan restore save, serta tidak masuk ke serialisasi. Format dan versi
save tetap sama. Nilai operand yang memang dijepit, diperlakukan sebagai mask,
atau diterima oleh handler yang ada mengikuti perilaku handler tersebut.
Mode ini memeriksa dukungan dispatch, tanpa menjamin validasi setiap operand
atau kelengkapan emulasi perilaku PC.

## Pengujian

`strict_opcodes_test` menggunakan MES sintetis tanpa aset game. Cakupannya
meliputi default nonaktif, aktivasi dan penonaktifan, opcode serta selector
tidak dikenal, perintah dialog tertunda, transfer skrip, cabang yang dilewati, no-op yang dikenal, byte
opcode sebelum alias dialek, dan diagnostik operator VM. Test save membandingkan
hasil serialisasi strict dan default byte demi byte lalu menguji restore dua arah.

`strict_opcodes_cli_test` menjalankan executable desktop dengan driver SDL dummy
dan direktori save terpisah. Test memeriksa help, capture yang berhasil, exit
code kesalahan, diagnostik, serta ketiadaan capture ketika eksekusi gagal.
