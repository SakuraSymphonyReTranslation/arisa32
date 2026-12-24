package org.dc4engine.profile;

import android.graphics.RectF;

import java.io.File;
import java.util.List;

/** Shared profile behavior for D.C. 1-series titles (D.C.P.C., White Season, Summer Vacation). */
abstract class Dc1BaseProfile implements GameProfile {
    private static final int FIRST_MANUAL_SAVE = 2;

    protected abstract int[] classicMesVersions();

    @Override public String getDisplayName() {
        return GameTitle.byId(getId()).displayName;
    }

    @Override public boolean matches(File dataRoot, String titleOrPath) {
        if (dataRoot == null) return false;
        File mes = GameDataFiles.child(dataRoot, "MES");
        if (!mes.isDirectory()) mes = GameDataFiles.child(GameDataFiles.child(dataRoot, "AdvData"), "MES");
        File main = GameDataFiles.child(mes, "main.mes");
        if (main.isFile()) return matchesAnyVersion(main);
        File originalMes = GameDataFiles.child(GameDataFiles.child(GameDataFiles.gameRoot(dataRoot), "AdvData"), "MES");
        return matchesAnyVersion(GameDataFiles.child(originalMes, "main.mes"));
    }

    private boolean matchesAnyVersion(File script) {
        for (int version : classicMesVersions()) {
            if (GameDataFiles.hasClassicMesVersion(script, version)) return true;
        }
        return false;
    }

    @Override public String getSaveSubdir() { return "SaveData"; }

    @Override public int extractSlotNumber(String filename) {
        return NativeSaveFiles.slot(filename, getSaveFilePrefix(), FIRST_MANUAL_SAVE);
    }

    @Override public File resolveSlotSaveFile(File dir, int index) {
        return NativeSaveFiles.resolve(dir, getSaveFilePrefix(), FIRST_MANUAL_SAVE, index + 1);
    }

    @Override public File resolveQuickSaveFile(File dir) {
        return NativeSaveFiles.resolve(dir, getSaveFilePrefix(), FIRST_MANUAL_SAVE, 0);
    }

    @Override public File resolveLatestSaveCopy(File dir) {
        return NativeSaveFiles.latestCopy(dir, getSaveFilePrefix());
    }

    @Override public File resolveAutoSaveFile(File dir) {
        if (dir == null) return null;
        File nativeSave = GameDataFiles.child(dir, getSaveFilePrefix() + "00.dat");
        return nativeSave.isFile() ? nativeSave : GameProfile.super.resolveAutoSaveFile(dir);
    }

    @Override public File saveTarget(File dir, int index) {
        return NativeSaveFiles.target(dir, getSaveFilePrefix(), FIRST_MANUAL_SAVE, index + 1);
    }

    @Override public File[] resolveSaveFiles(File dir, int count) {
        return NativeSaveFiles.resolveAll(dir, getSaveFilePrefix(), FIRST_MANUAL_SAVE, count);
    }

    @Override public boolean isNativeSaveFile(String filename) {
        String id = getId();
        return (id + "-name.dat").equalsIgnoreCase(filename)
                || (id + "-system-voice.dat").equalsIgnoreCase(filename)
                || NativeSaveFiles.accepts(filename, getSaveFilePrefix());
    }

    @Override public List<String> getStandardScanPaths() {
        return GameTitle.byId(getId()).getStandardScanPaths();
    }

    @Override public RectF getActiveFrameRect() {
        return new RectF(160, 0, 1120, 720);
    }
}
