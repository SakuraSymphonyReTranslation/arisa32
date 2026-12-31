package org.dc4engine;

import java.io.File;
import java.io.IOException;
import java.util.Locale;
import org.dc4engine.profile.GameProfile;

final class RemoteSaveFiles {
    private RemoteSaveFiles() {}

    static int deleteOnDevice(File filesDir, GameLibrary.Entry game) throws IOException {
        if (game == null || !game.remote || !game.id.matches("bridge-[a-f0-9]{64}")) {
            throw new IOException("Invalid Remote Play save destination.");
        }
        File gameRoot = new File(filesDir, "games/" + game.id);
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquire(gameRoot)) {
            return deleteLocked(filesDir, game, gameRoot);
        }
    }

    private static int deleteLocked(File filesDir, GameLibrary.Entry game, File gameRoot) throws IOException {
        File savesRoot = new File(gameRoot, "saves");
        int deleted = 0;
        for (String folder : new String[]{"shared", "jp", "en", "id", ".merge"}) {
            File saves = new File(savesRoot, folder);
            SaveArchive.recover(saves);
            File[] entries = saves.listFiles();
            if (entries == null) continue;
            for (File file : entries) {
                if (!file.isFile() || !isKnownSave(file.getName(), game.profile())) continue;
                if (!file.delete()) throw new IOException("Some Remote Play saves could not be deleted.");
                deleted++;
            }
        }
        for (String language : new String[]{"jp", "en", "id"}) {
            File pause = new File(gameRoot, "pause-" + language + ".dc4save");
            if (pause.isFile()) {
                if (!pause.delete()) throw new IOException("Cannot delete the Remote Play pause state.");
                deleted++;
            }
            for (String folder : new String[]{"shared", language}) {
                CloudSaveTarget target = new CloudSaveTarget(game.id, new File(savesRoot, folder),
                        game.gameTitle != null ? game.gameTitle.id : game.profile().getId(), game.profile(), language);
                deleted += CloudSavePackager.deleteSafetyBackup(filesDir, target);
            }
        }
        return deleted;
    }

    private static boolean isKnownSave(String name, GameProfile profile) {
        String lower = name.toLowerCase(Locale.ROOT);
        if (lower.equals("system.dat") || lower.equals("system01.dat")
                || lower.equals("system-profile.dat") || lower.equals("read-lines.txt")) return true;
        String primary = SaveArchive.primaryName(lower, profile);
        return primary.equals("autosave.dc4sav") || profile.isNativeSaveFile(lower) || profile.isNativeSaveFile(primary)
                || primary.equals("quicksave.dc4sav") || primary.matches("slot[0-9]+\\.dc4sav");
    }
}
