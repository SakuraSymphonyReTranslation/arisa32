package org.dc4engine.profile;

import java.io.File;

public final class GameFonts {
    public static final String ASSET_PREFIX = "asset://";
    public static final String BUNDLED_MS_GOTHIC = ASSET_PREFIX + "fonts/MSGOTHIC.TTC";
    public static final String BUNDLED_PRETENDARD = ASSET_PREFIX + "fonts/PretendardJP-Bold.ttf";

    private GameFonts() {}

    public static File defaultFont(GameProfile profile, File dataRoot, File fallback) {
        File nativeFont = profile.resolveDefaultFont(dataRoot);
        return nativeFont != null ? nativeFont : fallback;
    }

    public static String resolve(GameProfile profile, File dataRoot, String selected, File fallback) {
        if ("SYSTEM_DEFAULT".equals(selected)) return "";
        if (selected != null && selected.startsWith(ASSET_PREFIX)) return selected;
        if (selected != null && !selected.isEmpty() && new File(selected).isFile()) return selected;
        File font = defaultFont(profile, dataRoot, fallback);
        return font != null ? font.getAbsolutePath() : "";
    }

    public static String resolveWithAssetDefault(GameProfile profile, File dataRoot, String selected) {
        if ("SYSTEM_DEFAULT".equals(selected)) return "";
        if (selected != null && selected.startsWith(ASSET_PREFIX)) return selected;
        if (selected != null && !selected.isEmpty() && new File(selected).isFile()) return selected;
        File nativeFont = profile.resolveDefaultFont(dataRoot);
        return nativeFont != null ? nativeFont.getAbsolutePath() : BUNDLED_MS_GOTHIC;
    }
}
