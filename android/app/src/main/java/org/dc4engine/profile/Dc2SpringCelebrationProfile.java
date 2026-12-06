package org.dc4engine.profile;

import android.graphics.RectF;
import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.Arrays;
import java.util.List;

/** Dedicated profile for D.C. II Spring Celebration (MES 0x3B69, 800x600 classic layout, SaveData/DC2SC*.dat). */
public final class Dc2SpringCelebrationProfile implements GameProfile {
    public static final String ID = "dc2sc";

    @Override public String getId() { return ID; }
    @Override public String getDisplayName() { return "D.C. II Spring Celebration ~Da Capo II Spring Celebration~"; }

    @Override public boolean matches(File dataRoot, String titleOrPath) {
        if (dataRoot != null) {
            Boolean verified = matchesDataRoot(dataRoot);
            if (verified != null) return verified;
        }
        String query = GameTitle.normalizeQuery(titleOrPath);
        if (query.contains("dc2sc") || query.contains("\u30b9\u30d7\u30ea\u30f3\u30b0\u30bb\u30ec\u30d6\u30ec\u30a4\u30b7\u30e7\u30f3")
                || query.contains("\u30b9\u30d7\u30ea\u30f3\u30b0 \u30bb\u30ec\u30d6\u30ec\u30a4\u30b7\u30e7\u30f3")) return true;
        return query.contains("spring celebration")
                && (query.contains("da capo 2") || query.contains("da capo ii")
                || query.contains("d.c. ii") || query.contains("d.c.ii"));
    }

    private static Boolean matchesDataRoot(File dataRoot) {
        File mes = GameDataFiles.child(dataRoot, "MES");
        if (!mes.isDirectory()) {
            mes = GameDataFiles.child(GameDataFiles.child(dataRoot, "AdvData"), "MES");
        }
        File title = GameDataFiles.child(mes, "title_01.mes");
        if (title == null || !title.isFile()) return null;
        try (RandomAccessFile in = new RandomAccessFile(title, "r")) {
            long count = Integer.toUnsignedLong(Integer.reverseBytes(in.readInt()));
            long header = 4 + count * 4;
            if (count > 0x100000 || header + 2 > in.length()) return false;
            in.seek(header);
            return in.readUnsignedByte() == 0x69 && in.readUnsignedByte() == 0x3B
                    && GameDataFiles.child(mes, "story_select.mes").isFile()
                    && GameDataFiles.child(mes, "scr_bgm.mes").isFile();
        } catch (IOException ignored) {
            return false;
        }
    }

    @Override public String getSaveSubdir() { return "SaveData"; }
    @Override public String getSaveFilePrefix() { return "DC2SC"; }
    @Override public int extractSlotNumber(String filename) { return NativeSaveFiles.slot(filename, "DC2SC", 1); }
    @Override public File resolveSlotSaveFile(File savesDir, int slotIndex) {
        return NativeSaveFiles.resolve(savesDir, "DC2SC", 1, slotIndex + 1);
    }
    @Override public File resolveQuickSaveFile(File savesDir) {
        return NativeSaveFiles.resolve(savesDir, "DC2SC", 1, 0);
    }
    @Override public File resolveLatestSaveCopy(File savesDir) { return NativeSaveFiles.latestCopy(savesDir, "DC2SC"); }
    @Override public File saveTarget(File savesDir, int slotIndex) {
        return NativeSaveFiles.target(savesDir, "DC2SC", 1, slotIndex < 0 ? 0 : slotIndex + 1);
    }
    @Override public File[] resolveSaveFiles(File savesDir, int count) {
        return NativeSaveFiles.resolveAll(savesDir, "DC2SC", 1, count);
    }
    @Override public boolean isNativeSaveFile(String filename) { return NativeSaveFiles.accepts(filename, "DC2SC"); }
    @Override public List<String> getStandardScanPaths() {
        return Arrays.asList("DC2SC/AdvData", "DC2SC/Advdata", "Games/DC2SC/AdvData",
                "Da Capo II Spring Celebration/AdvData",
                "Da Capo 2 Spring Celebration/AdvData",
                "D.C. II Spring Celebration ~Da Capo II Spring Celebration~/AdvData");
    }
    @Override public RectF getActiveFrameRect() {
        return new RectF(160, 0, 1120, 720);
    }
}
