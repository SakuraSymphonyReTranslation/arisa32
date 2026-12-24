package org.dc4engine.profile;

import java.io.File;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

public final class DcsvProfile extends Dc1BaseProfile {
    public static final String ID = "dcsv";
    private static final int[] VERSIONS = {0x636C};
    private static final Map<String, String> SIDE_STORY_TITLES = new HashMap<>();
    static {
        SIDE_STORY_TITLES.put("ss_main", "Side Story");
        SIDE_STORY_TITLES.put("ss_a", "Side Story - Alice");
        SIDE_STORY_TITLES.put("ss_ae", "Side Story - Alice (End)");
        SIDE_STORY_TITLES.put("ss_b", "Side Story - Miharu");
        SIDE_STORY_TITLES.put("ss_be", "Side Story - Miharu (End)");
        SIDE_STORY_TITLES.put("ss_d", "Side Story - Kanae");
        SIDE_STORY_TITLES.put("ss_de", "Side Story - Kanae (End)");
        SIDE_STORY_TITLES.put("ss_e", "Side Story - Emi");
        SIDE_STORY_TITLES.put("ss_ee", "Side Story - Emi (End)");
        SIDE_STORY_TITLES.put("ss_g", "Side Story - Suginami");
        SIDE_STORY_TITLES.put("ss_ge", "Side Story - Suginami (End)");
        SIDE_STORY_TITLES.put("ss_k", "Side Story - Kotori");
        SIDE_STORY_TITLES.put("ss_ke", "Side Story - Kotori (End)");
        SIDE_STORY_TITLES.put("ss_m", "Side Story - Mako");
        SIDE_STORY_TITLES.put("ss_me", "Side Story - Mako (End)");
        SIDE_STORY_TITLES.put("ss_n", "Side Story - Nemu");
        SIDE_STORY_TITLES.put("ss_ne", "Side Story - Nemu (End)");
        SIDE_STORY_TITLES.put("ss_r", "Side Story - Yoriko");
        SIDE_STORY_TITLES.put("ss_re", "Side Story - Yoriko (End)");
        SIDE_STORY_TITLES.put("ss_s", "Side Story - Sakura");
        SIDE_STORY_TITLES.put("ss_se", "Side Story - Sakura (End)");
        SIDE_STORY_TITLES.put("ss_t", "Side Story - Tamaki");
        SIDE_STORY_TITLES.put("ss_te", "Side Story - Tamaki (End)");
        SIDE_STORY_TITLES.put("ss_w", "Side Story - Moe");
        SIDE_STORY_TITLES.put("ss_we", "Side Story - Moe (End)");
        SIDE_STORY_TITLES.put("ss_y", "Side Story - Yoriko");
        SIDE_STORY_TITLES.put("ss_ye", "Side Story - Yoriko (End)");
    }

    @Override public String getId() { return ID; }
    @Override public String getSaveFilePrefix() { return "DCSV"; }
    @Override protected int[] classicMesVersions() { return VERSIONS; }

    @Override public String resolveScenarioTitle(String scriptName, String language,
            Map<String, String> exeTitles, Map<String, String> jpToIdTitles) {
        if (scriptName != null) {
            String key = scriptName.toLowerCase(Locale.ROOT);
            if (key.endsWith(".mes")) key = key.substring(0, key.length() - 4);
            String title = SIDE_STORY_TITLES.get(key);
            if (title != null) return title;
        }
        return super.resolveScenarioTitle(scriptName, language, exeTitles, jpToIdTitles);
    }

    @Override public List<File> getMovieSearchDirs(File dataRoot, String language) {
        List<File> dirs = MovieFiles.searchDirs(dataRoot, language);
        if (dataRoot == null) return dirs;
        // D.C. Summer Vacation ships dcsvop.mpg / ekaki2.mpg directly in AdvData/.
        File advData = GameDataFiles.child(GameDataFiles.gameRoot(dataRoot), "AdvData");
        if (dataRoot.isDirectory() && !dirs.contains(dataRoot)) dirs.add(dataRoot);
        if (advData != null && advData.isDirectory() && !dirs.contains(advData)) dirs.add(advData);
        return dirs;
    }
}
