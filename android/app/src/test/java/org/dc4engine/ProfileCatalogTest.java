package org.dc4engine;

import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GameTitle;
import org.dc4engine.profile.GenericCircusProfile;
import org.dc4engine.profile.ProfileCatalog;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.File;
import java.io.InputStream;
import java.security.MessageDigest;
import java.util.Collections;
import java.util.HashSet;
import java.util.Set;

import static org.junit.Assert.*;

public final class ProfileCatalogTest {
    @Rule public final TemporaryFolder temp = new TemporaryFolder();

    @Test public void generatedMetadataMatchesThePackagedContract() throws Exception {
        try (InputStream input = getClass().getResourceAsStream("/game-profiles.json")) {
            assertNotNull(input);
            byte[] digest = MessageDigest.getInstance("SHA-256").digest(input.readAllBytes());
            StringBuilder hex = new StringBuilder();
            for (byte value : digest) hex.append(String.format("%02x", value & 255));
            assertEquals(ProfileCatalog.MANIFEST_SHA256, hex.toString());
        }
    }

    @Test public void everyTitleAndRegisteredProfileHasAnExplicitPolicy() throws Exception {
        Set<String> expected = new HashSet<>();
        for (GameTitle title : GameTitle.all()) expected.add(title.id);
        expected.add(GenericCircusProfile.ID);
        Set<String> actual = new HashSet<>();
        Set<String> dedicated = new HashSet<>();
        for (GameProfile profile : GameProfileRegistry.getAllProfiles()) {
            if (!GenericCircusProfile.ID.equals(profile.getId())) dedicated.add(profile.getId());
        }
        Set<String> allowed = new HashSet<>();
        for (ProfileCatalog.Entry entry : ProfileCatalog.all()) {
            assertTrue(entry.id, actual.add(entry.id));
            if (!entry.allowsRemotePlay()) {
                assertEquals(entry.id, "generic", entry.tier);
                assertEquals(entry.id, "unverified", entry.saveFormat);
                assertTrue(entry.id, entry.mesDialects.isEmpty());
                assertFalse(entry.id, dedicated.contains(entry.id));
                continue;
            }
            allowed.add(entry.id);
            GameProfile profile = GameProfileRegistry.remoteProfile(entry.id);
            assertEquals(entry.id, "dedicated", entry.tier);
            assertEquals(entry.id, "profile-native", entry.saveFormat);
            assertEquals(entry.id, profile.getSaveFilePrefix(), entry.nativeSavePrefix);
            assertFalse(entry.id, entry.mesDialects.isEmpty());
            assertEquals(entry.id, GameLibrary.remote(temp.getRoot(), "a".repeat(64), "Game",
                    entry.id, Collections.emptyList()).profile().getId());
        }
        assertEquals(expected, actual);
        assertEquals(dedicated, allowed);
        assertEquals(18, allowed.size());
    }

    @Test public void deniedAndUnknownProfilesCannotCreateRemoteEntriesOrSaveDirectories() throws Exception {
        for (ProfileCatalog.Entry entry : ProfileCatalog.all()) {
            if (entry.allowsRemotePlay()) continue;
            GameProfileRegistry.RemoteProfileException error = assertThrows(
                    GameProfileRegistry.RemoteProfileException.class, () -> GameLibrary.remote(temp.getRoot(),
                    "a".repeat(64), "Game", entry.id, Collections.emptyList()));
            assertEquals(entry.id, error.profileId);
            assertTrue(error.getMessage(), error.getMessage().contains(entry.displayName));
            assertTrue(error.getMessage(), error.getMessage().contains("native save format"));
        }
        for (String id : new String[]{null, "unknown", "DC4", "dc4ph ", "../dc4"}) {
            assertFalse(ProfileCatalog.allowsRemotePlay(id));
            GameProfileRegistry.RemoteProfileException error = assertThrows(
                    GameProfileRegistry.RemoteProfileException.class, () -> GameProfileRegistry.remoteProfile(id));
            assertEquals(id, error.profileId);
        }
        assertArrayEquals(new String[0], temp.getRoot().list());
    }

    @Test public void deniedCatalogTitlesKeepTheirExistingLocalFallback() {
        for (String id : new String[]{"dconsen", "dc2fy", "cdcd", "cdcd2", "tpsakura"}) {
            assertNotNull(GameTitle.byId(id));
            assertEquals("generic", ProfileCatalog.byId(id).tier);
            assertFalse(ProfileCatalog.allowsRemotePlay(id));
            assertEquals(GenericCircusProfile.ID, GameProfileRegistry.getProfileById(id).getId());
        }
    }

    @Test public void catalogCollectionsCannotBeChanged() {
        assertThrows(UnsupportedOperationException.class, () -> ProfileCatalog.all().clear());
        assertThrows(UnsupportedOperationException.class, () -> ProfileCatalog.byId("dc4").mesDialects.clear());
        assertFalse(new File(temp.getRoot(), "bridge").exists());
    }
}
