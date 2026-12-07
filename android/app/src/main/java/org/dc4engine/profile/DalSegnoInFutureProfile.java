package org.dc4engine.profile;

import android.graphics.RectF;

import java.io.File;
import java.util.Arrays;
import java.util.List;

/**
 * Dedicated profile for D.S. i.F. -Dal Segno- in Future (MES 0xA1A1).
 * Kept strictly isolated from the original D.S. -Dal Segno- (0x9F9A) profile.
 */
public final class DalSegnoInFutureProfile implements GameProfile {
    public static final String ID = "dsif";
    public static final String DISPLAY_NAME = "D.S. i.F. -Dal Segno- in Future";
    public static final String SAVE_PREFIX = "DSIF";

    @Override
    public String getId() {
        return ID;
    }

    @Override
    public String getDisplayName() {
        return DISPLAY_NAME;
    }

    @Override
    public boolean matches(File dataRoot, String pathLower) {
        if (dataRoot == null && pathLower == null) return false;
        if (hasNativeScenario(dataRoot)) return true;
        String p = GameDataFiles.pathHint(dataRoot, pathLower);
        if (isExcludedGamePath(p)) return false;
        if (dataRoot != null) {
            File parent = dataRoot.getParentFile();
            String[] excludedExes = {"DC4PHDL.exe", "DC4PHLauncher.exe", "DC4.exe", "DC4Launcher.exe", "DSAO.exe"};
            if (GameDataFiles.hasAnyFile(parent, excludedExes) || GameDataFiles.hasAnyFile(dataRoot, excludedExes)) {
                return false;
            }
            File mes = GameDataFiles.mesDir(dataRoot);
            if (GameDataFiles.hasEntryWithPrefix(mes, "dc4_", "dc3_", "dc2_", "dc_")) return false;
        }
        return DalSegnoProfile.isInFuture(dataRoot, pathLower);
    }

    private static boolean isExcludedGamePath(String p) {
        return p.contains("plus harmony") || p.contains("dc4") || p.contains("da capo") || p.contains("d.c.")
                || Dc4Profile.kirikiriTitle(p) != null || p.contains("dc3") || p.contains("dc2")
                || p.contains("dcpc") || p.contains("dcas") || p.contains("dcdx") || p.contains("dsao");
    }

    static boolean hasNativeScenario(File root) {
        if (root == null) return false;
        File mes = GameDataFiles.child(root, "MES");
        if (!mes.isDirectory()) mes = GameDataFiles.child(GameDataFiles.child(root, "AdvData"), "MES");
        return DalSegnoProfile.hasMesVersion(GameDataFiles.child(mes, "main.mes"), 0xA1, 0xA1);
    }

    @Override
    public String getSaveSubdir() {
        return "savedata";
    }

    @Override
    public String getSaveFilePrefix() {
        return SAVE_PREFIX;
    }

    @Override
    public int extractSlotNumber(String name) {
        int slot = NativeSaveFiles.slot(name, SAVE_PREFIX, 3);
        return slot <= 97 ? slot : -1;
    }

    @Override
    public File resolveSlotSaveFile(File dir, int index) {
        return index >= 0 && index < 97 ? NativeSaveFiles.resolve(dir, SAVE_PREFIX, 3, index + 1) : null;
    }

    @Override
    public File resolveQuickSaveFile(File dir) {
        return NativeSaveFiles.resolve(dir, SAVE_PREFIX, 3, 0);
    }

    @Override
    public File resolveLatestSaveCopy(File dir) {
        return NativeSaveFiles.latestCopy(dir, SAVE_PREFIX);
    }

    @Override
    public File resolveAutoSaveFile(File dir) {
        return dir == null ? null : GameDataFiles.child(dir, "DSIF01.dat");
    }

    @Override
    public File[] resolveSaveFiles(File dir, int count) {
        return Arrays.copyOf(NativeSaveFiles.resolveAll(dir, SAVE_PREFIX, 3, Math.min(count, 97)), count + 1);
    }

    @Override
    public File saveTarget(File dir, int slot) {
        return slot >= 0 && slot < 97 ? NativeSaveFiles.target(dir, SAVE_PREFIX, 3, slot + 1) : null;
    }

    @Override
    public boolean isNativeSaveFile(String name) {
        return NativeSaveFiles.accepts(name, SAVE_PREFIX);
    }

    @Override
    public List<String> getStandardScanPaths() {
        return Arrays.asList(
                "Gamehub/DSIF/AdvData",
                "Gamehub/DSIF",
                "Gamehub/D.S. i.F. -Dal Segno- in Future/AdvData",
                "Gamehub/D.S. i.F. -Dal Segno- in Future",
                "Gamehub/Dal Segno in Future/AdvData",
                "Gamehub/Dal Segno in Future",
                "DSIF/AdvData",
                "DSIF/Advdata",
                "DSIF",
                "D.S. i.F. -Dal Segno- in Future/AdvData",
                "Dal Segno in Future/AdvData",
                "Games/DSIF/AdvData",
                "Games/DSIF/Advdata",
                "Games/Dal Segno in Future/AdvData",
                "Download/DSIF/AdvData"
        );
    }

    @Override
    public List<File> getMovieSearchDirs(File dataRoot, String language) {
        return DalSegnoProfile.movieSearchDirs(dataRoot);
    }

    @Override
    public File resolveMovieFile(File dataRoot, String language, String assetName) {
        return DalSegnoProfile.resolveMovie(dataRoot, assetName);
    }

    @Override
    public RectF getActiveFrameRect() {
        return new RectF(0, 0, 1280, 720);
    }
}
