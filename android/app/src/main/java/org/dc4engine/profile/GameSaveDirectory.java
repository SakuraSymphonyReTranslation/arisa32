package org.dc4engine.profile;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Selects the game's existing save folder, or creates the profile default. */
public final class GameSaveDirectory {
    private GameSaveDirectory() {}

    /** Copies saves from older APKs without replacing files in the selected folder. */
    public static void migrateDc2pcSnapshots(File advData, File target) throws IOException {
        File source = GameDataFiles.child(
                GameDataFiles.child(advData, "arisa32-saves"), "dc2pc");
        if (source == null || !source.isDirectory() || source.equals(target)) return;
        File[] files = source.listFiles();
        if (files == null) return;
        byte[] buffer = new byte[65536];
        for (File file : files) {
            String name = file.getName().toLowerCase(Locale.ROOT);
            if (!file.isFile() || !(name.matches("(?:slot[0-9]+|quicksave|autosave)\\.dc4sav(?:\\.(?:png|txt|icon))?")
                    || name.equals("system-profile.dat") || name.equals("read-lines.txt"))) continue;
            File dest = GameDataFiles.child(target, file.getName());
            if (dest.exists()) continue;
            File temporary = File.createTempFile(".dc2pc-migrate-", ".tmp", target);
            try {
                try (FileInputStream in = new FileInputStream(file); FileOutputStream out = new FileOutputStream(temporary)) {
                    int count;
                    while ((count = in.read(buffer)) != -1) out.write(buffer, 0, count);
                    out.getFD().sync();
                }
                if (!dest.exists() && !temporary.renameTo(dest))
                    throw new IOException("Cannot migrate save: " + file.getName());
            } finally {
                temporary.delete();
            }
        }
    }

    private static final String[] SAVE_SUBDIR_NAMES = {
        "savedata", "Savedata", "SAVEDATA", "savegame", "Savegame", "SAVEGAME"
    };

    private static void collectSaveCandidates(File baseDir, List<File> out) {
        if (baseDir == null || !baseDir.isDirectory()) return;
        File[] children = baseDir.listFiles();
        if (children == null) return;
        for (File child : children) {
            if (!child.isDirectory()) continue;
            String name = child.getName();
            for (String sub : SAVE_SUBDIR_NAMES) {
                if (name.equalsIgnoreCase(sub) && !out.contains(child)) {
                    out.add(child);
                    break;
                }
            }
        }
    }

    private static long scoreSaveDirectory(File dir) {
        if (dir == null || !dir.isDirectory()) return -1;
        File[] files = dir.listFiles();
        if (files == null) return 0;
        long score = 0;
        for (File f : files) {
            if (!f.isFile() || f.length() == 0) continue;
            String name = f.getName().toLowerCase(Locale.ROOT);
            if (name.equals("system.dat") || name.equals("system01.dat")) {
                score += 1000000L + f.lastModified();
            } else if (name.equals("system-profile.dat")) {
                score += 500000L;
            } else if (name.matches("^(save|dc4|dc3|dc2|dcpc|dcws|dcsv|dcas|ds|quick|auto|qsave).*\\.dat$")) {
                score += 100000L;
            } else if (name.endsWith(".dc4sav")) {
                score += 50000L;
            }
        }
        return score;
    }

    public static File resolve(File gameRoot, File gamePath, File advData) {
        GameProfile detected = GameProfileRegistry.resolveProfile(advData != null ? advData : gameRoot, null);
        if (DalSegnoProfile.isDstEdition(detected.getId())) {
            return dalSegnoAllAgeSaveDirectory(advData != null ? advData : gameRoot, null, "en");
        }
        if (DcPlusCommunicationProfile.isFamily(detected.getId())) {
            File target = dcpcSaveDirectory(advData != null ? advData : gameRoot);
            return target != null && (target.isDirectory() || target.mkdir() || target.isDirectory()) ? target : null;
        }
        List<File> candidates = new ArrayList<>();
        // Priority 1: Inside AdvData (e.g. AdvData/SAVEDATA, AdvData/savedata)
        if (advData != null) {
            collectSaveCandidates(advData, candidates);
        }
        // Priority 2: Outer directory (fallback only if existing saves are already there)
        if (gameRoot != null && !gameRoot.equals(advData)) {
            collectSaveCandidates(gameRoot, candidates);
        }
        if (gamePath != null && !gamePath.equals(gameRoot) && !gamePath.equals(advData)) {
            collectSaveCandidates(gamePath, candidates);
        }

        File bestDir = null;
        long bestScore = -1;
        for (File dir : candidates) {
            long score = scoreSaveDirectory(dir);
            if (score > bestScore) {
                bestScore = score;
                bestDir = dir;
            }
        }

        if (bestDir != null && bestScore > 0) return bestDir;
        if (bestDir != null) return bestDir;

        return profileDirectory(gameRoot, advData, detected);
    }

    public static File dalSegnoAllAgeSaveDirectory(File gamePath, File overlay, String language) {
        File data = DalSegnoProfile.originalDataDir(gamePath);
        if (data == null) return null;
        return checkedDalSegnoAllAgeSaveDir(GameDataFiles.child(data, "savedata"));
    }

    /**
     * Older builds placed Dal Segno All Age Indonesian saves under {@code id_Data/savedata}.
     * Used only for safe one-way migration into {@code AdvData/savedata} and local cleanup.
     */
    public static File legacyDalSegnoAllAgePatchSaveDirectory(File gamePath, File overlay) {
        File data = DalSegnoProfile.originalDataDir(gamePath);
        if (data == null || overlay == null) return null;
        if (!DalSegnoProfile.isOverlayCompatible(data, overlay)
                || !Dc3Profile.isOverlayCompatible(data, overlay)) return null;
        File parent = overlay.getAbsoluteFile().getParentFile();
        if (!GameDataFiles.gameRoot(data.getAbsoluteFile()).equals(parent)
                && !data.getAbsoluteFile().equals(parent)) return null;
        return checkedDalSegnoAllAgeSaveDir(GameDataFiles.child(overlay, "savedata"));
    }

    private static File checkedDalSegnoAllAgeSaveDir(File target) {
        String[] names = target.list();
        if (names == null) return target;
        for (String name : names) {
            String edition = DalSegnoProfile.nativeSaveEdition(name);
            if (edition != null && !DalSegnoProfile.isDstEdition(edition)) return null;
        }
        return target;
    }

    public static File dcpcSaveDirectory(File dataDir) {
        if (dataDir == null) return null;
        File originalData = GameDataFiles.child(GameDataFiles.gameRoot(dataDir), "AdvData");
        File base = originalData.isDirectory() ? originalData : dataDir;
        return GameDataFiles.child(base, GameProfileRegistry.getProfileById(DcPlusCommunicationProfile.ID).getSaveSubdir());
    }

    private static File profileDirectory(File gameRoot, File advData, GameProfile profile) {
        String prefSub = profile.getSaveSubdir();
        if (advData != null) {
            File prefInside = new File(advData, prefSub);
            if (prefInside.isDirectory() || prefInside.mkdirs()) return prefInside;
        }

        if (gameRoot == null) return null;
        File preferred = new File(gameRoot, prefSub);
        if (preferred.isDirectory() || preferred.mkdirs()) return preferred;

        return null;
    }

}
