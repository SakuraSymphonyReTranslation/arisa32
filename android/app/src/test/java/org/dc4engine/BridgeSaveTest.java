package org.dc4engine;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GenericCircusProfile;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Collections;
import static org.junit.Assert.*;

public final class BridgeSaveTest {
    @Rule public TemporaryFolder files = new TemporaryFolder();

    private GameLibrary.Entry game(String id, String language) throws IOException {
        GameLibrary.Entry entry = GameLibrary.remote(files.getRoot(), id.repeat(64), "PC game", "dc2pc",
                Collections.singletonList("id"));
        entry.language = language;
        return entry;
    }

    private byte[] backup(GameLibrary.Entry game) throws IOException {
        return backup(game, game.contentId());
    }

    private byte[] backup(GameLibrary.Entry game, String content) throws IOException {
        File folder = files.newFolder();
        for (String name : new String[]{"DC2PC00.dat", "DC2PC02.dat", "DC2PC02.dat.arisa", "DC2PC02.dat.preview.bmp"}) {
            Files.write(new File(folder, name).toPath(), new byte[]{1, 2, 3});
        }
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        SaveArchive.write(bytes, folder, game.id, content, true, null, game.profile());
        return bytes.toByteArray();
    }

    private int restore(byte[] zip, File target, GameLibrary.Entry game) throws IOException {
        return SaveArchive.readForProfile(new ByteArrayInputStream(zip), target, game.id, game.contentId(), game.profile());
    }

    @Test public void reconnectRestoresQuickSaveSlotCompanionAndPreview() throws Exception {
        File folder = files.newFolder();
        byte[] zip = backup(game("a", "id"));
        assertEquals(4, restore(zip, folder, game("a", "id")));
        for (String name : new String[]{"DC2PC00.dat", "DC2PC02.dat", "DC2PC02.dat.arisa", "DC2PC02.dat.preview.bmp"}) {
            assertArrayEquals(new byte[]{1, 2, 3}, Files.readAllBytes(new File(folder, name).toPath()));
        }
    }

    @Test public void oldAndNewBackupsRestoreInEveryLanguage() throws Exception {
        GameLibrary.Entry source = game("a", "id");
        for (String suffix : new String[]{"", "/jp", "/id", "/en"}) {
            byte[] zip = backup(source, source.id + suffix);
            for (String language : new String[]{"jp", "id", "en"}) {
                assertEquals(4, restore(zip, files.newFolder(), game("a", language)));
            }
        }
    }

    @Test public void olderZipRestoresOnlyItsOwnSlotData() throws Exception {
        GameLibrary.Entry source = game("a", "jp");
        File folder = files.newFolder();
        write(folder, "DC2PC00.dat", 7);
        write(folder, "DC2PC00.dat.arisa", 7);
        write(folder, "DC2PC00.preview.bmp", 7);
        write(folder, "DC2PC02.dat.icon", 8);
        write(folder, "DC2PC03.dat", 9);
        write(folder, "DC2PC03.dat.arisa", 9);
        assertEquals(4, restore(backup(source, source.id + "/jp"), folder, game("a", "id")));
        for (String stale : new String[]{"DC2PC00.dat.arisa", "DC2PC00.preview.bmp", "DC2PC02.dat.icon"}) {
            assertFalse(stale, new File(folder, stale).exists());
        }
        assertArrayEquals(new byte[]{1, 2, 3}, Files.readAllBytes(new File(folder, "DC2PC02.dat.arisa").toPath()));
        assertArrayEquals(new byte[]{9}, Files.readAllBytes(new File(folder, "DC2PC03.dat.arisa").toPath()));
        assertEquals(6, folder.list().length);
    }

    @Test public void differentAccountOrInvalidManifestDoesNotReplaceExistingSaves() throws Exception {
        GameLibrary.Entry other = game("b", "id");
        for (byte[] zip : new byte[][]{backup(game("a", "id")), backup(other, other.id + "/unknown"),
                backup(other, game("a", "jp").id + "/jp"), backup(other, null)}) {
            File folder = files.newFolder();
            File current = new File(folder, "DC2PC00.dat");
            Files.write(current.toPath(), new byte[]{9});
            assertThrows(SaveArchive.RemoteBackupMismatch.class, () -> restore(zip, folder, other));
            assertArrayEquals(new byte[]{9}, Files.readAllBytes(current.toPath()));
            assertArrayEquals(new String[]{current.getName()}, folder.list());
        }
    }

    private static File write(File root, String name, int value) throws IOException {
        File file = new File(root, name);
        Files.createDirectories(file.getParentFile().toPath());
        Files.write(file.toPath(), new byte[]{(byte)value});
        assertTrue(file.setLastModified(1700000000000L + value * 10000L));
        return file;
    }

    @Test public void newerSlotAndItsOwnCompanionsWinOnceAndOriginalsRemain() throws Exception {
        GameProfile profile = game("a", "id").profile();
        File root = files.newFolder();
        write(root, ".merge/partial.dat", 9);
        File old = write(root, "jp/DC2PC02.dat", 1);
        write(root, "jp/DC2PC02.dat.arisa", 8);
        write(root, "jp/DC2PC02.preview.bmp", 8);
        write(root, "jp/DC2PC02.dat.icon", 8);
        write(root, "jp/DC2PC00.dat", 6);
        write(root, "id/DC2PC00.dat", 3);
        File latest = write(root, "id/DC2PC02.dat", 4);
        write(root, "id/DC2PC02.dat.arisa", 4);
        write(root, "id/DC2PC02.dat.preview.bmp", 4);
        write(root, "id/slot2.dc4sav", 1);
        write(root, "en/DC2PC03.dat", 3);
        write(root, "en/DC2PC03.png", 3);
        write(root, "en/slot3.dc4sav", 5);
        write(root, "en/slot3.dc4sav.txt", 5);
        write(root, "en/system-profile.dat", 7);
        write(root, "en/ignored.tmp", 7);
        File shared = SharedSaves.prepare(root, profile);
        assertEquals(3, SharedSaves.previous(root, profile).size());
        assertEquals(latest.lastModified(), profile.resolveSlotSaveFile(shared, 0).lastModified());
        assertArrayEquals(new byte[]{1}, Files.readAllBytes(old.toPath()));
        assertArrayEquals(new byte[]{6}, Files.readAllBytes(profile.resolveQuickSaveFile(shared).toPath()));
        for (String name : new String[]{"DC2PC02.dat", "DC2PC02.dat.arisa", "DC2PC02.dat.preview.bmp"}) {
            assertArrayEquals(new byte[]{4}, Files.readAllBytes(new File(shared, name).toPath()));
        }
        for (String name : new String[]{"DC2PC03.dat", "DC2PC03.png", "slot3.dc4sav", "slot3.dc4sav.txt", "system-profile.dat"}) {
            assertTrue(name, new File(shared, name).isFile());
        }
        for (String name : new String[]{"partial.dat", "ignored.tmp", "slot2.dc4sav", "DC2PC02.preview.bmp", "DC2PC02.dat.icon"}) {
            assertFalse(name, new File(shared, name).exists());
        }
        File quick = write(shared, "DC2PC00.dat", 2);
        Files.delete(new File(shared, "DC2PC03.dat").toPath());
        assertEquals(shared, SharedSaves.prepare(root, profile));
        assertArrayEquals(new byte[]{2}, Files.readAllBytes(quick.toPath()));
        assertFalse(new File(shared, "DC2PC03.dat").exists());
    }

    @Test public void writableGameFolderRetainsWholeExistingSlots() throws Exception {
        GameProfile profile = game("a", "id").profile();
        File source = files.newFolder(), target = files.newFolder();
        File existing = write(target, "dc2pc02.dat", 3);
        write(source, "DC2PC02.dat", 7);
        write(source, "DC2PC02.dat.arisa", 7);
        write(source, "DC2PC02.preview.bmp", 7);
        write(target, "slot2.dc4sav", 5);
        write(source, "DC2PC03.dat", 1);
        File quick = write(source, "DC2PC00.dat", 4);
        write(source, "DC2PC00.dat.arisa", 4);
        SharedSaves.migrateMissing(source, target, profile);
        assertArrayEquals(new byte[]{3}, Files.readAllBytes(existing.toPath()));
        assertFalse(new File(target, "DC2PC02.dat.arisa").exists());
        assertFalse(new File(target, "DC2PC02.preview.bmp").exists());
        assertFalse(new File(target, "DC2PC03.dat").exists());
        assertEquals(quick.lastModified(), profile.resolveQuickSaveFile(target).lastModified());
        assertArrayEquals(new byte[]{4}, Files.readAllBytes(new File(target, "DC2PC00.dat.arisa").toPath()));
        assertTrue(quick.exists());
        assertEquals(4, target.list().length);
    }

    @Test public void everyProfileRetainsItsOwnNativeSlotsAndQuickSave() throws Exception {
        int count = 0;
        for (GameProfile profile : GameProfileRegistry.getAllProfiles()) {
            if (GenericCircusProfile.ID.equals(profile.getId())) continue;
            File root = files.newFolder();
            String quick = profile.resolveQuickSaveFile(root).getName();
            assertEquals(profile.getId(), new File(root, quick), profile.saveTarget(root, -1));
            String slot = profile.saveTarget(root, 0).getName();
            write(root, "jp/" + quick, 7);
            write(root, "id/" + quick, 2);
            write(root, "id/" + slot, 3);
            write(root, "en/" + slot, 4);
            File shared = SharedSaves.prepare(root, profile);
            assertArrayEquals(profile.getId(), new byte[]{7}, Files.readAllBytes(profile.resolveQuickSaveFile(shared).toPath()));
            assertArrayEquals(profile.getId(), new byte[]{4}, Files.readAllBytes(profile.resolveSlotSaveFile(shared, 0).toPath()));
            count++;
        }
        assertEquals(17, count);
    }

    @Test public void dalSegnoCompanionBelongsToItsNativeFile() throws Exception {
        GameProfile profile = GameProfileRegistry.getProfileById("dal_segno");
        File root = files.newFolder();
        String primary = profile.saveTarget(root, 0).getName();
        String companion = primary.substring(0, primary.length() - 4) + ".arisa.dat";
        write(root, "en/" + primary, 1);
        write(root, "en/" + companion, 9);
        write(root, "id/" + primary, 4);
        write(root, "id/" + companion, 4);
        File shared = SharedSaves.prepare(root, profile);
        assertArrayEquals(new byte[]{4}, Files.readAllBytes(new File(shared, companion).toPath()));
    }

    @Test public void interruptedArchiveDoesNotInstallPartialSlots() throws Exception {
        GameLibrary.Entry game = game("a", "jp");
        byte[] zip = backup(game);
        File folder = files.newFolder();
        File slot = new File(folder, "DC2PC00.dat");
        Files.write(slot.toPath(), new byte[]{8});
        byte[] partial = Arrays.copyOf(zip, zip.length / 2);
        assertThrows(IOException.class, () -> restore(partial, folder, game));
        assertArrayEquals(new byte[]{8}, Files.readAllBytes(slot.toPath()));
        assertArrayEquals(new String[]{slot.getName()}, folder.list());
    }

    @Test public void localAndRemoteBackupsCannotOverwriteEachOther() throws Exception {
        GameLibrary.Entry remote = game("a", "id");
        GameLibrary.Entry local = game("a", "id");
        local.remote = false;
        local.id = "c".repeat(64);
        local.idFingerprint = "local-id";
        File folder = files.newFolder();
        File slot = new File(folder, "DC2PC00.dat");
        Files.write(slot.toPath(), new byte[]{7});
        byte[] pc = backup(remote);
        byte[] phone = backup(local);
        assertTrue(assertThrows(SaveArchive.RemoteBackupMismatch.class,
                () -> restore(pc, folder, local)).localTarget);
        assertFalse(assertThrows(SaveArchive.RemoteBackupMismatch.class,
                () -> restore(phone, folder, remote)).localTarget);
        assertArrayEquals(new byte[]{7}, Files.readAllBytes(slot.toPath()));
        assertArrayEquals(new String[]{slot.getName()}, folder.list());
        assertEquals(4, restore(phone, folder, local));
    }

    @Test public void remoteExportRequiresANonemptySaveFile() throws Exception {
        GameLibrary.Entry game = game("a", "id");
        File folder = files.newFolder();
        assertFalse(SaveArchive.hasRemoteSaves(folder, game.profile()));
        Files.write(new File(folder, "unused.tmp").toPath(), new byte[]{1});
        File slot = new File(folder, "DC2PC00.dat");
        Files.createFile(slot.toPath());
        assertFalse(SaveArchive.hasRemoteSaves(folder, game.profile()));
        Files.write(slot.toPath(), new byte[]{5});
        assertTrue(SaveArchive.hasRemoteSaves(folder, game.profile()));
    }
}
