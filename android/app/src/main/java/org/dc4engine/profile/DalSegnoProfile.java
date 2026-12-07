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
    public static final String DISPLAY_NAME = "D.S. -Dal Segno-";
    public static final String DEFAULT_MC_FAMILY_NAME = "Takamura";
    public static final String DEFAULT_MC_GIVEN_NAME = "Atsuya";

    @Override
    public String getId() {
        return ID;
    }

    @Override
    public String getDisplayName() {
        return DISPLAY_NAME;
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
        if (isInFuture(dataRoot, pathLower)) return false;
        if (hasNativeScenario(dataRoot)) return true;
        if (dataRoot != null && GameDataFiles.child(GameDataFiles.mesDir(dataRoot), "main.mes").isFile()) {
            return false;
        }
        String p = GameDataFiles.pathHint(dataRoot, pathLower);
        if (isExcludedDaCapoPath(p)) return false;
        if (dataRoot != null) {
            Boolean dataMatch = matchDataDir(dataRoot, p);
            if (dataMatch != null) return dataMatch;
        }
        return isDalSegnoPath(p);
    }

    private static boolean isExcludedDaCapoPath(String p) {
        return p.contains("plus harmony") || p.contains("dc4") || p.contains("da capo") || p.contains("d.c.")
                || Dc4Profile.kirikiriTitle(p) != null || p.contains("dc3") || p.contains("dc2")
                || p.contains("dcpc") || p.contains("dcas") || p.contains("dcdx")
                || p.contains("future") || p.contains("dsif");
    }

    private static boolean isDalSegnoPath(String p) {
        return p.contains("dal segno") || p.contains("dsao") || p.contains("[mangagamer] d.s.");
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
        return "DSAO";
    }

    @Override
    public int extractSlotNumber(String name) {
        int slot = NativeSaveFiles.slot(name, "DSAO", 3);
        return slot <= 97 ? slot : -1;
    }

    @Override
    public File resolveSlotSaveFile(File dir, int index) {
        return index >= 0 && index < 97 ? NativeSaveFiles.resolve(dir, "DSAO", 3, index + 1) : null;
    }

    @Override
    public File resolveQuickSaveFile(File dir) {
        return NativeSaveFiles.resolve(dir, "DSAO", 3, 0);
    }

    @Override
    public File resolveLatestSaveCopy(File dir) {
        return NativeSaveFiles.latestCopy(dir, "DSAO");
    }

    @Override
    public File resolveAutoSaveFile(File dir) {
        return dir == null ? null : GameDataFiles.child(dir, "DSAO01.dat");
    }

    @Override
    public File[] resolveSaveFiles(File dir, int count) {
        return Arrays.copyOf(NativeSaveFiles.resolveAll(dir, "DSAO", 3, Math.min(count, 97)), count + 1);
    }

    @Override
    public File saveTarget(File dir, int slot) {
        return slot >= 0 && slot < 97 ? NativeSaveFiles.target(dir, "DSAO", 3, slot + 1) : null;
    }

    @Override
    public boolean isNativeSaveFile(String name) {
        return NativeSaveFiles.accepts(name, "DSAO");
    }

    public static boolean isInFuture(File root, String titleOrPath) {
        String query = titleOrPath == null ? "" : titleOrPath.toLowerCase(Locale.ROOT);
        if (root != null) query += " " + root.getAbsolutePath().toLowerCase(Locale.ROOT);
        if (query.contains("dsif") || query.contains("in future") || query.contains("d.s. i.f.") || query.contains("d.s.i.f.")) return true;
        if (root == null) return false;
        if (DalSegnoInFutureProfile.hasNativeScenario(root)) return true;
        File data = GameDataFiles.child(root, "MES").isDirectory() ? root : GameDataFiles.child(root, "AdvData");
        for (File directory : new File[]{data, data.getParentFile(), GameDataFiles.child(data, "MES")}) {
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

    private static boolean hasNativeScenario(File root) {
        if (root == null) return false;
        File mes = GameDataFiles.child(root, "MES");
        if (!mes.isDirectory()) mes = GameDataFiles.child(GameDataFiles.child(root, "AdvData"), "MES");
        return hasNativeVersion(GameDataFiles.child(mes, "main.mes")) &&
            hasNativeVersion(GameDataFiles.child(mes, "DS_1129B_CM.mes"));
    }

    private static boolean hasNativeVersion(File script) {
        return hasMesVersion(script, 0x9A, 0x9F);
    }

    static boolean hasMesVersion(File script, int b0, int b1) {
        if (script == null || !script.isFile()) return false;
        try (RandomAccessFile in = new RandomAccessFile(script, "r")) {
            long count = Integer.toUnsignedLong(Integer.reverseBytes(in.readInt()));
            long versionOffset = 4 + count * 6;
            if (count > 0x100000 || versionOffset + 3 > in.length()) return false;
            in.seek(versionOffset);
            return in.readUnsignedByte() == b0 && in.readUnsignedByte() == b1 && in.readUnsignedByte() == 0;
        } catch (IOException ignored) { return false; }
    }

    @Override
    public List<String> getStandardScanPaths() {
        return Arrays.asList(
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
