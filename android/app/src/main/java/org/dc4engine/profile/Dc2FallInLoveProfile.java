package org.dc4engine.profile;

import android.graphics.RectF;
import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

/** Dedicated profile for D.C. II Fall in Love (MES 0x9C69, 800x600 classic layout, SaveData/DC2FL*.dat). */
public final class Dc2FallInLoveProfile implements GameProfile {
    public static final String ID = "dc2fl";

    @Override public String getId() { return ID; }
    @Override public String getDisplayName() { return "D.C. II Fall in Love ~Da Capo II Fall in Love~"; }

    @Override public boolean matches(File dataRoot, String titleOrPath) {
        if (dataRoot != null) {
            Boolean verified = matchesDataRoot(dataRoot);
            if (verified != null) return verified;
        }
        String query = GameTitle.normalizeQuery(titleOrPath);
        if (query.contains("dc2fl") || query.contains("\u30d5\u30a9\u30fc\u30ea\u30f3\u30e9\u30d6")
                || query.contains("\u30d5\u30a9\u30fc\u30a4\u30f3\u30e9\u30d6")) return true;
        return query.contains("fall in love")
                && (query.contains("da capo 2") || query.contains("da capo ii")
                || query.contains("d.c. ii") || query.contains("d.c.ii"));
    }

    private static Boolean matchesDataRoot(File dataRoot) {
        File mes = GameDataFiles.child(dataRoot, "MES");
        if (!mes.isDirectory()) {
            mes = GameDataFiles.child(GameDataFiles.child(dataRoot, "AdvData"), "MES");
        }
        File main = GameDataFiles.child(mes, "main.mes");
        if (main == null || !main.isFile()) return null;
        try (RandomAccessFile in = new RandomAccessFile(main, "r")) {
            long count = Integer.toUnsignedLong(Integer.reverseBytes(in.readInt()));
            long header = 4 + count * 4;
            if (count > 0x100000 || header + 2 > in.length()) return false;
            in.seek(header);
            return in.readUnsignedByte() == 0x69 && in.readUnsignedByte() == 0x9C
                    && GameDataFiles.child(mes, "sce_sel.mes").isFile();
        } catch (IOException ignored) {
            return false;
        }
    }

    @Override public String getSaveSubdir() { return "SaveData"; }
    @Override public String getSaveFilePrefix() { return "DC2FL"; }
    @Override public int extractSlotNumber(String filename) { return NativeSaveFiles.slot(filename, "DC2FL", 1); }
    @Override public File resolveSlotSaveFile(File savesDir, int slotIndex) {
        return NativeSaveFiles.resolve(savesDir, "DC2FL", 1, slotIndex + 1);
    }
    @Override public File resolveQuickSaveFile(File savesDir) {
        return NativeSaveFiles.resolve(savesDir, "DC2FL", 1, 0);
    }
    @Override public File resolveLatestSaveCopy(File savesDir) { return NativeSaveFiles.latestCopy(savesDir, "DC2FL"); }
    @Override public File saveTarget(File savesDir, int slotIndex) {
        return NativeSaveFiles.target(savesDir, "DC2FL", 1, slotIndex < 0 ? 0 : slotIndex + 1);
    }
    @Override public File[] resolveSaveFiles(File savesDir, int count) {
        return NativeSaveFiles.resolveAll(savesDir, "DC2FL", 1, count);
    }
    @Override public boolean isNativeSaveFile(String filename) { return NativeSaveFiles.accepts(filename, "DC2FL"); }
    @Override public List<String> getStandardScanPaths() {
        return Arrays.asList("DC2FL/AdvData", "DC2FL/Advdata", "Games/DC2FL/AdvData",
                "Da Capo II Fall in Love/AdvData",
                "D.C. II Fall in Love ~Da Capo II Fall in Love~/AdvData");
    }
    @Override public RectF getActiveFrameRect() {
        return new RectF(160, 0, 1120, 720);
    }
}
