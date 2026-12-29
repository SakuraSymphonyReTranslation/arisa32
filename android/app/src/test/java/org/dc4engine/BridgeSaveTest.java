package org.dc4engine;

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
        File folder = files.newFolder();
        for (String name : new String[]{"DC2PC00.dat", "DC2PC02.dat", "DC2PC02.dat.arisa", "DC2PC02.dat.preview.bmp"}) {
            Files.write(new File(folder, name).toPath(), new byte[]{1, 2, 3});
        }
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        SaveArchive.write(bytes, folder, game.id, game.contentId(), true, null, game.profile());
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

    @Test public void differentLanguageOrAccountDoesNotReplaceExistingSaves() throws Exception {
        byte[] zip = backup(game("a", "id"));
        for (GameLibrary.Entry other : Arrays.asList(game("a", "jp"), game("b", "id"))) {
            File folder = files.newFolder();
            File current = new File(folder, "DC2PC00.dat");
            Files.write(current.toPath(), new byte[]{9});
            assertThrows(SaveArchive.RemoteBackupMismatch.class, () -> restore(zip, folder, other));
            assertArrayEquals(new byte[]{9}, Files.readAllBytes(current.toPath()));
            assertArrayEquals(new String[]{current.getName()}, folder.list());
        }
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
