package org.dc4engine.profile;

import java.io.File;
import java.util.*;

/**
 * Modular profile for Da Capo 4 Plus Harmony release.
 */
public final class Dc4PlusHarmonyProfile implements GameProfile {
    public static final String ID = "dc4ph";
    public static final String DISPLAY_NAME = "D.C.4 ~Da Capo 4~ Plus Harmony";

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
        if (dataRoot != null) {
            Boolean dataMatch = matchDataDir(dataRoot);
            if (dataMatch != null) return dataMatch;
        }
        return p.contains("plus harmony") || p.contains("dc4ph") || p.contains("dc4_ph") || p.contains("プラスハーモニー");
    }

    private static Boolean matchDataDir(File dataRoot) {
        File parent = dataRoot.getParentFile();
        if (GameDataFiles.hasAnyFile(parent, "DC4PHDL.exe", "DC4PHLauncher.exe")
                || GameDataFiles.hasAnyFile(dataRoot, "DC4PHDL.exe")) {
            return true;
        }
        File mes = GameDataFiles.mesDir(dataRoot);
        if (mes.isDirectory() && GameDataFiles.hasAnyFile(mes,
                "dc4_asu20190506c.mes", "dc4_asu20190511b.mes",
                "dc4_asu20190513c.mes", "dc4_asa20190513c.mes")) {
            return true;
        }
        File grp = new File(dataRoot, "GRP");
        File namesDat = new File(grp, "NAMES.DAT");
        if (!namesDat.isFile()) namesDat = new File(grp, "names.dat");
        if (!namesDat.isFile() || namesDat.length() <= 65000) return null;
        if (GameDataFiles.hasAnyFile(dataRoot, "DSAO.exe") || GameDataFiles.hasAnyFile(parent, "DSAO.exe")) {
            return false;
        }
        return GameDataFiles.hasEntryWithPrefix(mes, "ds_", "ds0") ? null : true;
    }

    @Override
    public String getSaveSubdir() {
        return "SAVEDATA";
    }

    @Override
    public String getSaveFilePrefix() {
        return "DC4PHDL";
    }

    @Override public int extractSlotNumber(String name) {
        return NativeSaveFiles.slot(name, "DC4PHDL", 3);
    }
    @Override public File resolveSlotSaveFile(File dir, int index) {
        return NativeSaveFiles.resolve(dir, "DC4PHDL", 3, index + 1);
    }
    @Override public File resolveQuickSaveFile(File dir) {
        return NativeSaveFiles.resolve(dir, "DC4PHDL", 3, 0);
    }
    @Override public File[] resolveSaveFiles(File dir, int count) {
        return NativeSaveFiles.resolveAll(dir, "DC4PHDL", 3, count);
    }
    @Override public File saveTarget(File dir, int slot) {
        return NativeSaveFiles.target(dir, "DC4PHDL", 3, slot + 1);
    }
    @Override public boolean isNativeSaveFile(String name) {
        return NativeSaveFiles.accepts(name, "DC4PHDL");
    }

    @Override
    public String resolveScenarioTitle(String scriptName, String language, Map<String, String> exeTitles, Map<String, String> jpToIdTitles) {
        return ScenarioTitles.dc4Title(scriptName, language, exeTitles, jpToIdTitles);
    }

    @Override
    public List<String> getStandardScanPaths() {
        return Arrays.asList(
            "Gamehub/D.C.4 Da Capo 4 Plus Harmony/Advdata",
            "Gamehub/D.C.4 Da Capo 4 Plus Harmony/AdvData",
            "GameHub/D.C.4 Da Capo 4 Plus Harmony/Advdata",
            "GameHub/D.C.4 Da Capo 4 Plus Harmony/AdvData",
            "gamehub/D.C.4 Da Capo 4 Plus Harmony/Advdata",
            "D.C.4 Da Capo 4 Plus Harmony/Advdata",
            "D.C.4 Da Capo 4 Plus Harmony/AdvData",
            "DC4PH/AdvData",
            "DC4PH/Advdata",
            "Games/DC4PH/AdvData",
            "Games/DC4PH/Advdata",
            "Games/D.C.4 Da Capo 4 Plus Harmony/Advdata",
            "Download/DC4PH/AdvData",
            "Download/DC4PH/Advdata",
            "Download/D.C.4 Da Capo 4 Plus Harmony/Advdata"
        );
    }
}
