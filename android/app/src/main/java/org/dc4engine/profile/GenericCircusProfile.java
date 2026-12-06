package org.dc4engine.profile;

import java.io.File;
import java.util.*;

/**
 * Fallback profile for general Circus ADV32 engine games
 * (e.g. D.C. II, D.C. III, Dal Segno, etc.).
 * Guarantees zero regression for existing non-DC4 games.
 */
public final class GenericCircusProfile implements GameProfile {
    public static final String ID = "circus_generic";
    public static final String DISPLAY_NAME = "CIRCUS ADV32 Game";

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
        return true; // Fallback for all other titles
    }

    @Override
    public String getSaveSubdir() {
        return "savedata";
    }

    @Override
    public String getSaveFilePrefix() {
        return "";
    }

    @Override
    public int extractSlotNumber(String filename) {
        if (filename == null || filename.isEmpty()) return -1;
        String lower = filename.toLowerCase(Locale.ROOT);
        if (lower.startsWith("quicksave") || lower.contains("quick") || lower.equals("slot0.dc4sav")) return 0;
        if (lower.startsWith("slot") && lower.endsWith(".dc4sav")) {
            try {
                String num = lower.substring(4, lower.indexOf(".dc4sav"));
                return Integer.parseInt(num);
            } catch (Exception ignored) {}
        }
        if (lower.endsWith(".dat") && lower.length() >= 6) {
            String lastTwo = lower.substring(lower.length() - 6, lower.length() - 4);
            try {
                return Integer.parseInt(lastTwo);
            } catch (Exception ignored) {}
        }
        return -1;
    }

    @Override
    public File resolveSlotSaveFile(File savesDir, int slotIndex) {
        if (savesDir == null) return null;
        int slotNum = slotIndex + 1;
        File dc4File = new File(savesDir, "slot" + slotNum + ".dc4sav");
        if (dc4File.isFile()) return dc4File;

        File[] files = savesDir.listFiles();
        if (files != null) {
            for (File f : files) {
                if (!f.isFile()) continue;
                if (extractSlotNumber(f.getName()) == slotNum) {
                    return f;
                }
            }
        }
        return dc4File;
    }

    @Override
    public File resolveQuickSaveFile(File savesDir) {
        if (savesDir == null) return null;
        File dc4File = new File(savesDir, "quicksave.dc4sav");
        if (dc4File.isFile()) return dc4File;
        File[] files = savesDir.listFiles();
        if (files != null) {
            for (File f : files) {
                if (!f.isFile()) continue;
                String name = f.getName().toLowerCase(Locale.ROOT);
                if (name.startsWith("system") || name.startsWith("uinst")) continue;
                if (name.contains("quick") || extractSlotNumber(name) == 0) return f;
            }
        }
        return dc4File;
    }

    @Override
    public boolean isNativeSaveFile(String filename) {
        if (filename == null || filename.isEmpty()) return false;
        String lower = filename.toLowerCase(Locale.ROOT);
        if (lower.endsWith(".dc4sav") || lower.endsWith(".dc4sav.png") || lower.endsWith(".dc4sav.txt")) return true;
        if (lower.equals("system-profile.dat") || lower.equals("read-lines.txt") || lower.equals("system.dat")) return true;
        if (lower.endsWith(".dat") || lower.endsWith(".png") || lower.endsWith(".txt")) {
            if (lower.startsWith("license") || lower.equals("readme.txt") || lower.startsWith("uinst")) return false;
            return true;
        }
        return false;
    }

    @Override
    public List<String> getStandardScanPaths() {
        return Arrays.asList(
            "DC3/AdvData", "DC3/Advdata",
            "DC3R/AdvData", "DC3R/Advdata",
            "DC3PP/AdvData", "DC3PP/Advdata",
            "DC3WY/AdvData", "DC3WY/Advdata",
            "DC3DD/AdvData", "DC3DD/Advdata",
            "DC2/AdvData", "DC2/Advdata",
            "DC2SC/AdvData", "DC2SC/Advdata",
            "DC2PC/AdvData", "DC2PC/Advdata",
            "DC2TY/AdvData", "DC2TY/Advdata",
            "DC2FL/AdvData", "DC2FL/Advdata",
            "DC2DM/AdvData", "DC2DM/Advdata",
            "DC/AdvData", "DC/Advdata",
            "DCPC/AdvData", "DCPC/Advdata",
            "DCWS/AdvData", "DCWS/Advdata",
            "DCSV/AdvData", "DCSV/Advdata",
            "DCAS/AdvData", "DCAS/Advdata",
            "DCDX/AdvData", "DCDX/Advdata",
            "DS/AdvData", "DS/Advdata",
            "DSIF/AdvData", "DSIF/Advdata",
            "Games/DC3/AdvData", "Games/DC3/Advdata",
            "Games/DC3R/AdvData", "Games/DC3R/Advdata",
            "Games/DC2/AdvData", "Games/DC2/Advdata",
            "Games/DS/AdvData", "Games/DS/Advdata",
            "Games/DSIF/AdvData", "Games/DSIF/Advdata",
            "AdvData", "Advdata"
        );
    }
}
