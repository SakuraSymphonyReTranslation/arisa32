package org.dc4engine;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import org.dc4engine.profile.DalSegnoProfile;
import org.dc4engine.profile.Dc3Profile;
import org.dc4engine.profile.GameProfile;

final class ScenarioTitleResolver {
    interface AssetSource {
        InputStream open(String path) throws IOException;
    }

    interface MesTitleSource {
        byte[][] read(String path);
    }

    private final AssetSource assets;
    private final MesTitleSource mesTitles;
    private final Map<String, String> scriptTitles = new HashMap<>();
    private final Map<String, String> jpToIdTitles = new HashMap<>();
    private String currentTitleGamePath = null;
    private boolean remoteBasePending;

    ScenarioTitleResolver(AssetSource assets, MesTitleSource mesTitles) {
        this.assets = assets;
        this.mesTitles = mesTitles;
    }

    void invalidate() {
        currentTitleGamePath = null;
    }

    String resolveScenarioTitle(GameProfile profile, String script, String language) {
        return profile.resolveScenarioTitle(script, language, scriptTitles, jpToIdTitles);
    }

    void loadScenarioTitles(GameLibrary.Entry game, String script) {
        if (game == null || game.path == null) return;
        String lang = game.language == null ? "jp" : game.language;
        String overlay = game.overlay();
        String encoding = game.encoding();
        String cacheKey = game.path + "|" + lang + "|" + overlay + "|" + encoding;
        if (cacheKey.equals(currentTitleGamePath)) {
            if (remoteBasePending) fillMissingRemoteTitle(game, script);
            return;
        }
        currentTitleGamePath = cacheKey;
        remoteBasePending = false;
        scriptTitles.clear();
        jpToIdTitles.clear();
        String profileId = game.profile().getId();
        if ("dcas".equals(profileId)) {
            loadBundledScenarioTitles(profileId);
            return;
        }
        if (usesBundledOriginalTitles(profileId)) {
            loadLocalizedScenarioTitles(game, lang, overlay, encoding, script);
            return;
        }
        if (game.remote && !overlay.isEmpty()) {
            scriptTitles.putAll(extractMesScenarioTitles(new File(overlay), encoding));
            remoteBasePending = true;
            fillMissingRemoteTitle(game, script);
            return;
        }
        loadBundledScenarioTitles(profileId);

        File base = new File(game.path);
        File parent = base.getParentFile();
        File overlayDir = overlay.isEmpty() ? null : new File(overlay);

        // Read base AdvData/MES/sce_*.mes so unpatched JP/EN builds use their own
        // authentic scenario titles rather than a different language's bundled table.
        String baseEncoding = overlayDir == null ? encoding : "windows-31j";
        Map<String, String> baseMesTitles = extractMesScenarioTitles(base, baseEncoding);
        if (!baseMesTitles.isEmpty()) scriptTitles.putAll(baseMesTitles);

        if (overlayDir != null || !"jp".equalsIgnoreCase(lang)) {
            boolean appliedOverlay = loadOverlayScenarioTitles(base, parent, overlayDir, lang, encoding,
                    "dc4ph".equals(profileId) ? baseMesTitles : null);
            // If Dal Segno runs in English with an overlay that lacks sce_*.mes/INI/EXE
            // titles on top of Japanese AdvData, keep bundled English titles as fallback.
            if (!appliedOverlay && "en".equalsIgnoreCase(lang) && DalSegnoProfile.isBaseEdition(profileId)) {
                loadBundledScenarioTitles(profileId);
            }
        }

        if (game.remote || !scriptTitles.isEmpty()) return;

        // 2. Scan for game executable (*.exe)
        List<File> exeCandidates = collectExeCandidates(base, parent);
        for (File exe : exeCandidates) {
            if (extractTitlesFromExe(exe)) break;
        }
    }

    private static boolean usesBundledOriginalTitles(String profileId) {
        return "dc2dm".equals(profileId) || Dc3Profile.isFamily(profileId);
    }

    private void loadLocalizedScenarioTitles(GameLibrary.Entry game, String lang, String overlay,
                                             String encoding, String script) {
        loadBundledScenarioTitles(game.profile().getId());
        File base = new File(game.path);
        File overlayDir = overlay.isEmpty() ? null : new File(overlay);
        if (!game.remote) {
            // Installed patches can replace the base MES as well as the executable.
            extractMesScenarioTitles(base, "windows-31j").forEach(scriptTitles::putIfAbsent);
            if (!"jp".equalsIgnoreCase(lang)) {
                loadLocalizedTitleFiles(base, overlayDir, lang);
            }
        }
        Map<String, String> activeMes = extractMesScenarioTitles(overlayDir, encoding);
        if ("jp".equalsIgnoreCase(lang)) scriptTitles.putAll(activeMes);
        else jpToIdTitles.putAll(activeMes);
        if (game.remote) {
            remoteBasePending = true;
            fillMissingRemoteTitle(game, script);
        }
    }

    private void loadLocalizedTitleFiles(File base, File overlayDir, String lang) {
        for (File ini : org.dc4engine.profile.ScenarioTitles.collectIniCandidates(
                base, base.getParentFile(), overlayDir, lang)) {
            org.dc4engine.profile.ScenarioTitles.parseScenarioIni(ini, lang, jpToIdTitles);
            if (!jpToIdTitles.isEmpty()) break;
        }
        if (overlayDir == null) return;
        File[] exes = overlayDir.listFiles((dir, name) -> name.toLowerCase(Locale.ROOT).endsWith(".exe"));
        if (exes == null) return;
        for (File exe : exes) {
            try {
                Map<String, String> titles = org.dc4engine.profile.ScenarioTitles.readExe(exe);
                for (Map.Entry<String, String> title : titles.entrySet()) {
                    if (!jpToIdTitles.containsKey(scriptTitles.get(title.getKey())))
                        jpToIdTitles.putIfAbsent(title.getKey(), title.getValue());
                }
                if (!titles.isEmpty()) break;
            } catch (IOException ignored) {}
        }
    }

    // Avoid a second set of PC reads when the patch covers all displayed slots.
    private void fillMissingRemoteTitle(GameLibrary.Entry game, String script) {
        String key = script.toLowerCase(Locale.ROOT);
        if (scriptTitles.containsKey(key) || jpToIdTitles.containsKey(key)) return;
        remoteBasePending = false;
        Map<String, String> patch = new HashMap<>(scriptTitles);
        loadBundledScenarioTitles(game.profile().getId());
        Map<String, String> base = extractMesScenarioTitles(new File(game.path), "windows-31j");
        if (usesBundledOriginalTitles(game.profile().getId())) base.forEach(scriptTitles::putIfAbsent);
        else scriptTitles.putAll(base);
        scriptTitles.putAll(patch);
    }

    private void loadBundledScenarioTitles(String profileId) {
        String titleTable = DalSegnoProfile.isBaseEdition(profileId) ? DalSegnoProfile.ID : profileId;
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                assets.open("scenario-titles/" + titleTable + ".tsv"), StandardCharsets.UTF_8))) {
            String line;
            while ((line = reader.readLine()) != null) {
                int tab = line.indexOf('\t');
                if (tab > 0) scriptTitles.put(line.substring(0, tab), line.substring(tab + 1));
            }
        } catch (IOException ignored) {}
    }

    private boolean loadOverlayScenarioTitles(File base, File parent, File overlayDir, String lang, String encoding,
                                               Map<String, String> activeBaseTitles) {
        Map<String, String> overlayMes = extractMesScenarioTitles(overlayDir, encoding);
        scriptTitles.putAll(overlayMes);
        boolean applied = !overlayMes.isEmpty();
        if ("jp".equalsIgnoreCase(lang) || !base.isDirectory()) return applied;
        List<File> iniCandidates = org.dc4engine.profile.ScenarioTitles.collectIniCandidates(base, parent, overlayDir, lang);
        for (File iniFile : iniCandidates) {
            if (!iniFile.isFile()) continue;
            org.dc4engine.profile.ScenarioTitles.parseScenarioIni(iniFile, lang, jpToIdTitles);
            if (!jpToIdTitles.isEmpty()) {
                applied = true;
                break;
            }
        }
        if (overlayDir != null && jpToIdTitles.isEmpty()) {
            applied |= loadOverlayExecutableTitles(overlayDir);
        }
        // Plus Harmony's active MES captions override optional INI/EXE title tables.
        if (activeBaseTitles != null) {
            Map<String, String> active = overlayDir == null ? activeBaseTitles : overlayMes;
            scriptTitles.putAll(active);
            jpToIdTitles.putAll(active);
        }
        return applied;
    }

    private boolean loadOverlayExecutableTitles(File overlayDir) {
        File[] exes = overlayDir.listFiles((dir, name) -> name.toLowerCase(Locale.ROOT).endsWith(".exe"));
        if (exes == null) return false;
        for (File exe : exes) {
            if (extractTitlesFromExe(exe)) return true;
        }
        return false;
    }

    private Map<String, String> extractMesScenarioTitles(File dataDir, String encoding) {
        Map<String, String> out = new HashMap<>();
        if (dataDir == null) return out;
        try {
            byte[][] pairs = mesTitles.read(dataDir.getAbsolutePath());
            if (pairs == null || pairs.length < 2) return out;
            java.nio.charset.Charset charset;
            try { charset = java.nio.charset.Charset.forName(encoding == null || encoding.isEmpty() ? "windows-31j" : encoding); }
            catch (Exception ignored) { charset = java.nio.charset.Charset.forName("windows-31j"); }
            for (int i = 0; i + 1 < pairs.length; i += 2) {
                if (pairs[i] == null || pairs[i + 1] == null) continue;
                String key = new String(pairs[i], StandardCharsets.US_ASCII);
                String title = org.dc4engine.profile.ScenarioTitles.cleanDecodedCaption(
                        new String(pairs[i + 1], charset));
                if (!key.isEmpty() && !title.isEmpty()) out.put(key, title);
            }
        } catch (UnsatisfiedLinkError | RuntimeException ignored) {}
        return out;
    }

    private static List<File> collectExeCandidates(File base, File parent) {
        List<File> exeCandidates = new ArrayList<>();
        String[] knownExes = new String[]{"DC2DM.EXE", "dc2dm.exe", "DC4.EXE", "dc4.exe", "DC4PHDL.exe", "dc4phdl.exe", "DC4Launcher.exe", "DC4PHLauncher.exe"};
        for (String kn : knownExes) {
            if (parent != null) {
                File pe = new File(parent, kn);
                if (pe.isFile() && !exeCandidates.contains(pe)) exeCandidates.add(pe);
            }
            File be = new File(base, kn);
            if (be.isFile() && !exeCandidates.contains(be)) exeCandidates.add(be);
        }
        if (parent != null) {
            File[] list = parent.listFiles((dir, name) -> name.toLowerCase(Locale.ROOT).endsWith(".exe"));
            if (list != null) for (File f : list) if (!exeCandidates.contains(f)) exeCandidates.add(f);
        }
        File[] listBase = base.listFiles((dir, name) -> name.toLowerCase(Locale.ROOT).endsWith(".exe"));
        if (listBase != null) for (File f : listBase) if (!exeCandidates.contains(f)) exeCandidates.add(f);
        return exeCandidates;
    }

    private boolean extractTitlesFromExe(File exe) {
        try {
            java.util.Map<String,String> titles = org.dc4engine.profile.ScenarioTitles.readExe(exe);
            scriptTitles.putAll(titles);
            return !titles.isEmpty();
        } catch (IOException error) { return false; }
    }

}
