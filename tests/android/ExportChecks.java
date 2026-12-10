package org.dc4engine;

import java.io.*;
import java.nio.file.Files;
import java.util.*;
import java.util.zip.*;
import org.dc4engine.profile.DalSegnoInFutureProfile;
import org.dc4engine.profile.DalSegnoProfile;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;

/** Standalone export checks; no Android runtime or game assets required. */
public final class ExportChecks {
    private static boolean companion(String name) {
        String lower = name.toLowerCase(Locale.ROOT);
        return lower.endsWith(".dat.arisa") || lower.endsWith(".arisa.dat");
    }
    private static int assertions;
    private static void check(boolean value, String message) {
        assertions++;
        if (!value) throw new AssertionError(message);
    }
    private static Map<String, byte[]> unpack(byte[] bytes) throws IOException {
        Map<String, byte[]> entries = new LinkedHashMap<>();
        try (ZipInputStream zip = new ZipInputStream(new ByteArrayInputStream(bytes))) {
            ZipEntry entry;
            while ((entry = zip.getNextEntry()) != null) entries.put(entry.getName(), zip.readAllBytes());
        }
        return entries;
    }

    private static byte[] pack(Map<String, byte[]> entries) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream zip = new ZipOutputStream(bytes)) {
            for (Map.Entry<String, byte[]> entry : entries.entrySet()) {
                zip.putNextEntry(new ZipEntry(entry.getKey()));
                zip.write(entry.getValue());
                zip.closeEntry();
            }
        }
        return bytes.toByteArray();
    }

    private static void checkRejectedArchive(File target, GameProfile profile, byte[] archive,
                                             Map<String, byte[]> existing, String label) throws IOException {
        boolean rejected = false;
        try {
            SaveArchive.readForProfile(new ByteArrayInputStream(archive), target, "harmony-en", "en", profile);
        } catch (IOException expected) { rejected = true; }
        check(rejected, label + " is rejected");
        check(target.list().length == existing.size(), label + " leaves the save folder intact");
        for (Map.Entry<String, byte[]> entry : existing.entrySet()) {
            check(Arrays.equals(entry.getValue(), Files.readAllBytes(new File(target, entry.getKey()).toPath())),
                    label + " preserves " + entry.getKey());
        }
    }

    private static void checkProfileArchiveImports(File root) throws IOException {
        GameProfile harmony = GameProfileRegistry.getProfileById("dc4ph");
        GameProfile allAge = GameProfileRegistry.getProfileById(DalSegnoProfile.ALL_AGE_ID);
        File target = Files.createDirectory(new File(root, "harmony-target").toPath()).toFile();
        byte[] original = {1, 2};
        byte[] replacement = {3, 4};
        Map<String, byte[]> existing = Map.of("system.dat", original, "system-profile.dat", original,
                "read-lines.txt", original, "DC4PHDL03.dat", original);
        for (Map.Entry<String, byte[]> entry : existing.entrySet()) {
            Files.write(new File(target, entry.getKey()).toPath(), entry.getValue());
        }

        File foreign = Files.createDirectory(new File(root, "foreign-harmony-archive").toPath()).toFile();
        Files.write(new File(foreign, "system.dat").toPath(), replacement);
        ByteArrayOutputStream tagged = new ByteArrayOutputStream();
        SaveArchive.write(tagged, foreign, "dal-segno-en", "en", true, null, allAge);
        File fresh = Files.createDirectory(new File(root, "harmony-empty-target").toPath()).toFile();
        checkRejectedArchive(fresh, harmony, tagged.toByteArray(), Collections.emptyMap(), "Dal Segno backup in empty Plus Harmony folder");
        checkRejectedArchive(target, harmony, tagged.toByteArray(), existing, "Dal Segno settings-only backup");

        Map<String, byte[]> legacy = new LinkedHashMap<>();
        legacy.put("system.dat", replacement);
        legacy.put("system-profile.dat", replacement);
        legacy.put("read-lines.txt", replacement);
        checkRejectedArchive(target, harmony, pack(legacy), existing, "unidentified settings-only ZIP");
        for (String filename : new String[]{"AdvData/SAVEDATA/DSAO03.dat", "AdvData\\SAVEDATA\\dsT03.arisa.dat",
                "DSIF03.dat", "DC403.dat"}) {
            legacy.put(filename, replacement);
            checkRejectedArchive(target, harmony, pack(legacy), existing, "legacy ZIP containing " + filename);
            legacy.remove(filename);
        }

        legacy.put("AdvData/SAVEDATA/dc4phdl03.dat", replacement);
        legacy.put("DSAO03.dat", replacement);
        checkRejectedArchive(target, harmony, pack(legacy), existing, "mixed Plus Harmony and Dal Segno ZIP");
        legacy.remove("DSAO03.dat");
        String foreignManifest = "format=arisa32-saves-1\nedition=" + allAge.getId() + "\n";
        legacy.put("manifest.properties", foreignManifest.getBytes(java.nio.charset.StandardCharsets.US_ASCII));
        checkRejectedArchive(target, harmony, pack(legacy), existing, "legacy Dal Segno manifest after matching slot");
        legacy.put("manifest.properties", "format=arisa32-saves-1\ngame=harmony-jp\ncontent=jp\n"
                .getBytes(java.nio.charset.StandardCharsets.US_ASCII));
        check(SaveArchive.readForProfile(new ByteArrayInputStream(pack(legacy)), target, "harmony-en", "en", harmony) == 4,
                "legacy Plus Harmony ZIP imports with a different script fingerprint");
        check(Arrays.equals(Files.readAllBytes(new File(target, "DC4PHDL03.dat").toPath()), replacement),
                "native save with different case replaces the same slot");
        check(Arrays.equals(Files.readAllBytes(new File(target, "system.dat").toPath()), replacement),
                "matching Plus Harmony slot authorizes the accompanying system data");

        Map<String, byte[]> legacySettings = Map.of("system.dat", original, "manifest.properties",
                "format=arisa32-saves-1\ngame=harmony-en\n".getBytes(java.nio.charset.StandardCharsets.US_ASCII));
        check(SaveArchive.readForProfile(new ByteArrayInputStream(pack(legacySettings)),
                target, "harmony-en", "en", harmony) == 1, "legacy settings-only ZIP with the same game identity imports");
        check(Arrays.equals(Files.readAllBytes(new File(target, "system.dat").toPath()), original),
                "legacy settings restored before testing a new backup");

        ByteArrayOutputStream sameTitle = new ByteArrayOutputStream();
        SaveArchive.write(sameTitle, foreign, "harmony-jp", "jp", true, null, harmony);
        check(SaveArchive.readForProfile(new ByteArrayInputStream(sameTitle.toByteArray()),
                target, "harmony-en", "en", harmony) == 1, "same-title settings backup works across translations");
    }
    private static void checkImportFailures(File root) throws IOException {
        File source = Files.createDirectory(new File(root, "folder-import").toPath()).toFile();
        File nested = Files.createDirectory(new File(source, "SaveData").toPath()).toFile();
        File dest = Files.createDirectory(new File(root, "folder-import-target").toPath()).toFile();
        byte[] original = {1, 2};
        byte[] replacement = {3, 4};
        Files.write(new File(nested, "DC401.dat").toPath(), replacement);
        Files.write(new File(source, "DC401.dat").toPath(), original);
        Files.write(new File(source, "DC402.dat").toPath(), original);
        Files.createFile(new File(nested, "DC403.dat").toPath());
        File blocked = Files.createDirectory(new File(dest, "DC404.dat").toPath()).toFile();
        File retained = new File(blocked, "retained");
        Files.write(retained.toPath(), original);
        Files.write(new File(nested, "DC404.dat").toPath(), replacement);

        check(SaveArchive.importDirectory(source, dest) == 2, "only committed folder imports count");
        check(Arrays.equals(Files.readAllBytes(new File(dest, "DC401.dat").toPath()), replacement),
                "nested save wins over the duplicate at the root");
        check(Arrays.equals(Files.readAllBytes(new File(dest, "DC402.dat").toPath()), original),
                "root save is imported after a blocked file");
        check(!new File(dest, "DC403.dat").exists(), "empty saves are skipped");
        check(Arrays.equals(Files.readAllBytes(retained.toPath()), original),
                "failed folder replacement retains destination data");

        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream zip = new ZipOutputStream(bytes)) {
            zip.putNextEntry(new ZipEntry(blocked.getName()));
            zip.write(replacement);
        }
        boolean failed = false;
        try {
            SaveArchive.read(new ByteArrayInputStream(bytes.toByteArray()), dest, null, null);
        } catch (IOException expected) {
            failed = true;
        }
        check(failed && Arrays.equals(Files.readAllBytes(retained.toPath()), original),
                "failed archive replacement retains destination data");
        check(dest.list((dir, name) -> name.endsWith(".tmp")).length == 0,
                "failed imports clean up their temporary files");
    }

    private static void checkDalSegnoTransfers(File root) throws IOException {
        GameProfile allAge = GameProfileRegistry.getProfileById(DalSegnoProfile.ALL_AGE_ID);
        GameProfile uncensored = GameProfileRegistry.getProfileById(DalSegnoProfile.ID);
        GameProfile dsif = GameProfileRegistry.getProfileById(DalSegnoInFutureProfile.ID);
        File source = new File(root, "all-age-saves");
        File target = new File(root, "other-edition-saves");
        check(source.mkdir() && target.mkdir(), "create separate Dal Segno save folders");
        Files.write(new File(source, "system.dat").toPath(), new byte[]{1});
        Files.write(new File(source, "DST05.dat").toPath(), new byte[]{2});
        Files.write(new File(source, "DST05.arisa.dat").toPath(), new byte[]{3});
        File system = new File(target, "system.dat");
        Files.write(system.toPath(), new byte[]{9});
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        SaveArchive.write(bytes, source, "all-age", "english", true, null, allAge);
        SaveArchive.write(new ByteArrayOutputStream(), source, "all-age", "english", false, null, allAge);

        boolean rejected = false;
        try {
            SaveArchive.readForProfile(new ByteArrayInputStream(bytes.toByteArray()), target, "uncensored", "english", uncensored);
        } catch (IOException expected) { rejected = true; }
        check(rejected && Files.readAllBytes(system.toPath())[0] == 9 && target.list().length == 1,
                "foreign archive cannot replace shared system data");

        rejected = false;
        try {
            SaveArchive.importDirectory(source, target, uncensored);
        } catch (IOException expected) { rejected = true; }
        check(rejected && Files.readAllBytes(system.toPath())[0] == 9 && target.list().length == 1,
                "foreign PC folder cannot replace shared system data");
        File sequel = new File(root, "sequel-saves");
        File legacy = new File(root, "sequel-legacy-saves");
        check(sequel.mkdir() && legacy.mkdir(), "create DSIF save folders");
        File sequelSystem = new File(sequel, "system.dat");
        Files.write(sequelSystem.toPath(), new byte[]{7});
        Files.write(new File(legacy, "system.dat").toPath(), new byte[]{8});
        rejected = false;
        try {
            SaveArchive.readForProfile(new ByteArrayInputStream(bytes.toByteArray()), sequel, "sequel", "japanese", dsif);
        } catch (IOException expected) { rejected = true; }
        check(rejected && Files.readAllBytes(sequelSystem.toPath())[0] == 7,
                "All Age cannot replace DSIF progress");
        check(SaveArchive.importDirectory(legacy, sequel, dsif) == 1 && Files.readAllBytes(sequelSystem.toPath())[0] == 8,
                "DSIF still imports legacy system-only folders");
        check(SaveArchive.readForProfile(new ByteArrayInputStream(bytes.toByteArray()), target,
                "all-age", "indonesian", allAge) == 3 && Files.readAllBytes(system.toPath())[0] == 1 &&
                new File(target, "DST05.arisa.dat").isFile(), "same edition can transfer between languages");
        File install = new File(root, "steam-install");
        File nested = Files.createDirectories(new File(install, "AdvData/savedata").toPath()).toFile();
        Files.write(new File(nested, "DST05.dat").toPath(), new byte[]{4});
        check(SaveArchive.importDirectory(install, target, allAge) == 1 &&
                Files.readAllBytes(new File(target, "DST05.dat").toPath())[0] == 4,
                "import finds the Steam save folder inside AdvData");
    }

    public static void main(String[] args) throws Exception {
        File root = Files.createTempDirectory("arisa-export-check-").toFile();
        try {
            File saves = new File(root, "saves"); check(saves.mkdir(), "create isolated save folder");
            Map<String, byte[]> source = new LinkedHashMap<>();
            for (String name : new String[]{"DC2PC03.dat", "DC2PC03.dat.arisa", "DC403.dat", "DC403.DAT.ARISA",
                    "DC4PHDL03.dat", "DC4PHDL03.dat.arisa", "DC403.dat.icon", "DC403.png", "DC403.txt",
                    "DC2DM00.dat", "DC2DM01.dat", "DC2DM01.dat.arisa", "DC2DM01.png",
                    "dc2ty00.dat", "dc2ty02.dat", "dc2ty02.dat.arisa", "dc2ty02.dat.icon", "dc2ty02.png",
                    "system.dat", "system-profile.dat", "read-lines.txt", "slot1.dc4sav", "quicksave.dc4sav",
                    "autosave.dc4sav", "slot1.dc4sav.png", "slot1.dc4sav.txt", "DSAO03.dat", "DSAO03.arisa.dat", "DSAO02.DAT.ARISA"}) {
                byte[] bytes = ("fixture:" + name).getBytes(java.nio.charset.StandardCharsets.UTF_8);
                source.put(name, bytes); Files.write(new File(saves, name).toPath(), bytes);
            }
            Files.write(new File(saves, "readme.txt").toPath(), new byte[]{1});
            Files.write(new File(saves, "DC403.dat.arisa.tmp").toPath(), new byte[]{1});
            check(new File(saves, "folder.dat").mkdir(), "create non-file fixture");
            for (boolean include : new boolean[]{true, false}) {
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                int expected = source.size() - (include ? 0 : 7);
                int[] updates = {0}, lastCompleted = {-1};
                SaveArchive.write(out, saves, "game", "content", include, (name, completed, total) -> {
                    check(total == expected, "progress counts only exported files");
                    check(completed >= lastCompleted[0] && completed <= total, "progress is monotonic and bounded");
                    if (name != null) check(include || !companion(name), "progress excludes omitted companions");
                    else check(completed == total, "completion follows successful archive close");
                    lastCompleted[0] = completed; updates[0]++;
                });
                Map<String, byte[]> entries = unpack(out.toByteArray());
                check(entries.size() == expected + 1, "archive contains selected files and manifest only");
                Properties manifest = new Properties();
                manifest.load(new ByteArrayInputStream(entries.get("manifest.properties")));
                check(String.valueOf(include).equals(manifest.getProperty("arisa_companions")), "manifest records chosen mode");
                check("arisa32-saves-1".equals(manifest.getProperty("format")), "archive format remains compatible");
                for (Map.Entry<String, byte[]> file : source.entrySet()) {
                    boolean omitted = !include && companion(file.getKey());
                    check(omitted ? !entries.containsKey(file.getKey()) : Arrays.equals(file.getValue(), entries.get(file.getKey())), "selected file bytes: " + file.getKey());
                    check(Arrays.equals(file.getValue(), Files.readAllBytes(new File(saves, file.getKey()).toPath())), "export preserves original: " + file.getKey());
                }
                check(updates[0] > 0 && lastCompleted[0] == expected, "progress reaches completion");
                File restored = new File(root, include ? "with" : "without");
                check(SaveArchive.read(new ByteArrayInputStream(out.toByteArray()), restored, "game", "content") == expected, "both archive modes import into a fresh directory");
                for (Map.Entry<String, byte[]> file : source.entrySet()) {
                    File target = new File(restored, file.getKey());
                    boolean omitted = !include && companion(file.getKey());
                    check(omitted ? !target.exists() : Arrays.equals(file.getValue(), Files.readAllBytes(target.toPath())), "restored file bytes: " + file.getKey());
                }
            }
            ByteArrayOutputStream legacy = new ByteArrayOutputStream();
            SaveArchive.write(legacy, saves, "game", "content");
            check(unpack(legacy.toByteArray()).containsKey("DC403.DAT.ARISA"), "default API keeps companions");
            File onlyCompanion = new File(root, "only-companion"); check(onlyCompanion.mkdir(), "create companion-only fixture");
            Files.write(new File(onlyCompanion, "DC403.dat.arisa").toPath(), new byte[]{1});
            ByteArrayOutputStream empty = new ByteArrayOutputStream();
            boolean rejected = false;
            try { SaveArchive.write(empty, onlyCompanion, null, null, false, null); }
            catch (IOException expected) { rejected = true; }
            check(rejected && empty.size() == 0, "filtered empty export fails before writing an archive");
            boolean[] completed = {false};
            rejected = false;
            try {
                SaveArchive.write(new OutputStream() {
                    @Override public void write(int value) throws IOException { throw new IOException("destination full"); }
                }, saves, null, null, true, (name, done, total) -> { if (name == null) completed[0] = true; });
            } catch (IOException expected) { rejected = true; }
            check(rejected && !completed[0], "failed destination never reports completion");
            checkImportFailures(root);
            checkDalSegnoTransfers(root);
            checkProfileArchiveImports(root);
            System.out.println("PASS: " + assertions + " export and import checks");
        } finally { SaveArchive.removeTree(root); }
    }
}
