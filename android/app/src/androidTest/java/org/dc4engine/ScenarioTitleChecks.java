package org.dc4engine;

import android.content.res.AssetManager;
import android.os.Looper;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.HashMap;
import java.util.Map;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.ScenarioTitles;

public final class ScenarioTitleChecks {
    private static final Charset SJIS = Charset.forName("windows-31j");
    private static final String FIRST = "mar_0101_f1";
    private static final String SECOND = "mar_0114_a1";
    private static final String THIRD = "mar_0114_b1";
    private static final String FOURTH = "mar_0114_e1";
    private final Arisa32Activity activity;
    private final Method resolve;
    private final Field selected;
    private int checks;

    private ScenarioTitleChecks(Arisa32Activity activity) throws Exception {
        this.activity = activity;
        resolve = Arisa32Activity.class.getDeclaredMethod("resolveSlotExcerpt", File.class, int.class);
        resolve.setAccessible(true);
        selected = Arisa32Activity.class.getDeclaredField("selected");
        selected.setAccessible(true);
    }

    static void run(Arisa32Activity activity, File root) throws Exception {
        new ScenarioTitleChecks(activity).synthetic(root);
    }

    private void synthetic(File root) throws Exception {
        File base = new File(root, "DC2DM/AdvData");
        File id = new File(root, "DC2DM/id_Data");
        File en = new File(root, "DC2DM/eng_data");
        write(new File(base, "MES/sce_mar.mes"), mes(FIRST, "Stale base translation", SECOND, "Stale second caption"));
        write(new File(id, "MES/sce_mar.mes"), mes(FIRST, "Permulaan yang baru", SECOND, "Patch second caption"));
        write(new File(en, "MES/sce_mar.mes"), mes(FIRST, "A new beginning"));
        write(new File(base.getParentFile(), "DC2DM.EXE"), exe(FIRST, "Stale executable title"));
        File patchExe = new File(id, "patch.exe");
        write(patchExe, exe(FIRST, "Older patch wording", THIRD, "Older third title", FOURTH, "Exe fallback title"));
        check("Older patch wording".equals(ScenarioTitles.readExe(patchExe).get(FIRST)), "valid executable fixture");
        write(new File(id, "scenario_titles.ini"), ("[ScenarioTitles_ID]\n" + FIRST
                + "=Older INI wording\n" + THIRD + "=INI fallback title\n").getBytes(StandardCharsets.UTF_8));
        GameLibrary.Entry game = entry(base, id, en, "dc2dm");
        File slot = new File(root, "slot.dat");
        Object previous = selected.get(activity);
        try {
            for (boolean remote : new boolean[]{false, true}) {
                game.remote = remote;
                clearCache();
                selected.set(activity, game);
                for (String language : new String[]{"id", "jp", "en", "id"}) {
                    game.language = language;
                    String first = language.equals("id") ? "Permulaan yang baru"
                            : language.equals("en") ? "A new beginning" : "新しいはじまり";
                    caption(slot, FIRST, first);
                    caption(slot, SECOND, language.equals("id") ? "Patch second caption" : "学園最後の学期スタート");
                    caption(slot, THIRD, language.equals("id") && !remote ? "INI fallback title" : "卒パと委員長");
                    caption(slot, FOURTH, language.equals("id") && !remote ? "Exe fallback title" : "由夢と下校");
                }
                game.language = "jp";
                game.japanese = en.getAbsolutePath();
                caption(slot, FIRST, "A new beginning");
                game.japanese = "";
                caption(slot, FIRST, "新しいはじまり");
            }
        } finally {
            selected.set(activity, previous);
            clearCache();
        }
        plusHarmony(root);
        afterSeasons(root);
        System.out.println("Scenario title fixtures passed, " + checks + " checks");
    }

    private void afterSeasons(File root) throws Exception {
        File base = new File(root, "DCAS/AdvData"), id = new File(root, "DCAS/id_Data");
        File en = new File(root, "DCAS/eng_data"), slot = new File(root, "DCAS/DCAS02.dat");
        Files.createDirectories(base.toPath());
        Files.createDirectories(id.toPath());
        Files.createDirectories(en.toPath());
        GameLibrary.Entry game = entry(base, id, en, "dcas");
        Object previous = selected.get(activity);
        try {
            selected.set(activity, game);
            for (boolean remote : new boolean[]{false, true}) {
                game.remote = remote;
                for (String language : new String[]{"jp", "id", "en", "jp"}) {
                    game.language = language;
                    clearCache();
                    caption(slot, "as_00_main", "思い出のアルバム", true);
                    caption(slot, "as_01_winter", "もうすぐクリスマス", true);
                    caption(slot, "as_02_spring", "愛し合っているのが一番", true);
                    caption(slot, "as_03_summer", "一足遅れの夏休み", true);
                    caption(slot, "as_04_autumn", "行楽の秋", true);
                    caption(slot, "as_ktr_0318_01", "春休みの過ごし方", true);
                    caption(slot, "as_unknown", "AS_UNKNOWN", true);
                }
            }
        } finally {
            selected.set(activity, previous);
            clearCache();
        }
    }

    private void plusHarmony(File root) throws Exception {
        String first = "dc4_kyo20190204a1", second = "dc4_sen20181214a2", third = "dc4_sen20181214b";
        File base = new File(root, "DC4PH/AdvData"), id = new File(root, "DC4PH/id_Data");
        File en = new File(root, "DC4PH/eng_data"), slot = new File(root, "ph-slot.dat");
        File active = new File(id, "MES/sce_com.mes");
        write(new File(base, "MES/sce_com.mes"), harmonyMes(0xab,
                first, "これはただの夢？", second, "いつもの朝"));
        write(active, harmonyMes(0xab, first, "Apakah Ini Hanya Mimpi?", second, "Pagi Seperti Biasanya"));
        write(new File(en, "MES/sce_com.mes"), harmonyMes(0xab, first, "Is this just a dream?"));
        File englishExe = new File(en, "patch.exe");
        write(englishExe, exe(first, "古い実行ファイルのタイトル", third, "実行ファイルの予備タイトル"));
        check("実行ファイルの予備タイトル".equals(ScenarioTitles.readExe(englishExe).get(third)),
                "valid Plus Harmony executable fixture");
        write(new File(id, "scenario_titles.ini"), ("[ScenarioTitles_ID]\n" + first
                + "=Older INI title\n" + third + "=INI fallback title\n").getBytes(StandardCharsets.UTF_8));
        write(new File(id, "patch.exe"), exe(first, "Older executable title"));
        GameLibrary.Entry game = entry(base, id, en, "dc4ph");
        Object previous = selected.get(activity);
        try {
            selected.set(activity, game);
            for (boolean remote : new boolean[]{false, true}) {
                game.remote = remote;
                clearCache();
                for (String language : new String[]{"id", "jp", "en", "id"}) {
                    game.language = language;
                    caption(slot, first, language.equals("id") ? "Apakah Ini Hanya Mimpi?"
                            : language.equals("en") ? "Is this just a dream?" : "これはただの夢？");
                    caption(slot, second, language.equals("id") ? "Pagi Seperti Biasanya" : "いつもの朝");
                    String fallback = "日常的学園生活";
                    if (!remote && language.equals("id")) fallback = "INI fallback title";
                    if (!remote && language.equals("en")) fallback = "実行ファイルの予備タイトル";
                    caption(slot, third, fallback);
                }
                write(active, harmonyMes(0xab, first, "Judul hasil edit MES", second, "Pagi Seperti Biasanya"));
                clearCache();
                caption(slot, first, "Judul hasil edit MES");
                write(active, harmonyMes(0xab, first, "Apakah Ini Hanya Mimpi?", second, "Pagi Seperti Biasanya"));
            }
            game.remote = false;
            game.indonesian = "";
            write(new File(base, "MES/sce_com.mes"), harmonyMes(0xab, first, "Edited installed MES title"));
            write(new File(base, "scenario_titles.ini"), ("[ScenarioTitles_ID]\n" + first
                    + "=Stale installed INI\n").getBytes(StandardCharsets.UTF_8));
            clearCache();
            caption(slot, first, "Edited installed MES title");
            game.language = "jp";
            caption(slot, first, "Edited installed MES title");
            game.remote = true;
            clearCache();
            caption(slot, first, "Edited installed MES title");
            File standard = new File(root, "DC4/AdvData"), standardId = new File(root, "DC4/id_Data");
            write(new File(standard, "MES/sce_com.mes"), harmonyMes(0xaa, first, "Ignored PH-style caption"));
            write(new File(standardId, "MES/sce_com.mes"), harmonyMes(0xaa, first, "Ignored patch caption"));
            game = entry(standard, standardId, new File(root, "DC4/eng_data"), "dc4");
            game.language = "id";
            selected.set(activity, game);
            for (boolean remote : new boolean[]{false, true}) {
                game.remote = remote;
                clearCache();
                caption(slot, first, "これはただの夢？");
            }
        } finally {
            selected.set(activity, previous);
            clearCache();
        }
    }

    private void real(File root) throws Exception {
        Object previous = selected.get(activity);
        try {
            for (String profile : new String[]{"dc2dm", "dc3pp", "dc3wy", "dc3dd", "dc4ph"}) {
                File sample = new File(root, profile);
                if (!sample.isDirectory()) continue;
                File base = new File(sample, "AdvData"), id = new File(sample, "id_data");
                GameLibrary.Entry game = entry(base, id, new File(sample, "eng_data"), profile);
                Map<String, String> original = new HashMap<>();
                try (java.io.BufferedReader reader = new java.io.BufferedReader(new java.io.InputStreamReader(
                        activity.getAssets().open("scenario-titles/" + profile + ".tsv"), StandardCharsets.UTF_8))) {
                    String line;
                    while ((line = reader.readLine()) != null) putRow(original, line);
                }
                File baseExpected = new File(sample, "expected-base.tsv");
                if (baseExpected.isFile()) original.putAll(readExpectedTitles(baseExpected));
                Map<String, String> translated = readExpectedTitles(new File(sample, "expected-id.tsv"));
                Map<String, String> idExpected = new HashMap<>(original);
                idExpected.putAll(translated);
                System.out.println("Checking " + profile + " with " + translated.size() + " patch titles");
                selected.set(activity, game);
                for (boolean remote : new boolean[]{false, true}) {
                    game.remote = remote;
                    clearCache();
                    for (String language : new String[]{"id", "jp", "en", "id"}) {
                        game.language = language;
                        Map<String, String> expected = language.equals("id") ? idExpected : original;
                        File slot = new File(sample, "slot.dat");
                        for (Map.Entry<String, String> row : expected.entrySet()) caption(slot, row.getKey(), row.getValue());
                        System.out.println(profile + (remote ? " remote " : " local ") + language + " passed");
                    }
                }
                System.out.println(profile + ": " + original.size() + " base/fallback, " + translated.size() + " patch titles passed locally and remotely");
            }
        } finally {
            selected.set(activity, previous);
            clearCache();
        }
    }

    private static Map<String, String> readExpectedTitles(File file) throws Exception {
        Map<String, String> titles = new HashMap<>();
        String previousKey = null;
        for (String line : Files.readAllLines(file.toPath(), StandardCharsets.UTF_8)) {
            int tab = line.indexOf('\t');
            if (tab > 0) {
                previousKey = line.substring(0, tab);
                titles.put(previousKey, line.substring(tab + 1));
            } else if (previousKey != null) {
                titles.put(previousKey, titles.get(previousKey) + "\n" + line);
            }
        }
        titles.replaceAll((key, title) -> ScenarioTitles.cleanDecodedCaption(title));
        return titles;
    }

    private void caption(File slot, String script, String expected) throws Exception {
        caption(slot, script, expected, false);
    }

    private void caption(File slot, String script, String expected, boolean dc1Native) throws Exception {
        byte[] save = new byte[dc1Native ? 0x2944 : 256];
        if (dc1Native) save[0] = 1;
        byte[] name = script.toUpperCase(java.util.Locale.ROOT).getBytes(StandardCharsets.US_ASCII);
        System.arraycopy(name, 0, save, dc1Native ? 4 : 8, name.length);
        write(slot, save);
        String actual = (String) resolve.invoke(activity, slot, 1);
        check(expected.equals(actual), script + ": expected " + expected + ", got " + actual);
        check(Arrays.equals(save, Files.readAllBytes(slot.toPath())), "slot bytes preserved");
        check(actual.equals(resolve.invoke(activity, slot, -1)), "cached quick-save caption");
    }

    private void clearCache() throws Exception {
        Field resolver = Arisa32Activity.class.getDeclaredField("scenarioTitleResolver");
        resolver.setAccessible(true);
        ((ScenarioTitleResolver) resolver.get(activity)).invalidate();
    }

    private void check(boolean ok, String message) {
        if (!ok) throw new AssertionError(message);
        checks++;
    }

    private static void putRow(Map<String, String> map, String row) {
        int tab = row.indexOf('\t');
        if (tab > 0) map.put(row.substring(0, tab), ScenarioTitles.cleanDecodedCaption(row.substring(tab + 1)));
    }

    private static GameLibrary.Entry entry(File base, File id, File en, String profile) throws Exception {
        GameLibrary.Entry game = new GameLibrary.Entry();
        game.path = base.getAbsolutePath();
        game.indonesian = id.getAbsolutePath();
        game.english = en.getAbsolutePath();
        Field field = GameLibrary.Entry.class.getDeclaredField("profile");
        field.setAccessible(true);
        field.set(game, GameProfileRegistry.getProfileById(profile));
        return game;
    }

    private static byte[] mes(String... pairs) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        out.write(new byte[]{0,0,0,0,0x72,(byte)0x9d,0});
        for (int i = 0; i < pairs.length; i += 2) {
            String label = "sce" + i;
            out.write(0x3d); out.write(label.getBytes(StandardCharsets.US_ASCII)); out.write(0);
            out.write(new byte[]{0x56,0x34,2,44,0,11,0,1,0,0x44,'@','s',(byte)0x81,(byte)0x9f});
            out.write(pairs[i + 1].getBytes(SJIS)); out.write(0);
            out.write(new byte[]{0x44,'@','s','X',0,0x34});
            out.write(label.getBytes(StandardCharsets.US_ASCII)); out.write(0);
            out.write(new byte[]{0x62,3,0,4,0,(byte)i,0,0,0,0x66,3,0,4,0,(byte)i,0,0,0,0x38});
            out.write(pairs[i].getBytes(StandardCharsets.US_ASCII)); out.write(0);
        }
        out.write(0);
        return out.toByteArray();
    }

    private static byte[] exe(String... pairs) {
        ByteBuffer out = ByteBuffer.allocate(4096).order(ByteOrder.LITTLE_ENDIAN);
        out.put(0, (byte)'M').put(1, (byte)'Z').putInt(60, 128);
        out.putInt(128, 0x4550).putShort(134, (short)1).putShort(148, (short)224).putInt(180, 0x400000);
        int section = 128 + 24 + 224;
        out.putInt(section + 12, 0x1000).putInt(section + 16, 3584).putInt(section + 20, 512);
        for (int i = 0; i < pairs.length; i += 2) {
            int script = 600 + i * 192, title = script + 96;
            out.position(script); out.put(pairs[i].getBytes(StandardCharsets.US_ASCII));
            out.position(title); out.put(pairs[i + 1].getBytes(SJIS));
            out.putInt(3000 + i * 4, 0x401000 + script - 512);
            out.putInt(3004 + i * 4, 0x401000 + title - 512);
        }
        return out.array();
    }

    private static byte[] harmonyMes(int version, String... pairs) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        out.write(new byte[]{0,0,0,0,(byte)0xb6,(byte)version,0});
        for (int i = 0; i < pairs.length; i += 2) {
            byte[] label = ("sce" + i).getBytes(StandardCharsets.US_ASCII);
            byte[] script = pairs[i].getBytes(StandardCharsets.US_ASCII);
            out.write(0x54); out.write(label); out.write(0);
            out.write(new byte[]{0x5d,'N','o','t',' ','a',' ','t','i','t','l','e',0});
            out.write(new byte[]{0x76,8,2,46,0,(byte)135,0,1,0,0x5d,'@','s',(byte)0x81,(byte)0x9f});
            out.write(pairs[i + 1].getBytes(SJIS));
            out.write(new byte[]{(byte)0x81,(byte)0x9f,0,0x4b});
            out.write(label); out.write(0);
            out.write(new byte[]{(byte)0x82,99,0,100,0,(byte)i,0,0,0,0x4b,'s','e','t',0,
                    (byte)0x86,99,0,100,0,(byte)i,0,0,0,0x3c,0});
            out.write(script); out.write(0);
            out.write(0x4f); out.write(script); out.write(0);
        }
        out.write(0);
        return out.toByteArray();
    }

    private static void write(File file, byte[] bytes) throws Exception {
        Files.createDirectories(file.getParentFile().toPath());
        Files.write(file.toPath(), bytes);
    }

    private static final class OfflineActivity extends Arisa32Activity {
        AssetManager assets;
        @Override public AssetManager getAssets() { return assets; }
    }

    public static void main(String[] args) {
        try { runOffline(args); }
        catch (Throwable error) {
            error.printStackTrace(System.out);
            System.exit(1);
        }
    }

    private static void runOffline(String[] args) throws Exception {
        Looper.prepareMainLooper();
        OfflineActivity activity = new OfflineActivity();
        java.lang.reflect.Constructor<AssetManager> constructor = AssetManager.class.getDeclaredConstructor();
        constructor.setAccessible(true);
        activity.assets = constructor.newInstance();
        Method add = AssetManager.class.getDeclaredMethod("addAssetPath", String.class);
        add.setAccessible(true);
        if ((Integer) add.invoke(activity.assets, args[0]) == 0) throw new AssertionError("APK assets");
        ScenarioTitleChecks probe = new ScenarioTitleChecks(activity);
        probe.synthetic(new File(args[1], "synthetic"));
        if (args.length > 2) probe.real(new File(args[2]));
        System.out.println("PASS " + probe.checks + " checks without launching a game");
        activity.assets.close();
    }
}
