package org.dc4engine.profile;

import android.graphics.RectF;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

/**
 * Shared profile implementation for D.C. III titles (With You 0xA09F, Dream Days 0xA5A8).
 * Each edition is strictly isolated by MES version, script prefix, save prefix, and overlay check.
 */
public final class Dc3Profile implements GameProfile {
    public static final String PLATINUM_PARTNER_ID = "dc3pp";
    public static final String WITH_YOU_ID = "dc3wy";
    public static final String DREAM_DAYS_ID = "dc3dd";
    public static final int PLATINUM_PARTNER_VERSION = 0x9872;
    public static final int WITH_YOU_VERSION = 0xA09F;
    public static final int DREAM_DAYS_VERSION = 0xA5A8;

    public enum Edition {
        PLATINUM_PARTNER(
                PLATINUM_PARTNER_ID,
                "D.C. III P.P. ~Da Capo III Platinum Partner~",
                "DC3PP",
                "SaveData",
                4,
                100,
                "02.dat",
                PLATINUM_PARTNER_VERSION,
                "dc3pp_",
                new String[]{"DC3PP.EXE", "DC3PP.exe", "DC3PPLauncher.exe"},
                new String[]{"dc3pp", "platinum partner", "d.c.iii p.p.", "d.c. iii p.p.", "\u30d7\u30e9\u30c1\u30ca\u30d1\u30fc\u30c8\u30ca\u30fc"},
                Arrays.asList(
                        "Gamehub/DC3PP/AdvData",
                        "Gamehub/DC3PP",
                        "Gamehub/D.C. III P.P/AdvData",
                        "Gamehub/Da Capo III Platinum Partner/AdvData",
                        "DC3PP/AdvData",
                        "DC3PP/Advdata",
                        "DC3PP",
                        "Games/DC3PP/AdvData",
                        "Games/DC3PP/Advdata",
                        "Download/DC3PP/AdvData"
                )
        ),
        WITH_YOU(
                WITH_YOU_ID,
                "D.C. III With You ~Da Capo III With You~",
                "DC3WY",
                "Savegame",
                3,
                97,
                "01.dat",
                WITH_YOU_VERSION,
                "wy_",
                new String[]{"DC3WY.EXE", "DC3WY.exe", "DC3WYLauncher.exe"},
                new String[]{"dc3wy", "with you", "\u30a6\u30a3\u30ba\u30e6\u30fc"},
                Arrays.asList(
                        "Gamehub/DC3WY/AdvData",
                        "Gamehub/DC3WY",
                        "Gamehub/D.C. III With You/AdvData",
                        "Gamehub/Da Capo III With You/AdvData",
                        "DC3WY/AdvData",
                        "DC3WY/Advdata",
                        "DC3WY",
                        "Games/DC3WY/AdvData",
                        "Games/DC3WY/Advdata",
                        "Download/DC3WY/AdvData"
                )
        ),
        DREAM_DAYS(
                DREAM_DAYS_ID,
                "D.C. III Dream Days ~Da Capo III Dream Days~",
                "DC3DD",
                "savedata",
                3,
                97,
                "01.dat",
                DREAM_DAYS_VERSION,
                "dd_",
                new String[]{"DC3DD.exe", "DC3DD.EXE", "DC3DDLauncher.exe"},
                new String[]{"dc3dd", "dream days", "dreamdays", "\u30c9\u30ea\u30fc\u30e0\u30c7\u30a4\u30ba"},
                Arrays.asList(
                        "Gamehub/DC3DD/AdvData",
                        "Gamehub/DC3DD",
                        "Gamehub/D.C. III Dream Days/AdvData",
                        "Gamehub/Da Capo III Dream Days/AdvData",
                        "DC3DD/AdvData",
                        "DC3DD/Advdata",
                        "DC3DD",
                        "Games/DC3DD/AdvData",
                        "Games/DC3DD/Advdata",
                        "Download/DC3DD/AdvData"
                )
        );

        final String id;
        final String displayName;
        final String savePrefix;
        final String saveSubdir;
        final int firstManualSlot;
        final int regularSlots;
        final String autoSaveSuffix;
        final int mesVersion;
        final String scriptPrefix;
        final String[] exeNames;
        final String[] pathTokens;
        final List<String> scanPaths;

        Edition(String id, String displayName, String savePrefix, String saveSubdir,
                int firstManualSlot, int regularSlots, String autoSaveSuffix,
                int mesVersion, String scriptPrefix,
                String[] exeNames, String[] pathTokens, List<String> scanPaths) {
            this.id = id;
            this.displayName = displayName;
            this.savePrefix = savePrefix;
            this.saveSubdir = saveSubdir;
            this.firstManualSlot = firstManualSlot;
            this.regularSlots = regularSlots;
            this.autoSaveSuffix = autoSaveSuffix;
            this.mesVersion = mesVersion;
            this.scriptPrefix = scriptPrefix;
            this.exeNames = exeNames;
            this.pathTokens = pathTokens;
            this.scanPaths = scanPaths;
        }
    }

    private final Edition edition;

    public Dc3Profile(Edition edition) {
        this.edition = edition;
    }

    public static boolean isFamily(String id) {
        return PLATINUM_PARTNER_ID.equals(id) || WITH_YOU_ID.equals(id) || DREAM_DAYS_ID.equals(id);
    }

    public static String detectedEditionId(File dataRoot) {
        if (dataRoot == null) return null;
        File mes = originalMesDir(dataRoot);
        int version = readMesVersion(GameDataFiles.child(mes, "main.mes"));
        for (Edition ed : Edition.values()) {
            if (version == ed.mesVersion) return ed.id;
        }
        File gameRoot = GameDataFiles.gameRoot(dataRoot);
        for (Edition ed : Edition.values()) {
            if (GameDataFiles.hasEntryWithPrefix(mes, ed.scriptPrefix)
                    || GameDataFiles.hasAnyFile(gameRoot, ed.exeNames)
                    || GameDataFiles.hasAnyFile(dataRoot, ed.exeNames)) {
                return ed.id;
            }
        }
        return null;
    }

    public static String nativeSaveEdition(String filename) {
        if (filename == null) return null;
        String lower = filename.toLowerCase(Locale.ROOT);
        if (!lower.matches("(?:dc3pp|dc3wy|dc3dd)[0-9]{2,3}\\.(?:arisa\\.dat|png|dat(?:\\.(?:arisa|icon|png|txt|preview\\.bmp))?)")) {
            return null;
        }
        if (lower.startsWith("dc3pp")) return PLATINUM_PARTNER_ID;
        return lower.startsWith("dc3wy") ? WITH_YOU_ID : DREAM_DAYS_ID;
    }

    public static boolean isOverlayCompatible(File base, File overlay) {
        if (overlay == null) return true;
        String id = detectedEditionId(base);
        if (id == null) return true;
        int expected = PLATINUM_PARTNER_ID.equals(id) ? PLATINUM_PARTNER_VERSION
                : WITH_YOU_ID.equals(id) ? WITH_YOU_VERSION : DREAM_DAYS_VERSION;
        File mes = GameDataFiles.child(overlay, "MES");
        return !mes.exists() || overlayScriptsMatch(mes, expected, 0);
    }

    @Override
    public String getId() {
        return edition.id;
    }

    @Override
    public String getDisplayName() {
        return edition.displayName;
    }

    @Override
    public boolean matches(File dataRoot, String pathLower) {
        if (dataRoot == null && pathLower == null) return false;
        String detected = detectedEditionId(dataRoot);
        if (detected != null) return edition.id.equals(detected);
        String hint = GameDataFiles.pathHint(dataRoot, pathLower);
        if (Dc4Profile.kirikiriTitle(hint) != null || DalSegnoProfile.detectedEditionId(dataRoot) != null) {
            return false;
        }
        for (String token : edition.pathTokens) {
            if (hint.contains(token)) return true;
        }
        return false;
    }

    @Override
    public String getSaveSubdir() {
        return edition.saveSubdir;
    }

    @Override
    public String getSaveFilePrefix() {
        return edition.savePrefix;
    }

    @Override
    public int extractSlotNumber(String name) {
        int slot = NativeSaveFiles.slot(name, edition.savePrefix, edition.firstManualSlot);
        return slot <= edition.regularSlots ? slot : -1;
    }

    @Override
    public File resolveSlotSaveFile(File dir, int index) {
        return index >= 0 && index < edition.regularSlots
                ? NativeSaveFiles.resolve(dir, edition.savePrefix, edition.firstManualSlot, index + 1) : null;
    }

    @Override
    public File resolveQuickSaveFile(File dir) {
        return NativeSaveFiles.resolve(dir, edition.savePrefix, edition.firstManualSlot, 0);
    }

    @Override
    public File resolveLatestSaveCopy(File dir) {
        return NativeSaveFiles.latestCopy(dir, edition.savePrefix);
    }

    @Override
    public File resolveAutoSaveFile(File dir) {
        return dir == null ? null : GameDataFiles.child(dir, edition.savePrefix + edition.autoSaveSuffix);
    }

    @Override
    public File[] resolveSaveFiles(File dir, int count) {
        return Arrays.copyOf(
                NativeSaveFiles.resolveAll(dir, edition.savePrefix, edition.firstManualSlot, Math.min(count, edition.regularSlots)),
                count + 1);
    }

    @Override
    public File saveTarget(File dir, int slot) {
        return slot >= -1 && slot < edition.regularSlots
                ? NativeSaveFiles.target(dir, edition.savePrefix, edition.firstManualSlot, slot + 1) : null;
    }

    @Override
    public boolean isNativeSaveFile(String name) {
        return NativeSaveFiles.accepts(name, edition.savePrefix);
    }

    @Override
    public List<String> getStandardScanPaths() {
        return edition.scanPaths;
    }

    @Override
    public List<File> getMovieSearchDirs(File dataRoot, String language) {
        List<File> dirs = new ArrayList<>();
        if (dataRoot == null) return dirs;
        File gameRoot = GameDataFiles.gameRoot(dataRoot);
        if ("id".equalsIgnoreCase(language)) addMovieDir(dirs, GameDataFiles.child(gameRoot, "id_Data"));
        if ("en".equalsIgnoreCase(language)) addMovieDir(dirs, GameDataFiles.child(gameRoot, "eng_data"));
        addMovieDir(dirs, dataRoot);
        addMovieDir(dirs, gameRoot);
        return dirs;
    }

    @Override
    public File resolveMovieFile(File dataRoot, String language, String assetName) {
        if (dataRoot == null || assetName == null || assetName.isEmpty()) return null;
        String clean = new File(assetName.replace('\\', '/')).getName();
        for (File dir : getMovieSearchDirs(dataRoot, language)) {
            File candidate = GameDataFiles.child(dir, clean);
            if (candidate.isFile()) return candidate;
        }
        return null;
    }

    @Override
    public RectF getActiveFrameRect() {
        return new RectF(0, 0, 1280, 720);
    }

    private static void addMovieDir(List<File> out, File root) {
        if (root == null) return;
        File movie = GameDataFiles.child(root, "MOVIE");
        if (movie.isDirectory()) out.add(movie);
    }

    private static File originalMesDir(File root) {
        File advData = GameDataFiles.child(GameDataFiles.gameRoot(root), "AdvData");
        File mes = GameDataFiles.child(advData, "MES");
        return mes.isDirectory() ? mes : GameDataFiles.mesDir(root);
    }

    private static boolean overlayScriptsMatch(File directory, int version, int depth) {
        if (depth > 12) return false;
        File[] files = directory.listFiles();
        if (files == null) return false;
        for (File file : files) {
            if (file.isDirectory()) {
                if (!overlayScriptsMatch(file, version, depth + 1)) return false;
            } else if (file.getName().toLowerCase(Locale.ROOT).endsWith(".mes")
                    && readMesVersion(file) != version) {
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
        } catch (IOException ignored) {
            return 0;
        }
    }
}
