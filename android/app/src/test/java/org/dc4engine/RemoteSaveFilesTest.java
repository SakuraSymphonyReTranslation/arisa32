package org.dc4engine;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Collections;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import static org.junit.Assert.*;

public final class RemoteSaveFilesTest {
    @Rule public final TemporaryFolder files = new TemporaryFolder();

    private File write(File root, String path) throws IOException {
        File file = new File(root, path);
        Files.createDirectories(file.getParentFile().toPath());
        Files.write(file.toPath(), new byte[]{7});
        return file;
    }

    @Test public void deletionClearsSharedLegacyPauseAndSafetyCopiesForOnlyOneRemoteGame() throws Exception {
        File app = files.newFolder();
        GameLibrary.Entry game = GameLibrary.remote(app, "a".repeat(64), "Summer Vacation", "dcsv", Collections.emptyList());
        String root = "games/" + game.id + "/";
        for (String language : new String[]{"jp", "en", "id", "shared", ".merge"}) {
            write(app, root + "saves/" + language + "/DCSV02.dat");
            write(app, root + "saves/" + language + "/DCSV02.dat.arisa");
            write(app, root + "saves/" + language + "/DCSV02.dat.preview.bmp");
            write(app, root + "saves/" + language + "/system01.dat");
        }
        write(app, root + "pause-jp.dc4save");
        File keepUnknown = write(app, root + "saves/shared/user-notes.txt");
        File keepPc = write(app, "pc/AdvData/SaveData/DCSV02.dat");
        File keepLocal = write(app, "games/local/saves/shared/DCSV02.dat");
        File keepOtherRemote = write(app, "games/bridge-" + "b".repeat(64) + "/saves/shared/DCSV02.dat");
        File keepOtherBackup = write(app, "cloud_backups/dcsv_jp_other-target-pre-sync-backup.zip");
        CloudSaveTarget target = CloudSaveTarget.forGame(game, new File(app, root + "saves/shared"));
        File ownBackup = write(app, "cloud_backups/" + CloudSyncManager.backupKey(target) + "-pre-sync-backup.zip");
        assertTrue(RemoteSaveFiles.deleteOnDevice(app, game) >= 22);
        assertFalse(ownBackup.exists());
        for (File kept : new File[]{keepUnknown, keepPc, keepLocal, keepOtherRemote, keepOtherBackup}) {
            assertArrayEquals(kept.toString(), new byte[]{7}, Files.readAllBytes(kept.toPath()));
        }
        assertTrue(SharedSaves.previous(new File(app, root + "saves"), game.profile()).isEmpty());
        assertEquals(Collections.singletonList(keepUnknown), CloudSavePackager.listSaveFiles(
                SharedSaves.prepare(new File(app, root + "saves"), game.profile()), game.profile()));
    }

    @Test public void localOrInvalidGameCannotBePassedToRemoteDeletion() throws Exception {
        GameLibrary.Entry game = new GameLibrary.Entry();
        game.id = "a".repeat(64);
        assertThrows(IOException.class, () -> RemoteSaveFiles.deleteOnDevice(files.getRoot(), game));
        game.remote = true;
        game.id = "bridge-../local";
        assertThrows(IOException.class, () -> RemoteSaveFiles.deleteOnDevice(files.getRoot(), game));
    }

    @Test public void catalogKeepsAccountIdentityAndLanguageWhileBridgeIsDisconnected() throws Exception {
        File root = files.newFolder();
        RemoteSaveCatalog catalog = new RemoteSaveCatalog(root);
        GameLibrary library = new GameLibrary(root);
        GameLibrary.Entry game = GameLibrary.remote(root, "a".repeat(64), "Summer Vacation", "dcsv", Collections.singletonList("id"));
        game.language = "id";
        library.connectPc(Collections.singletonList(game));
        catalog.remember("account-a", library.visibleEntries());
        catalog.remember("account-a", library.visibleEntries());
        library.disconnectPc();
        assertTrue(library.visibleEntries().isEmpty());
        assertEquals(1, catalog.entries("account-a").size());
        GameLibrary.Entry remembered = catalog.entries("account-a").get(0);
        assertTrue(remembered.remote);
        assertEquals(game.id, remembered.id);
        assertEquals(game.profile().getId(), remembered.profile().getId());
        assertEquals("id", remembered.language);
        assertEquals(-1, library.pcIndex(remembered));
        assertTrue(catalog.entries("account-b").isEmpty());
        assertFalse(new File(root, "bridge").exists());
    }
}
