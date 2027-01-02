# ADV32 profile contract

The canonical catalog for Android and Arisa32 Bridge is `game-profiles.json` in
this repository. Schema version 1 covers identity, display name, support tier,
Remote Play policy, native save prefix and MES dialects.

The catalog contains 29 entries. Eighteen dedicated Android profiles allow Remote
Play. Eleven generic catalog entries explicitly deny it. In particular,
`dconsen`, `dc2fy`, `cdcd`, `cdcd2` and `tpsakura` remain unavailable over Remote Play
because their dedicated Android profiles and native save formats have not been
verified. Existing local detection and Generic Circus behavior remain unchanged.

## Scope

The manifest describes the existing profile implementations. Save readers,
writers, system filenames and compatibility rules continue to live in their
current classes. The `profile-native` kind and `native_prefix` identify a profile's
existing native slot family. They do not enumerate every accepted legacy file
or guarantee interoperability for an untested game edition.

Remote Play validates the policy before creating a library entry or save
directory. Unknown profiles request matching Android and Bridge versions.
Known denied profiles explain the support limitation. This check runs while
reading the catalog and adds no per-frame work or JNI calls.

## Updating the contract

1. Change the manifest and schema here. Verify the profile implementation and
   native save evidence before changing a denied policy.
2. Run the generator and tests below, then commit the Android changes.
3. Copy the two JSON files and the two Python tools to Bridge. Generate its Rust
   metadata and update `profiles/upstream.json` to the full Android commit SHA.
4. Run Bridge's parity tests and submit the coordinated PRs. Its CI checks the
   copied files against that immutable Android commit. Branch deletion does not
   change the pinned source.

```sh
python -B tools/profile_catalog.py java
python -B tools/profile_catalog.py java --check
python -B -m unittest discover -s tools -p test_profile_catalog.py
cd android
./gradlew testDebugUnitTest
```

Generated Java metadata is checked in. Normal Android builds require no Python.
The JVM tests compare all `GameTitle` and registry IDs, allowed profiles, native
prefixes and the manifest hash. CI also checks that the generated file is
current. LF attributes keep byte comparisons stable across Windows and Linux.
