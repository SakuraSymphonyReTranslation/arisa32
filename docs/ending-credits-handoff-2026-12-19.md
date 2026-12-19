# Handoff: Audit & Rencana Perbaikan Ending Credits Lintas Profil (2026-12-19)

> **Status: SELESAI (v0.8.6)** — Seluruh Tahap 1, Tahap 2, dan Tahap 3 di bawah ini telah diimplementasikan (`core/src/scene_endings.cpp`, `core/src/scene.cpp`, `core/src/mesvm.cpp`, `core/src/mesopcode.cpp`) dan lulus uji regresi desktop (`credits_test`, `scene_test`, `mesopcode_test`, `mesvm_test`, `dc2dm_ending_test`, `dc2ty_menu_test`, `media_test`, `system_menu_test`).

Dokumen ini merangkum hasil audit menyeluruh pemutaran ending / credit scene pada seluruh profil game yang didukung Arisa32, agar pengerjaan implementasi bisa langsung dilanjutkan pada sesi berikutnya tanpa mengulang investigasi.

---

## 1. Status Working Tree Saat Ini (Sudah Selesai, Belum Di-commit)

Baseline Git terakhir: `v0.8.5` (`ad83740`, `versionCode 33`).
Perubahan lokal pada working tree saat ini sudah selesai dibangun, diuji (`scene_test` lulus, APK debug terpasang di perangkat `10DF1N05QN000H8`), dan mencakup:
1. Perbaikan `system.dat` & title background D.C. II To You (`dc2ty`).
2. Ukuran font dialog (`18`–`22`, live apply) untuk semua judul non-D.C.1.
3. Cloud Save folder-agnostic restore & fallback lintas bahasa (`CloudSavePackager.java`, `CloudSyncManager.java`, `CloudSaveUi.java`).
4. Penyatuan folder save Dal Segno (`AdvData/savedata`) & judul skenario adaptif bahasa.
5. Perbaikan Config (voice tidak terpotong, slider presisi, fade-in) & Music Mode scroll/pilihan pada D.C. III Platinum Partner (`dc3pp`).
6. Render penuh teks dialog saat Skip aktif (`arisa32_jni.cpp`, `sdl_desktop/main.cpp`).
7. Fallback glyph font `PretendardJP-Bold.ttf` (`─`/`━` → `―`/`—`, `〇`/`◎` → `○`, `♫` → `♪`).
8. Transisi break `EFF.CRX`/`EFFBREAK.CRX` (`16, 4` / `16, 5`) saat Scenario Replay (DC2DM, DC3PP, DC3WY, DC3DD) & perbaikan UI nyangkut saat pilih skenario DC3DD/DC3WY.
9. Perbaikan Skip & akses tombol Config saat Scenario Replay DC2DM (`var(99, 30)` / `var(99, 28)` polarity + `:option` diizinkan).
10. Perbaikan Config D.C.P.C.: hilangkan kedip JP→EN saat fade-in (`prepare_classic_transition` mengompositkan `dc2pc_scene_buttons_`) & bar oranye slider `Screen Fade Speed` (`configure_dcpc_slider`: cek `button.slider_stops.back() == 0`).

> **Catatan:** Jangan menyentuh file untracked pra-sesi (`docs/codex-handoff-2026-12-09.md`, `docs/dalsegno-*.png`, `docs/dalsegno-patch-id-2026-11-28.md`, `docs/dcpc-*.md`, `save-screen-test-data/`).

---

## 2. Lokasi Aset Game Uji (PC & HP)

- **PC (`E:\Games\`)**:
  - `Da Capo Plus Communication` (`dcpc`)
  - `DC2PC` / `Da Capo 2 Plus Communication All Age` (`dc2pc`)
  - `DC2SC` (`dc2sc`)
  - `DC2TY` (`dc2ty`)
  - `DC2FL` (`dc2fl`)
  - `DC3WY` (`dc3wy`)
  - `DC3DD` (`dc3dd`)
  - `DSIF` (`dsif`)
- **HP (`adb -s 10DF1N05QN000H8`, `/sdcard/Gamehub/`)**:
  - `DC2DM`, `DC2TY`, `DC3DD`, `DC3PP`, `DC3WY`, `Da Capo 2 Fall in Love`, `Da Capo 2 Spring Celebration`, `Da Capo 4`, `Da Capo Plus Communication`, `Da capo 2 Plus Communication`.
- **Tidak terpasang saat audit**: `D.S. -Dal Segno-` (base / All Age).

---

## 3. Hasil Audit Ending / Credit Scene Semua Profil

Engine Circus memakai 3 mekanisme ending:
1. **Video `.mpg`** (`Opcode::MOVIE`)
2. **Slideshow CRX ber-skrip** (skrip `.mes` mengganti `GRP/ED/*.CRX` / `GRP/STAFF/*.CRX` + `WAIT` + BGM ending)
3. **Renderer scroll native (`SYSTEM_SERVICE`)** di executable asli game.

### Ringkasan Matriks

| Profil | Ending Heroine / Rute | Grand Ending / Staff Roll | Status Saat Ini |
|---|---|---|---|
| **DC2SC** (`0x3B69`) | `38 "movie\end_aft.mpg"`, `end_drm.mpg`, `end_umb.mpg` | Sama (semua video) | **Jalan penuh** via `MoviePlayer` |
| **DC2DM** (`0x9D72`) | *(Grand Ending tunggal)* | `med.mes` → `1B 208` / `1B 209` (`GED.PCK`, `GEDANIME.PCK`, `ANIME00..14.PCK`, `photo.CRX`) | **Jalan penuh** (`core/src/scene_dc2dm_ending.cpp`) |
| **DC4 / DC4PH** (`0xAAB6`/`0xABB6`) | `ed_*.mes`: slideshow 9 CRX (`ed_xxx_01..09.CRX`) + loop `99[250]` | `med.mes` → `bank3[0]=125`, `1E 9, 0` (`GRP/ED/ED.PCK`, 22 hal `1280×720`/`721`) | Grand Ending **jalan penuh**; Heroine **kena bug `var(99, 250)`** |
| **DC2TY** (`0x5F69`) | `ed_ajs/mhr/myu/sgk.mes`: slideshow 11 CRX (`end_xxx_01..11.CRX`) + loop `99[250]` | *(tidak ada `1C`)* | Slideshow jalan; **kena bug `var(99, 250)`** |
| **DC2PC** (`0x9969`) | `ed_*.mes`: slideshow 18–25 CRX (`ed_xxx_01..25.CRX`) + loop `99[250]` | `gend*.mes` → `1C 10, 0` + `1C 11, 1..4` + `1C 11, 0` (`gend_01..31.CRX`, `gend_rno/skr/snb`) | Heroine **kena bug `var(99, 250)`**; Grand Ending **BELUM** (`0x1C` = `UNKNOWN`) |
| **DCPC** (`0x2163`) | `roll_*.mes`: slideshow CRX (`staff\ea01..` + overlay `emoji01..12` via `53`/`52`) + `12 <n>, 4` + loop `99[250]` | `STAFF.mes` → `1D 10, 0` + `1D 11, 0` (`staff2_01..12.CRX`) | Heroine **kena bug `99[250]`** & `12 <n>, 4` belum armed-timer; `STAFF.mes` **BELUM** (`1D 10/11` diabaikan) |
| **DC3PP** (`0x9872`) | `ed_aoi/hmn/rcc/sra/srr.mes`: slideshow 14 CRX (`ED_XXX_01..14.CRX`) + `32 3, "end_skip"` + loop `99[250]` | `med.mes` → `2C 20, "ED\GED.PCK"` (19 hal `1024×600`) + `05 89, 2` + **`1C 210, 0`** | Heroine **kena bug `99[250]` + `0x32` skip tidak dipetakan**; Grand Ending **BELUM** (`1C 210` belum ada) |
| **DC2FL** (`0x9C69`) | `med.mes` → **`1C 11, 1`** (CRX di `GRP/ED/aft\|drm\|ask\|etc\|koi`, dipilih via `var(3, 50)`) | `ed.mes` → **`1C 11, 0`** (`GRP/ED/ged.CRX`, `gend.CRX`) | **BELUM** (`0x1C` = `UNKNOWN`, semua credit dilewati) |
| **DC3WY** (`0xA09F`) | `med.mes` → **`1C 9, 0`** (`ED.PCK` 23 hal `562×576` + `EDxxx01/02.PCK` 6 hal `1024×576` + `EDBACK.CRX`, pilih via `var(5, 10)`) | Sama | **BELUM** (`start_credits` hanya terima DC4 `1280×720/721` + `var(3, 0)` detik) |
| **DC3DD** (`0xA5A8`) | `med.mes` → **`1D 9, 0`** (tanpa `ED.PCK`; per-heroine `EDxxx.PCK` 21 hal `1024×576` + `EDxxx01/02.PCK` 10 hal `1024×576` + `EDBACK.CRX`, pilih via `var(5, 10)`) | Sama | **BELUM** (`ED.PCK` tidak ada + `var(3, 0)` bukan detik) |
| **DSIF** (`0xA1A1`) | `ed.mes` → **`1D 9, 0`** (`ed.PCK` 17 hal `1024×720` + `edam/hd/hm/io/ne.PCK` 5 hal `745×720` + `ed*list.PCK` 7 hal `536×720` + `edcharbase/edgdback/gedback01/edlast.CRX`) | Sama | **BELUM** (`start_credits` menolak dimensi `1024×720` + `var(3, 0)` bukan detik) |
| **Dal Segno (base/AA)** | Belum diperiksa (aset tidak ada di PC/HP) | Belum ada renderer khusus di core selain DC4 `start_credits()` | **Perlu verifikasi aset & skrip** |

---

## 4. Detail Akar Masalah yang Ditemukan di Kode Core

### A. Bug Universal `var(99, 250)` (Status BGM Selesai) di `SceneRunner`
- Semua ending slideshow (`DC4`/`DC4PH` `ed_*.mes`, `DC3PP` `ed_*.mes`, `DC2PC` `ed_*.mes`, `DC2TY` `ed_*.mes`, `DCPC` `roll_*.mes` & `STAFF.mes`) mengakhiri sequence dengan loop:
  ```text
  next:
    COMPARE bank 99[250] == 0
    IF true:
      WAIT 3, 0
      JUMP "next"
    END IF
  JUMP "cont"
  ```
- Saat ini di `core/src/`, `var(99, 250)` hanya diset di `SystemMenu` (`core/src/system_menu.cpp:3081, 3088`) dan `dc3pp_music_` (`core/src/scene_dc3series.cpp:334, 365`).
- `SceneRunner` & `MesVm::read_variable(99, 250)` **tidak pernah** mengembalikan/menulis `1` ketika BGM one-shot (`PLAY_BGM_ONCE` / mode `2`) pada channel 0 selesai diputar.
- Akibatnya, setelah slide terakhir dan lagu selesai, ending tertahan di loop `next:` selamanya hingga pemain tap untuk skip.
- **Catatan perbaikan:** Cek juga apakah `MesVm` sebaiknya membaca status `!bgm_playing` secara dinamis di `read_variable(99, 250)` (mirip `kDcpcVoiceIdleIndex = 249` di `core/src/mesvm.cpp:415`) atau disinkronkan di `SceneRunner::update()` saat BGM non-loop berhenti, dengan tetap menjaga kompatibilitas test Music Mode (`dc2ty_menu_test`, `dc3pp_music`).

### B. `DC3PP` `0x32` (`INPUT_SKIP_TARGET`) Belum Dipetakan
- Di `DC3PP` `ed_aoi.mes`..`ed_srr.mes`:
  - `32 3, "end_skip"` / `32 2, "end_skip"` (baris 42–53)
  - `32 3, "cont"` / `32 2, "cont"` (baris 1179–1186)
  - `32 3, ""` / `32 2, ""` (baris 1289–1292)
- Di `core/src/mesopcode.cpp:555-620`, raw opcode `0x32` di profil `dc3pp` masih `Opcode::UNKNOWN` (belum dipetakan ke `Opcode::INPUT_SKIP_TARGET`).
- Selain itu, cek `DC2PC`/`DC2TY`/`DCPC` penanganan `3B "end_skip"` / `3C "end_skip"` / `3D "end0"` agar tap selama ending slideshow (jika `var(100, 28) != 0` atau sudah di akhir `cont`) melompat dengan benar.

### C. `DCPC` `WAIT 12 <n>, 4` & `STAFF.mes` (`1D 10/11`)
- `roll_*.mes` memakai `12 0, 4` (arm timer) lalu `12 75, 4`, `12 23, 4`, dst. Saat ini `dispatch_dcpc_command` (`core/src/scene.cpp:1484-1499`) belum membedakan flag `p2 & 4` (armed timer reference) seperti `classic_dc2()` (`core/src/scene.cpp:1821-1851`).
- `STAFF.mes` memakai `1D 10, 0` (mulai/persiapan scroll `staff2_01..12`) dan `1D 11, 0` (jalur scroll). `case 0x1D:` di `core/src/scene.cpp:1507-1509` saat ini hanya menangani `c.p1 == 1`.

### D. Renderer Native `SYSTEM_SERVICE` yang Belum Diimplementasikan
1. **`DC3PP` Grand Ending (`1C 210, 0`)**:
   - `med.mes`: `2C 20, "ED\GED.PCK"` → `05 89, 2` → `1C 210, 0` → `SYSTEM\GDLOGO`.
   - `GED.PCK`: 19 halaman CRX ukuran `1024×600`.
   - Reverse-engineer fungsi `1C 210` di `DC3PP.EXE` (ada di `/sdcard/Gamehub/DC3PP/DC3PP.EXE`) untuk kecepatan scroll, hold, dan skip flag.
2. **`DC3WY` (`1C 9, 0`) & `DC3DD` (`1D 9, 0`)**:
   - Keduanya memakai `SYSTEM_SERVICE p1 == 9` di `med.mes`, tetapi bukan format DC4 (`1280×720` + `var(3, 0)` detik).
   - `DC3WY`: `ED.PCK` (`562×576`, 23 hal) + `EDxxx01/02.PCK` (`1024×576`, 6 hal) + `EDBACK.CRX`, rute dipilih dari `var(5, 10)` (dan BGM 273 vs 271).
   - `DC3DD`: per-heroine `EDxxx.PCK` (`1024×576`, 21 hal) + `EDxxx01/02.PCK` (`1024×576`, 10 hal) + `EDBACK.CRX`, rute dipilih dari `var(5, 10)` (BGM 283 vs 282).
   - Reverse-engineer handler service `9` di `DC3WY.exe` (`E:\Games\DC3WY\`) dan `DC3DD.exe` (`E:\Games\DC3DD\`).
3. **`DSIF` (`1D 9, 0`)**:
   - `ed.mes`: `1D 9, 0`, aset `ed.PCK` (`1024×720`, 17 hal) + per-heroine `edam/hd/hm/io/ne.PCK` (`745×720`, 5 hal) + `ed*list.PCK` (`536×720`, 7 hal) + `edcharbase/edgdback/gedback01/edlast.CRX`.
   - Reverse-engineer handler service `9` di `DSIF.exe` (`E:\Games\DSIF\`).
4. **`DC2PC` (`1C 10, 0` / `1C 11, 1..4` / `1C 11, 0`)**:
   - `gend.mes`, `gend_rno.mes`, `gend_s.mes`, `gend_snb.mes` memakai 31 CRX (`gend_01..31`, `gend_rno_01..31`, `gend_skr_01..31`, `gend_snb_01..31`).
   - Reverse-engineer handler `0x1C` (sub-kode `10` dan `11`) di `DC2PC.exe` (`E:\Games\DC2PC\`).
5. **`DC2FL` (`1C 11, 1` & `1C 11, 0`)**:
   - `med.mes` (`1C 11, 1`, memakai `GRP/ED/aft|drm|ask|etc|koi` berdasarkan `var(3, 50)`) dan `ed.mes` (`1C 11, 0`, memakai `GRP/ED/ged.CRX`/`gend.CRX`).
   - Reverse-engineer handler `0x1C` (sub-kode `11`) di `DC2FL.exe` (`E:\Games\DC2FL\`).

---

## 5. Urutan Pengerjaan yang Disarankan untuk Sesi Berikutnya

1. **Tahap 1 (Quick Win — berdampak ke 5+ game sekaligus):**
   - Perbaiki `var(99, 250)` (BGM one-shot selesai) di `SceneRunner` / `MesVm` + uji regresi `ed_asa.mes`, `ed_aoi.mes`, `ed_otm.mes`, `ed_ajs.mes`, `roll_a.mes` sampai selesai natural tanpa infinite loop.
   - Petakan `0x32` → `Opcode::INPUT_SKIP_TARGET` untuk `dc3pp` di `core/src/mesopcode.cpp` & cek skip ending `DC2PC`/`DC2TY`/`DCPC`.
   - Perbaiki timer `12 <n>, 4` pada `DCPC`.
2. **Tahap 2 (Renderer `.PCK` modern — pola mirip `scene_dc2dm_ending.cpp` / `draw_credits`):**
   - `DC3PP` (`1C 210, 0`, `GED.PCK`)
   - `DC3WY` (`1C 9, 0`) & `DC3DD` (`1D 9, 0`)
   - `DSIF` (`1D 9, 0`)
3. **Tahap 3 (Renderer CRX klasik `0x1C` / `0x1D`):**
   - `DC2PC` (`gend*.mes`, `1C 10/11`)
   - `DC2FL` (`med.mes` & `ed.mes`, `1C 11`)
   - `DCPC` (`STAFF.mes`, `1D 10/11`)
4. **Tahap 4 (Opsional jika aset tersedia):**
   - Verifikasi `D.S. -Dal Segno-` (base / All Age).
