package org.dc4engine.profile;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import java.util.regex.Pattern;

public final class GameTitle {
    private static final GameTitle DC4PH = new GameTitle("dc4ph", Dc4PlusHarmonyProfile.DISPLAY_NAME,
            "", "plus harmony|dc4ph|dc4_ph");
    private static final GameTitle DC4 = new GameTitle("dc4", Dc4Profile.DISPLAY_NAME, "", "dc4|d.c.4|da capo 4");
    private static final GameTitle DAL_SEGNO = new GameTitle("dal_segno", DalSegnoProfile.DISPLAY_NAME,
            "ds_|ds0", "dal segno|ds_");
    private static final GameTitle DSIF = new GameTitle("dsif", "D.S. i.F. -Dal Segno- in Future",
            "dsif", "dsif|in future", "Games/DSIF/AdvData");
    private static final String[] PLUS_HARMONY_SCRIPTS = {
            "dc4_asu20190506c.mes", "dc4_asu20190511b.mes", "dc4_asu20190513c.mes", "dc4_asa20190513c.mes"
    };
    private static final Pattern DA_CAPO_II = Pattern.compile("(?:^|[\\W_])(?:ii|2)(?:$|[\\W_])");
    private static final String[] SCRIPT_PROFILES = {"dc2pc", "dc2ty", "dc2dm"};

    private static final GameTitle[] TITLES = {
            DC4PH,
            DC4,
            new GameTitle("dc3pp", "D.C. III P.P. ~Da Capo III Platinum Partner~", "dc3pp", "dc3pp|platinum partner", "Games/DC3PP/AdvData"),
            new GameTitle("dc3wy", "D.C. III With You ~Da Capo III With You~", "dc3wy", "dc3wy|with you", "Games/DC3WY/AdvData"),
            new GameTitle("dc3dd", "D.C. III Dream Days ~Da Capo III Dream Days~", "dc3dd", "dc3dd|dream days", "Games/DC3DD/AdvData"),
            new GameTitle("dc3r", "D.C. III R ~Da Capo III R~", "dc3r", "dc3r|iii r|da capo 3 r", "D.C. III R/AdvData", "Games/DC3R/AdvData"),
            new GameTitle("dc3", "D.C. III ~Da Capo III~", "dc3", "dc3|d.c. iii|da capo iii|da capo 3", "D.C. III/AdvData", "Games/DC3/AdvData"),
            new GameTitle("dc2sc", "D.C. II Spring Celebration ~Da Capo II Spring Celebration~", "dc2sc", "spring celebration|dc2sc"),
            new GameTitle("dc2pc", "D.C. II P.C. ~Da Capo II Plus Communication~", "dc2pc", ""),
            new GameTitle("dc2ty", "D.C. II To You ~Da Capo II To You~", "dc2ty", "to you|dc2ty"),
            new GameTitle("dc2fl", "D.C. II Fall in Love ~Da Capo II Fall in Love~", "dc2fl", "fall in love|dc2fl"),
            new GameTitle("dc2dm", "D.C. II Dearest Marriage ~Da Capo II Dearest Marriage~", "dc2dm", "dearest marriage|dc2dm"),
            new GameTitle("dc2", "D.C. II ~Da Capo II~", "dc2", "dc2|d.c. ii|da capo ii|da capo 2", "D.C. II/AdvData", "Games/DC2/AdvData"),
            new GameTitle("dcws", "D.C. White Season ~Da Capo White Season~", "dcws", "white season|dcws"),
            new GameTitle("dcsv", "D.C. Summer Vacation ~Da Capo Summer Vacation~", "dcsv", "summer vacation|dcsv"),
            new GameTitle("dcas", "D.C.A.S. ~Da Capo After Seasons~", "dcas", "after seasons|dcas"),
            new GameTitle("dcdx", "D.C. Dream X'mas ~Da Capo Dream X'mas~", "dcdx", "dream x'mas|dream xmas|dcdx"),
            new GameTitle("dcpc", "D.C.P.C. ~Da Capo Plus Communication~", "dcpc", "dcpc|plus communication"),
            new GameTitle("dc", "D.C. ~Da Capo~", "dc0|dc1|dc_", "da capo|d.c.", "D.C./AdvData", "Games/DC/AdvData"),
            DSIF,
            DAL_SEGNO
    };
    private static final String[][] LEGACY_ALIASES = {
            {"dc3pp", "Platinum Partner", "P.P."},
            {"dc3wy", "With You"},
            {"dc3dd", "Dream Days"},
            {"dc3r", "III R", "\u30a2\u30fc\u30eb"},
            {"dc3", "III"},
            {"dc2sc", "Spring Celebration"},
            {"dc2ty", "To You"},
            {"dc2fl", "Fall in Love"},
            {"dc2dm", "Dearest Marriage"},
            {"dc2pc", "II P.C."},
            {"dc2", "II"},
            {"dcws", "White Season"},
            {"dcsv", "Summer Vacation"},
            {"dcas", "After Seasons"},
            {"dcdx", "Dream X'mas", "Dream Xmas"},
            {"dcpc", "P.C.", "Plus Communication"},
            {"dsif", "Future", "i.F."},
            {"dal_segno", "Dal Segno", "D.S."}
    };

    public final String id;
    public final String displayName;
    private final String[] scriptPrefixes;
    private final String[] folderAliases;
    private final String[] extraScanPaths;

    private GameTitle(String id, String displayName, String scriptPrefixes, String folderAliases,
                      String... extraScanPaths) {
        this.id = id;
        this.displayName = displayName;
        this.extraScanPaths = extraScanPaths;
        this.scriptPrefixes = scriptPrefixes.isEmpty() ? new String[0] : scriptPrefixes.split("\\|");
        this.folderAliases = folderAliases.isEmpty() ? new String[0] : folderAliases.split("\\|");
    }

    public static GameTitle byId(String id) {
        for (GameTitle title : TITLES) {
            if (title.id.equals(id)) return title;
        }
        return null;
    }

    public static GameTitle byDisplayName(String name) {
        for (GameTitle title : TITLES) {
            if (title.displayName.equals(name)) return title;
        }
        return null;
    }

    public static String legacyDisplayName(String name) {
        if (name.contains("Plus Harmony") || name.contains("\u30d7\u30e9\u30b9\u30cf\u30fc\u30e2\u30cb\u30fc")) return DC4PH.displayName;
        String kirikiri = Dc4Profile.kirikiriTitle(name);
        if (kirikiri != null) return kirikiri;
        for (String[] rule : LEGACY_ALIASES) {
            if (rule[0].equals("dc2pc") && name.contains("II") && name.contains("Communication")) return byId(rule[0]).displayName;
            for (int i = 1; i < rule.length; i++) {
                if (name.contains(rule[i])) return byId(rule[0]).displayName;
            }
        }
        return DC4.displayName;
    }

    public List<String> getStandardScanPaths() {
        if (this == DAL_SEGNO || this == DC4 || this == DC4PH) {
            return GameProfileRegistry.getProfileById(id).getStandardScanPaths();
        }
        String folder = id.toUpperCase(Locale.ROOT);
        List<String> paths = new ArrayList<>(Arrays.asList(folder + "/AdvData", folder + "/Advdata"));
        paths.addAll(Arrays.asList(extraScanPaths));
        return paths;
    }

    public boolean matchesPreset(File dataRoot, boolean standardPath) {
        GameTitle known = detect(dataRoot, true);
        if (known != null) return this == known;
        return standardPath && this != DAL_SEGNO;
    }

    public static GameTitle detect(File dataRoot) {
        return detect(dataRoot, false);
    }

    private static GameTitle detect(File dataRoot, boolean presetSearch) {
        File source = dataRoot;
        if (!new File(source, "MES").isDirectory()) {
            File advData = GameDataFiles.child(source, "AdvData");
            if (advData.isDirectory()) source = advData;
        }
        File mes = new File(source, "MES");
        File grp = new File(source, "GRP");
        File parent = dataRoot.getParentFile();
        String folder = GameDataFiles.gameRoot(dataRoot).getName().toLowerCase(Locale.ROOT);
        String path = presetSearch ? folder : dataRoot.getAbsolutePath().toLowerCase(Locale.ROOT);
        if (!presetSearch && parent != null) path += " " + parent.getName().toLowerCase(Locale.ROOT);

        if (DalSegnoProfile.isInFuture(dataRoot, null)) return DSIF;
        if (!presetSearch && isDalSegno(dataRoot)) return DAL_SEGNO;

        if ((parent != null && (new File(parent, "DC4PHDL.exe").isFile() ||
                new File(parent, "DC4PHLauncher.exe").isFile())) ||
                new File(dataRoot, "DC4PHDL.exe").isFile() ||
                (!presetSearch && matchesAny(path, DC4PH.folderAliases, false))) return DC4PH;
        for (String script : PLUS_HARMONY_SCRIPTS) {
            if (new File(mes, script).isFile()) return DC4PH;
        }

        for (String profileId : SCRIPT_PROFILES) {
            if (GameProfileRegistry.getProfileById(profileId).matches(dataRoot, presetSearch ? null : path)) return byId(profileId);
        }
        GameTitle fromScripts = detectFromScripts(mes, grp);
        if (fromScripts != null) return fromScripts;
        if (new File(mes, "dc4_kyo20190204a1.mes").isFile() || new File(mes, "dc4_start.mes").isFile()) return DC4;

        if (presetSearch && isDalSegno(dataRoot)) return DAL_SEGNO;
        for (GameTitle title : TITLES) {
            if (presetSearch && title == DAL_SEGNO) continue;
            if (matchesAny(path, title.folderAliases, false)) return title;
            if (title.id.equals("dc2pc") && (folder.contains("dc2pc") ||
                    (folder.contains("plus communication") && DA_CAPO_II.matcher(folder).find()))) return title;
        }
        if (presetSearch) return folder.equals("dc") ? byId("dc") : null;
        return path.contains("ds") && !path.contains("android") && !path.contains("download") ? DAL_SEGNO : null;
    }

    private static boolean isDalSegno(File dataRoot) {
        return GameProfileRegistry.getProfileById(DAL_SEGNO.id).matches(dataRoot, null);
    }

    private static GameTitle detectFromScripts(File mes, File grp) {
        File[] files = mes.listFiles();
        if (files == null) return null;

        File names = new File(grp, "NAMES.DAT");
        if (!names.isFile()) names = new File(grp, "names.dat");
        if (names.isFile() && names.length() > 65000) {
            for (File file : files) {
                if (file.getName().toLowerCase(Locale.ROOT).startsWith("dc4_")) return DC4PH;
            }
        }
        for (File file : files) {
            GameTitle title = byScriptName(file.getName().toLowerCase(Locale.ROOT));
            if (title != null) return title;
        }
        return null;
    }

    private static GameTitle byScriptName(String name) {
        for (String script : PLUS_HARMONY_SCRIPTS) {
            if (name.equals(script)) return DC4PH;
        }
        for (GameTitle title : TITLES) {
            if (matchesAny(name, title.scriptPrefixes, true)) return title;
        }
        return null;
    }

    private static boolean matchesAny(String text, String[] patterns, boolean prefix) {
        for (String pattern : patterns) {
            if (prefix ? text.startsWith(pattern) : text.contains(pattern)) return true;
        }
        return false;
    }
}
