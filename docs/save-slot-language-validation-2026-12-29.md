# Save/Load title-language verification

## Result on December 29, 2026

D.C.4 Plus Harmony now reads Save/Load titles from the active language's MES
catalogue. Its `0x00ABB6` scripts store captions in a `0x5D` string after
`CONTROL_CAPTION`. The extractor previously missed this pattern. The selected
MES captions now override stale optional INI/EXE tables. Reopen the game after
editing MES files to refresh the title cache. D.C.4 all-age handling is unchanged.

D.C. II Dearest Marriage already had partial translated-title support. The
Save/Load caption path missed its MES caption opcode, and the executable table
could overwrite a caption from the active patch. The supplied Indonesian data
contains `Permulaan yang baru` for `MAR_0101_F1`. The resolver now displays it
when Indonesian is selected. Japanese displays `新しいはじまり`.

This change resolves captions when displaying a slot. Existing saves require
no rewrite. Save paths, save formats, language sharing, and profile-specific
slot numbering remain unchanged. The shared Remote Play save directory
remains the phone's private `files/games/bridge-<ID>/saves/shared/` directory.

The initial caption work started at commit
`b600541c442d49d835c32e0b708b5fb5bf81be0a`. The Plus Harmony follow-up started
at `253a457220b401e41103b3340f6bfd5ffed805e3`, then tagged `v0.8.9`. The user
authorized replacing the public GitHub release.
Release packaging retained version name `0.8.9` and version code `37`. No APK
was installed over the player's application. The Rust Bridge repository was
unchanged.

## Implementation

- The C++ scenario-title extractor recognizes Dearest Marriage's raw `0x44`
  caption opcode. The gameplay opcode mapping remains unchanged. Classic
  D.C. II still uses `0x45` in its scene catalogue.
- Plus Harmony recognizes a raw `0x5D` string only after `CONTROL_CAPTION`
  in MES version `0x00ABB6`. Standalone strings and D.C.4 all-age scripts
  do not use this rule.
- Dearest Marriage and the supported D.C. III fandisks retain bundled Japanese
  originals. Base MES entries fill missing original keys, so a patched base
  installation cannot replace the known Japanese table in Japanese mode.
- Captions in the selected patch's MES have priority. Local INI and patch-folder
  EXE tables supply remaining translations. An explicitly selected Japanese
  overlay can supply Japanese captions.
- The title cache includes the game path, language, overlay, and encoding.
  Changing languages refreshes displayed captions, including Quick Save.
- Patch detection accepts a single nested `AdvData` directory inside a
  language folder or a wrapper named for a patch or translation. Direct MES
  files have priority. Save, backup, cache, and original directories are
  excluded. Ambiguous nested packages are left unselected.
- D.C. II Plus Communication and the D.C. I fandisk title-format rules were
  left unchanged.

## Verification

| Check | Result |
| --- | --- |
| Full desktop build | Passed |
| Registered desktop tests | All 53 passed in the final asset-enabled full run |
| Android debug unit tests | All 41 passed |
| Android debug APK | Built for ARM64 and ARMv7 |
| Android instrumentation test APK | Built after the final test-source changes |
| Java profile checks with supplied game executables | All 1,130 passed |
| Isolated Android slot-caption checks | All 35,195 passed, including 203 synthetic assertions |
| Actual MES through virtual Bridge file reads | Five profiles matched local extraction exactly |
| Whitespace validation | `git diff --check` passed |

The first desktop run passed 51 tests and skipped the two asset-dependent
tests. A follow-up supplied DCSV and DC2TY assets. Both
`dc1_minigame_music_test` and `dc2ty_voice_test` then passed. The final desktop
build and full test run retained those asset paths and passed all 53 tests
without skips.

### Real game data

| Profile | Bundled JP titles | Available ID MES titles | Local and Remote Play resolver branches |
| --- | --- | --- | --- |
| D.C. II Dearest Marriage | 279 | 279 | Passed |
| D.C. III Platinum Partner | 307 | 307 | Passed |
| D.C. III With You | 189 | 179 | Passed, including 10 JP fallback titles |
| D.C. III Dream Days | 190 | 190 | Passed |
| D.C.4 Plus Harmony | 493 | 492 | Passed, including one JP fallback title |

Each resolver branch was checked in the order ID, JP, EN, ID. Real English
patch assets were unavailable. DM and the D.C. III samples checked Japanese
fallback in EN mode. Plus Harmony used its supplied patched base catalogue.
Synthetic fixtures separately checked actual English captions. Every lookup
checked that the isolated save bytes remained unchanged.

The virtual Bridge check compared complete base and patch MES maps against
local reads. Matching map sizes were 279/279 for DM, 307/307 for PP, 179/179
for WY, and 190/190 for DD. WY's additional 10 Japanese fallback entries come
from the bundled table. The maintained `bridge_asset_test` includes a DM
fixture for its caption opcode and translated overlay. Plus Harmony's local
and virtual Bridge base/patch maps matched at 492/492 entries. Its fixtures
check contextual captions, nested patches, English captions, unrelated
scripts, and the separate all-age version.

The supplied Plus Harmony base and Indonesian SCE catalogues are byte-identical
and already translated. All 492 extracted titles matched an independent INI
oracle. Production title extraction does not depend on that INI. This sample
cannot establish clean Japanese base behaviour. Separate synthetic Japanese
and English MES fixtures cover language switching and user edits, including
conflicts with valid stale INI/EXE tables. Each lookup checks save bytes and
the cached Quick Save result.

The bundled Plus Harmony table includes `dc4_nin20190410c` with the title
`気持ちは本物`. That key is absent from the extracted sample catalogue. Its
menu assignment uses 539 while the comparison and transfer use 53. The
resolver retains the bundled Japanese fallback. No game assets were changed.

The DM patch sample was nested at
`id_Data/Da Capo 2 Dearest Marriage INDO PATCH/AdvData`. Its outer MES and
MOVIE directories were empty. Patch-detection tests cover that structure,
direct-MES priority, and ambiguous packages.

### Limits

These checks used the packaged JNI on an ARM64 Android device through
`app_process`. They exercised the real Activity resolver and separate virtual
Bridge file reads. A live paired Remote Play session and a visual Save/Load
interaction were not rerun for this change. The player's application and
save files were untouched.

Bridge currently exposes MES assets, without local INI or EXE title tables.
Remote titles therefore need translated MES captions. A patch that translates
titles only in an INI or EXE can still differ from local playback. The five
real patch samples above supply their translated titles through MES. Native
PC Save/Load behaviour for the classic games was not rechecked at runtime.
The Plus Harmony change preserves their existing resolver rules.

### Remote Play save storage

The active directory is
`/data/user/0/org.dc4engine/files/games/bridge-<ID>/saves/shared/`. The Bridge
save ID includes the Google account owner, game profile, and MAIN.MES hash.
Different accounts therefore use different directories. Returning to the
same account and game reuses its save ID. Patch language does not change it.
JP, EN, and ID share slots within that account and game. Old language
directories remain available for export after migration.

Disconnecting hides Remote Play cards without deleting saves. Signing out
also preserves them. The current Remote Play menu has Export ZIP and Restore
ZIP, with no delete action. The existing local-save deletion commands skip
Remote Play. No save was deleted and no automatic cleanup policy was added.

Remote games bypass the Cloud Save launch and exit hooks. Google sign-in
alone therefore does not back up these saves to Drive. Export ZIP remains
the available Remote Play backup action. Native asset caches and compressed
streaming buffers inspected here are memory-backed and released when the
session ends. They do not copy the entire game into app storage.

### Debug artifact

The verified APK is
`android/app/build/outputs/apk/debug/app-debug.apk`.

Its SHA-256 is
`c2d75b5fcc4ca0ace7c1a98b34cdb7424b0d172961b9942245984db1ffcc3c89`.

### Replacement release packaging

The signed release APK, debug APK, and instrumentation test APK built
successfully after the release-note changes. The existing 41 Android unit
tests remained successful. All 315 release-description parser checks passed
against the bilingual documents. The requested reinstall paragraph and its
English equivalent were removed from the release documents and changelog.

Both application APKs identify as `org.dc4engine`, version `0.8.9`, code `37`,
with minimum API 21, target API 36, ARM64, and ARMv7. Signature verification
passed. The release APK has V1, V2, and V3 signatures and is not debuggable.
Its signing certificate matches the previous public v0.8.9 APK, with SHA-1
`5C:5E:67:2D:43:1D:A8:98:18:33:A8:7D:35:88:F1:90:02:0A:97:F3`.
The debug APK retains the separate debug key.

| Published asset name | Bytes | SHA-256 |
| --- | --- | --- |
| `Arisa32-v0.8.9.apk` | 19,741,155 | `33813c37043294b163cc7b450a30319e53f353a9b2607bd7394900a7fdc341d5` |
| `Arisa32-v0.8.9-debug.apk` | 23,487,962 | `c2d75b5fcc4ca0ace7c1a98b34cdb7424b0d172961b9942245984db1ffcc3c89` |

Build logs, the previous release metadata, and the prior APK used to check
certificate continuity are in `%TEMP%/arisa32-rerelease-089`. APK signing
credentials and game assets are excluded from the commit.

### Temporary fixtures

Automatic approval review rejected the cleanup command with `blocked by policy`.
It provided no more specific reason. The task-owned PC directories remain at
`%TEMP%/arisa32-save-title-089` and `%TEMP%/arisa32-rerelease-089`, containing
logs, copied game samples, test tools, and release artifacts. The device
fixture remains at `/data/local/tmp/arisa32-save-title-3211282f77`. These
fixtures are separate from the player's application data. No deletion was
performed after that rejection.

## Scoped antislop delivery gate

The scope covers caption selection, patch discovery, regression tests,
technical notes, and bilingual release descriptions. It introduces no visual
design, widgets, assets, or game tutorial copy. Visual-only items are outside
this change's scope. This gate does not claim a new visual audit of the entire
application.

| Rule | Status | Evidence |
| --- | --- | --- |
| R-01 gradients | N/A | No visual styling changed. |
| R-02 prose punctuation | PASS | Added documentation and comments contain no em dashes. |
| R-03 mobile layout | N/A | No layout or view dimensions changed. |
| R-04 icons | N/A | No icons added. |
| R-05 composition | N/A | Existing Save/Load composition retained. |
| R-06 typography | N/A | No typography changed. |
| R-07 backgrounds | N/A | No background changed. |
| R-08 arrows | N/A | No decorative arrows added. |
| R-09 badges | N/A | No badges added. |
| R-10 glass | N/A | No surfaces added. |
| R-11 shapes | N/A | Existing widget shapes retained. |
| R-12 shadows | N/A | No shadows added. |
| R-13 glow | N/A | No glow added. |
| R-14 cards | N/A | No cards added or rearranged. |
| R-15 action labels | N/A | No action labels changed. |
| R-16 vocabulary | PASS | Notes describe the extractor, precedence, tests, and limitations directly. |
| R-17 numbers | PASS | Test totals and caption counts come from successful runs. |
| R-18 testimonials | N/A | No testimonials present. |
| R-19 motion | N/A | No animation changed. |
| R-20 identity | N/A | Existing game-specific Save/Load presentation retained. |
| R-21 themes | N/A | No theme changed. |
| R-22 illustrations | N/A | No illustration added. |
| R-23 assets | PASS | Synthetic fixtures remain test-only and no game assets enter the repository. |
| R-24 links | PASS | The added README reference resolves to this report. Release download names match the prepared APKs. |
| R-25 contrast | N/A | No colors or text styles changed. |
| R-26 controls | N/A | No controls added or changed. |
| R-27 states | PASS | Partial or absent translations retain Japanese captions in the tested profiles. |
| R-28 FAQ | N/A | No FAQ added. |
| R-29 palette | N/A | No palette changed. |
| R-30 imitation | N/A | No design generated. |
| R-31 purpose | PASS | The extractor comment documents the differing opcode meanings. |
| R-32 keyboard | N/A | No focus or input handling changed. |
| R-33 source changes | PASS | Product behavior is implemented in maintained Java and C++ source. |
| R-34 theme toggle | N/A | No theme behavior changed. |
| R-35 execution | PASS | Builds, unit tests, and isolated on-device caption checks passed. |
| R-36 claims | PASS | Live-session and unavailable-English-asset limits are explicit above. |
| R-37 direction | N/A | The user's existing game-specific title behavior is preserved without a visual redesign. |
| R-38 content | PASS | The DM example comes from supplied data. Synthetic English captions are identified as fixtures. |
| Liveliness dials | N/A | No visual design generated. |
| Liveliness consistency | N/A | Existing visual treatment retained. |
| Focal points | N/A | Existing Save/Load hierarchy retained. |
| Whitespace | N/A | No view spacing changed. |
| Accent | N/A | No visual accent changed. |
| Identity motif | N/A | Existing native-game presentation retained. |
| Design read | N/A | No new design direction required for caption resolution. |
| C-1 intent | PASS | The changed precedence follows the selected language and supplied patch captions. |
| C-2 function | PASS | Resolver and virtual Bridge paths were exercised with real MES data. |
| C-3 content | PASS | Notes cover the observed bug, changed behavior, and test limits. |
| C-4 resilience | PASS | Tests include cache reuse, language switching, partial patches, and ambiguous packages. |
| C-5 evidence | PASS | Results distinguish real data, synthetic fixtures, and untested interactions. |
| Comment checklist | PASS | Added production comments state specific constraints in one line. No decorative separators or workflow narration added. |
| Copywriting checklist | PASS | Release descriptions preserve existing download guidance, identify the affected games, disclose MES-only remote title lookup, and add no unsupported compatibility claims. |

The scoped gate passes. Visual-only items require no changes for this fix.
