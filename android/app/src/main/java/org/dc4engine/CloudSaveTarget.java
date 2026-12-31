package org.dc4engine;

import java.io.File;
import java.io.IOException;
import org.dc4engine.profile.GameProfile;

final class CloudSaveTarget {
    static final String LOCAL = "local";
    static final String REMOTE_PLAY = "remote_play";
    static final String UNKNOWN = "unknown";

    final String gameId;
    final File savesDir;
    final String titleId;
    final GameProfile profile;
    final String language;
    final String origin;

    CloudSaveTarget(String gameId, File savesDir, String titleId, GameProfile profile, String language) {
        this.gameId = gameId;
        this.savesDir = savesDir;
        this.titleId = titleId;
        this.profile = profile;
        this.language = language;
        origin = GameLibrary.isRemoteId(gameId) ? REMOTE_PLAY : LOCAL;
    }

    static CloudSaveTarget forGame(GameLibrary.Entry game, File savesDir) {
        String titleId = game.gameTitle != null ? game.gameTitle.id : game.profile().getId();
        return new CloudSaveTarget(game.id, savesDir, titleId, game.profile(), game.language);
    }

    String profileId() { return profile != null ? profile.getId() : ""; }

    String stateScope() {
        String path;
        try { path = savesDir.getCanonicalPath(); }
        catch (IOException error) { path = savesDir.getAbsolutePath(); }
        try {
            return CloudSaveCrypto.sha256Hex(CloudSaveCrypto.utf8(gameId + "\n" + path));
        } catch (IOException error) { throw new IllegalStateException(error); }
    }

    static String normalizeOrigin(String origin) {
        if (LOCAL.equals(origin) || REMOTE_PLAY.equals(origin)) return origin;
        return UNKNOWN;
    }

    boolean needsOriginConfirmation(String sourceOrigin) {
        return !origin.equals(normalizeOrigin(sourceOrigin));
    }
}
