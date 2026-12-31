package org.dc4engine;

import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GenericCircusProfile;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.Properties;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

import static org.junit.Assert.*;

public final class RemoteSaveArchiveTest {
    @Rule public final TemporaryFolder files = new TemporaryFolder();

    private GameLibrary.Entry game(GameProfile profile) throws IOException {
        return GameLibrary.remote(files.getRoot(), "a".repeat(64), "PC game", profile.getId(),
                Collections.singletonList("jp"));
    }

    private byte[] export(File folder, GameLibrary.Entry game) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        SaveArchive.write(bytes, folder, game.id, game.contentId(), true, null, game.profile());
        return bytes.toByteArray();
    }

    private Map<String, byte[]> backup(GameLibrary.Entry game) throws IOException {
        File source = files.newFolder();
        for (String name : new String[]{game.profile().resolveQuickSaveFile(source).getName(),
                game.profile().saveTarget(source, 0).getName(), "system.dat"}) {
            Files.write(new File(source, name).toPath(), new byte[]{11, 22, 33, 44});
        }
        return unpack(export(source, game));
    }

    private int restore(byte[] zip, File folder, GameLibrary.Entry game) throws IOException {
        return SaveArchive.readForProfile(new ByteArrayInputStream(zip), folder, game.id,
                game.contentId(), game.profile());
    }

    private static Map<String, byte[]> unpack(byte[] bytes) throws IOException {
        Map<String, byte[]> entries = new LinkedHashMap<>();
        try (ZipInputStream zip = new ZipInputStream(new ByteArrayInputStream(bytes))) {
            ZipEntry entry;
            while ((entry = zip.getNextEntry()) != null) {
                if (entry.isDirectory()) continue;
                String name = new File(entry.getName().replace('\\', '/')).getName();
                assertNull("Duplicate archive entry " + name, entries.put(name, zip.readAllBytes()));
            }
        }
        return entries;
    }

    private static byte[] pack(Map<String, byte[]> entries) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream zip = new ZipOutputStream(bytes)) {
            for (Map.Entry<String, byte[]> file : entries.entrySet()) {
                ZipEntry entry = new ZipEntry(file.getKey());
                CRC32 crc = new CRC32();
                crc.update(file.getValue());
                entry.setMethod(ZipEntry.STORED);
                entry.setSize(file.getValue().length);
                entry.setCrc(crc.getValue());
                zip.putNextEntry(entry);
                zip.write(file.getValue());
                zip.closeEntry();
            }
        }
        return bytes.toByteArray();
    }

    private static Properties manifest(Map<String, byte[]> entries) throws IOException {
        Properties manifest = new Properties();
        manifest.load(new ByteArrayInputStream(entries.get("manifest.properties")));
        return manifest;
    }

    private static void property(Map<String, byte[]> entries, String key, String value) throws IOException {
        Properties manifest = manifest(entries);
        if (value == null) manifest.remove(key);
        else manifest.setProperty(key, value);
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        manifest.store(bytes, null);
        entries.put("manifest.properties", bytes.toByteArray());
    }

    private void assertRejectedWithoutChanges(byte[] archive, GameLibrary.Entry game) throws IOException {
        File target = files.newFolder();
        File existing = game.profile().saveTarget(target, 0);
        Files.write(existing.toPath(), new byte[]{9, 8, 7});
        assertThrows(IOException.class, () -> restore(archive, target, game));
        assertArrayEquals(new byte[]{9, 8, 7}, Files.readAllBytes(existing.toPath()));
        assertArrayEquals(new String[]{existing.getName()}, target.list());
    }

    @Test public void pcCanAddTwoSlotsWithAnOlderCountInEveryProfile() throws Exception {
        int checked = 0;
        for (GameProfile profile : GameProfileRegistry.getAllProfiles()) {
            if (GenericCircusProfile.ID.equals(profile.getId())) continue;
            GameLibrary.Entry game = game(profile);
            Map<String, byte[]> archive = backup(game);
            assertEquals(profile.getId(), "3", manifest(archive).getProperty("file_count"));
            File target = files.newFolder();
            archive.put(profile.saveTarget(target, 1).getName(), new byte[]{4, 5});
            archive.put(profile.saveTarget(target, 2).getName(), new byte[]{6, 7});
            byte[] zip = pack(archive);
            byte[] original = zip.clone();
            assertEquals(profile.getId(), 5, restore(zip, target, game));
            assertArrayEquals(original, zip);
            for (Map.Entry<String, byte[]> file : archive.entrySet()) {
                if (file.getKey().equals("manifest.properties")) continue;
                assertArrayEquals(profile.getId() + "/" + file.getKey(), file.getValue(),
                        Files.readAllBytes(new File(target, file.getKey()).toPath()));
            }
            Map<String, byte[]> exported = unpack(export(target, game));
            assertEquals("5", manifest(exported).getProperty("file_count"));
            assertEquals(manifest(archive).getProperty("game"), manifest(exported).getProperty("game"));
            assertEquals(profile.getId(), manifest(exported).getProperty("profile"));
            checked++;
        }
        assertEquals(18, checked);
    }

    @Test public void dcasSevenFilesRestoreWithTheOriginalThreeFileManifest() throws Exception {
        GameLibrary.Entry game = game(GameProfileRegistry.getProfileById("dcas"));
        Map<String, byte[]> archive = backup(game);
        archive.put("DCAS00.dat", new byte[]{5});
        archive.put("dcas-name.dat", new byte[]{6});
        archive.put("dcas-system-voice.dat", new byte[]{7});
        archive.put("read-lines.txt", new byte[]{8});
        assertEquals("3", manifest(archive).getProperty("file_count"));
        assertEquals(7, restore(pack(archive), files.newFolder(), game));
    }

    @Test public void fewerFilesOrMissingCountUseActualPayloadAndKeepOtherSlots() throws Exception {
        GameLibrary.Entry game = game(GameProfileRegistry.getProfileById("dc4"));
        for (String count : new String[]{"3", null}) {
            Map<String, byte[]> archive = backup(game);
            File target = files.newFolder();
            String slot = game.profile().saveTarget(target, 0).getName();
            archive.keySet().removeIf(name -> !name.equals("manifest.properties") && !name.equals(slot));
            property(archive, "file_count", count);
            File other = game.profile().saveTarget(target, 4);
            Files.write(other.toPath(), new byte[]{9});
            assertEquals(1, restore(pack(archive), target, game));
            assertArrayEquals(new byte[]{9}, Files.readAllBytes(other.toPath()));
            assertEquals("2", manifest(unpack(export(target, game))).getProperty("file_count"));
        }
    }

    @Test public void identityChecksRemainRequiredWhenCountsDiffer() throws Exception {
        GameLibrary.Entry game = game(GameProfileRegistry.getProfileById("dcas"));
        for (String key : new String[]{"format", "game", "content", "profile"}) {
            for (String value : new String[]{"different", null}) {
                Map<String, byte[]> archive = backup(game);
                archive.put("DCAS03.dat", new byte[]{6});
                property(archive, key, value);
                assertRejectedWithoutChanges(pack(archive), game);
            }
        }
        Map<String, byte[]> archive = backup(game);
        archive.put("DC403.dat", new byte[]{6});
        assertRejectedWithoutChanges(pack(archive), game);
    }

    @Test public void nativePcArchivesWithoutManifestWorkLocallyAndRemotelyForEveryProfile() throws Exception {
        for (GameProfile profile : GameProfileRegistry.getAllProfiles()) {
            if (GenericCircusProfile.ID.equals(profile.getId())) continue;
            GameLibrary.Entry game = game(profile);
            Map<String, byte[]> archive = backup(game);
            archive.remove("manifest.properties");
            archive.remove(profile.resolveQuickSaveFile(files.getRoot()).getName());
            byte[] zip = pack(archive);
            for (boolean remote : new boolean[]{false, true}) {
                File target = files.newFolder();
                if (remote) assertEquals(profile.getId(), 2, restore(zip, target, game));
                else assertEquals(profile.getId(), 2, SaveArchive.readForProfile(
                        new ByteArrayInputStream(zip), target, "local-game", "jp", profile));
                Properties exported = manifest(unpack(export(target, game)));
                assertEquals(profile.getId(), exported.getProperty("profile"));
                assertEquals("2", exported.getProperty("file_count"));
            }
        }
    }

    @Test public void localManifestsAlsoRefreshCountsAfterPcPlayInEveryProfile() throws Exception {
        for (GameProfile profile : GameProfileRegistry.getAllProfiles()) {
            if (GenericCircusProfile.ID.equals(profile.getId())) continue;
            File source = files.newFolder();
            String slot = profile.saveTarget(source, 0).getName();
            Files.write(new File(source, slot).toPath(), new byte[]{1, 2});
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            SaveArchive.write(bytes, source, "local-game", "jp", true, null, profile);
            Map<String, byte[]> archive = unpack(bytes.toByteArray());
            assertEquals("1", manifest(archive).getProperty("file_count"));
            archive.put(profile.saveTarget(source, 1).getName(), new byte[]{3});
            archive.put(profile.saveTarget(source, 2).getName(), new byte[]{4});
            File target = files.newFolder();
            assertEquals(profile.getId(), 3, SaveArchive.readForProfile(new ByteArrayInputStream(pack(archive)),
                    target, "local-game", "jp", profile));
            bytes.reset();
            SaveArchive.write(bytes, target, "local-game", "jp", true, null, profile);
            assertEquals("3", manifest(unpack(bytes.toByteArray())).getProperty("file_count"));
        }
    }

    private static byte[] systemData(String profile) {
        int size;
        switch (profile) {
            case "dcpc": size = 0x6D4; break;
            case "dcws": case "dcsv": size = 0x714; break;
            case "dcas": size = 0x724; break;
            case "dc2ty": size = 0x738; break;
            case "dc2fl": size = 0x7F0; break;
            case "dc2sc": size = 0x928; break;
            case "dc2pc": size = 0xCF4; break;
            case "dc3pp": size = 0x3C8C; break;
            case "dc2dm": size = 0x3D64; break;
            case "dal_segno": case "dalsegno_steam_adult": case "dalsegno_all_age": size = 0x4D18; break;
            case "dc3wy": size = 0x4D20; break;
            case "dsif": size = 0x5364; break;
            case "dc3dd": size = 0x536C; break;
            case "dc4": case "dc4ph": size = 0x5378; break;
            default: throw new AssertionError(profile);
        }
        byte[] bytes = new byte[size];
        bytes[8] = 8;
        bytes[0x10] = 1;
        bytes[0x100] = 1;
        return bytes;
    }

    private static String systemFilename(String profile) {
        return profile.equals("dcws") || profile.equals("dcsv") ? "system01.dat" : "system.dat";
    }

    @Test public void systemDataWithoutAnySlotsWorksLocallyRemotelyAndFromFolders() throws Exception {
        for (GameProfile profile : GameProfileRegistry.getAllProfiles()) {
            if (GenericCircusProfile.ID.equals(profile.getId())) continue;
            GameLibrary.Entry game = game(profile);
            String name = systemFilename(profile.getId());
            byte[] system = systemData(profile.getId());
            byte[] archive = pack(Collections.singletonMap(name, system));
            for (boolean remote : new boolean[]{false, true}) {
                File target = files.newFolder();
                assertEquals(profile.getId(), 1, SaveArchive.readForProfile(new ByteArrayInputStream(archive),
                        target, remote ? game.id : "local-game", remote ? game.contentId() : "jp", profile));
                assertArrayEquals(system, Files.readAllBytes(new File(target, name).toPath()));
                Properties metadata = manifest(unpack(export(target, game)));
                assertEquals(profile.getId(), metadata.getProperty("profile"));
                assertEquals("1", metadata.getProperty("file_count"));
            }
            File source = files.newFolder();
            Files.write(new File(source, name).toPath(), system);
            File folderTarget = files.newFolder();
            assertEquals(profile.getId(), 1, SaveArchive.importDirectory(source, folderTarget, profile));
            assertArrayEquals(system, Files.readAllBytes(new File(source, name).toPath()));
            assertEquals(profile.getId(), 1, SaveArchive.importTree(null, null, source, files.newFolder(), profile));
        }
    }

    @Test public void sharedSystemFormatsRetainAllCompatibleCandidates() throws Exception {
        File source = files.newFolder();
        File system = new File(source, "system.dat");
        Files.write(system.toPath(), systemData("dal_segno"));
        assertEquals(new java.util.HashSet<>(Arrays.asList("dal_segno", "dalsegno_steam_adult", "dalsegno_all_age")),
                GameProfileRegistry.nativeSystemProfileIds(system));
        Files.write(system.toPath(), systemData("dc4"));
        assertEquals(new java.util.HashSet<>(Arrays.asList("dc4", "dc4ph")),
                GameProfileRegistry.nativeSystemProfileIds(system));
    }

    @Test public void invalidOrForeignSystemDataCannotReplaceProgress() throws Exception {
        GameProfile profile = GameProfileRegistry.getProfileById("dcas");
        GameLibrary.Entry game = game(profile);
        byte[] invalidFlags = systemData("dcas");
        invalidFlags[0xD4] = 2;
        byte[] invalidHeader = systemData("dcas");
        Arrays.fill(invalidHeader, 0, 4, (byte)255);
        for (byte[] bytes : new byte[][]{invalidFlags, invalidHeader, systemData("dal_segno"),
                Arrays.copyOf(systemData("dcas"), 0x723)}) {
            assertRejectedWithoutChanges(pack(Collections.singletonMap("system.dat", bytes)), game);
        }
        File source = files.newFolder();
        Files.write(new File(source, "system.dat").toPath(), systemData("dal_segno"));
        File target = files.newFolder();
        File original = new File(target, "system.dat");
        Files.write(original.toPath(), new byte[]{9});
        assertThrows(IOException.class,
                () -> SaveArchive.importTree(null, null, source, target, profile));
        assertArrayEquals(new byte[]{9}, Files.readAllBytes(original.toPath()));
        assertArrayEquals(new String[]{"system.dat"}, target.list());
    }

    @Test public void originalPcArchiveWithoutManifestWorksLocallyAndRemotely() throws Exception {
        String sample = System.getenv("ARISA_PC_SAVE_ARCHIVE");
        org.junit.Assume.assumeTrue(sample != null);
        String profileId = System.getenv("ARISA_PC_SAVE_ARCHIVE_PROFILE");
        GameProfile profile = GameProfileRegistry.getProfileById(profileId == null ? "dcpc" : profileId);
        byte[] archive = Files.readAllBytes(new File(sample).toPath());
        Map<String, byte[]> original = unpack(archive);
        assertFalse(original.containsKey("manifest.properties"));
        GameLibrary.Entry game = game(profile);
        for (boolean remote : new boolean[]{false, true}) {
            File target = files.newFolder();
            assertEquals(original.size(), SaveArchive.readForProfile(new ByteArrayInputStream(archive),
                    target, remote ? game.id : "local-game", remote ? game.contentId() : "jp", profile));
            for (Map.Entry<String, byte[]> file : original.entrySet()) {
                assertArrayEquals(file.getKey(), file.getValue(),
                        Files.readAllBytes(new File(target, file.getKey()).toPath()));
            }
            Map<String, byte[]> exported = unpack(export(target, game));
            Properties metadata = manifest(exported);
            assertEquals(profile.getId(), metadata.getProperty("profile"));
            assertEquals(Integer.toString(original.size()), metadata.getProperty("file_count"));
            for (Map.Entry<String, byte[]> file : original.entrySet())
                assertArrayEquals(file.getKey(), file.getValue(), exported.get(file.getKey()));
        }
        assertArrayEquals(archive, Files.readAllBytes(new File(sample).toPath()));
    }

    @Test public void originalNativeSystemSamplesCanBeImportedWithoutSlots() throws Exception {
        String samples = System.getenv("ARISA_NATIVE_SYSTEM_SAMPLES");
        org.junit.Assume.assumeTrue(samples != null);
        for (String line : Files.readAllLines(new File(samples).toPath())) {
            if (line.trim().isEmpty()) continue;
            String[] item = line.split("=", 2);
            GameProfile profile = GameProfileRegistry.getProfileById(item[0]);
            File source = new File(item[1]);
            byte[] original = Files.readAllBytes(source.toPath());
            assertTrue(profile.getId() + " native system structure",
                    GameProfileRegistry.nativeSystemProfileIds(source).contains(profile.getId()));
            GameLibrary.Entry game = game(profile);
            File target = files.newFolder();
            assertEquals(profile.getId(), 1, restore(pack(Collections.singletonMap(source.getName(), original)), target, game));
            assertArrayEquals(original, Files.readAllBytes(new File(target, source.getName()).toPath()));
            assertArrayEquals(original, Files.readAllBytes(source.toPath()));
        }
    }

    @Test public void originalRemoteBackupUsesActualPayloadCount() throws Exception {
        String sample = System.getenv("ARISA_REMOTE_SAVE_SAMPLE");
        org.junit.Assume.assumeTrue(sample != null);
        File source = new File(sample);
        byte[] original = Files.readAllBytes(source.toPath());
        Map<String, byte[]> entries = unpack(original);
        Properties metadata = manifest(entries);
        GameProfile profile = GameProfileRegistry.getProfileById(metadata.getProperty("profile"));
        int payloads = entries.size() - 1;
        assertNotEquals(Integer.toString(payloads), metadata.getProperty("file_count"));
        File target = files.newFolder();
        String game = metadata.getProperty("game");
        String content = metadata.getProperty("content");
        assertEquals(payloads, SaveArchive.readForProfile(new ByteArrayInputStream(original), target, game, content, profile));
        for (Map.Entry<String, byte[]> entry : entries.entrySet()) {
            if (entry.getKey().equals("manifest.properties")) continue;
            assertArrayEquals(entry.getKey(), entry.getValue(), Files.readAllBytes(new File(target, entry.getKey()).toPath()));
        }
        ByteArrayOutputStream exported = new ByteArrayOutputStream();
        SaveArchive.write(exported, target, game, content, true, null, profile);
        assertEquals(Integer.toString(payloads), manifest(unpack(exported.toByteArray())).getProperty("file_count"));
        assertArrayEquals(original, Files.readAllBytes(source.toPath()));
    }

    @Test public void folderImportsIdentifyNativePcSavesAndKeepSourceFiles() throws Exception {
        for (GameProfile profile : GameProfileRegistry.getAllProfiles()) {
            if (GenericCircusProfile.ID.equals(profile.getId())) continue;
            File source = files.newFolder();
            File saveData = new File(source, "SaveData");
            assertTrue(saveData.mkdir());
            String slot = profile.saveTarget(saveData, 0).getName();
            Files.write(new File(saveData, slot).toPath(), new byte[]{1, 2});
            Files.write(new File(saveData, "system.dat").toPath(), new byte[]{3, 4});
            File target = files.newFolder();
            assertEquals(profile.getId(), 2, SaveArchive.importDirectory(source, target, profile));
            assertArrayEquals(new byte[]{1, 2}, Files.readAllBytes(new File(target, slot).toPath()));
            assertArrayEquals(new byte[]{1, 2}, Files.readAllBytes(new File(saveData, slot).toPath()));
            assertArrayEquals(new byte[]{3, 4}, Files.readAllBytes(new File(saveData, "system.dat").toPath()));
        }
    }

    @Test public void unidentifiedProgressAndForeignNativeFilesNeedCorrectIdentity() throws Exception {
        GameLibrary.Entry game = game(GameProfileRegistry.getProfileById("dcas"));
        for (Map<String, byte[]> archive : Arrays.asList(
                Collections.singletonMap("system.dat", new byte[]{1}),
                Collections.singletonMap("DC403.dat", new byte[]{1}))) {
            assertRejectedWithoutChanges(pack(archive), game);
        }
    }

    @Test public void duplicateManifestOrSlotsAndEmptyPayloadCannotReplaceSaves() throws Exception {
        GameLibrary.Entry game = game(GameProfileRegistry.getProfileById("dcas"));
        Map<String, byte[]> archive = backup(game);
        archive.put("nested/MANIFEST.properties", archive.get("manifest.properties"));
        assertRejectedWithoutChanges(pack(archive), game);
        archive = backup(game);
        archive.put("nested/dcas02.DAT", new byte[]{6});
        assertRejectedWithoutChanges(pack(archive), game);
        archive = backup(game);
        archive.replaceAll((name, bytes) -> name.equals("manifest.properties") ? bytes : new byte[0]);
        assertRejectedWithoutChanges(pack(archive), game);
    }

    @Test public void truncatedDirectoryAndCorruptPayloadCannotReplaceSaves() throws Exception {
        GameLibrary.Entry game = game(GameProfileRegistry.getProfileById("dcas"));
        byte[] zip = pack(backup(game));
        int directory = find(zip, new byte[]{0x50, 0x4b, 1, 2});
        assertTrue(directory > 0);
        assertRejectedWithoutChanges(Arrays.copyOf(zip, directory), game);
        int payload = find(zip, new byte[]{11, 22, 33, 44});
        assertTrue(payload > 0);
        assertRejectedWithoutChanges(Arrays.copyOf(zip, payload + 2), game);
        zip[payload] ^= 1;
        assertRejectedWithoutChanges(zip, game);
    }

    private static int find(byte[] bytes, byte[] needle) {
        for (int i = 0; i <= bytes.length - needle.length; ++i) {
            int j = 0;
            while (j < needle.length && bytes[i + j] == needle[j]) ++j;
            if (j == needle.length) return i;
        }
        return -1;
    }
}
