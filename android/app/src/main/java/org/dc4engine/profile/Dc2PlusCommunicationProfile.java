package org.dc4engine.profile;

import android.graphics.RectF;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/** DC2PC has its own MES version and uses the game's SaveData folder. */
public final class Dc2PlusCommunicationProfile implements GameProfile {
    public static final String ID = "dc2pc";

    @Override public String getId() { return ID; }
    @Override public String getDisplayName() { return "D.C. II P.C. ~Da Capo II Plus Communication~"; }

    @Override public boolean matches(File dataRoot, String titleOrPath) {
        if (dataRoot != null) {
            File mes = GameDataFiles.child(dataRoot, "MES");
            if (!mes.isDirectory()) mes = GameDataFiles.child(GameDataFiles.child(dataRoot, "AdvData"), "MES");
            File main = GameDataFiles.child(mes, "main.mes");
            if (main != null && main.isFile()) {
                try (RandomAccessFile in = new RandomAccessFile(main, "r")) {
                    long count = Integer.toUnsignedLong(Integer.reverseBytes(in.readInt()));
                    long header = 4 + count * 4;
                    if (header + 2 > in.length()) return false;
                    in.seek(header);
                    return in.readUnsignedByte() == 0x69 && in.readUnsignedByte() == 0x99
                            && GameDataFiles.child(mes, "title_00.mes").isFile();
                } catch (IOException ignored) { return false; }
            }
        }
        String query = titleOrPath == null ? "" : titleOrPath.toLowerCase(Locale.ROOT);
        return query.contains("dc2pc") || (query.contains("plus communication")
                && (query.contains("da capo 2") || query.contains("da capo ii") || query.contains("d.c. ii")));
    }

    @Override public String getSaveSubdir() { return "SaveData"; }
    @Override public String getSaveFilePrefix() { return "DC2PC"; }
    @Override public int extractSlotNumber(String name) {
        return NativeSaveFiles.slot(name, "DC2PC", 1);
    }
    @Override public File resolveSlotSaveFile(File dir, int index) {
        return NativeSaveFiles.resolve(dir, "DC2PC", 1, index + 1);
    }
    @Override public File resolveQuickSaveFile(File dir) {
        return NativeSaveFiles.resolve(dir, "DC2PC", 1, 0);
    }
    @Override public File resolveLatestSaveCopy(File dir) {
        return NativeSaveFiles.latestCopy(dir, "DC2PC");
    }
    @Override public File[] resolveSaveFiles(File dir, int count) {
        return NativeSaveFiles.resolveAll(dir, "DC2PC", 1, count);
    }
    @Override public File saveTarget(File dir, int slot) {
        return NativeSaveFiles.target(dir, "DC2PC", 1, slot + 1);
    }
    @Override public boolean isNativeSaveFile(String name) {
        return NativeSaveFiles.accepts(name, "DC2PC");
    }

    @Override public List<String> getStandardScanPaths() {
        return Arrays.asList("DC2PC/AdvData", "DC2PC/Advdata", "Games/DC2PC/AdvData",
                "Da Capo 2 Plus Communication/AdvData", "Da Capo 2 Plus Communication All Age/AdvData");
    }

    @Override
    public RectF getActiveFrameRect() {
        return new RectF(160, 0, 1120, 720);
    }

}
