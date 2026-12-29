package org.dc4engine;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.*;

import org.dc4engine.profile.DalSegnoProfile;
import org.dc4engine.profile.Dc3Profile;
import org.dc4engine.profile.Dc4Profile;
import org.dc4engine.profile.GameDataFiles;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GameTitle;
import org.dc4engine.profile.GenericCircusProfile;

/** Only local entries belong in library.properties. PC games live for one Bridge connection. */
final class GameLibrary {
    private static final byte[] XP3_MAGIC = {'X', 'P', '3', 13, 10, 32, 10, 26, (byte) 139, 103, 1};
    private static final String[] INDONESIAN_PATCH_NAMES = {"id_Data", "id_data", "ID_DATA", "Id_Data", "id", "ID"};
    private static final String[] ENGLISH_PATCH_NAMES = {"eng_Data", "eng_data", "ENG_DATA", "Eng_Data", "en_Data", "en_data", "en", "EN"};


    static final class UnsupportedEngineException extends IOException {
        final String title;

        private UnsupportedEngineException(String title) {
            super((title.isEmpty() ? "This game" : title) + " uses KiriKiri. Arisa32 supports ADV32 games.");
            this.title = title;
        }
    }

    static final class Entry {
        String id, title, path, language = "jp", font = "";
        boolean remote;
        boolean remoteLanguageChosen;
        int fontSize = 22;
        boolean visualEffectsEnabled = true;
        int visualEffectLevel = 2; // 0=Off, 1=Low, 2=Normal, 3=High
        boolean stretchToScreen;
        boolean fullscreen;
        boolean cursorEnabled;
        String japanese = "", english = "", indonesian = "", enEncoding = "windows-31j", idEncoding = "windows-31j";
        String enFingerprint = "", idFingerprint = "";
        private GameProfile profile;
        GameTitle gameTitle;

        GameProfile profile() {
            if (profile == null) refreshProfile();
            return profile;
        }

        void refreshProfile() {
            File dataRoot = path == null || path.isEmpty() ? null : new File(path);
            profile = GameProfileRegistry.resolveProfile(dataRoot, title);
        }

        boolean refreshDalSegnoIdentity() {
            String edition = path == null || path.isEmpty() ? null : DalSegnoProfile.detectedEditionId(new File(path));
            if (edition == null) return false;
            gameTitle = GameTitle.byId(edition);
            profile = GameProfileRegistry.getProfileById(edition);
            if (title == null || title.isEmpty() || GameTitle.byTitle(title) != null) title = gameTitle.displayName;
            return true;
        }
        String overlay() {
            return switch (language) {
                case "jp" -> japanese;
                case "en" -> english;
                case "id" -> indonesian;
                default -> "";
            };
        }
        List<String> languages() {
            List<String> codes = new ArrayList<>();
            boolean nativeEnglish = isNativeEnglish(this);
            if (!nativeEnglish || !japanese.isEmpty()) codes.add("jp");
            if (nativeEnglish || !english.isEmpty()) codes.add("en");
            if (!indonesian.isEmpty()) codes.add("id");
            return codes;
        }
        String languageBadge() {
            if (language.equals("jp") && !japanese.isEmpty()) return "JP PATCH";
            if (language.equals("id")) return "ID PATCH";
            if (isNativeEnglish(this)) return "OFFICIAL ENG";
            return language.equals("en") ? "EN PATCH" : "JP (ORIGINAL)";
        }
        String encoding() { return language.equals("en") ? enEncoding : language.equals("id") ? idEncoding : "windows-31j"; }
        String contentId() {
            if (remote) return id;
            return language.equals("en") ? enFingerprint : language.equals("id") ? idFingerprint : id;
        }
        @Override public boolean equals(Object o) {
            if (this == o) return true;
            if (o == null || getClass() != o.getClass()) return false;
            Entry entry = (Entry) o;
            return id != null && id.equals(entry.id);
        }
        @Override public int hashCode() { return id != null ? id.hashCode() : 0; }
    }

    private static final String BRIDGE_PREFIX = "bridge-";

    static boolean isRemoteId(String id) {
        return id != null && id.startsWith(BRIDGE_PREFIX);
    }

    static Entry remote(File filesDir, String id, String name, String profile, List<String> patches) throws IOException {
        GameProfile registered = GameProfileRegistry.getProfileById(profile);
        if (!id.matches("[a-f0-9]{64}") || !registered.getId().equals(profile)
                || GenericCircusProfile.ID.equals(profile) || name.isEmpty() || name.length() > 100) {
            throw new IOException("Invalid Bridge game");
        }
        Entry game = new Entry();
        game.remote = true;
        game.id = BRIDGE_PREFIX + id;
        game.title = name;
        game.path = new File(filesDir, "bridge/" + id + "/AdvData").getAbsolutePath();
        game.profile = registered;
        game.gameTitle = GameTitle.byId(profile);
        if (patches.contains("jp")) game.japanese = new File(game.path, "jp_data").getAbsolutePath();
        if (isNativeEnglish(game)) game.language = "en";
        else if (patches.contains("en")) game.english = new File(game.path, "eng_data").getAbsolutePath();
        if (patches.contains("id")) game.indonesian = new File(game.path, "id_data").getAbsolutePath();
        return game;
    }

    final ArrayList<Entry> entries = new ArrayList<>();
    // A connected PC can temporarily share zero games.
    private List<Entry> pcGames;

    void connectPc(List<Entry> games) {
        for (Entry game : games) if (!game.remote) throw new IllegalArgumentException();
        pcGames = new ArrayList<>(games);
    }

    void disconnectPc() { pcGames = null; }
    boolean pcConnected() { return pcGames != null; }
    boolean hasPcGames() { return pcGames != null && !pcGames.isEmpty(); }

    int pcIndex(Entry game) {
        if (pcGames == null) return -1;
        // An old card or a second copy with the same save ID must never launch the wrong installation.
        for (int i = 0; i < pcGames.size(); i++) if (pcGames.get(i) == game) return i;
        return -1;
    }

    List<Entry> visibleEntries() {
        List<Entry> visible = new ArrayList<>();
        if (pcGames != null) visible.addAll(pcGames);
        visible.addAll(entries);
        return visible;
    }

    private final File file;
    GameLibrary(File root) throws IOException {
        file = new File(root, "library.properties");
        File recovery = new File(file + ".backup");
        if (!file.exists() && recovery.isFile() && !recovery.renameTo(file)) throw new IOException("Cannot recover the game library.");
        Properties p = new Properties();
        if (file.isFile()) try (InputStream in = new FileInputStream(file)) { p.load(in); }
        for (String id : p.getProperty("ids", "").split(",")) {
            if (!id.matches("[a-f0-9]{64}")) continue;
            Entry e = new Entry(); e.id = id;
            e.path = p.getProperty(id + ".path", "");
            e.title = p.getProperty(id + ".title", "");
            if (!e.refreshDalSegnoIdentity()) restoreStoredIdentity(e, p);
            boolean nativeEnglish = isNativeEnglish(e);
            e.language = p.getProperty(id + ".language", nativeEnglish ? "en" : "jp");
            if (nativeEnglish && ("jp".equals(e.language) || e.language.isEmpty())) e.language = "en";
            if (!Arrays.asList("jp", "en", "id").contains(e.language)) e.language = nativeEnglish ? "en" : "jp";
            e.font = p.getProperty(id + ".font", "");
            try { e.fontSize = Math.max(18, Math.min(22, Integer.parseInt(p.getProperty(id + ".fontSize", "22")))); }
            catch (NumberFormatException ignored) { e.fontSize = 22; }
            e.visualEffectsEnabled = !"false".equals(p.getProperty(id + ".visualEffectsEnabled",
                    p.getProperty(id + ".sakuraEnabled", "true")));
            String storedLevel = p.getProperty(id + ".visualEffectLevel");
            if (storedLevel != null) {
                try { e.visualEffectLevel = Math.max(0, Math.min(3, Integer.parseInt(storedLevel.trim()))); }
                catch (NumberFormatException ignored) { e.visualEffectLevel = e.visualEffectsEnabled ? 2 : 0; }
                e.visualEffectsEnabled = e.visualEffectLevel > 0;
            } else {
                e.visualEffectLevel = e.visualEffectsEnabled ? 2 : 0;
            }
            e.stretchToScreen = "true".equals(p.getProperty(id + ".stretchToScreen", "false"));
            e.fullscreen = "true".equals(p.getProperty(id + ".fullscreen", "false"));
            e.cursorEnabled = "true".equals(p.getProperty(id + ".cursorEnabled", "false"));
            e.english = p.getProperty(id + ".en", ""); e.indonesian = p.getProperty(id + ".id", "");
            e.enEncoding = p.getProperty(id + ".enEncoding", "windows-31j");
            e.idEncoding = p.getProperty(id + ".idEncoding", "windows-31j");
            e.enFingerprint = p.getProperty(id + ".enFingerprint", "");
            e.idFingerprint = p.getProperty(id + ".idFingerprint", "");
            autoDetectOverlays(e);
            if (e.overlay().isEmpty() && (!nativeEnglish || e.language.equals("id"))) {
                e.language = nativeEnglish ? "en" : "jp";
            }
            entries.add(e);
        }
    }

    private static void restoreStoredIdentity(Entry e, Properties p) {
        String titleId = p.getProperty(e.id + ".titleId");
        e.gameTitle = GameTitle.byId(titleId);
        if (e.gameTitle == null && !"".equals(titleId)) restoreLegacyTitle(e);
        if (e.title.isEmpty() && e.gameTitle != null) e.title = e.gameTitle.displayName;
        String profileId = p.getProperty(e.id + ".profile");
        GameProfile storedProfile = GameProfileRegistry.getProfileById(profileId);
        if (storedProfile.getId().equalsIgnoreCase(profileId)) e.profile = storedProfile;
        if (e.profile != null && GenericCircusProfile.ID.equals(e.profile.getId())) {
            GameProfile upgraded = upgradeGenericProfile(e);
            if (upgraded != null) e.profile = upgraded;
        }
        if (e.gameTitle != null && e.profile != null && !e.profile.getId().equalsIgnoreCase(e.gameTitle.id)) {
            GameProfile byTitle = GameProfileRegistry.getProfileById(e.gameTitle.id);
            if (byTitle.getId().equalsIgnoreCase(e.gameTitle.id)) e.profile = byTitle;
        }
    }
    private static GameProfile upgradeGenericProfile(Entry e) {
        if (e.gameTitle != null) {
            GameProfile byTitle = GameProfileRegistry.getProfileById(e.gameTitle.id);
            if (byTitle.getId().equalsIgnoreCase(e.gameTitle.id)) return byTitle;
        }
        if (e.path != null && !e.path.isEmpty()) {
            GameProfile detected = GameProfileRegistry.resolveProfile(new File(e.path), e.title);
            if (!GenericCircusProfile.ID.equals(detected.getId())) return detected;
        }
        return null;
    }

    private static void restoreLegacyTitle(Entry e) {
        boolean normalize = e.title.isEmpty() || e.title.startsWith("D.C.4") || e.title.startsWith("D.S.") ||
                e.title.contains("\u30c0\u30fb\u30ab\u30fc\u30dd") || e.title.contains("\u30d5\u30a9\u30fc\u30c1\u30e5\u30cd\u30a4\u30c8") || e.title.contains("Archives");
        File dataRoot = new File(e.path);
        if (!e.path.isEmpty() && dataRoot.exists()) {
            String detected = detectTitle(dataRoot, e);
            if (normalize) e.title = detected;
        } else {
            if (normalize) e.title = GameTitle.legacyDisplayName(e.title);
            e.gameTitle = GameTitle.byDisplayName(e.title);
        }
    }

    static String detectTitle(File dataRoot) {
        return detectTitle(dataRoot, null);
    }

    static String detectTitle(File dataRoot, Entry entry) {
        if (entry != null) entry.gameTitle = null;
        if (dataRoot == null) return "CIRCUS ADV32";
        String kirikiri = Dc4Profile.kirikiriFolderTitle(dataRoot);
        if (kirikiri != null) return kirikiri;
        GameTitle detected = GameTitle.detect(dataRoot);
        if (entry != null) entry.gameTitle = detected;
        if (detected != null) return detected.displayName;
        return dataRoot.getName().isEmpty() ? "CIRCUS ADV32 Game" : dataRoot.getName();
    }

    void save() throws IOException {
        Properties p = new Properties(); StringBuilder ids = new StringBuilder();
        for (Entry e : entries) {
            if (ids.length() != 0) ids.append(','); ids.append(e.id);
            p.setProperty(e.id + ".path", e.path); p.setProperty(e.id + ".title", e.title);
            p.setProperty(e.id + ".profile", e.profile().getId());
            p.setProperty(e.id + ".titleId", e.gameTitle != null ? e.gameTitle.id : "");
            p.setProperty(e.id + ".language", e.language); p.setProperty(e.id + ".font", e.font);
            p.setProperty(e.id + ".fontSize", Integer.toString(e.fontSize));
            p.setProperty(e.id + ".visualEffectsEnabled", Boolean.toString(e.visualEffectLevel > 0));
            p.setProperty(e.id + ".visualEffectLevel", Integer.toString(e.visualEffectLevel));
            p.setProperty(e.id + ".stretchToScreen", Boolean.toString(e.stretchToScreen));
            p.setProperty(e.id + ".fullscreen", Boolean.toString(e.fullscreen));
            p.setProperty(e.id + ".cursorEnabled", Boolean.toString(e.cursorEnabled));
            p.setProperty(e.id + ".en", e.english); p.setProperty(e.id + ".id", e.indonesian);
            p.setProperty(e.id + ".enEncoding", e.enEncoding); p.setProperty(e.id + ".idEncoding", e.idEncoding);
            p.setProperty(e.id + ".enFingerprint", e.enFingerprint); p.setProperty(e.id + ".idFingerprint", e.idFingerprint);
        }
        p.setProperty("ids", ids.toString());
        File tmp = new File(file + ".new"), backup = new File(file + ".backup");
        try (FileOutputStream out = new FileOutputStream(tmp)) { p.store(out, "Arisa32 game library"); out.getFD().sync(); }
        if (backup.exists() && !backup.delete()) throw new IOException("Cannot update library backup");
        boolean existed = file.exists();
        if (existed && !file.renameTo(backup)) throw new IOException("Cannot back up library");
        if (!tmp.renameTo(file)) {
            if (existed && !backup.renameTo(file)) throw new IOException("Cannot restore library; backup retained");
            throw new IOException("Cannot save library");
        }
        if (backup.exists()) backup.delete();
    }
    Entry find(String id) { for (Entry e : entries) if (e.id.equals(id)) return e; return null; }
    Entry findByPath(String path) {
        if (path == null) return null;
        for (Entry e : entries) {
            if (e.path != null && e.path.equalsIgnoreCase(path)) return e;
        }
        return null;
    }
    void reload() throws IOException {
        GameLibrary restored = new GameLibrary(file.getParentFile());
        entries.clear(); entries.addAll(restored.entries);
    }
    static void autoDetectOverlays(Entry e) {
        if (e == null || e.path == null || e.path.isEmpty()) return;
        File dataDir = new File(e.path);
        File root = GameDataFiles.gameRoot(dataDir);
        boolean dalSegno = DalSegnoProfile.isBaseEdition(DalSegnoProfile.detectedEditionId(dataDir));
        File indonesian = dalSegno ? storedOverlay(dataDir, e.indonesian) : null;
        if (dalSegno && indonesian == null) {
            e.indonesian = "";
            e.idFingerprint = "";
        }
        if (indonesian == null) indonesian = findOverlay(root, dataDir, INDONESIAN_PATCH_NAMES, dalSegno);
        if (indonesian != null) {
            e.indonesian = indonesian.getAbsolutePath();
            e.idFingerprint = overlayFingerprint(indonesian, e.idFingerprint);
        }
        File english = dalSegno ? storedOverlay(dataDir, e.english) : null;
        if (dalSegno && english == null) {
            e.english = "";
            e.enFingerprint = "";
        }
        if (english == null) english = findOverlay(root, dataDir, ENGLISH_PATCH_NAMES, dalSegno);
        if (english != null) {
            e.english = english.getAbsolutePath();
            e.enFingerprint = overlayFingerprint(english, e.enFingerprint);
        }
    }

    private static File storedOverlay(File dataDir, String path) {
        if (path.isEmpty()) return null;
        File overlay = new File(path);
        return overlay.isDirectory() && DalSegnoProfile.isOverlayCompatible(dataDir, overlay)
                && Dc3Profile.isOverlayCompatible(dataDir, overlay) ? overlay : null;
    }

    private static File findOverlay(File root, File dataDir, String[] names, boolean dalSegno) {
        for (String name : names) {
            File candidate = new File(root, name);
            if (!candidate.isDirectory() && !root.equals(dataDir)) candidate = new File(dataDir, name);
            candidate = packagedOverlay(candidate);
            if (candidate != null && candidate.isDirectory()
                    && (!dalSegno || DalSegnoProfile.isOverlayCompatible(dataDir, candidate))
                    && Dc3Profile.isOverlayCompatible(dataDir, candidate) &&
                    (hasMesScripts(candidate, true) ||
                    new File(candidate, "MOVIE").isDirectory() || new File(candidate, "Movie").isDirectory() ||
                    new File(candidate, "MOVIES").isDirectory())) {
                return candidate;
            }
        }
        return null;
    }

    private static File packagedOverlay(File directory) {
        if (!directory.isDirectory() || hasMesScripts(directory, true)) return directory;
        File[] children = directory.listFiles();
        if (children == null) return directory;
        List<File> candidates = new ArrayList<>();
        for (File child : children) {
            String name = child.getName().toLowerCase(Locale.ROOT);
            if (!child.isDirectory() || name.startsWith("save") || name.contains("backup")
                    || name.contains("cache") || name.contains("original")) continue;
            File data = name.equals("advdata") ? child
                    : name.contains("patch") || name.contains("translation")
                            ? GameDataFiles.child(child, "AdvData") : null;
            if (data != null && hasMesScripts(data, true)) candidates.add(data);
        }
        if (candidates.size() > 1) return null;
        return candidates.isEmpty() ? directory : candidates.get(0);
    }

    private static String overlayFingerprint(File directory, String previous) {
        try {
            return fingerprint(directory);
        } catch (Exception ignored) {
            return previous;
        }
    }

    static boolean isNativeEnglish(Entry e) {
        return e != null && DalSegnoProfile.isBaseEdition(e.profile().getId());
    }

    private static boolean hasMesScripts(File dir, boolean overlay) {
        if (dir == null || !dir.isDirectory()) return false;
        File mes = new File(dir, "MES");
        if (!mes.isDirectory()) {
            File[] sub = dir.listFiles();
            if (sub != null) {
                for (File s : sub) {
                    if (s.isDirectory() && s.getName().equalsIgnoreCase("MES")) {
                        mes = s;
                        break;
                    }
                }
            }
        }
        if (!mes.isDirectory()) return false;
        if (!overlay && kirikiriGame(dir) != null) return false;
        if (!overlay && (new File(mes, "start.mes").isFile() || new File(mes, "dc4_start.mes").isFile())) return true;
        File[] list = mes.listFiles();
        if (list != null) {
            for (File f : list) {
                if (f.isFile() && f.getName().toLowerCase(Locale.ROOT).endsWith(".mes")) return true;
            }
        }
        return false;
    }

    static String baseDataError(File root) {
        File[] scripts = new File(root, "MES").listFiles();
        if (scripts == null) return null;
        boolean dc4 = false;
        for (File script : scripts) {
            String name = script.getName().toLowerCase(Locale.ROOT);
            if (name.startsWith("dc4_") && name.endsWith(".mes") && script.isFile()) {
                dc4 = true;
                break;
            }
        }
        if (!dc4) return null;
        for (String folder : new String[]{"GRP", "DAT"}) {
            File[] files = new File(root, folder).listFiles();
            if (files == null) continue;
            for (File file : files) {
                if (!file.getName().equalsIgnoreCase("NAMES.DAT") || !file.isFile()) continue;
                try (InputStream in = new FileInputStream(file)) {
                    if (in.read() == 7 && in.read() == 0 && in.read() == 0 && in.read() == 0
                            && file.length() > 4) return null;
                } catch (IOException ignored) {}
            }
        }
        return "GRP/NAMES.DAT";
    }

    static boolean isXp3Archive(InputStream input) throws IOException {
        byte[] header = new byte[XP3_MAGIC.length];
        try {
            new DataInputStream(input).readFully(header);
            return Arrays.equals(header, XP3_MAGIC);
        } catch (EOFException truncated) {
            return false;
        }
    }

    private static boolean hasKirikiriData(File folder) {
        if (folder == null) return false;
        String[] names = folder.list();
        if (names == null) return false;
        for (String name : names) {
            if (name.equalsIgnoreCase("startup.tjs") && new File(folder, name).isFile()) return true;
            if (!name.toLowerCase(Locale.ROOT).endsWith(".xp3")) continue;
            try (InputStream in = new FileInputStream(new File(folder, name))) {
                if (isXp3Archive(in)) return true;
            } catch (IOException ignored) {}
        }
        return false;
    }

    static String kirikiriGame(File path) {
        if (path == null) return null;
        String title = org.dc4engine.profile.Dc4Profile.kirikiriFolderTitle(path);
        if (title != null) return title;
        File game = path.getName().equalsIgnoreCase("AdvData") ? path.getParentFile() : path;
        if (hasKirikiriData(path) || (game != path && hasKirikiriData(game)))
            return game == null ? path.getName() : game.getName();
        return null;
    }

    static void rejectKirikiri(String title) throws UnsupportedEngineException {
        if (title != null) throw new UnsupportedEngineException(title);
    }

    static File findPreset(File storage, String presetId) {
        if (storage == null || !storage.isDirectory()) return null;
        GameTitle preset = GameTitle.byPresetId(presetId);
        List<String> paths = preset != null ? preset.getStandardScanPaths()
                : Arrays.asList("AdvData", "Advdata", "Games/AdvData");
        for (String path : paths) {
            File data = probeDir(new File(storage, path));
            if (data != null && (preset == null || preset.matchesPreset(data, true))) return data;
        }
        return preset == null ? null : findPresetInFolders(storage, preset, 2);
    }

    private static File findPresetInFolders(File parent, GameTitle preset, int levels) {
        File[] folders = parent.listFiles();
        if (folders == null) return null;
        for (File folder : folders) {
            String name = folder.getName().toLowerCase(Locale.ROOT);
            if (!folder.isDirectory() || name.startsWith(".") || (levels == 2 && name.startsWith("android"))) continue;
            File data = probeDir(folder);
            if (data != null && preset.matchesPreset(data, false)) return data;
            if (levels == 1 || kirikiriGame(folder) != null) continue;
            File nested = findPresetInFolders(folder, preset, levels - 1);
            if (nested != null) return nested;
        }
        return null;
    }

    static File probeDir(File dir) {
        if (dir == null || !dir.isDirectory()) return null;
        File target = dir;
        File mesDir = new File(target, "MES");
        if (!mesDir.isDirectory()) {
            File adv = new File(target, "AdvData");
            if (!adv.isDirectory()) adv = new File(target, "Advdata");
            if (adv.isDirectory() && new File(adv, "MES").isDirectory()) {
                target = adv;
                mesDir = new File(adv, "MES");
            }
        }
        if (!mesDir.isDirectory() || GameLibrary.kirikiriGame(target) != null ||
                GameLibrary.baseDataError(target) != null) return null;
        File startMes = new File(mesDir, "start.mes");
        if (startMes.isFile()) {
            try (InputStream in = new FileInputStream(startMes)) {
                if (in.read() >= 0) return target;
            } catch (IOException ignored) {}
        }
        File dc4StartMes = new File(mesDir, "dc4_start.mes");
        if (dc4StartMes.isFile()) {
            try (InputStream in = new FileInputStream(dc4StartMes)) {
                if (in.read() >= 0) return target;
            } catch (IOException ignored) {}
        }
        File[] mesList = mesDir.listFiles();
        if (mesList != null) {
            for (File f : mesList) {
                if (f.getName().toLowerCase(Locale.ROOT).endsWith(".mes") && f.isFile()) {
                    try (InputStream in = new FileInputStream(f)) {
                        if (in.read() >= 0) return target;
                    } catch (IOException ignored) {}
                }
            }
        }
        return null;
    }


    static File dataRoot(File path, boolean overlay) throws IOException {
        if (!overlay) rejectKirikiri(kirikiriGame(path));
        if (hasMesScripts(path, overlay)) return path;
        File[] list = path.listFiles();
        if (list != null) {
            for (File child : list) {
                if (child.isDirectory() && child.getName().equalsIgnoreCase("AdvData")) {
                    if (hasMesScripts(child, overlay)) return child;
                }
            }
            for (File child : list) {
                if (child.isDirectory()) {
                    if (hasMesScripts(child, overlay)) return child;
                    File[] sub = child.listFiles();
                    if (sub != null) {
                        for (File sc : sub) {
                            if (sc.isDirectory() && sc.getName().equalsIgnoreCase("AdvData") && hasMesScripts(sc, overlay)) {
                                return sc;
                            }
                        }
                    }
                }
            }
        }
        throw new IOException(overlay ? "Choose a translation folder containing MES." : "Choose AdvData or its parent folder containing MES scripts.");
    }
    static String fingerprint(File data) throws IOException {
        try {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            File root = new File(data, "MES"); ArrayList<File> scripts = new ArrayList<>();
            collect(root, scripts, 0);
            if (scripts.isEmpty()) throw new IOException("The MES folder contains no scripts.");
            Collections.sort(scripts, Comparator.comparing(f -> f.getAbsolutePath()));
            long total = 0; byte[] bytes = new byte[65536];
            for (File script : scripts) {
                String relative = root.toURI().relativize(script.toURI()).getPath();
                digest.update(relative.getBytes(StandardCharsets.UTF_8)); digest.update((byte) 0);
                try (InputStream in = new FileInputStream(script)) {
                    int n; while ((n = in.read(bytes)) >= 0) {
                        total += n; if (total > 1024L * 1024 * 1024) throw new IOException("MES scripts exceed 1 GiB.");
                        digest.update(bytes, 0, n);
                    }
                }
                digest.update((byte) 0);
            }
            StringBuilder out = new StringBuilder();
            for (byte b : digest.digest()) out.append(String.format(Locale.ROOT, "%02x", b & 255));
            return out.toString();
        } catch (java.security.NoSuchAlgorithmException error) { throw new IOException(error); }
    }
    private static void collect(File dir, ArrayList<File> out, int depth) throws IOException {
        if (depth > 12) throw new IOException("MES folders are nested too deeply.");
        File[] files = dir.listFiles(); if (files == null) throw new IOException("Cannot read " + dir);
        for (File file : files) {
            if (!file.getCanonicalPath().startsWith(dir.getCanonicalPath() + File.separator)) throw new IOException("Linked files are unsupported.");
            if (file.isDirectory()) collect(file, out, depth + 1);
            else if (file.getName().toLowerCase(Locale.ROOT).endsWith(".mes")) out.add(file);
            if (out.size() > 20000) throw new IOException("Too many script files.");
        }
    }
}
