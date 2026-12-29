package org.dc4engine;

import android.content.Context;
import android.content.SharedPreferences;

/** The Bridge ID is scoped to the Google account, game profile and base script. */
final class BridgePreferences {
    private BridgePreferences() {}

    private static SharedPreferences settings(Context context, GameLibrary.Entry game) {
        if (!game.remote) throw new IllegalArgumentException();
        return context.getSharedPreferences(game.id, Context.MODE_PRIVATE);
    }

    static void restore(Context context, GameLibrary.Entry game) {
        SharedPreferences p = settings(context, game);
        String language = p.getString("language", null);
        if (language != null && game.languages().contains(language)) {
            game.language = language;
            game.remoteLanguageChosen = true;
        }
        game.font = p.getString("font", game.font);
        game.fontSize = p.getInt("fontSize", game.fontSize);
        game.visualEffectLevel = p.getInt("effects", game.visualEffectLevel);
        game.visualEffectsEnabled = game.visualEffectLevel > 0;
        game.stretchToScreen = p.getBoolean("stretch", game.stretchToScreen);
        game.fullscreen = p.getBoolean("fullscreen", game.fullscreen);
        game.cursorEnabled = p.getBoolean("cursor", game.cursorEnabled);
    }

    static void save(Context context, GameLibrary.Entry game) {
        SharedPreferences.Editor editor = settings(context, game).edit();
        if (game.remoteLanguageChosen) editor.putString("language", game.language);
        editor.putString("font", game.font).putInt("fontSize", game.fontSize)
                .putInt("effects", game.visualEffectLevel).putBoolean("stretch", game.stretchToScreen)
                .putBoolean("fullscreen", game.fullscreen).putBoolean("cursor", game.cursorEnabled).apply();
    }
}
