package org.dc4engine.profile;

import java.io.File;
import java.util.*;

/**
 * Modular profile for Da Capo 4 (Standard / All-Age release).
 */
public final class Dc4Profile implements GameProfile {
    public static final String ID = "dc4";
    public static final String DISPLAY_NAME = "D.C.4 ~Da Capo 4~";

    public static String kirikiriTitle(String name) {
        String lower = name.toLowerCase(Locale.ROOT);
        if (lower.contains("sweet harmony") || lower.contains("dc4_sh") || lower.contains("dc4sh") ||
                lower.contains("スイートハーモニー") || lower.contains("スウィートハーモニー")) return "D.C.4 Sweet Harmony";
        if (lower.contains("fortunate departures") || lower.contains("dc4_fd") || lower.contains("dc4fd") ||
                lower.contains("フォーチュネイトデパーチャーズ")) return "D.C.4 Fortunate Departures";
        return null;
    }

    public static String kirikiriFolderTitle(File dir) {
        if (dir == null) return null;
        File game = dir.getName().equalsIgnoreCase("AdvData") ? dir.getParentFile() : dir;
        return game == null ? null : kirikiriTitle(game.getName());
    }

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
        String p = GameDataFiles.pathHint(dataRoot, pathLower);
        if (kirikiriTitle(p) != null || kirikiriFolderTitle(dataRoot) != null) return false;
        if (dataRoot != null) {
            Boolean dataMatch = matchDataDir(dataRoot, p);
            if (dataMatch != null) return dataMatch;
        }
        return (p.contains("da capo 4") || p.contains("dc4")) && !p.contains("plus harmony") && !p.contains("dc4ph");
    }

    private static Boolean matchDataDir(File dataRoot, String pathHint) {
        if (pathHint.contains("plus harmony") || pathHint.contains("dc4ph") || pathHint.contains("dc4_ph")) return false;
        if (GameDataFiles.hasAnyFile(dataRoot.getParentFile(), "DC4PHDL.exe", "DC4PHLauncher.exe")) return false;
        File mes = GameDataFiles.mesDir(dataRoot);
        if (mes.isDirectory()) {
            if (GameDataFiles.hasAnyFile(mes, "dc4_asu20190506c.mes", "dc4_asu20190511b.mes")) return false;
            if (GameDataFiles.hasAnyFile(mes, "dc4_kyo20190204a1.mes", "dc4_start.mes")) return true;
        }
        File grp = new File(dataRoot, "GRP");
        File namesDat = new File(grp, "NAMES.DAT");
        if (!namesDat.isFile()) namesDat = new File(grp, "names.dat");
        if (namesDat.isFile() && namesDat.length() > 0 && namesDat.length() <= 65000) return true;
        return null;
    }

    @Override
    public String getSaveSubdir() {
        return "savedata";
    }

    @Override
    public String getSaveFilePrefix() {
        return "DC4";
    }

    @Override public int extractSlotNumber(String name) {
        return NativeSaveFiles.slot(name, "DC4", 3);
    }
    @Override public File resolveSlotSaveFile(File dir, int index) {
        return NativeSaveFiles.resolve(dir, "DC4", 3, index + 1);
    }
    @Override public File resolveQuickSaveFile(File dir) {
        return NativeSaveFiles.resolve(dir, "DC4", 3, 0);
    }
    @Override public File[] resolveSaveFiles(File dir, int count) {
        return NativeSaveFiles.resolveAll(dir, "DC4", 3, count);
    }
    @Override public File saveTarget(File dir, int slot) {
        return NativeSaveFiles.target(dir, "DC4", 3, slot + 1);
    }
    @Override public boolean isNativeSaveFile(String name) {
        return NativeSaveFiles.accepts(name, "DC4");
    }

    @Override
    public String resolveScenarioTitle(String scriptName, String language, Map<String, String> exeTitles, Map<String, String> jpToIdTitles) {
        return ScenarioTitles.dc4Title(scriptName, language, exeTitles, jpToIdTitles);
    }

    @Override
    public List<String> getStandardScanPaths() {
        return Arrays.asList(
            "Gamehub/D.C.4 Da Capo 4/AdvData",
            "Gamehub/D.C.4 Da Capo 4/Advdata",
            "GameHub/D.C.4 Da Capo 4/AdvData",
            "GameHub/D.C.4 Da Capo 4/Advdata",
            "gamehub/D.C.4 Da Capo 4/AdvData",
            "D.C.4 Da Capo 4/AdvData",
            "D.C.4 Da Capo 4/Advdata",
            "DC4/AdvData",
            "DC4/Advdata",
            "Games/DC4/AdvData",
            "Games/DC4/Advdata",
            "Games/D.C.4 Da Capo 4/AdvData",
            "Download/DC4/AdvData",
            "Download/DC4/Advdata",
            "Download/D.C.4 Da Capo 4/AdvData"
        );
    }
}
