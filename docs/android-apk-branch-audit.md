# Audit percabangan APK Arisa32 v0.7.7

Audit memindai sumber aplikasi Android dari checkout `E:\Games\Adv32roid` pada 6 Desember 2026. Angka mencakup perubahan katalog yang sudah ada di working tree di atas commit `69aef79`.

## Cakupan dan cara hitung

| Sumber aplikasi | Berkas | Baris fisik | Baris kode | `if` | `else if` | `else` | `if` bersarang | Kedalaman maksimum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Java Android | 34 | 9.000 | 8.271 | 1.216 | 97 | 66 | 339 | 8 |
| C++ inti dan JNI | 30 | 23.586 | 21.953 | 4.024 | 245 | 195 | 1.401 | 6 |
| Header/INC aplikasi | 33 | 3.444 | 2.850 | 76 | 5 | 4 | 11 | 2 |
| **Total** | **97** | **36.030** | **33.074** | **5.316** | **347** | **265** | **1.751** | **8** |

- Tree-sitter menghitung simpul sintaks Java/C++. Kolom `if` mencakup pembuka rantai dan `if` di dalam blok. Setiap `else if` menambah panjang rantai pada kedalaman yang sama. `if` di dalam isi cabang menambah kedalaman. Fungsi dan lambda memulai hitungan kedalaman baru. Lizard menghitung baris kode dan kompleksitas siklomatik. Skor kompleksitas juga dipengaruhi kondisi majemuk dan tipe cabang lain.
- Sumber native diambil dari `compile_commands.json` dan dependensi Ninja untuk rilis `arm64-v8a` dan `armeabi-v7a`. Kedua ABI memakai berkas aplikasi yang sama. Inventaris vendor mencakup tiga unit C miniz beserta header miniz, stb, miniaudio, dan FFmpeg. Lima pustaka FFmpeg masuk sebagai biner per ABI. Angka percabangan menggunakan sumber aplikasi sebelum praproses, sehingga blok khusus platform bisa ikut terhitung. Tujuh simpul pemulihan parser C++ tersisa setelah normalisasi anotasi JNI. Angka native merupakan hasil pemindaian statis. [CMake Android](../android/app/src/main/cpp/CMakeLists.txt#L9)
- Manifest, XML resource, dan aturan Gradle/CMake ditinjau melalui konfigurasi paket. Guard Gradle memvalidasi ABI. CMake memeriksa kelengkapan lima pustaka FFmpeg dan memisahkan target probe opsional. Tes, desktop SDL, dan kode internal dependensi vendor berada di luar tabel kode aplikasi. [Gradle](../android/app/build.gradle) · [Manifest](../android/app/src/main/AndroidManifest.xml) · [CMake](../android/app/src/main/cpp/CMakeLists.txt#L85)

## Temuan dan urutan refaktor

1. **Preset game mengulang aturan di tiga tempat.** `probePresetCandidate()` dan `scanForSpecificGame()` masing-masing punya satu rantai berisi 21 kondisi, termasuk 20 `else if`. ID, label, dan jalur default juga ditulis di daftar preset. Cabang Dal Segno di akhir `probePresetCandidate()` tidak pernah tercapai karena kedua ID sudah dikembalikan di awal fungsi. Filter `!name.contains("r")` pada preset D.C. III menolak nama folder yang mengandung huruf `r` seperti `Da Capo 3 JP Ver` pada jalur pencarian berdasarkan nama. Pakai `GameTitle` sebagai sumber ID judul, letakkan jalur pencarian dan alias preset di satu tempat, lalu periksa identitas dari data game saat tersedia. Uji prioritas lokasi dan edisi berdekatan seperti D.C. III/R, D.C. I/II Plus Communication, dan Dal Segno/i.F. README mencantumkan 21 judul ADV32. ID judul dapat berbeda dari ID profil mesin karena beberapa judul berbagi perilaku. [Daftar preset](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java#L2371) · [Pencocokan nama](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java#L2679) · [Jalur pemindaian](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java#L2719) · [GameTitle](../android/app/src/main/java/org/dc4engine/profile/GameTitle.java#L22) · [README](../README.md#L19)
2. **Impor save melalui pemilih folder punya risiko kehilangan data saat penggantian gagal.** `SaveArchive.importTree()` mencapai delapan tingkat `if` dan mengulang penyalinan di tiga level folder. Ketiga blok menghapus tujuan lama, mengabaikan hasil `renameTo()`, dan menaikkan jumlah impor. Jika penggantian gagal setelah penghapusan berhasil, aplikasi dapat melaporkan keberhasilan dan kehilangan save lama. Pisahkan traversal dokumen dari penyalinan. Gunakan satu jalur penggantian yang mempertahankan tujuan lama saat gagal dan menaikkan jumlah hanya setelah penggantian berhasil. Tambahkan tes file kosong, pembacaan gagal, dan penggantian gagal pada level folder berbeda. Temuan ini berasal dari pembacaan kode. [SaveArchive.java](../android/app/src/main/java/org/dc4engine/SaveArchive.java#L174) · [Blok terdalam](../android/app/src/main/java/org/dc4engine/SaveArchive.java#L249)
3. **Resolusi video sudah memiliki tiga salinan identik.** Pohon sintaks menemukan isi `getMovieSearchDirs()` dan `resolveMovieFile()` yang sama pada DC4, Plus Harmony, dan Generic Circus. Tempatkan pencarian bersama di satu implementasi sambil menjaga urutan folder, ekstensi, dan fallback bahasa. Dal Segno mempunyai implementasi video sendiri. `resolveScenarioTitle()` di Dal Segno dan Generic Circus juga memiliki isi identik. [DC4](../android/app/src/main/java/org/dc4engine/profile/Dc4Profile.java#L136) · [Plus Harmony](../android/app/src/main/java/org/dc4engine/profile/Dc4PlusHarmonyProfile.java#L137) · [Generic Circus](../android/app/src/main/java/org/dc4engine/profile/GenericCircusProfile.java#L159) · [Dal Segno](../android/app/src/main/java/org/dc4engine/profile/DalSegnoProfile.java#L207)
4. **Percabangan Android terkonsentrasi di Activity dan jembatan JNI.** `Arisa32Activity` memuat 627 kondisi `if` dan `else if`, sekitar 48% dari Java. Selain preset, `findSharedDataDir()` mencapai kedalaman enam dan `onActivityResult()` menangani hasil berbagai operasi berkas. Pada JNI, rantai terpanjang memuat sembilan kondisi di dalam `dc4Touch()`. Pisahkan alur berdasarkan operasi saat mengubah fitur, dengan tes perilaku input dan lifecycle untuk jalur JNI. [Penyimpanan bersama](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java#L1037) · [Hasil operasi berkas](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java#L3758) · [Input JNI](../android/app/src/main/cpp/arisa32_jni.cpp#L1602)
5. **Native paling sulit dirawat di pemulihan state, menu, dan dispatch layer.** `SceneRunner::restore_state()` memiliki skor kompleksitas Lizard 332 dan 467 baris kode. Fungsi itu membaca versi snapshot dan memulihkan status VM, aset, dan tampilan. `SystemMenu::activate_confirmed()` memiliki skor 202 dan 332 baris kode. `dispatch_layer_command()` mencapai enam tingkat `if`. Pisahkan pembacaan versi snapshot dari penerapan state lewat perubahan kecil yang diuji terhadap fixture save lama dan lintas bahasa. Untuk opcode, lanjutkan pola tabel handler yang sudah ada sambil memeriksa aturan per dialek dan urutan efek. [Pemulihan state](../core/src/scene_state.cpp#L1780) · [Aksi menu](../core/src/system_menu.cpp#L2342) · [Dispatch layer](../core/src/scene.cpp#L1449) · [Registrasi handler](../core/src/scene.cpp#L1005)

## Perubahan katalog yang sudah ada

Pada `GameLibrary.java`, jumlah `if` turun dari 137 ke 74, `else if` dari 21 ke 1, dan `if` bersarang dari 43 ke 12 dibanding `HEAD`. Kedalaman maksimum tetap empat. Pencarian overlay Indonesia dan Inggris sudah memakai satu fungsi. Katalog menyimpan `.titleId` untuk identitas judul serta `.profile` untuk perilaku mesin. Pilihan bahasa Inggris bawaan memakai ID profil. Pengurangan pada satu berkas mencakup perpindahan aturan identitas ke `GameTitle`. [Penyimpanan katalog](../android/app/src/main/java/org/dc4engine/GameLibrary.java#L134) · [Overlay dan bahasa](../android/app/src/main/java/org/dc4engine/GameLibrary.java#L175) · [GameTitle](../android/app/src/main/java/org/dc4engine/profile/GameTitle.java)

## Ukuran APK rilis

`app-release.apk` universal berukuran **16.465.192 byte (15,70 MiB)**. Ukuran komponen memakai byte terkompresi di ZIP. Baris terakhir mencakup resource, manifest, metadata, tanda tangan, dan overhead ZIP.

| Komponen | Byte | Persentase |
| --- | ---: | ---: |
| Dua font bawaan | 7.644.939 | 46,4% |
| FFmpeg untuk dua ABI | 5.169.390 | 31,4% |
| `libarisa32.so` untuk dua ABI | 1.889.549 | 11,5% |
| `libc++_shared.so` untuk dua ABI | 755.602 | 4,6% |
| `classes.dex` | 158.973 | 1,0% |
| Aset lain | 35.109 | 0,2% |
| Sisanya | 811.630 | 4,9% |

Font dan FFmpeg menyumbang 77,8%. Refaktor Java ditujukan pada keterbacaan dan konsistensi aturan. Dampak perubahan percabangan terhadap waktu startup belum diukur. Gradle menyediakan `-ParisaAbi` untuk build satu ABI dengan minimum Android API 23. Build universal ini memakai dua ABI, minimum API 21, dan `minifyEnabled false`. [Gradle](../android/app/build.gradle#L5) · [Konfigurasi FFmpeg](../android/build_ffmpeg.sh#L62)

## Verifikasi

- Build rilis dan kompilasi tes instrumentasi Android berhasil. Pemeriksaan integritas ZIP serta tanda tangan APK v1/v2 juga berhasil.
- `ProfileChecks` lulus 665 pemeriksaan dan `ExportChecks` lulus 349 pemeriksaan. `LibraryChecks` gagal pada `wrong game rejected`, sesuai ketidaksesuaian ekspektasi validasi arsip yang tercatat. [Catatan tes arsip](../tests/android/README.md#L230)
- CTest pada build desktop yang tersedia meluluskan 45 tes. `dc2ty_voice_test` dilewati karena `DC2TY_DATA` tidak disetel. [Fixture suara DC2TY](../tests/dc2ty_voice_test.cpp#L224)
- Saat audit, ADB tidak menemukan perangkat. Pengujian perangkat untuk pemilih folder, lifecycle Android, dan jalur input JNI masih tertunda.

## Inventaris per berkas

### Java

| Sumber | Baris kode | `if` | `else if` | `else` | `if` bersarang | Kedalaman | Rantai terpanjang |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Arisa32Activity.java](../android/app/src/main/java/org/dc4engine/Arisa32Activity.java) | 3993 | 548 | 79 | 44 | 156 | 6 | 21 |
| [GameLibrary.java](../android/app/src/main/java/org/dc4engine/GameLibrary.java) | 342 | 74 | 1 | 1 | 12 | 4 | 2 |
| [SaveArchive.java](../android/app/src/main/java/org/dc4engine/SaveArchive.java) | 325 | 64 | 2 | 6 | 28 | 8 | 2 |
| [DalSegnoProfile.java](../android/app/src/main/java/org/dc4engine/profile/DalSegnoProfile.java) | 291 | 60 | 0 | 0 | 28 | 4 | 1 |
| [GenericCircusProfile.java](../android/app/src/main/java/org/dc4engine/profile/GenericCircusProfile.java) | 206 | 41 | 1 | 0 | 15 | 4 | 2 |
| [AppUpdate.java](../android/app/src/main/java/org/dc4engine/AppUpdate.java) | 253 | 39 | 1 | 5 | 3 | 2 | 2 |
| [Dc4PlusHarmonyProfile.java](../android/app/src/main/java/org/dc4engine/profile/Dc4PlusHarmonyProfile.java) | 188 | 32 | 1 | 0 | 21 | 5 | 2 |
| [Dc4Profile.java](../android/app/src/main/java/org/dc4engine/profile/Dc4Profile.java) | 184 | 31 | 1 | 0 | 16 | 3 | 2 |
| [FloatingNavigation.java](../android/app/src/main/java/org/dc4engine/FloatingNavigation.java) | 236 | 25 | 5 | 2 | 2 | 2 | 3 |
| [ScenarioTitles.java](../android/app/src/main/java/org/dc4engine/profile/ScenarioTitles.java) | 120 | 27 | 0 | 0 | 0 | 1 | 1 |
| [GameSaveDirectory.java](../android/app/src/main/java/org/dc4engine/profile/GameSaveDirectory.java) | 109 | 23 | 3 | 0 | 1 | 2 | 4 |
| [GameTitle.java](../android/app/src/main/java/org/dc4engine/profile/GameTitle.java) | 157 | 26 | 0 | 0 | 2 | 2 | 1 |
| [UpdateUi.java](../android/app/src/main/java/org/dc4engine/UpdateUi.java) | 162 | 26 | 0 | 4 | 4 | 2 | 1 |
| [FolderImporter.java](../android/app/src/main/java/org/dc4engine/FolderImporter.java) | 100 | 24 | 1 | 1 | 10 | 3 | 2 |
| [UpdateDownload.java](../android/app/src/main/java/org/dc4engine/UpdateDownload.java) | 168 | 23 | 0 | 1 | 4 | 2 | 1 |
| [NativeSaveFiles.java](../android/app/src/main/java/org/dc4engine/profile/NativeSaveFiles.java) | 81 | 21 | 0 | 0 | 6 | 3 | 1 |
| [CursorOverlay.java](../android/app/src/main/java/org/dc4engine/CursorOverlay.java) | 165 | 19 | 1 | 2 | 3 | 3 | 2 |
| [GlesFrameRenderer.java](../android/app/src/main/java/org/dc4engine/GlesFrameRenderer.java) | 211 | 18 | 1 | 0 | 5 | 3 | 2 |
| [SurfaceFrameRenderer.java](../android/app/src/main/java/org/dc4engine/SurfaceFrameRenderer.java) | 86 | 14 | 0 | 0 | 3 | 2 | 1 |
| [SaveMetadata.java](../android/app/src/main/java/org/dc4engine/profile/SaveMetadata.java) | 78 | 13 | 0 | 0 | 1 | 2 | 1 |
| [ArisaUi.java](../android/app/src/main/java/org/dc4engine/ArisaUi.java) | 186 | 12 | 0 | 0 | 0 | 1 | 1 |
| [ReleaseNotes.java](../android/app/src/main/java/org/dc4engine/ReleaseNotes.java) | 96 | 10 | 0 | 0 | 3 | 2 | 1 |
| [Dc2PlusCommunicationProfile.java](../android/app/src/main/java/org/dc4engine/profile/Dc2PlusCommunicationProfile.java) | 84 | 8 | 0 | 0 | 4 | 3 | 1 |
| [UpdateAssetSelection.java](../android/app/src/main/java/org/dc4engine/UpdateAssetSelection.java) | 38 | 8 | 0 | 0 | 3 | 2 | 1 |
| [GameDataFiles.java](../android/app/src/main/java/org/dc4engine/profile/GameDataFiles.java) | 22 | 5 | 0 | 0 | 1 | 2 | 1 |
| [GameProfileRegistry.java](../android/app/src/main/java/org/dc4engine/profile/GameProfileRegistry.java) | 59 | 5 | 0 | 0 | 1 | 2 | 1 |
| [ScreenViewport.java](../android/app/src/main/java/org/dc4engine/ScreenViewport.java) | 36 | 5 | 0 | 0 | 0 | 1 | 1 |
| [FrameFilter.java](../android/app/src/main/java/org/dc4engine/FrameFilter.java) | 92 | 4 | 0 | 0 | 1 | 2 | 1 |
| [Dc2DearestMarriageProfile.java](../android/app/src/main/java/org/dc4engine/profile/Dc2DearestMarriageProfile.java) | 69 | 4 | 0 | 0 | 3 | 3 | 1 |
| [Dc2ToYouProfile.java](../android/app/src/main/java/org/dc4engine/profile/Dc2ToYouProfile.java) | 69 | 4 | 0 | 0 | 3 | 3 | 1 |
| [GameFonts.java](../android/app/src/main/java/org/dc4engine/profile/GameFonts.java) | 15 | 2 | 0 | 0 | 0 | 1 | 1 |
| [UpdateReceiver.java](../android/app/src/main/java/org/dc4engine/UpdateReceiver.java) | 10 | 1 | 0 | 0 | 0 | 1 | 1 |
| [Dc4Activity.java](../android/app/src/main/java/org/dc4engine/Dc4Activity.java) | 3 | 0 | 0 | 0 | 0 | 0 | 0 |
| [GameProfile.java](../android/app/src/main/java/org/dc4engine/profile/GameProfile.java) | 37 | 0 | 0 | 0 | 0 | 0 | 0 |

### C++

| Sumber | Baris kode | `if` | `else if` | `else` | `if` bersarang | Kedalaman | Rantai terpanjang |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [scene.cpp](../core/src/scene.cpp) | 4806 | 844 | 80 | 37 | 367 | 6 | 5 |
| [system_menu.cpp](../core/src/system_menu.cpp) | 3433 | 680 | 32 | 28 | 304 | 5 | 5 |
| [scene_state.cpp](../core/src/scene_state.cpp) | 2208 | 478 | 15 | 11 | 161 | 4 | 5 |
| [arisa32_jni.cpp](../android/app/src/main/cpp/arisa32_jni.cpp) | 2304 | 426 | 38 | 26 | 128 | 5 | 9 |
| [scene_dalsegno.cpp](../core/src/scene_dalsegno.cpp) | 797 | 166 | 19 | 5 | 48 | 5 | 6 |
| [save_screen.cpp](../core/src/save_screen.cpp) | 869 | 168 | 8 | 17 | 62 | 3 | 6 |
| [mesvm.cpp](../core/src/mesvm.cpp) | 737 | 158 | 0 | 0 | 44 | 4 | 1 |
| [scene_audio.cpp](../core/src/scene_audio.cpp) | 498 | 119 | 1 | 1 | 32 | 4 | 2 |
| [log_screen.cpp](../core/src/log_screen.cpp) | 640 | 113 | 4 | 3 | 25 | 3 | 2 |
| [movie_ffmpeg.cpp](../core/src/movie_ffmpeg.cpp) | 516 | 110 | 3 | 7 | 24 | 4 | 2 |
| [dc2dm_minigame.cpp](../core/src/dc2dm_minigame.cpp) | 392 | 91 | 14 | 12 | 35 | 3 | 7 |
| [audio.cpp](../core/src/audio.cpp) | 539 | 87 | 2 | 3 | 12 | 3 | 2 |
| [crm.cpp](../core/src/crm.cpp) | 381 | 83 | 2 | 3 | 42 | 4 | 2 |
| [dc2dm_reversi.cpp](../core/src/dc2dm_reversi.cpp) | 357 | 76 | 3 | 3 | 18 | 2 | 2 |
| [resource.cpp](../core/src/resource.cpp) | 456 | 59 | 7 | 7 | 13 | 4 | 4 |
| [scene_dc4_effects.cpp](../core/src/scene_dc4_effects.cpp) | 522 | 62 | 3 | 2 | 14 | 2 | 2 |
| [confirm_dialog.cpp](../core/src/confirm_dialog.cpp) | 432 | 60 | 2 | 8 | 14 | 2 | 2 |
| [scene_sprite_motion.cpp](../core/src/scene_sprite_motion.cpp) | 329 | 57 | 3 | 7 | 16 | 3 | 3 |
| [crx.cpp](../core/src/crx.cpp) | 260 | 32 | 3 | 9 | 16 | 3 | 3 |
| [voice.cpp](../core/src/voice.cpp) | 158 | 34 | 1 | 0 | 9 | 3 | 2 |
| [movie_resource.cpp](../core/src/movie_resource.cpp) | 119 | 26 | 0 | 0 | 1 | 2 | 1 |
| [scene_dc2dm_ending.cpp](../core/src/scene_dc2dm_ending.cpp) | 219 | 26 | 0 | 3 | 7 | 3 | 1 |
| [mesfile.cpp](../core/src/mesfile.cpp) | 112 | 19 | 5 | 1 | 6 | 2 | 5 |
| [circus_vq.cpp](../core/src/circus_vq.cpp) | 247 | 13 | 0 | 1 | 0 | 1 | 1 |
| [dc2dm_suit.cpp](../core/src/dc2dm_suit.cpp) | 124 | 9 | 0 | 1 | 0 | 1 | 1 |
| [bgm.cpp](../core/src/bgm.cpp) | 69 | 6 | 0 | 0 | 2 | 2 | 1 |
| [messtream.cpp](../core/src/messtream.cpp) | 72 | 6 | 0 | 0 | 0 | 1 | 1 |
| [names.cpp](../core/src/names.cpp) | 34 | 6 | 0 | 0 | 0 | 1 | 1 |
| [xpcm.cpp](../core/src/xpcm.cpp) | 60 | 6 | 0 | 0 | 1 | 2 | 1 |
| [mesopcode.cpp](../core/src/mesopcode.cpp) | 263 | 4 | 0 | 0 | 0 | 1 | 1 |

### Header/INC

| Sumber | Baris kode | `if` | `else if` | `else` | `if` bersarang | Kedalaman | Rantai terpanjang |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [save_paths.h](../core/include/arisa32/save_paths.h) | 123 | 26 | 3 | 2 | 5 | 2 | 3 |
| [comu_text.h](../core/src/comu_text.h) | 100 | 15 | 1 | 0 | 3 | 2 | 2 |
| [dc2pc_menu_transition.h](../core/include/arisa32/dc2pc_menu_transition.h) | 131 | 11 | 1 | 1 | 1 | 2 | 2 |
| [movie_audio_queue.h](../core/src/movie_audio_queue.h) | 78 | 7 | 0 | 1 | 2 | 2 | 1 |
| [mem_safe.h](../core/include/arisa32/mem_safe.h) | 76 | 6 | 0 | 0 | 0 | 1 | 1 |
| [scene.h](../core/include/arisa32/scene.h) | 779 | 5 | 0 | 0 | 0 | 1 | 1 |
| [dc2ty_scenario_titles.h](../core/src/dc2ty_scenario_titles.h) | 150 | 4 | 0 | 0 | 0 | 1 | 1 |
| [dc2dm_title_particles.h](../core/include/arisa32/dc2dm_title_particles.h) | 15 | 1 | 0 | 0 | 0 | 1 | 1 |
| [mesvm.h](../core/include/arisa32/mesvm.h) | 80 | 1 | 0 | 0 | 0 | 1 | 1 |
| [audio.h](../core/include/arisa32/audio.h) | 134 | 0 | 0 | 0 | 0 | 0 | 0 |
| [bgm.h](../core/include/arisa32/bgm.h) | 11 | 0 | 0 | 0 | 0 | 0 | 0 |
| [confirm_dialog.h](../core/include/arisa32/confirm_dialog.h) | 84 | 0 | 0 | 0 | 0 | 0 | 0 |
| [crm.h](../core/include/arisa32/crm.h) | 43 | 0 | 0 | 0 | 0 | 0 | 0 |
| [crx.h](../core/include/arisa32/crx.h) | 22 | 0 | 0 | 0 | 0 | 0 | 0 |
| [dc2dm_minigame.h](../core/include/arisa32/dc2dm_minigame.h) | 38 | 0 | 0 | 0 | 0 | 0 | 0 |
| [dc2dm_music_titles.h](../core/include/arisa32/dc2dm_music_titles.h) | 82 | 0 | 0 | 0 | 0 | 0 | 0 |
| [dc2dm_reversi.h](../core/include/arisa32/dc2dm_reversi.h) | 39 | 0 | 0 | 0 | 0 | 0 | 0 |
| [dc2dm_suit.h](../core/include/arisa32/dc2dm_suit.h) | 47 | 0 | 0 | 0 | 0 | 0 | 0 |
| [log_screen.h](../core/include/arisa32/log_screen.h) | 79 | 0 | 0 | 0 | 0 | 0 | 0 |
| [mesfile.h](../core/include/arisa32/mesfile.h) | 33 | 0 | 0 | 0 | 0 | 0 | 0 |
| [mesopcode.h](../core/include/arisa32/mesopcode.h) | 123 | 0 | 0 | 0 | 0 | 0 | 0 |
| [messtream.h](../core/include/arisa32/messtream.h) | 38 | 0 | 0 | 0 | 0 | 0 | 0 |
| [movie.h](../core/include/arisa32/movie.h) | 43 | 0 | 0 | 0 | 0 | 0 | 0 |
| [names.h](../core/include/arisa32/names.h) | 9 | 0 | 0 | 0 | 0 | 0 | 0 |
| [resource.h](../core/include/arisa32/resource.h) | 29 | 0 | 0 | 0 | 0 | 0 | 0 |
| [save_screen.h](../core/include/arisa32/save_screen.h) | 101 | 0 | 0 | 0 | 0 | 0 | 0 |
| [scene_audio.h](../core/include/arisa32/scene_audio.h) | 73 | 0 | 0 | 0 | 0 | 0 | 0 |
| [system_menu.h](../core/include/arisa32/system_menu.h) | 107 | 0 | 0 | 0 | 0 | 0 | 0 |
| [voice.h](../core/include/arisa32/voice.h) | 22 | 0 | 0 | 0 | 0 | 0 | 0 |
| [xpcm.h](../core/include/arisa32/xpcm.h) | 22 | 0 | 0 | 0 | 0 | 0 | 0 |
| [circus_vq.h](../core/src/circus_vq.h) | 7 | 0 | 0 | 0 | 0 | 0 | 0 |
| [dc2pc_music.h](../core/src/dc2pc_music.h) | 79 | 0 | 0 | 0 | 0 | 0 | 0 |
| [dc2ty_music.h](../core/src/dc2ty_music.h) | 53 | 0 | 0 | 0 | 0 | 0 | 0 |
