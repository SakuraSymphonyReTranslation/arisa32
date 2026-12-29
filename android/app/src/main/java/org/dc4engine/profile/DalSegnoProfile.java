package org.dc4engine.profile;

import android.graphics.RectF;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.*;

/**
 * Modular profile for D.S. -Dal Segno- (including MangaGamer official English release).
 */
public final class DalSegnoProfile implements GameProfile {
    public static final String ID = "dal_segno";
    public static final String STEAM_ADULT_ID = "dalsegno_steam_adult";
    public static final String ALL_AGE_ID = "dalsegno_all_age";
    static final String ORIGINAL_TITLE = "D.S. -Dal Segno-";
    public static final String DISPLAY_NAME = ORIGINAL_TITLE + " (Uncensored)";
    public static final String STEAM_ADULT_DISPLAY_NAME = ORIGINAL_TITLE + " (Steam Adult)";
    public static final String ALL_AGE_DISPLAY_NAME = ORIGINAL_TITLE + " (All Age)";
    public static final String DEFAULT_MC_FAMILY_NAME = "Takamura";
    public static final String DEFAULT_MC_GIVEN_NAME = "Atsuya";
    private static final int UNCENSORED_VERSION = 0x9F9A;
    private static final int ALL_AGE_VERSION = 0xA29A;
    private static final String STEAM_ADULT_START_MARKER = "t adult version";
    private static final String ADULT_ONLY_CG = "ev_am11c.crx";

    public enum Edition {
        UNCENSORED(ID, DISPLAY_NAME, "DSAO"),
        STEAM_ADULT(STEAM_ADULT_ID, STEAM_ADULT_DISPLAY_NAME, "DST"),
        ALL_AGE(ALL_AGE_ID, ALL_AGE_DISPLAY_NAME, "DST");

        final String id;
        final String displayName;
        final String savePrefix;

        Edition(String id, String displayName, String savePrefix) {
            this.id = id;
            this.displayName = displayName;
            this.savePrefix = savePrefix;
        }
    }

    private final Edition edition;

    public DalSegnoProfile() {
        this(Edition.UNCENSORED);
    }

    DalSegnoProfile(boolean allAge) {
        this(allAge ? Edition.ALL_AGE : Edition.UNCENSORED);
    }

    DalSegnoProfile(Edition edition) {
        this.edition = edition;
    }

    @Override
    public String getId() {
        return edition.id;
    }

    @Override
    public String getDisplayName() {
        return edition.displayName;
    }

    public static boolean isDstEdition(String id) {
        return ALL_AGE_ID.equals(id) || STEAM_ADULT_ID.equals(id);
    }

    public static boolean isBaseEdition(String id) {
        return ID.equals(id) || isDstEdition(id);
    }

    public static boolean isFamily(String id) {
        return isBaseEdition(id) || DalSegnoInFutureProfile.ID.equals(id);
    }

    public static boolean matchesNativeSaveEdition(String profileId, String nativeEdition) {
        if (profileId == null || nativeEdition == null) return false;
        return profileId.equals(nativeEdition) || (isDstEdition(profileId) && isDstEdition(nativeEdition));
    }

    public static String nativeSaveEdition(String filename) {
        String name = filename.toLowerCase(Locale.ROOT);
        if (!name.matches("(?:dst|dsao|dsif)[0-9]{2,3}\\.(?:arisa\\.dat|png|dat(?:\\.(?:arisa|icon|png|txt|preview\\.bmp))?)")) {
            return null;
        }
        if (name.startsWith("dst")) return ALL_AGE_ID;
        if (name.startsWith("dsao")) return ID;
        return DalSegnoInFutureProfile.ID;
    }

    @Override
    public File resolveDefaultFont(File dataRoot) {
        if (dataRoot == null) return null;
        File font = fontIn(dataRoot);
        if (font.isFile()) return font;
        File root = GameDataFiles.gameRoot(dataRoot);
        font = fontIn(GameDataFiles.child(root, "AdvData"));
        if (font.isFile()) return font;
        font = fontIn(root);
        return font.isFile() ? font : null;
    }

    private static File fontIn(File dataRoot) {
        return GameDataFiles.child(GameDataFiles.child(dataRoot, "GRP"), "mplus-1c-heavy.ttf");
    }

    @Override
    public boolean matches(File dataRoot, String pathLower) {
        if (dataRoot == null && pathLower == null) return false;
        String edition = detectedEditionId(dataRoot);
        if (edition != null) return getId().equals(edition) && !isFutureTitle(pathLower);
        if (isInFuture(dataRoot, pathLower)) return false;
        File main = GameDataFiles.child(originalMesDir(dataRoot), "main.mes");
        if (main != null && main.isFile()) return false;
        String p = GameDataFiles.pathHint(dataRoot, pathLower);
        if (isExcludedDaCapoPath(p)) return false;
        boolean steamAdultHint = isSteamAdultHint(dataRoot, p);
        if (this.edition == Edition.STEAM_ADULT || steamAdultHint) {
            return this.edition == Edition.STEAM_ADULT && steamAdultHint;
        }
        boolean allAgeHint = isAllAgeHint(dataRoot, p);
        if (this.edition == Edition.ALL_AGE || allAgeHint) {
            return this.edition == Edition.ALL_AGE && allAgeHint;
        }
        if (dataRoot != null) {
            Boolean dataMatch = matchDataDir(dataRoot, p);
            if (dataMatch != null) return dataMatch;
        }
        return isDalSegnoPath(p);
    }

    private static boolean isSteamAdultHint(File dataRoot, String path) {
        if ((path.contains("steam adult") || path.contains("t adult")) && isDalSegnoPath(path)) return true;
        if (dataRoot == null) return false;
        File exe = GameDataFiles.child(GameDataFiles.gameRoot(dataRoot), "DST.exe");
        return exe.isFile() && hasSteamAdultContent(dataRoot, originalMesDir(dataRoot));
    }

    private static boolean isExcludedDaCapoPath(String p) {
        return p.contains("plus harmony") || p.contains("dc4") || p.contains("da capo") || p.contains("d.c.")
                || Dc4Profile.kirikiriTitle(p) != null || p.contains("dc3") || p.contains("dc2")
                || p.contains("dcpc") || p.contains("dcws") || p.contains("dcsv") || p.contains("dcas") || p.contains("dcdx")
                || p.contains("future") || p.contains("dsif");
    }

    private static boolean isDalSegnoPath(String p) {
        return p.contains("dal segno") || p.contains("dsao") || p.contains("[mangagamer] d.s.");
    }

    private static boolean isAllAgeHint(File dataRoot, String path) {
        if (path.contains("all age") && isDalSegnoPath(path)) return true;
        if (dataRoot == null) return false;
        File exe = GameDataFiles.child(GameDataFiles.gameRoot(dataRoot), "DST.exe");
        return exe.isFile();
    }

    private static Boolean matchDataDir(File dataRoot, String pathHint) {
        File parent = dataRoot.getParentFile();
        String[] dc4Exes = {"DC4PHDL.exe", "DC4PHLauncher.exe", "DC4.exe", "DC4Launcher.exe"};
        if (GameDataFiles.hasAnyFile(parent, dc4Exes) || GameDataFiles.hasAnyFile(dataRoot, dc4Exes)) {
            return false;
        }
        File mes = GameDataFiles.mesDir(dataRoot);
        if (GameDataFiles.hasEntryWithPrefix(mes, "dc4_", "dc3_", "dc2_", "dc_")) return false;
        String[] dsExes = {"DSAO.exe", "DSAO_directX_check.exe"};
        if (GameDataFiles.hasAnyFile(parent, dsExes) || GameDataFiles.hasAnyFile(dataRoot, dsExes)) {
            return true;
        }
        if (mes.isDirectory() && GameDataFiles.child(mes, "ds_1129b_cm.mes").isFile()) return true;
        if (isDalSegnoPath(pathHint) && hasMangaGamerAssets(dataRoot)) return true;
        return null;
    }

    private static boolean hasMangaGamerAssets(File dataRoot) {
        File grp = new File(dataRoot, "GRP");
        if (!grp.isDirectory()) {
            File adv = new File(dataRoot, "AdvData");
            if (!adv.isDirectory()) adv = new File(dataRoot, "Advdata");
            if (adv.isDirectory()) grp = new File(adv, "GRP");
        }
        if (!grp.isDirectory()) return false;
        File sys = new File(grp, "SYSTEM");
        if (!sys.isDirectory()) sys = new File(grp, "system");
        if (sys.isDirectory() && GameDataFiles.hasAnyFile(sys, "mangagamer.CRX", "mangagamer.crx")) return true;
        return new File(grp, "mplus-1c-heavy.ttf").isFile();
    }

    @Override
    public String getSaveSubdir() {
        return "savedata";
    }

    @Override
    public String getSaveFilePrefix() {
        return edition.savePrefix;
    }

    @Override
    public int extractSlotNumber(String name) {
        int slot = NativeSaveFiles.slot(name, getSaveFilePrefix(), 3);
        return slot <= 97 ? slot : -1;
    }

    @Override
    public File resolveSlotSaveFile(File dir, int index) {
        return index >= 0 && index < 97 ? NativeSaveFiles.resolve(dir, getSaveFilePrefix(), 3, index + 1) : null;
    }

    @Override
    public File resolveQuickSaveFile(File dir) {
        return NativeSaveFiles.resolve(dir, getSaveFilePrefix(), 3, 0);
    }

    @Override
    public File resolveLatestSaveCopy(File dir) {
        return NativeSaveFiles.latestCopy(dir, getSaveFilePrefix());
    }

    @Override
    public File resolveAutoSaveFile(File dir) {
        return GameDataFiles.child(dir, getSaveFilePrefix() + "01.dat");
    }

    @Override
    public File[] resolveSaveFiles(File dir, int count) {
        return Arrays.copyOf(NativeSaveFiles.resolveAll(dir, getSaveFilePrefix(), 3, Math.min(count, 97)), count + 1);
    }

    @Override
    public File saveTarget(File dir, int slot) {
        return slot >= -1 && slot < 97 ? NativeSaveFiles.target(dir, getSaveFilePrefix(), 3, slot + 1) : null;
    }

    @Override
    public boolean isNativeSaveFile(String name) {
        return NativeSaveFiles.accepts(name, getSaveFilePrefix());
    }

    public static boolean isInFuture(File root, String titleOrPath) {
        String edition = detectedEditionId(root);
        if (edition != null) return DalSegnoInFutureProfile.ID.equals(edition);
        if (root == null) return false;
        return isFutureTitle(titleOrPath) || isFutureTitle(root.getAbsolutePath()) ||
                hasFutureFiles(root, originalMesDir(root));
    }

    private static boolean isFutureTitle(String title) {
        if (title == null) return false;
        String query = title.toLowerCase(Locale.ROOT);
        return query.contains("dsif") || query.contains("in future") ||
                query.contains("d.s. i.f.") || query.contains("d.s.i.f.");
    }

    private static boolean hasFutureFiles(File root, File mes) {
        File gameRoot = GameDataFiles.gameRoot(root);
        for (File directory : new File[]{root, gameRoot, mes}) {
            File[] entries = directory == null ? null : directory.listFiles();
            if (entries == null) continue;
            for (File entry : entries) {
                String name = entry.getName().toLowerCase(Locale.ROOT);
                if ((name.startsWith("dsif") || name.startsWith("ds_if")) &&
                        (name.endsWith(".exe") || name.endsWith(".mes")) && entry.isFile()) return true;
            }
        }
        return false;
    }

    private static File originalMesDir(File root) {
        File advData = originalDataDir(root);
        return GameDataFiles.child(advData, "MES");
    }

    static File originalDataDir(File root) {
        if (root == null) return null;
        File advData = GameDataFiles.child(GameDataFiles.gameRoot(root), "AdvData");
        File originalMes = GameDataFiles.child(advData, "MES");
        return originalMes.isDirectory() ? advData : root;
    }

    static int originalVersion(File root) {
        return readMesVersion(GameDataFiles.child(originalMesDir(root), "main.mes"));
    }

    public static String detectedEditionId(File root) {
        if (root == null) return null;
        File mes = originalMesDir(root);
        int version = readMesVersion(GameDataFiles.child(mes, "main.mes"));
        if (version == 0xA1A1) return DalSegnoInFutureProfile.ID;
        if (version != ALL_AGE_VERSION && version != UNCENSORED_VERSION) return null;
        if (hasFutureFiles(root, mes)) return DalSegnoInFutureProfile.ID;
        if (readMesVersion(GameDataFiles.child(mes, "DS_1129B_CM.mes")) != version) return null;
        if (version == UNCENSORED_VERSION) return ID;
        return hasSteamAdultContent(root, mes) ? STEAM_ADULT_ID : ALL_AGE_ID;
    }

    private static boolean hasSteamAdultContent(File root, File mes) {
        if (hasSteamAdultStartMarker(GameDataFiles.child(mes, "start.mes"))) return true;
        File data = originalDataDir(root);
        File bg = GameDataFiles.child(GameDataFiles.child(data, "GRP"), "BG");
        return GameDataFiles.child(bg, ADULT_ONLY_CG).isFile();
    }

    private static boolean hasSteamAdultStartMarker(File startScript) {
        if (startScript == null || !startScript.isFile()) return false;
        try (RandomAccessFile in = new RandomAccessFile(startScript, "r")) {
            long count = Integer.reverseBytes(in.readInt()) & 0xffff_ffffL;
            long bodyOffset = 4 + count * 6 + 3;
            if (count > 0x100000 || bodyOffset >= in.length()) return false;
            int length = (int) Math.min(256, in.length() - bodyOffset);
            byte[] header = new byte[length];
            in.seek(bodyOffset);
            in.readFully(header);
            return new String(header, java.nio.charset.StandardCharsets.ISO_8859_1)
                    .toLowerCase(Locale.ROOT).contains(STEAM_ADULT_START_MARKER);
        } catch (IOException ignored) { return false; }
    }

    public static boolean isOverlayCompatible(File base, File overlay) {
        if (overlay == null || !isBaseEdition(detectedEditionId(base))) return true;
        int version = originalVersion(base);
        File mes = GameDataFiles.child(overlay, "MES");
        return !mes.exists() || overlayScriptsMatch(mes, version, 0);
    }

    private static boolean overlayScriptsMatch(File directory, int version, int depth) {
        if (depth > 12) return false;
        File[] scripts = directory.listFiles();
        if (scripts == null) return false;
        for (File script : scripts) {
            if (script.isDirectory()) {
                if (!overlayScriptsMatch(script, version, depth + 1)) return false;
            } else if (script.getName().toLowerCase(Locale.ROOT).endsWith(".mes") &&
                    readMesVersion(script) != version) {
                return false;
            }
        }
        return true;
    }

    private static int readMesVersion(File script) {
        if (script == null || !script.isFile()) return 0;
        try (RandomAccessFile in = new RandomAccessFile(script, "r")) {
            long count = Integer.reverseBytes(in.readInt()) & 0xffff_ffffL;
            long versionOffset = 4 + count * 6;
            if (count > 0x100000 || versionOffset + 3 > in.length()) return 0;
            in.seek(versionOffset);
            return in.readUnsignedByte() | (in.readUnsignedByte() << 8) | (in.readUnsignedByte() << 16);
        } catch (IOException ignored) { return 0; }
    }

    @Override
    public List<String> getStandardScanPaths() {
        switch (edition) {
            case ALL_AGE:
                return Arrays.asList(
                    "Gamehub/Dal Segno All Age Edition/AdvData",
                    "Gamehub/Dal Segno All Age Edition",
                    "Gamehub/Dal Segno All Age/AdvData",
                    "Games/Dal Segno All Age/AdvData",
                    "Dal Segno All Age/AdvData"
                );
            case STEAM_ADULT:
                return Arrays.asList(
                    "Gamehub/D.S. -Dal Segno- Steam Adult/AdvData",
                    "Gamehub/D.S. -Dal Segno- Steam Adult",
                    "Gamehub/Dal Segno Steam Adult/AdvData",
                    "Gamehub/Dal Segno T Adult/AdvData",
                    "Games/Dal Segno Steam Adult/AdvData"
                );
            default:
                return Arrays.asList(
                    "Gamehub/D.S. -Dal Segno Uncensored Edition/AdvData",
                    "Gamehub/D.S. -Dal Segno Uncensored Edition",
                    "Gamehub/[MangaGamer] D.S. -Dal Segno-/AdvData",
                    "Gamehub/[MangaGamer] D.S. -Dal Segno-",
                    "Gamehub/D.S. -Dal Segno-/AdvData",
                    "Gamehub/D.S. -Dal Segno-",
                    "Gamehub/Dal Segno/AdvData",
                    "Gamehub/Dal Segno",
                    "[MangaGamer] D.S. -Dal Segno-/AdvData",
                    "[MangaGamer] D.S. -Dal Segno-",
                    "D.S. -Dal Segno-/AdvData",
                    "D.S. -Dal Segno-",
                    "Dal Segno/AdvData",
                    "Dal Segno",
                    "DS/AdvData",
                    "DS/Advdata",
                    "Games/DS/AdvData",
                    "Games/Dal Segno/AdvData",
                    "Games/[MangaGamer] D.S. -Dal Segno-/AdvData",
                    "Download/DS/AdvData",
                    "Download/[MangaGamer] D.S. -Dal Segno-/AdvData"
                );
        }
    }

    @Override
    public List<File> getMovieSearchDirs(File dataRoot, String language) {
        return movieSearchDirs(dataRoot);
    }

    static List<File> movieSearchDirs(File dataRoot) {
        List<File> dirs = new ArrayList<>();
        if (dataRoot == null) return dirs;
        File root = GameDataFiles.gameRoot(dataRoot);

        String[] movieSubDirs = new String[]{"MOVIE", "Movie", "movie", "MOVIES", "Movies", "movies"};
        for (String sub : movieSubDirs) {
            File d = new File(new File(root, "AdvData"), sub);
            if (d.isDirectory() && !dirs.contains(d)) dirs.add(d);
            File d2 = new File(root, sub);
            if (d2.isDirectory() && !dirs.contains(d2)) dirs.add(d2);
            File d3 = new File(dataRoot, sub);
            if (d3.isDirectory() && !dirs.contains(d3)) dirs.add(d3);
        }
        return dirs;
    }

    @Override
    public File resolveMovieFile(File dataRoot, String language, String assetName) {
        return resolveMovie(dataRoot, assetName);
    }

    static File resolveMovie(File dataRoot, String assetName) {
        if (dataRoot == null || assetName == null || assetName.isEmpty()) return null;
        String baseName = assetName;
        int lastSlash = baseName.lastIndexOf('/');
        if (lastSlash < 0) lastSlash = baseName.lastIndexOf('\\');
        if (lastSlash >= 0) baseName = baseName.substring(lastSlash + 1);

        String stem = baseName;
        int dot = stem.lastIndexOf('.');
        if (dot >= 0) stem = stem.substring(0, dot);

        List<File> dirs = movieSearchDirs(dataRoot);
        String[] extensions = new String[]{".mpg", ".mp4", ".wmv", ".avi", ".mkv", ".m4v"};

        for (File dir : dirs) {
            for (String ext : extensions) {
                File candidate = new File(dir, stem + ext);
                if (candidate.isFile()) return candidate;
                File candidateLower = new File(dir, stem.toLowerCase(Locale.ROOT) + ext);
                if (candidateLower.isFile()) return candidateLower;
            }
        }
        return null;
    }

    @Override
    public RectF getActiveFrameRect() {
        return new RectF(0, 0, 1280, 720);
    }
}
