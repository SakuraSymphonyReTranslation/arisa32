package org.dc4engine.profile;

import java.util.Locale;
import java.util.Map;

public final class DcwsProfile extends Dc1BaseProfile {
    public static final String ID = "dcws";
    private static final int[] VERSIONS = {0x656C, 0x005C};

    @Override public String getId() { return ID; }
    @Override public String getSaveFilePrefix() { return "DCWS"; }
    @Override protected int[] classicMesVersions() { return VERSIONS; }

    @Override public String resolveScenarioTitle(String scriptName, String language,
            Map<String, String> exeTitles, Map<String, String> jpToIdTitles) {
        if (scriptName != null) {
            String key = scriptName.toLowerCase(Locale.ROOT);
            if (key.endsWith(".mes")) key = key.substring(0, key.length() - 4);
            if ("f_prologue".equals(key)) return "Prologue";
            if ("f_epilogue".equals(key)) return "Epilogue";
            if (key.startsWith("ed_")) return "Ending";
        }
        return super.resolveScenarioTitle(scriptName, language, exeTitles, jpToIdTitles);
    }
}
