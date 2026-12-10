package org.dc4engine.profile;

import android.graphics.RectF;

import java.io.File;
import java.util.List;

public final class DcPlusCommunicationProfile implements GameProfile {
    public static final String ID = "dcpc";
    private static final int FIRST_MANUAL_SAVE = 2;

    @Override public String getId() { return ID; }

    @Override public String getDisplayName() { return GameTitle.byId(ID).displayName; }

    @Override public boolean matches(File dataRoot, String titleOrPath) {
        if (dataRoot == null) return false;
        File mes = GameDataFiles.child(dataRoot, "MES");
        if (!mes.isDirectory()) mes = GameDataFiles.child(GameDataFiles.child(dataRoot, "AdvData"), "MES");
        File main = GameDataFiles.child(mes, "main.mes");
        if (main.isFile()) return GameDataFiles.hasClassicMesVersion(main, 0x2163);
        File originalMes = GameDataFiles.child(GameDataFiles.child(GameDataFiles.gameRoot(dataRoot), "AdvData"), "MES");
        return GameDataFiles.hasClassicMesVersion(GameDataFiles.child(originalMes, "main.mes"), 0x2163);
    }

    @Override public String getSaveSubdir() { return "SaveData"; }
    @Override public String getSaveFilePrefix() { return ID; }

    @Override public int extractSlotNumber(String filename) {
        return NativeSaveFiles.slot(filename, ID, FIRST_MANUAL_SAVE);
    }

    @Override public File resolveSlotSaveFile(File dir, int index) {
        return NativeSaveFiles.resolve(dir, ID, FIRST_MANUAL_SAVE, index + 1);
    }

    @Override public File resolveQuickSaveFile(File dir) {
        return NativeSaveFiles.resolve(dir, ID, FIRST_MANUAL_SAVE, 0);
    }

    @Override public File resolveLatestSaveCopy(File dir) { return NativeSaveFiles.latestCopy(dir, ID); }

    @Override public File resolveAutoSaveFile(File dir) {
        if (dir == null) return null;
        File nativeSave = GameDataFiles.child(dir, "dcpc00.dat");
        return nativeSave.isFile() ? nativeSave : GameProfile.super.resolveAutoSaveFile(dir);
    }

    @Override public File saveTarget(File dir, int index) {
        return NativeSaveFiles.target(dir, ID, FIRST_MANUAL_SAVE, index + 1);
    }

    @Override public File[] resolveSaveFiles(File dir, int count) {
        return NativeSaveFiles.resolveAll(dir, ID, FIRST_MANUAL_SAVE, count);
    }

    @Override public boolean isNativeSaveFile(String filename) {
        return "dcpc-name.dat".equalsIgnoreCase(filename) || "dcpc-system-voice.dat".equalsIgnoreCase(filename)
                || NativeSaveFiles.accepts(filename, ID);
    }

    @Override public List<String> getStandardScanPaths() {
        return GameTitle.byId(ID).getStandardScanPaths();
    }

    @Override public RectF getActiveFrameRect() {
        return new RectF(160, 0, 1120, 720);
    }
}
