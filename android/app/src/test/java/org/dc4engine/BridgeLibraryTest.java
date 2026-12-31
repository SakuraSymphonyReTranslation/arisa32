package org.dc4engine;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GenericCircusProfile;
import java.io.File;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Collections;
import static org.junit.Assert.*;

public final class BridgeLibraryTest {
    @Rule public final TemporaryFolder files = new TemporaryFolder();

    private GameLibrary.Entry remote(String profile, String... patches) throws Exception {
        return GameLibrary.remote(files.getRoot(), "a".repeat(64), "PC game", profile, Arrays.asList(patches));
    }

    @Test public void disconnectRemovesOnlyRemoteCardsAndRejectsStaleClicks() throws Exception {
        GameLibrary library = new GameLibrary(files.getRoot());
        GameLibrary.Entry local = new GameLibrary.Entry();
        local.id = "b".repeat(64);
        local.title = "Local game";
        local.path = files.newFolder("AdvData").getAbsolutePath();
        library.entries.add(local);
        GameLibrary.Entry game = remote("dc2pc", "id");
        GameLibrary.Entry second = GameLibrary.remote(files.getRoot(), "c".repeat(64), "Another game", "dcsv", Collections.emptyList());
        library.connectPc(Arrays.asList(game, second));
        assertTrue(library.pcConnected());
        assertEquals(Arrays.asList(game, second, local), library.visibleEntries());
        assertEquals(1, library.pcIndex(second));
        assertEquals(-1, library.pcIndex(local));
        library.save();
        GameLibrary restored = new GameLibrary(files.getRoot());
        assertEquals(Collections.singletonList(local), restored.visibleEntries());
        assertFalse(restored.pcConnected());
        File save = files.newFile("remote-save.dat");
        Files.write(save.toPath(), new byte[]{1, 2, 3});
        library.disconnectPc();
        assertEquals(Collections.singletonList(local), library.visibleEntries());
        assertSame(local, library.entries.get(0));
        assertArrayEquals(new byte[]{1, 2, 3}, Files.readAllBytes(save.toPath()));
        library.connectPc(Collections.singletonList(remote("dc2pc", "id")));
        assertEquals(-1, library.pcIndex(game));
        assertEquals(-1, library.pcIndex(second));
    }

    @Test public void editingTheListCanRemoveEveryGameWithoutEndingPairing() throws Exception {
        GameLibrary library = new GameLibrary(files.getRoot());
        GameLibrary.Entry oldCard = remote("dc2pc", "id");
        GameLibrary.Entry newCard = remote("dc2pc", "id");
        library.connectPc(Collections.singletonList(oldCard));
        library.connectPc(Collections.emptyList());
        assertTrue(library.pcConnected());
        assertFalse(library.hasPcGames());
        assertTrue(library.visibleEntries().isEmpty());
        assertEquals(-1, library.pcIndex(oldCard));
        library.connectPc(Collections.singletonList(newCard));
        assertTrue(library.hasPcGames());
        assertEquals(0, library.pcIndex(newCard));
        assertEquals(-1, library.pcIndex(oldCard));
        library.disconnectPc();
        assertFalse(library.pcConnected());
        assertEquals(-1, library.pcIndex(newCard));
    }

    @Test public void languageAndBadgeSurviveReturningToLibraryWithinSession() throws Exception {
        GameLibrary library = new GameLibrary(files.getRoot());
        GameLibrary.Entry game = remote("dc2pc", "id", "../../other");
        library.connectPc(Collections.singletonList(game));
        assertEquals(Arrays.asList("jp", "id"), game.languages());
        assertEquals("JP (ORIGINAL)", game.languageBadge());
        assertEquals("", game.overlay());
        game.language = "id";
        GameLibrary.Entry returned = library.visibleEntries().get(0);
        assertEquals("ID PATCH", returned.languageBadge());
        assertEquals(new File(game.path, "id_data"), new File(returned.overlay()));
        assertEquals(0, library.pcIndex(returned));
        library.disconnectPc();
        assertTrue(library.visibleEntries().isEmpty());
    }

    @Test public void everyRemoteProfileOffersTheInstalledLanguagesAndItsOwnBase() throws Exception {
        int checked = 0;
        for (GameProfile profile : GameProfileRegistry.getAllProfiles()) {
            String id = profile.getId();
            if (GenericCircusProfile.ID.equals(id)) continue;
            checked++;
            boolean official = Arrays.asList("dal_segno", "dalsegno_all_age", "dalsegno_steam_adult").contains(id);
            String original = official ? "en" : "jp";
            GameLibrary.Entry base = remote(id);
            assertEquals(id, Collections.singletonList(original), base.languages());
            assertEquals(id, original, base.language);
            assertEquals(id, "", base.overlay());
            GameLibrary.Entry game = remote(id, "jp", "id", "en", "id");
            assertEquals(id, Arrays.asList("jp", "en", "id"), game.languages());
            assertEquals(id, original, game.language);
            for (String language : game.languages()) {
                game.language = language;
                assertEquals(id, game.id, game.contentId());
                if (official && language.equals("en")) {
                    assertEquals(id, "OFFICIAL ENG", game.languageBadge());
                    assertEquals(id, "", game.overlay());
                } else {
                    String folder = language.equals("en") ? "eng_data" : language + "_data";
                    assertEquals(id, new File(game.path, folder), new File(game.overlay()));
                    assertEquals(id, language.toUpperCase(java.util.Locale.ROOT) + " PATCH", game.languageBadge());
                }
            }
        }
        assertEquals(18, checked);
    }

    @Test public void officialEnglishHasNoJapaneseOrDuplicateEnglishOption() throws Exception {
        GameLibrary.Entry game = remote("dal_segno", "en", "id");
        assertEquals(Arrays.asList("en", "id"), game.languages());
        assertEquals("OFFICIAL ENG", game.languageBadge());
        assertEquals("", game.overlay());
        game.language = "id";
        assertEquals("ID PATCH", game.languageBadge());
        GameLibrary.Entry translated = remote("dc2pc", "en");
        translated.language = "en";
        assertEquals("EN PATCH", translated.languageBadge());
        assertEquals(new File(translated.path, "eng_data"), new File(translated.overlay()));
        assertEquals(Collections.singletonList("jp"), remote("dcsv").languages());
    }

    @Test public void packagedPatchUsesItsScriptsDespiteEmptyMesAndMovieFolders() throws Exception {
        File root = files.newFolder("DC2DM");
        File base = new File(root, "AdvData");
        File patch = new File(root, "id_Data");
        File nested = new File(patch, "Da Capo 2 Dearest Marriage INDO PATCH/AdvData");
        Files.createDirectories(new File(base, "MES").toPath());
        Files.createDirectories(new File(patch, "MES").toPath());
        Files.createDirectories(new File(patch, "MOVIE").toPath());
        writePatchScript(nested);
        writePatchScript(new File(patch, "Original backup/AdvData"));
        GameLibrary.Entry game = new GameLibrary.Entry();
        game.path = base.getAbsolutePath();
        GameLibrary.autoDetectOverlays(game);
        assertEquals(nested.getAbsolutePath(), game.indonesian);
        writePatchScript(patch);
        GameLibrary.autoDetectOverlays(game);
        assertEquals(patch.getAbsolutePath(), game.indonesian);
    }

    @Test public void packagedPatchDoesNotChooseBetweenTwoTranslations() throws Exception {
        File root = files.newFolder("ambiguous");
        File base = new File(root, "AdvData");
        Files.createDirectories(new File(base, "MES").toPath());
        writePatchScript(new File(root, "id_Data/First patch/AdvData"));
        writePatchScript(new File(root, "id_Data/Second translation/AdvData"));
        GameLibrary.Entry game = new GameLibrary.Entry();
        game.path = base.getAbsolutePath();
        GameLibrary.autoDetectOverlays(game);
        assertEquals("", game.indonesian);
    }

    private static void writePatchScript(File data) throws Exception {
        File script = new File(data, "MES/main.mes");
        Files.createDirectories(script.getParentFile().toPath());
        Files.write(script.toPath(), new byte[]{0, 0, 0, 0, 0x72, (byte) 0x9d, 0, 0});
    }
}
