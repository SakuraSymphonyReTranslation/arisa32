package org.dc4engine;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public final class ScenarioTitleResolverTest {
    private static final String FIRST = "dc4_fixture";
    private static final String SECOND = "dc4_second";
    private static final String THIRD = "dc4_third";
    private static final Charset SJIS = Charset.forName("windows-31j");
    @Rule public final TemporaryFolder temp = new TemporaryFolder();
    private final Map<String, byte[]> assets = new HashMap<>();
    private final Map<String, byte[][]> mes = new HashMap<>();
    private final List<String> reads = new ArrayList<>();
    private final ScenarioTitleResolver resolver = new ScenarioTitleResolver(path -> {
        reads.add("asset:" + path);
        byte[] bytes = assets.get(path);
        if (bytes == null) throw new IOException(path);
        return new ByteArrayInputStream(bytes);
    }, path -> {
        reads.add("mes:" + path);
        return mes.get(path);
    });

    @Test
    public void cachesUntilInvalidatedWithoutDiscardingCurrentTitles() throws Exception {
        GameLibrary.Entry game = game("dc4");
        mes.put(game.path, pairs(SJIS, FIRST, "Base title"));
        resolver.loadScenarioTitles(game, FIRST);
        int count = reads.size();
        mes.put(game.path, pairs(SJIS, FIRST, "Changed title"));
        resolver.loadScenarioTitles(game, SECOND);
        assertEquals(count, reads.size());
        assertEquals("Base title", title(game, FIRST));
        resolver.invalidate();
        assertEquals("Base title", title(game, FIRST));
        assertEquals(count, reads.size());
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals("Changed title", title(game, FIRST));
        assertEquals(2, Collections.frequency(reads, "mes:" + game.path));
    }

    @Test
    public void cacheKeyIncludesPathLanguageOverlayAndEncoding() throws Exception {
        GameLibrary.Entry game = game("dc4");
        resolver.loadScenarioTitles(game, FIRST);
        game.language = "en";
        resolver.loadScenarioTitles(game, FIRST);
        game.english = temp.newFolder("English").getAbsolutePath();
        resolver.loadScenarioTitles(game, FIRST);
        game.enEncoding = "UTF-8";
        resolver.loadScenarioTitles(game, FIRST);
        game.path = temp.newFolder("OtherBase").getAbsolutePath();
        resolver.loadScenarioTitles(game, FIRST);
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals(5, Collections.frequency(reads, "asset:scenario-titles/dc4.tsv"));
    }

    @Test
    public void missingGameOrPathLeavesCurrentCacheUntouched() throws Exception {
        GameLibrary.Entry game = game("dc4");
        bundled("dc4", FIRST, "Bundled title");
        resolver.loadScenarioTitles(game, FIRST);
        int count = reads.size();
        resolver.loadScenarioTitles(null, FIRST);
        resolver.loadScenarioTitles(new GameLibrary.Entry(), FIRST);
        assertEquals(count, reads.size());
        assertEquals("Bundled title", title(game, FIRST));
    }

    @Test
    public void afterSeasonsAlwaysUsesBundledTitles() throws Exception {
        GameLibrary.Entry game = game("dcas");
        game.indonesian = temp.newFolder("Patch").getAbsolutePath();
        bundled("dcas", FIRST, "Bundled original");
        mes.put(game.path, pairs(SJIS, FIRST, "Base title"));
        mes.put(game.indonesian, pairs(SJIS, FIRST, "Patch title"));
        for (boolean remote : new boolean[]{false, true}) {
            game.remote = remote;
            for (String language : new String[]{"jp", "id", "en"}) {
                game.language = language;
                resolver.invalidate();
                resolver.loadScenarioTitles(game, FIRST);
                assertEquals("Bundled original", title(game, FIRST));
            }
        }
        assertEquals(Collections.nCopies(6, "asset:scenario-titles/dcas.tsv"), reads);
    }

    @Test
    public void bundledOriginalsWinOverInstalledMesForDc2DmAndDc3() throws Exception {
        for (String profile : new String[]{"dc2dm", "dc3pp", "dc3wy", "dc3dd"}) {
            GameLibrary.Entry game = game(profile);
            bundled(profile, FIRST, "Bundled original");
            mes.put(game.path, pairs(SJIS, FIRST, "Installed translation", SECOND, "Extra title"));
            resolver.loadScenarioTitles(game, FIRST);
            assertEquals("Bundled original", title(game, FIRST));
            assertEquals("Extra title", title(game, SECOND));
        }
    }

    @Test
    public void localizedMesOverridesIniForDc2DmAndDc3() throws Exception {
        for (String profile : new String[]{"dc2dm", "dc3pp", "dc3wy", "dc3dd"}) {
            GameLibrary.Entry game = game(profile);
            game.language = "id";
            File patch = temp.newFolder(profile + "Patch");
            game.indonesian = patch.getAbsolutePath();
            bundled(profile, FIRST, "Bundled original");
            mes.put(game.path, pairs(SJIS, FIRST, "Installed translation"));
            mes.put(game.indonesian, pairs(SJIS, FIRST, "Active patch"));
            Files.write(new File(patch, "scenario_titles.ini").toPath(),
                    ("[ScenarioTitles_ID]\n" + FIRST + "=Older INI title\n"
                            + THIRD + "=INI fallback\n").getBytes(StandardCharsets.UTF_8));
            resolver.loadScenarioTitles(game, FIRST);
            assertEquals("Active patch", title(game, FIRST));
            assertEquals("INI fallback", title(game, THIRD));
        }
    }

    @Test
    public void remoteOverlayReadsBaseOnlyForFirstMissingTitleAndPreservesPatch() throws Exception {
        GameLibrary.Entry game = game("dc4");
        game.remote = true;
        game.language = "id";
        game.indonesian = temp.newFolder("Patch").getAbsolutePath();
        bundled("dc4", THIRD, "Bundled fallback");
        mes.put(game.indonesian, pairs(SJIS, FIRST, "Patch title"));
        mes.put(game.path, pairs(SJIS, FIRST, "Base title", SECOND, "Base second"));
        resolver.loadScenarioTitles(game, FIRST);
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals(Collections.singletonList("mes:" + game.indonesian), reads);
        resolver.loadScenarioTitles(game, SECOND.toUpperCase(java.util.Locale.ROOT));
        assertEquals(Arrays.asList("mes:" + game.indonesian, "asset:scenario-titles/dc4.tsv",
                "mes:" + game.path), reads);
        assertEquals("Patch title", title(game, FIRST));
        assertEquals("Base second", title(game, SECOND));
        assertEquals("Bundled fallback", title(game, THIRD));
        resolver.loadScenarioTitles(game, "missing_script");
        assertEquals(3, reads.size());
    }

    @Test
    public void remoteLocalizedFallbackPreservesBundledOriginalsAndPatch() throws Exception {
        GameLibrary.Entry game = game("dc2dm");
        game.remote = true;
        game.language = "id";
        game.indonesian = temp.newFolder("Patch").getAbsolutePath();
        bundled("dc2dm", FIRST, "Original first", SECOND, "Original second");
        mes.put(game.indonesian, pairs(SJIS, FIRST, "Patch first"));
        mes.put(game.path, pairs(SJIS, SECOND, "Stale base", THIRD, "Base fallback"));
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals(0, Collections.frequency(reads, "mes:" + game.path));
        resolver.loadScenarioTitles(game, THIRD);
        assertEquals("Patch first", title(game, FIRST));
        assertEquals("Original second", title(game, SECOND));
        assertEquals("Base fallback", title(game, THIRD));
        assertEquals(1, Collections.frequency(reads, "mes:" + game.path));
    }

    @Test
    public void decodesUtf8AndCleansLatinCaptionSeparators() throws Exception {
        GameLibrary.Entry game = game("dc4");
        game.language = "en";
        game.enEncoding = "UTF-8";
        mes.put(game.path, pairs(StandardCharsets.UTF_8, FIRST, "  Caf\u00e9_title  "));
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals("Caf\u00e9 title", title(game, FIRST));
    }

    @Test
    public void invalidEncodingFallsBackToWindows31j() throws Exception {
        GameLibrary.Entry game = game("dc4");
        game.language = "en";
        game.enEncoding = "invalid-charset-fixture";
        mes.put(game.path, pairs(SJIS, FIRST, "\u57fa\u672c"));
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals("\u57fa\u672c", title(game, FIRST));
    }

    @Test
    public void malformedPairsLeaveBundledFallbacksAvailable() throws Exception {
        GameLibrary.Entry game = game("dc4");
        bundled("dc4", SECOND, "Bundled second");
        byte[] key = FIRST.getBytes(StandardCharsets.US_ASCII);
        mes.put(game.path, new byte[][]{null, key, key, null, new byte[0], key,
                key, new byte[0], key, " Valid_title ".getBytes(SJIS), key});
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals("Valid title", title(game, FIRST));
        assertEquals("Bundled second", title(game, SECOND));
        for (byte[][] pairs : new byte[][][]{null, new byte[0][], new byte[][]{key}}) {
            mes.put(game.path, pairs);
            resolver.invalidate();
            resolver.loadScenarioTitles(game, FIRST);
            assertEquals(FIRST, title(game, FIRST));
            assertEquals("Bundled second", title(game, SECOND));
        }
    }

    @Test
    public void nativeExtractionErrorsLeaveBundledFallbacksAvailable() throws Exception {
        GameLibrary.Entry game = game("dc4");
        for (boolean linked : new boolean[]{false, true}) {
            ScenarioTitleResolver failing = new ScenarioTitleResolver(
                    path -> new ByteArrayInputStream((FIRST + "\tBundled title\n")
                            .getBytes(StandardCharsets.UTF_8)), path -> {
                        if (!linked) throw new UnsatisfiedLinkError("fixture");
                        throw new IllegalStateException("fixture");
                    });
            failing.loadScenarioTitles(game, FIRST);
            assertEquals("Bundled title", failing.resolveScenarioTitle(game.profile(), FIRST, "jp"));
        }
    }

    @Test
    public void missingAssetsFallBackToMesAndUnknownScript() throws Exception {
        GameLibrary.Entry game = game("dc4");
        mes.put(game.path, pairs(SJIS, FIRST, "MES title"));
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals("MES title", title(game, FIRST));
        assertEquals(SECOND, title(game, SECOND));
    }

    @Test
    public void localExeFallbackUsesKnownParentCandidateFirst() throws Exception {
        GameLibrary.Entry game = game("dc4");
        File base = new File(game.path);
        Files.write(new File(base.getParentFile(), "DC4.EXE").toPath(), exe(FIRST, "\u57fa\u672c"));
        Files.write(new File(base, "other.exe").toPath(), exe(FIRST, "\u5225\u984c"));
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals("\u57fa\u672c", title(game, FIRST));
    }

    @Test
    public void remoteWithoutOverlayDoesNotScanLocalExe() throws Exception {
        GameLibrary.Entry game = game("dc4");
        game.remote = true;
        Files.write(new File(new File(game.path).getParentFile(), "DC4.EXE").toPath(),
                exe(FIRST, "\u57fa\u672c"));
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals(FIRST, title(game, FIRST));
    }

    @Test
    public void overlayExeSuppliesLocalizedTitleFallback() throws Exception {
        GameLibrary.Entry game = game("dc4");
        game.language = "en";
        File patch = temp.newFolder("Patch");
        game.english = patch.getAbsolutePath();
        Files.write(new File(patch, "patch.exe").toPath(), exe(FIRST, "\u57fa\u672c"));
        resolver.loadScenarioTitles(game, FIRST);
        assertEquals("\u57fa\u672c", title(game, FIRST));
    }

    @Test
    public void dalSegnoEnglishFallbackUsesSharedBundledTable() throws Exception {
        for (String profile : new String[]{"dal_segno", "dalsegno_steam_adult", "dalsegno_all_age"}) {
            GameLibrary.Entry game = game(profile);
            game.language = "en";
            game.english = temp.newFolder(profile + "Patch").getAbsolutePath();
            bundled("dal_segno", FIRST, "Bundled English");
            mes.put(game.path, pairs(SJIS, FIRST, "\u57fa\u672c"));
            resolver.loadScenarioTitles(game, FIRST);
            assertEquals("Bundled English", title(game, FIRST));
        }
        assertEquals(6, Collections.frequency(reads, "asset:scenario-titles/dal_segno.tsv"));
    }

    private GameLibrary.Entry game(String profile) throws Exception {
        File root = temp.newFolder(profile);
        File base = new File(root, "AdvData");
        assertTrue(base.mkdir());
        GameLibrary.Entry game = GameLibrary.remote(temp.getRoot(), "a".repeat(64),
                "Scenario fixture", profile, Collections.emptyList());
        game.path = base.getAbsolutePath();
        game.remote = false;
        return game;
    }

    private void bundled(String profile, String... pairs) {
        StringBuilder table = new StringBuilder();
        for (int i = 0; i < pairs.length; i += 2)
            table.append(pairs[i]).append('\t').append(pairs[i + 1]).append('\n');
        assets.put("scenario-titles/" + profile + ".tsv", table.toString().getBytes(StandardCharsets.UTF_8));
    }

    private String title(GameLibrary.Entry game, String script) {
        return resolver.resolveScenarioTitle(game.profile(), script, game.language);
    }

    private static byte[][] pairs(Charset charset, String... values) {
        byte[][] result = new byte[values.length][];
        for (int i = 0; i < values.length; i++)
            result[i] = values[i].getBytes(i % 2 == 0 ? StandardCharsets.US_ASCII : charset);
        return result;
    }

    private static byte[] exe(String script, String title) {
        byte[] bytes = new byte[1024];
        bytes[0] = 'M';
        bytes[1] = 'Z';
        bytes[60] = 64;
        bytes[64] = 'P';
        bytes[65] = 'E';
        byte[] name = script.getBytes(StandardCharsets.US_ASCII);
        byte[] caption = title.getBytes(SJIS);
        System.arraycopy(name, 0, bytes, 256, name.length);
        System.arraycopy(caption, 0, bytes, 516, caption.length);
        return bytes;
    }
}
