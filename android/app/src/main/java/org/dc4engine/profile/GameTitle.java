package org.dc4engine.profile;

import java.io.File;
import java.text.Normalizer;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import java.util.regex.Pattern;

public final class GameTitle {
    private static final GameTitle DC4PH = new GameTitle("dc4ph", Dc4PlusHarmonyProfile.DISPLAY_NAME,
            "D.C.4 Plus Harmony \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd4\uff5e \u30d7\u30e9\u30b9\u30cf\u30fc\u30e2\u30cb\u30fc",
            "DC4PHDL.exe|DC4PHLauncher.exe|DC4PH.exe",
            "", "plus harmony|dc4ph|dc4_ph|\u30d7\u30e9\u30b9\u30cf\u30fc\u30e2\u30cb\u30fc");
    private static final GameTitle DC4 = new GameTitle("dc4", Dc4Profile.DISPLAY_NAME,
            "D.C.4 \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd4\uff5e",
            "DC4.exe|DC4Launcher.exe",
            "", "dc4|d.c.4|d.c. 4|da capo 4|\u30c0\u30fb\u30ab\u30fc\u30dd4");
    private static final GameTitle DAL_SEGNO = new GameTitle(DalSegnoProfile.ID, DalSegnoProfile.DISPLAY_NAME,
            "D.S. -Dal Segno- (\u7121\u4fee\u6b63\u7248)",
            "DSAO.exe",
            "ds_|ds0", "dal segno|ds_|\u30c0\u30eb\u30bb\u30fc\u30cb\u30e7");
    private static final GameTitle DAL_SEGNO_STEAM_ADULT = new GameTitle(DalSegnoProfile.STEAM_ADULT_ID,
            DalSegnoProfile.STEAM_ADULT_DISPLAY_NAME, "D.S. -Dal Segno- (Steam 18+\u7248)",
            "", "", "dal segno steam adult|dal segno- (steam adult)|dal segno- t adult");
    private static final GameTitle DAL_SEGNO_ALL_AGE = new GameTitle(DalSegnoProfile.ALL_AGE_ID,
            DalSegnoProfile.ALL_AGE_DISPLAY_NAME, "D.S. -Dal Segno- (\u5168\u5e74\u9f62\u7248)",
            "DST.exe", "", "dal segno all age|dal segno- (all age)");
    private static final GameTitle DSIF = new GameTitle("dsif", "D.S. i.F. -Dal Segno- in Future",
            "D.S. i.F. -Dal Segno- in Future",
            "DSIF.exe",
            "dsif", "dsif|d.s.i.f.|d.s. i.f.|in future|\u30a4\u30f3\u30d5\u30e5\u30fc\u30c1\u30e3\u30fc|\u30a4\u30f3 \u30d5\u30e5\u30fc\u30c1\u30e3\u30fc",
            "Games/DSIF/AdvData");
    private static final String[] PLUS_HARMONY_SCRIPTS = {
            "dc4_asu20190506c.mes", "dc4_asu20190511b.mes", "dc4_asu20190513c.mes", "dc4_asa20190513c.mes"
    };
    private static final Pattern DA_CAPO_II = Pattern.compile("(?:^|[\\W_])(?:ii|2)(?:$|[\\W_])");
    private static final Pattern MULTI_SPACE = Pattern.compile("\\s+");
    private static final String[] SCRIPT_PROFILES = {"dcpc", "dcws", "dcsv", "dcas", "dc2sc", "dc2pc", "dc2ty", "dc2fl", "dc2dm"};

    private static final GameTitle[] TITLES = {
            DC4PH,
            DC4,
            new GameTitle("dc3pp", "D.C. III P.P. ~Da Capo III Platinum Partner~",
                    "D.C.III P.P. \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\uff5e \u30d7\u30e9\u30c1\u30ca\u30d1\u30fc\u30c8\u30ca\u30fc",
                    "DC3PP.exe", "dc3pp",
                    "dc3pp|platinum partner|d.c.iii p.p.|d.c. iii p.p.|\u30d7\u30e9\u30c1\u30ca\u30d1\u30fc\u30c8\u30ca\u30fc",
                    "Gamehub/DC3PP/AdvData", "DC3PP/AdvData", "Games/DC3PP/AdvData"),
            new GameTitle("dc3wy", "D.C. III With You ~Da Capo III With You~",
                    "D.C.III With You \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\uff5e \u30a6\u30a3\u30ba\u30e6\u30fc",
                    "DC3WY.exe", "dc3wy",
                    "dc3wy|with you|\u30a6\u30a3\u30ba\u30e6\u30fc",
                    "Gamehub/DC3WY/AdvData", "DC3WY/AdvData", "Games/DC3WY/AdvData"),
            new GameTitle("dc3dd", "D.C. III Dream Days ~Da Capo III Dream Days~",
                    "D.C.III DreamDays \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\uff5e \u30c9\u30ea\u30fc\u30e0\u30c7\u30a4\u30ba",
                    "DC3DD.exe", "dc3dd",
                    "dc3dd|dream days|dreamdays|\u30c9\u30ea\u30fc\u30e0\u30c7\u30a4\u30ba",
                    "Gamehub/DC3DD/AdvData", "DC3DD/AdvData", "Games/DC3DD/AdvData"),
            new GameTitle("dc3r", "D.C. III R ~Da Capo III R~",
                    "D.C.III R \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\u30a2\u30fc\u30eb\uff5e",
                    "DC3R.exe|DC3RX.exe", "dc3r",
                    "dc3r|dc3rx|iii r|da capo 3 r|\u30c0\u30fb\u30ab\u30fc\u30ddiii\u30a2\u30fc\u30eb|\u30c0\u30fb\u30ab\u30fc\u30ddiii \u30a2\u30fc\u30eb|\u30c0\u30fb\u30ab\u30fc\u30dd3\u30a2\u30fc\u30eb|\u30c0\u30fb\u30ab\u30fc\u30dd3 \u30a2\u30fc\u30eb",
                    "D.C. III R/AdvData", "Games/DC3R/AdvData"),
            new GameTitle("dc3", "D.C. III ~Da Capo III~",
                    "D.C.III \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\uff5e",
                    "DC3.exe", "dc3",
                    "dc3|d.c.iii|d.c. iii|da capo iii|da capo 3|\u30c0\u30fb\u30ab\u30fc\u30ddiii|\u30c0\u30fb\u30ab\u30fc\u30dd3",
                    "D.C. III/AdvData", "Games/DC3/AdvData"),
            new GameTitle("dc2sc", "D.C. II Spring Celebration ~Da Capo II Spring Celebration~",
                    "D.C.II Spring Celebration \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30b9\u30d7\u30ea\u30f3\u30b0 \u30bb\u30ec\u30d6\u30ec\u30a4\u30b7\u30e7\u30f3",
                    "DC2SC.exe|DC2SCDVD.exe", "dc2sc",
                    "spring celebration|dc2sc|d.c.ii s.c.|d.c. ii s.c.|\u30b9\u30d7\u30ea\u30f3\u30b0\u30bb\u30ec\u30d6\u30ec\u30a4\u30b7\u30e7\u30f3|\u30b9\u30d7\u30ea\u30f3\u30b0 \u30bb\u30ec\u30d6\u30ec\u30a4\u30b7\u30e7\u30f3"),
            new GameTitle("dc2pc", "D.C. II P.C. ~Da Capo II Plus Communication~",
                    "D.C.II P.C. \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30d7\u30e9\u30b9\u30b3\u30df\u30e5\u30cb\u30b1\u30fc\u30b7\u30e7\u30f3",
                    "DC2PC.exe", "dc2pc",
                    "dc2pc|d.c.ii p.c.|d.c. ii p.c."),
            new GameTitle("dc2ty", "D.C. II To You ~Da Capo II To You~",
                    "D.C.II To You \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30c8\u30a5\u30fc\u30e6\u30fc",
                    "DC2TY.exe", "dc2ty",
                    "to you|dc2ty|\u30c8\u30a5\u30fc\u30e6\u30fc"),
            new GameTitle("dc2fl", "D.C. II Fall in Love ~Da Capo II Fall in Love~",
                    "D.C.II Fall in Love \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30d5\u30a9\u30fc\u30ea\u30f3\u30e9\u30d6",
                    "DC2FL.exe", "dc2fl",
                    "fall in love|dc2fl|\u30d5\u30a9\u30fc\u30ea\u30f3\u30e9\u30d6|\u30d5\u30a9\u30fc\u30a4\u30f3\u30e9\u30d6"),
            new GameTitle("dc2dm", "D.C. II Dearest Marriage ~Da Capo II Dearest Marriage~",
                    "D.C.II Dearest Marriage \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30c7\u30a3\u30a2\u30ec\u30b9\u30c8\u30de\u30ea\u30c3\u30b8",
                    "DC2DM.exe", "dc2dm",
                    "dearest marriage|dc2dm|\u30c7\u30a3\u30a2\u30ec\u30b9\u30c8\u30de\u30ea\u30c3\u30b8"),
            new GameTitle("dc2fy", "D.C. II ~Featuring Yun2!~",
                    "D.C. II ~Featuring Yun2!~",
                    "DC2FY.exe", "dc2fy",
                    "featuring yun2|yun2|dc2fy",
                    "D.C. II Featuring Yun2/AdvData", "Games/DC2FY/AdvData"),
            new GameTitle("dc2", "D.C. II ~Da Capo II~",
                    "D.C.II \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e",
                    "DC2.exe", "dc2",
                    "dc2|d.c.ii|d.c. ii|da capo ii|da capo 2|\u30c0\u30fb\u30ab\u30fc\u30ddii|\u30c0\u30fb\u30ab\u30fc\u30dd2",
                    "D.C. II/AdvData", "Games/DC2/AdvData"),
            new GameTitle("dcws", "D.C. White Season ~Da Capo White Season~",
                    "D.C. White Season \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd \u30db\u30ef\u30a4\u30c8\u30b7\u30fc\u30ba\u30f3\uff5e",
                    "DCWS.exe", "dcws",
                    "white season|dcws|\u30db\u30ef\u30a4\u30c8\u30b7\u30fc\u30ba\u30f3"),
            new GameTitle("dcsv", "D.C. Summer Vacation ~Da Capo Summer Vacation~",
                    "D.C. Summer Vacation \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd \u30b5\u30de\u30fc\u30d0\u30b1\u30fc\u30b7\u30e7\u30f3\uff5e",
                    "DCSV.exe", "dcsv",
                    "summer vacation|dcsv|\u30b5\u30de\u30fc\u30d0\u30b1\u30fc\u30b7\u30e7\u30f3"),
            new GameTitle("dcas", "D.C.A.S. ~Da Capo After Seasons~",
                    "D.C. After Seasons \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\uff5e \u30a2\u30d5\u30bf\u30fc\u30b7\u30fc\u30ba\u30f3\u30ba",
                    "DCAS.exe|DCASLauncher.exe", "dcas|as_",
                    "after seasons|after season|dcas|d.c.a.s.|\u30a2\u30d5\u30bf\u30fc\u30b7\u30fc\u30ba\u30f3\u30ba",
                    "Da Capo After Season/AdvData", "Da Capo After Seasons/AdvData", "Games/DCAS/AdvData"),
            new GameTitle("dcdx", "D.C. Dream X'mas ~Da Capo Dream X'mas~",
                    "D.C. Dream X'mas \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\uff5e \u30c9\u30ea\u30fc\u30e0\u30af\u30ea\u30b9\u30de\u30b9",
                    "DCDX.exe", "dcdx",
                    "dream x'mas|dream xmas|dcdx|\u30c9\u30ea\u30fc\u30e0\u30af\u30ea\u30b9\u30de\u30b9"),
            new GameTitle("dconsen", "D.C. ~Da Capo~ Onsen Hen",
                    "D.C.~\u30c0\u30fb\u30ab\u30fc\u30dd~\u6e29\u6cc9\u7de8",
                    "DCOnsen.exe", "dconsen",
                    "onsen hen|da capo onsen|dconsen|\u6e29\u6cc9\u7de8",
                    "Da Capo Onsen Hen/AdvData", "Games/DCOnsen/AdvData"),
            new GameTitle("dcpc", "D.C.P.C. ~Da Capo Plus Communication~",
                    "D.C.P.C. \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\uff5e \u30d7\u30e9\u30b9\u30b3\u30df\u30e5\u30cb\u30b1\u30fc\u30b7\u30e7\u30f3",
                    "DCPC.exe|DCPCDVD.exe", "dcpc",
                    "dcpc|d.c.p.c.|da capo plus communication|da capo 1 plus communication|\u30d7\u30e9\u30b9\u30b3\u30df\u30e5\u30cb\u30b1\u30fc\u30b7\u30e7\u30f3",
                    "Da Capo Plus Communication/AdvData", "Gamehub/Da Capo Plus Communication PC test/AdvData"),
            new GameTitle("dc", "D.C. ~Da Capo~",
                    "D.C. \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\uff5e",
                    "DC.exe", "dc0|dc1|dc_",
                    "da capo|d.c.|\u30c0\u30fb\u30ab\u30fc\u30dd",
                    "D.C./AdvData", "Games/DC/AdvData"),
            new GameTitle("cdcd2", "Circus Disk Christmas Days 2",
                    "C.D.C.D.2 \uff5e\u30b7\u30fc\u30c7\u30a3\u30fc\u30b7\u30fc\u30c7\u30a3\u30fc2\uff5e",
                    "CDCD2.exe", "cdcd2",
                    "cdcd2|c.d.c.d.2|christmas days 2|circus disk christmas days 2|circus disc christmas days 2|\u30b7\u30fc\u30c7\u30a3\u30fc\u30b7\u30fc\u30c7\u30a3\u30fc2",
                    "Circus Disk Christmas Days 2/AdvData", "Games/CDCD2/AdvData"),
            new GameTitle("cdcd", "C.D. Christmas Days ~Circus Disc Christmas Days~",
                    "C.D. Christmas Days \uff5e\u30b5\u30fc\u30ab\u30b9\u30c7\u30a3\u30b9\u30af \u30af\u30ea\u30b9\u30de\u30b9\u30c7\u30a4\u30ba\uff5e",
                    "CDCD.exe", "cdcd",
                    "cdcd|christmas days|circus disc christmas days|circus disk christmas days|\u30b5\u30fc\u30ab\u30b9\u30c7\u30a3\u30b9\u30af|\u30af\u30ea\u30b9\u30de\u30b9\u30c7\u30a4\u30ba",
                    "C.D. Christmas Days/AdvData", "Games/CDCD/AdvData"),
            new GameTitle("tpsakura", "T.P. Sakura ~Time Paladin Sakura~",
                    "T.P.\u3055\u304f\u3089\uff5e\u30bf\u30a4\u30e0\u30d1\u30e9\u30c7\u30a3\u30f3\u3055\u304f\u3089\uff5e",
                    "TPSakura.exe", "tpsakura",
                    "tpsakura|t.p. sakura|t.p.sakura|time paladin sakura|t.p.\u3055\u304f\u3089|\u30bf\u30a4\u30e0\u30d1\u30e9\u30c7\u30a3\u30f3\u3055\u304f\u3089",
                    "T.P. Sakura/AdvData", "Games/TPSakura/AdvData"),
            DSIF,
            DAL_SEGNO_STEAM_ADULT,
            DAL_SEGNO_ALL_AGE,
            DAL_SEGNO
    };
    private static final String[][] LEGACY_ALIASES = {
            {"dc3pp", "platinum partner", "p.p.", "\u30d7\u30e9\u30c1\u30ca\u30d1\u30fc\u30c8\u30ca\u30fc"},
            {"dc3wy", "with you", "\u30a6\u30a3\u30ba\u30e6\u30fc"},
            {"dc3dd", "dream days", "dreamdays", "\u30c9\u30ea\u30fc\u30e0\u30c7\u30a4\u30ba"},
            {"dc3r", "iii r", "\u30a2\u30fc\u30eb"},
            {"dc3", "iii", "\u30c0\u30fb\u30ab\u30fc\u30dd3"},
            {"dc2sc", "spring celebration", "s.c.", "\u30b9\u30d7\u30ea\u30f3\u30b0\u30bb\u30ec\u30d6\u30ec\u30a4\u30b7\u30e7\u30f3", "\u30b9\u30d7\u30ea\u30f3\u30b0 \u30bb\u30ec\u30d6\u30ec\u30a4\u30b7\u30e7\u30f3"},
            {"dc2ty", "to you", "\u30c8\u30a5\u30fc\u30e6\u30fc"},
            {"dc2fl", "fall in love", "\u30d5\u30a9\u30fc\u30ea\u30f3\u30e9\u30d6", "\u30d5\u30a9\u30fc\u30a4\u30f3\u30e9\u30d6"},
            {"dc2dm", "dearest marriage", "\u30c7\u30a3\u30a2\u30ec\u30b9\u30c8\u30de\u30ea\u30c3\u30b8"},
            {"dc2fy", "featuring yun2", "yun2"},
            {"dc2pc", "ii p.c."},
            {"dc2", "ii", "\u30c0\u30fb\u30ab\u30fc\u30dd2"},
            {"dcws", "white season", "\u30db\u30ef\u30a4\u30c8\u30b7\u30fc\u30ba\u30f3"},
            {"dcsv", "summer vacation", "\u30b5\u30de\u30fc\u30d0\u30b1\u30fc\u30b7\u30e7\u30f3"},
            {"dcas", "after seasons", "after season", "d.c.a.s.", "\u30a2\u30d5\u30bf\u30fc\u30b7\u30fc\u30ba\u30f3\u30ba"},
            {"dcdx", "dream x'mas", "dream xmas", "\u30c9\u30ea\u30fc\u30e0\u30af\u30ea\u30b9\u30de\u30b9"},
            {"dconsen", "onsen hen", "da capo onsen", "\u6e29\u6cc9\u7de8"},
            {"cdcd2", "c.d.c.d.2", "christmas days 2", "\u30b7\u30fc\u30c7\u30a3\u30fc\u30b7\u30fc\u30c7\u30a3\u30fc2"},
            {"cdcd", "christmas days", "\u30b5\u30fc\u30ab\u30b9\u30c7\u30a3\u30b9\u30af", "\u30af\u30ea\u30b9\u30de\u30b9\u30c7\u30a4\u30ba"},
            {"tpsakura", "t.p. sakura", "time paladin sakura", "t.p.\u3055\u304f\u3089", "\u30bf\u30a4\u30e0\u30d1\u30e9\u30c7\u30a3\u30f3\u3055\u304f\u3089"},
            {"dcpc", "p.c.", "plus communication", "\u30d7\u30e9\u30b9\u30b3\u30df\u30e5\u30cb\u30b1\u30fc\u30b7\u30e7\u30f3"},
            {"dsif", "future", "i.f.", "\u30a4\u30f3\u30d5\u30e5\u30fc\u30c1\u30e3\u30fc", "\u30a4\u30f3 \u30d5\u30e5\u30fc\u30c1\u30e3\u30fc"},
            {"dal_segno", "dal segno", "d.s.", "\u30c0\u30eb\u30bb\u30fc\u30cb\u30e7"}
    };

    public final String id;
    public final String displayName;
    public final String japaneseTitle;
    private final String[] exeNames;
    private final String[] scriptPrefixes;
    private final String[] folderAliases;
    private final String[] extraScanPaths;

    private GameTitle(String id, String displayName, String japaneseTitle, String exeNames,
                      String scriptPrefixes, String folderAliases, String... extraScanPaths) {
        this.id = id;
        this.displayName = displayName;
        this.japaneseTitle = japaneseTitle;
        this.extraScanPaths = extraScanPaths;
        this.exeNames = exeNames.isEmpty() ? new String[0] : exeNames.split("\\|");
        this.scriptPrefixes = scriptPrefixes.isEmpty() ? new String[0] : scriptPrefixes.split("\\|");
        this.folderAliases = folderAliases.isEmpty() ? new String[0] : folderAliases.split("\\|");
    }

    public static String normalizeQuery(String text) {
        if (text == null || text.isEmpty()) return "";
        String normalized = Normalizer.normalize(text, Normalizer.Form.NFKC).toLowerCase(Locale.ROOT);
        return MULTI_SPACE.matcher(normalized).replaceAll(" ").trim();
    }

    public static GameTitle byId(String id) {
        for (GameTitle title : TITLES) {
            if (title.id.equals(id)) return title;
        }
        return null;
    }

    public static GameTitle byPresetId(String presetId) {
        if (presetId == null) return null;
        return byId("ds".equals(presetId) ? DalSegnoProfile.ID : presetId);
    }

    public static GameTitle byDisplayName(String name) {
        for (GameTitle title : TITLES) {
            if (title.displayName.equals(name)) return title;
        }
        return null;
    }

    public static GameTitle byTitle(String title) {
        if (title == null || title.isEmpty()) return null;
        if (DalSegnoProfile.ORIGINAL_TITLE.equals(title)) return DAL_SEGNO;
        for (GameTitle item : TITLES) {
            if (item.displayName.equals(title) || item.japaneseTitle.equals(title)) return item;
        }
        return null;
    }

    public String localizedTitle(String appLanguage) {
        return "jp".equalsIgnoreCase(appLanguage) || "ja".equalsIgnoreCase(appLanguage)
                ? japaneseTitle : displayName;
    }

    public static String localizedDisplayName(String storedTitle, String profileId, String appLanguage) {
        GameTitle known = byTitle(storedTitle);
        if (known != null) return known.localizedTitle(appLanguage);
        if ((storedTitle == null || storedTitle.isEmpty()) && profileId != null) {
            known = byId(profileId);
            if (known != null) return known.localizedTitle(appLanguage);
        }
        return storedTitle != null ? storedTitle : "";
    }

    public static GameTitle[] all() {
        return Arrays.copyOf(TITLES, TITLES.length);
    }

    public static String legacyDisplayName(String name) {
        String normalized = normalizeQuery(name);
        if (matchesAny(normalized, DAL_SEGNO_STEAM_ADULT.folderAliases, false)) return DAL_SEGNO_STEAM_ADULT.displayName;
        if (matchesAny(normalized, DAL_SEGNO_ALL_AGE.folderAliases, false)) return DAL_SEGNO_ALL_AGE.displayName;
        if (normalized.contains("plus harmony") || normalized.contains("\u30d7\u30e9\u30b9\u30cf\u30fc\u30e2\u30cb\u30fc")) {
            return DC4PH.displayName;
        }
        String kirikiri = Dc4Profile.kirikiriTitle(name);
        if (kirikiri != null) return kirikiri;
        for (String[] rule : LEGACY_ALIASES) {
            if (rule[0].equals("dc2pc") && hasDaCapoII(normalized) && isPlusCommunication(normalized)) {
                return byId(rule[0]).displayName;
            }
            for (int i = 1; i < rule.length; i++) {
                if (normalized.contains(rule[i])) return byId(rule[0]).displayName;
            }
        }
        return DC4.displayName;
    }

    public List<String> getStandardScanPaths() {
        if (DalSegnoProfile.isBaseEdition(id) || this == DC4 || this == DC4PH) {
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
        return standardPath && !DalSegnoProfile.isBaseEdition(id);
    }

    public static GameTitle detect(File dataRoot) {
        return detect(dataRoot, false);
    }

    private static GameTitle detect(File dataRoot, boolean presetSearch) {
        String edition = DalSegnoProfile.detectedEditionId(dataRoot);
        if (edition != null) return byId(edition);
        String dc3Edition = Dc3Profile.detectedEditionId(dataRoot);
        if (dc3Edition != null) return byId(dc3Edition);
        File source = dataRoot;
        if (!new File(source, "MES").isDirectory()) {
            File advData = GameDataFiles.child(source, "AdvData");
            if (advData.isDirectory()) source = advData;
        }
        File mes = new File(source, "MES");
        File grp = new File(source, "GRP");
        File parent = dataRoot.getParentFile();
        File gameRoot = GameDataFiles.gameRoot(dataRoot);
        String folder = normalizeQuery(gameRoot.getName());
        String path = presetSearch ? folder : normalizeQuery(dataRoot.getAbsolutePath());
        if (!presetSearch && parent != null) path += " " + normalizeQuery(parent.getName());

        if (DalSegnoProfile.isInFuture(dataRoot, null)) return DSIF;
        if (GameProfileRegistry.getProfileById(DAL_SEGNO_STEAM_ADULT.id).matches(dataRoot, path)) return DAL_SEGNO_STEAM_ADULT;
        if (GameProfileRegistry.getProfileById(DAL_SEGNO_ALL_AGE.id).matches(dataRoot, path)) return DAL_SEGNO_ALL_AGE;
        if (!presetSearch && isDalSegno(dataRoot)) return DAL_SEGNO;

        if (GameDataFiles.hasAnyFile(parent, DC4PH.exeNames) ||
                GameDataFiles.hasAnyFile(dataRoot, DC4PH.exeNames) ||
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

        GameTitle fromExecutable = detectFromExecutable(gameRoot, dataRoot, parent, presetSearch);
        if (fromExecutable != null) return fromExecutable;

        if (presetSearch && isDalSegno(dataRoot)) return DAL_SEGNO;
        for (GameTitle title : TITLES) {
            if (presetSearch && title == DAL_SEGNO) continue;
            if (matchesAny(path, title.folderAliases, false)) return title;
            if (title.id.equals("dc2pc") && isPlusCommunication(folder) && hasDaCapoII(folder)) return title;
        }
        if (presetSearch) return folder.equals("dc") ? byId("dc") : null;
        return path.contains("ds") && !path.contains("android") && !path.contains("download") ? DAL_SEGNO : null;
    }

    private static GameTitle detectFromExecutable(File gameRoot, File dataRoot, File parent, boolean presetSearch) {
        for (GameTitle title : TITLES) {
            if (presetSearch && title == DAL_SEGNO) continue;
            if (title.exeNames.length == 0) continue;
            if (GameDataFiles.hasAnyFile(gameRoot, title.exeNames) ||
                    GameDataFiles.hasAnyFile(dataRoot, title.exeNames) ||
                    GameDataFiles.hasAnyFile(parent, title.exeNames)) {
                return title;
            }
        }
        return null;
    }

    private static boolean hasDaCapoII(String text) {
        return DA_CAPO_II.matcher(text).find() || text.contains("d.c.ii")
                || text.contains("\u30c0\u30fb\u30ab\u30fc\u30ddii") || text.contains("\u30c0\u30fb\u30ab\u30fc\u30dd2");
    }

    private static boolean isPlusCommunication(String text) {
        return text.contains("plus communication") || text.contains("\u30d7\u30e9\u30b9\u30b3\u30df\u30e5\u30cb\u30b1\u30fc\u30b7\u30e7\u30f3");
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
