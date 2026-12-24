package org.dc4engine;

import java.io.File;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Comparator;
import java.util.HashMap;
import java.util.Map;
import java.util.Properties;
import org.dc4engine.profile.DalSegnoInFutureProfile;
import org.dc4engine.profile.DalSegnoProfile;
import org.dc4engine.profile.Dc3Profile;
import org.dc4engine.profile.DcPlusCommunicationProfile;
import org.dc4engine.profile.DcwsProfile;
import org.dc4engine.profile.DcsvProfile;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GenericCircusProfile;
import org.dc4engine.profile.Dc4Profile;
import org.dc4engine.profile.Dc4PlusHarmonyProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GameTitle;
import org.dc4engine.profile.GameFonts;
import org.dc4engine.profile.GameSaveDirectory;
import org.dc4engine.profile.SaveMetadata;
import org.dc4engine.profile.ScenarioTitles;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;

public final class ProfileChecks {
    private static int assertions;
    private static final Map<String,Integer> directoryReads = new HashMap<>();
    private static final class CountedFile extends File {
        CountedFile(String path) { super(path); }
        @Override public File getParentFile() {
            File parent = super.getParentFile();
            return parent == null ? null : new CountedFile(parent.getPath());
        }
        @Override public File[] listFiles() {
            directoryReads.merge(getAbsolutePath(),1,Integer::sum);
            File[] files = super.listFiles();
            if (files != null) for (int i=0;i<files.length;++i) files[i]=new CountedFile(files[i].getPath());
            return files;
        }
    }
    private static void check(boolean condition, String message) {
        ++assertions;
        if (!condition) throw new AssertionError(message);
    }
    private static void mes(Path root, int version, int labels) throws Exception {
        Path mes = Files.createDirectories(root.resolve("mes"));
        ByteBuffer bytes = ByteBuffer.allocate(4 + labels * 4 + 3).order(ByteOrder.LITTLE_ENDIAN);
        bytes.putInt(labels);
        for (int i = 0; i < labels; ++i) bytes.putInt(2);
        bytes.putShort((short) version).put((byte) 0);
        Files.write(mes.resolve("MAIN.MES"), bytes.array());
        Files.write(mes.resolve("TITLE_00.MES"), bytes.array());
    }
    private static void scenarioMetadata(Path root) throws Exception {
        Path save = root.resolve("metadata.dat");
        for (boolean classic : new boolean[]{true, false}) {
            byte[] bytes = new byte[classic ? 0x2B20 : 0x56FE4];
            byte[] script = "DC4_COM_01.MES".getBytes(StandardCharsets.US_ASCII);
            System.arraycopy(script, 0, bytes, classic ? 4 : 8, script.length);
            Files.write(save, bytes);
            check(SaveMetadata.script(save.toFile(), classic).equals("DC4_COM_01"), "native scenario identity");
        }
        byte[] script = "fst_01.mes".getBytes(StandardCharsets.US_ASCII);
        ByteBuffer envelope = ByteBuffer.allocate(28 + script.length).order(ByteOrder.LITTLE_ENDIAN);
        envelope.put("DC4SAVE\0".getBytes(StandardCharsets.US_ASCII));
        envelope.position(24); envelope.putInt(script.length).put(script);
        Files.write(save, envelope.array());
        check(SaveMetadata.script(save.toFile(), false).equals("fst_01"), "old emulator scenario identity");
        envelope.putInt(24, Integer.MAX_VALUE); Files.write(save, envelope.array());
        check(SaveMetadata.script(save.toFile(), false).isEmpty(), "invalid scenario length rejected");
        // One PE section contains both the classic inline table and modern pairs.
        ByteBuffer pe = ByteBuffer.allocate(4096).order(ByteOrder.LITTLE_ENDIAN);
        pe.put(0, (byte)'M'); pe.put(1, (byte)'Z'); pe.putInt(60, 128);
        pe.putInt(128, 0x4550); pe.putShort(134, (short)1); pe.putShort(148, (short)224);
        pe.putInt(180, 0x400000);
        int section = 128 + 24 + 224;
        pe.putInt(section + 12, 0x1000); pe.putInt(section + 16, 3584); pe.putInt(section + 20, 512);
        pe.position(600); pe.put("fst_chapter".getBytes(StandardCharsets.US_ASCII));
        pe.position(856); pe.put("STALE".getBytes(StandardCharsets.US_ASCII));
        String classicTitle = "最初の章", modernTitle = "次の章";
        pe.position(860); pe.put(classicTitle.getBytes(Charset.forName("windows-31j"))).put((byte)0);
        pe.position(1200); pe.put("DC4_COM_01".getBytes(StandardCharsets.US_ASCII));
        pe.position(1500); pe.put(modernTitle.getBytes(Charset.forName("windows-31j"))).put((byte)0);
        pe.putInt(2000, 0x401000 + 1200 - 512); pe.putInt(2004, 0x401000 + 1500 - 512);
        String dcScript = "dc4_dc99990101a", dcTitle = "Ｄ．Ｃ．";
        pe.position(1600); pe.put(dcScript.getBytes(StandardCharsets.US_ASCII));
        pe.position(1640); pe.put(dcTitle.getBytes(Charset.forName("windows-31j")));
        pe.putInt(2008, 0x401000 + 1600 - 512); pe.putInt(2012, 0x401000 + 1640 - 512);
        pe.position(2400); pe.put("2IND_CHAPTER".getBytes(StandardCharsets.US_ASCII));
        pe.position(2660); pe.put(classicTitle.getBytes(Charset.forName("windows-31j"))).put((byte)0);
        pe.position(3000); pe.put("dc4!invalid".getBytes(StandardCharsets.US_ASCII));
        pe.position(3260); pe.put(modernTitle.getBytes(Charset.forName("windows-31j"))).put((byte)0);
        pe.put(4095, (byte)'d'); // A truncated prefix at EOF must not read past the buffer.
        Path exe = root.resolve("titles.exe"); Files.write(exe, pe.array());
        Map<String,String> titles = ScenarioTitles.readExe(exe.toFile());
        check(classicTitle.equals(titles.get("fst_chapter")), "DC2PC title is at script plus 260");
        check(modernTitle.equals(titles.get("dc4_com_01")), "modern title pointer pair");
        check(classicTitle.equals(titles.get("2ind_chapter")), "uppercase numbered DC2PC prefix");
        check(dcTitle.equals(titles.get(dcScript)), "D.C.4 fullwidth Latin chapter title");
        for (GameProfile profile : new GameProfile[]{new Dc4Profile(), new Dc4PlusHarmonyProfile()}) {
            String id = profile.getId();
            String key = "DC4_DC99990101A.MES";
            check(Files.readAllLines(Path.of("android/app/src/main/assets/scenario-titles", id + ".tsv"))
                    .contains(dcScript + "\t" + dcTitle), id + " bundled D.C. title");
            check(dcTitle.equals(profile.resolveScenarioTitle(key, "jp", titles, null)), id + " original D.C. title");
            check("D.C.".equals(profile.resolveScenarioTitle(key, "id", titles,
                    Map.of(dcTitle, "Ｄ．Ｃ． / Ｄ．Ｃ． / D.C."))), id + " equivalent patch spellings");
            check("Judul pilihan".equals(profile.resolveScenarioTitle(key, "id", titles,
                    Map.of(dcTitle, "Judul pilihan"))), id + " custom patch title");
        }
        check(titles.size() == 4, "invalid and truncated script prefixes rejected");
        pe.position(2800); pe.put("MAR_0114_A1\0".getBytes(StandardCharsets.US_ASCII));
        pe.position(2860); pe.put("Awal semester terakhir sekolah\0".getBytes(StandardCharsets.US_ASCII));
        pe.putInt(2032,0x401000+2800-512);pe.putInt(2036,0x401000+2860-512);
        pe.position(3400); pe.put("SIN_0326_F1\0".getBytes(StandardCharsets.US_ASCII));
        pe.putInt(2040,0x401000+3400-512);pe.putInt(2044,0x401000+1500-512);
        pe.position(3500); pe.put("SUC60_0811_A1_OTM\0".getBytes(StandardCharsets.US_ASCII));
        pe.putInt(2048,0x401000+3500-512);pe.putInt(2052,0x401000+1500-512);
        Files.write(exe,pe.array());titles=ScenarioTitles.readExe(exe.toFile());
        check("Awal semester terakhir sekolah".equals(titles.get("mar_0114_a1")),"DM patched title pointer");
        check(modernTitle.equals(titles.get("sin_0326_f1")),"DM SIN title pointer");
        check(modernTitle.equals(titles.get("suc60_0811_a1_otm")),"DM SUC title pointer");
        byte[] dmSave=new byte[0x3FE0];
        ByteBuffer.wrap(dmSave).order(ByteOrder.LITTLE_ENDIAN).putInt(0x3FE1);
        System.arraycopy("MAR_0114_A1".getBytes(StandardCharsets.US_ASCII),0,dmSave,8,11);
        dmSave[0x28D9]=11;dmSave[0x28DA]=7;dmSave[0x28DB]=14;dmSave[0x28DC]=35;dmSave[0x28DD]=26;dmSave[0x28DE]=10;
        Files.write(save,dmSave);
        java.util.Calendar date=java.util.Calendar.getInstance();date.clear();date.set(2026,10,7,14,35,10);
        check(SaveMetadata.timestamp(save.toFile())==date.getTimeInMillis(),"DM embedded date survives copying");
        check(SaveMetadata.script(save.toFile(),false).equals("MAR_0114_A1"),"DM native scenario identity");
        dmSave[0x28D9]=13;Files.write(save,dmSave);
        check(SaveMetadata.timestamp(save.toFile())==save.toFile().lastModified(),"invalid DM date falls back to file date");
        String realExe=System.getenv("DC2DM_EXE");
        if(realExe!=null) {
            Map<String,String> actual=ScenarioTitles.readExe(new File(realExe));
            check(actual.size()==279,"all real DM scenario titles");
            check("Awal semester terakhir sekolah".equals(actual.get("mar_0114_a1")),"real Indonesian PC title");
        }
        ByteBuffer tyExe = ByteBuffer.allocate(4096).order(ByteOrder.LITTLE_ENDIAN);
        tyExe.put(0, (byte)'M'); tyExe.put(1, (byte)'Z'); tyExe.putInt(60, 128);
        tyExe.putInt(128, 0x4550); tyExe.putShort(134, (short)1); tyExe.putShort(148, (short)224);
        tyExe.putInt(180, 0x400000);
        tyExe.putInt(section + 12, 0x1000); tyExe.putInt(section + 16, 3584); tyExe.putInt(section + 20, 512);
        String[] tyScripts = {"HYD_0611_A1_AVN", "set_0214_f1_214", "ty_myu09_d1_myu"};
        String[] tyTitles = {"始まりの始まり", "小恋とバレンタイン", "機械の心"};
        for (int i = 0; i < tyScripts.length; ++i) {
            tyExe.position(512 + i * 520); tyExe.put(tyScripts[i].getBytes(StandardCharsets.US_ASCII));
            tyExe.position(772 + i * 520); tyExe.put(tyTitles[i].getBytes(Charset.forName("windows-31j")));
        }
        tyExe.position(3000); tyExe.put("HYD_0611_A1_AVN\0runtime reference".getBytes(StandardCharsets.US_ASCII));
        tyExe.position(3260); tyExe.put("別の文字列".getBytes(Charset.forName("windows-31j")));
        Files.write(exe, tyExe.array());
        Map<String,String> tyExtracted = ScenarioTitles.readExe(exe.toFile());
        check(tyExtracted.size() == 3, "TY title table has all three script families");
        GameProfile ty = GameProfileRegistry.getProfileById("dc2ty");
        for (int i = 0; i < tyScripts.length; ++i)
            check(ty.resolveScenarioTitle(tyScripts[i] + ".MES", "jp", tyExtracted, null).equals(tyTitles[i]),
                    "TY title resolves script identity " + tyScripts[i]);
        check(ty.resolveScenarioTitle(tyScripts[0], "id", tyExtracted,
                Map.of("始まりの始まり", "Awal dari awal")).equals("Awal dari awal"), "TY scenario.ini translation applied");
        byte[] tySave = new byte[0x2944];
        ByteBuffer.wrap(tySave).order(ByteOrder.LITTLE_ENDIAN).putInt(1);
        byte[] tyScript = "HYD_0611_A1_AVN".getBytes(StandardCharsets.US_ASCII);
        System.arraycopy(tyScript, 0, tySave, 4, tyScript.length);
        tySave[0x1388] = 2; tySave[0x1389] = 11; tySave[0x138A] = 10;
        tySave[0x138B] = 22; tySave[0x138C] = 35; tySave[0x138D] = 26;
        Files.write(save, tySave);
        date.clear(); date.set(2026, 10, 10, 22, 35, 0);
        check(SaveMetadata.timestamp(save.toFile()) == date.getTimeInMillis(), "TY date uses native minute precision");
        check(SaveMetadata.script(save.toFile(), false).equals("HYD_0611_A1_AVN"), "TY native script auto detection");
        check(SaveMetadata.characterIcon(save.toFile()) == 2, "TY native character icon");
        Path previousSave = root.resolve("previous-ty.dc4sav");
        Files.write(previousSave, new byte[]{1});
        check(previousSave.toFile().setLastModified(date.getTimeInMillis() + 40000), "legacy save timestamp fixture");
        check(save.toFile().setLastModified(date.getTimeInMillis() + 55000), "TY save timestamp fixture");
        check(SaveMetadata.isNewer(save.toFile(), previousSave.toFile(), true), "new TY save wins over earlier legacy save in same minute");
        check(!SaveMetadata.isNewer(previousSave.toFile(), save.toFile(), true), "earlier legacy save does not replace newer TY save");
        check(!SaveMetadata.isNewer(save.toFile(), previousSave.toFile(), false), "other profiles retain full timestamp precision");
        check(SaveMetadata.isNewer(save.toFile(), null, true) && !SaveMetadata.isNewer(null, save.toFile(), true), "newest-save empty state");
        check(previousSave.toFile().setLastModified(date.getTimeInMillis() - 1000), "earlier minute fixture");
        check(SaveMetadata.isNewer(save.toFile(), previousSave.toFile(), true), "TY latest selection respects distinct embedded minutes");
        tySave[0x1389] = 13; Files.write(save, tySave);
        check(SaveMetadata.timestamp(save.toFile()) == save.toFile().lastModified(), "invalid TY date falls back to file date");
        tySave[0] = 2; Files.write(save, tySave);
        check(SaveMetadata.characterIcon(save.toFile()) == -1, "unsupported native header has no icon");
        Files.write(save, new byte[]{1, 0, 0, 0});
        check(SaveMetadata.characterIcon(save.toFile()) == -1, "truncated native record has no icon");
        check(SaveMetadata.characterIcon(null) == -1, "missing native record has no icon");
        realExe = System.getenv("DC2TY_EXE");
        if (realExe != null) {
            Map<String,String> actual = ScenarioTitles.readExe(new File(realExe));
            check(actual.size() == 129, "all real TY scenario titles");
            check("始まりの始まり".equals(actual.get("hyd_0611_a1_avn")), "real TY quicksave title");
            check("小恋とバレンタイン".equals(actual.get("set_0214_f1_214")), "real TY current slot title");
            check("梅雨のある晴れた日".equals(actual.get("set_0613_b1_kko")), "real TY PC screenshot title");
            Map<String,String> bundled = new HashMap<>();
            for (String line : Files.readAllLines(Path.of("android/app/src/main/assets/scenario-titles/dc2ty.tsv"))) {
                int tab = line.indexOf('\t');
                check(tab > 0, "valid bundled TY title row");
                bundled.put(line.substring(0, tab), line.substring(tab + 1));
            }
            check(actual.equals(bundled), "bundled TY titles match native executable exactly");
        }
        check(GameProfileRegistry.getProfileById("dc4").isNativeSaveFile("DC403.png"), "native stem thumbnail archive");
        check(GameProfileRegistry.getProfileById("dc4").extractSlotNumber("DC4103.dat") == -1, "native slot beyond 100 rejected");
    }
    private static void dearestMarriage(Path root) throws Exception {
        Path data = root.resolve("renamed-dm/AdVdAtA");
        Path mes = Files.createDirectories(data.resolve("mEs"));
        ByteBuffer bytes = ByteBuffer.allocate(20).order(ByteOrder.LITTLE_ENDIAN);
        bytes.putInt(2).putShort((short) 0).putInt(3).putShort((short) 1).putInt(3);
        bytes.put(new byte[]{0x72, (byte) 0x9D, 0, 0});
        Path main = mes.resolve("MaIn.MeS");
        Files.write(main, bytes.array());
        GameProfile dm = GameProfileRegistry.resolveProfile(data.toFile(), "unknown");
        check(dm.getId().equals("dc2dm"), "DC2DM six-byte labels identify renamed data");
        check(GameProfileRegistry.resolveProfile(data.getParent().toFile(), null) == dm, "DC2DM game root with mixed-case AdvData");
        check(GameLibrary.detectTitle(data.toFile()).equals(dm.getDisplayName()), "DC2DM library title uses MES fingerprint");
        check(GameProfileRegistry.getProfileById("DC2DM") == dm, "DC2DM profile lookup");
        check(GameProfileRegistry.resolveProfile(null, "DC2DM").getId().equals("dc2dm"), "DC2DM short title fallback");
        check(dm.matches(null, dm.getDisplayName()), "DC2DM full title fallback");
        for (String title : new String[]{"DC2PC", "D.C. II ~Da Capo II~", "Da Capo II Fall in Love", "Dearest Marriage"})
            check(!dm.matches(null, title), "DC2DM excludes unrelated or incomplete title: " + title);
        check(dm.saveTarget(root.toFile(), 0).getName().equals("DC2DM04.dat"), "DC2DM native first slot");
        check(dm.saveTarget(root.toFile(), -1).getName().equals("DC2DM01.dat"), "DC2DM native quicksave");
        check(dm.getSaveFilePrefix().equals("DC2DM"), "DC2DM native prefix");
        Path existing = Files.createDirectories(data.resolve("sAvEdAtA"));
        check(GameSaveDirectory.resolve(data.getParent().toFile(), data.toFile(), data.toFile()).toPath().equals(existing),
                "DC2DM reuses existing save directory casing");
        Files.write(existing.resolve("DC2DM01.dat"), new byte[]{1, 2, 3});
        Files.write(existing.resolve("DC2DM00.dat"), new byte[]{4, 5, 6});
        check(dm.resolveSlotSaveFile(existing.toFile(), 0).getName().equals("DC2DM04.dat"), "DM quicksave does not occupy slot 1");
        check(dm.resolveQuickSaveFile(existing.toFile()).getName().equals("DC2DM01.dat"), "DM native quicksave lookup");
        Path snapshot = existing.resolve("SLOT1.DC4SAV");
        Files.write(snapshot, new byte[]{7, 8, 9});
        check(dm.resolveSlotSaveFile(existing.toFile(), 0).toPath().equals(snapshot),
                "DC2DM portable save lookup preserves existing casing");
        check(dm.saveTarget(existing.toFile(), 0).getName().equals("DC2DM04.dat"), "DM new save uses native target, preserving legacy file");
        Path quickSnapshot = existing.resolve("QUICKSAVE.DC4SAV");
        Files.write(quickSnapshot, new byte[]{10, 11, 12});
        check(dm.saveTarget(existing.toFile(), -1).getName().equals("DC2DM01.dat"), "DM native quicksave has priority");
        directoryReads.clear();
        File[] saves = dm.resolveSaveFiles(new CountedFile(existing.toString()), 100);
        check(saves.length == 101 && saves[0].getName().equals("DC2DM01.dat")
                        && saves[1].toPath().equals(snapshot),
                "DC2DM batched picker finds portable saves with existing casing");
        check(saves[2].getName().equals("DC2DM05.dat") && saves[100].getName().equals("DC2DM103.dat"),
                "DC2DM batched picker retains empty and legacy portable slot targets");
        check(directoryReads.getOrDefault(existing.toString(), 0) == 1,
                "DC2DM picker reads the save directory once");
        check(dm.resolveSaveFiles(null, 100)[0] == null, "DC2DM missing save directory leaves empty picker");
        check(dm.isNativeSaveFile("DC2DM01.dat"), "DC2DM PC records remain included in save archives");
        check(dm.isNativeSaveFile("DC2DM04.dat.arisa"), "DM companions included in archives");
        check(dm.extractSlotNumber("dc2dm01.dat")==0 && dm.extractSlotNumber("DC2DM04.dat")==1, "DM physical slot mapping");
        check(dm.extractSlotNumber("DC2DM02.dat")==-1 && dm.extractSlotNumber("DC2DM03.dat")==-1, "DM reserved records excluded");
        Path automatic=Files.write(existing.resolve("dC2Dm02.DaT"),new byte[]{1});
        Path latest=Files.write(existing.resolve("DC2DM03.dat"),new byte[]{1});
        check(dm.resolveAutoSaveFile(existing.toFile()).toPath().equals(automatic), "DM case-insensitive auto save");
        check(dm.resolveLatestSaveCopy(existing.toFile()).toPath().equals(latest), "DM latest copy");
        bytes.put(16, (byte) 0x73); Files.write(main, bytes.array());
        check(!dm.matches(data.toFile(), "DC2DM"), "neighboring MES version overrides matching DC2DM path");
        bytes.put(16, (byte) 0x72).put(18, (byte) 1); Files.write(main, bytes.array());
        check(!dm.matches(data.toFile(), "DC2DM"), "DC2DM verifies all three version bytes");
        Files.write(main, new byte[]{-1, -1, -1, -1});
        check(!dm.matches(data.toFile(), "DC2DM"), "DC2DM rejects overflowing label table");
        Files.write(main, new byte[]{0, 0, 0, 0, 0x72, (byte) 0x9D});
        check(!dm.matches(data.toFile(), "DC2DM"), "DC2DM rejects truncated version");
    }
    private static void toYou(Path root) throws Exception {
        Path data = root.resolve("renamed-ty/AdvData");
        mes(data, 0x5F69, 24);
        Files.delete(data.resolve("mes/TITLE_00.MES"));
        GameProfile ty = GameProfileRegistry.resolveProfile(data.toFile(), "unknown");
        check(ty.getId().equals("dc2ty"), "TY signature after four-byte labels");
        check(GameProfileRegistry.getProfileById("DC2TY") == ty, "TY profile ID lookup");
        check(GameLibrary.detectTitle(data.toFile()).equals(ty.getDisplayName()), "TY content title in neutral directory");
        check(ty.matches(data.getParent().toFile(), null), "TY accepts game parent directory");
        check(GameProfileRegistry.resolveProfile(null, ty.getDisplayName()) == ty, "TY full title fallback");
        check(GameProfileRegistry.resolveProfile(null, "DC2TY") == ty, "TY short name fallback");
        check(!GameProfileRegistry.getProfileById("dc2pc").matches(data.toFile(), "DC2PC"), "TY cannot select PC profile");
        check(ty.getSaveFilePrefix().equals("dc2ty"), "TY uses original lowercase native prefix");
        check(ty.getSaveSubdir().equals("Savegame"), "TY uses original native save directory");
        Path saves = Files.createDirectories(data.resolve("sAvEdAtA"));
        Files.write(saves.resolve("SLOT1.DC4SAV"), new byte[]{1});
        Files.write(saves.resolve("DC2PC02.dat"), new byte[]{2});
        check(GameSaveDirectory.resolve(data.getParent().toFile(), data.toFile(), data.toFile()).toPath().equals(saves),
                "TY preserves existing save folder casing");
        check(ty.resolveSlotSaveFile(saves.toFile(), 0).getName().equals("SLOT1.DC4SAV"), "TY finds existing snapshot casing");
        check(ty.saveTarget(saves.toFile(), 0).getName().equals("dc2ty02.dat"), "TY new save uses native target and preserves legacy snapshot");
        check(ty.saveTarget(saves.toFile(), 1).getName().equals("dc2ty03.dat"), "TY second native slot");
        check(ty.resolveQuickSaveFile(saves.toFile()).getName().equals("dc2ty00.dat"), "TY native quicksave target");
        check(ty.extractSlotNumber("SLOT100.DC4SAV") == 100 && ty.extractSlotNumber("slot101.dc4sav") == -1,
                "TY slot bounds match core save paths");
        check(ty.extractSlotNumber("DC2PC02.dat") == -1 && ty.extractSlotNumber("DC2TY02.dat") == 1,
                "TY native numbering is isolated from PC profile");
        check(ty.extractSlotNumber("dc2ty00.dat") == 0 && ty.extractSlotNumber("dc2ty01.dat") == -1,
                "TY quicksave and latest-copy identities");
        check(ty.extractSlotNumber("dc2ty05.dat") == -1 && ty.extractSlotNumber("dc2ty07.dat") == -1,
                "TY native page gaps are not regular slots");
        check(ty.extractSlotNumber("dc2ty08.dat") == 4 && ty.extractSlotNumber("dc2ty76.dat") == 48,
                "TY native page two and final visible slot");
        for (int logical = 0; logical <= 100; ++logical)
            check(ty.extractSlotNumber(ty.saveTarget(saves.toFile(), logical - 1).getName()) == logical,
                    "TY native sparse page mapping round trip " + logical);
        Path nativeSlot = Files.write(saves.resolve("Dc2Ty02.DAT"), new byte[]{3});
        Path nativeQuick = Files.write(saves.resolve("DC2TY00.dat"), new byte[]{4});
        Path nativeLatest = Files.write(saves.resolve("dc2ty01.DaT"), new byte[]{5});
        Files.write(saves.resolve("QUICKSAVE.DC4SAV"), new byte[]{6});
        check(ty.resolveSlotSaveFile(saves.toFile(), 0).toPath().equals(nativeSlot), "TY native slot takes priority over legacy snapshot");
        check(ty.saveTarget(saves.toFile(), 0).toPath().equals(nativeSlot), "TY native write preserves existing casing");
        check(ty.resolveQuickSaveFile(saves.toFile()).toPath().equals(nativeQuick), "TY native quicksave takes priority over legacy snapshot");
        check(ty.resolveLatestSaveCopy(saves.toFile()).toPath().equals(nativeLatest), "TY latest-copy uses existing casing");
        directoryReads.clear();
        File[] batch = ty.resolveSaveFiles(new CountedFile(saves.toString()), 100);
        check(batch[0].toPath().equals(nativeQuick) && batch[1].toPath().equals(nativeSlot), "TY batched save picker native priority");
        check(batch[4].getName().equals("dc2ty08.dat") && batch[48].getName().equals("dc2ty76.dat"), "TY batched save picker sparse pages");
        check(directoryReads.getOrDefault(saves.toString(), 0) == 1, "TY batched picker reads directory once");
        check(ty.resolveSaveFiles(null, 100)[0] == null, "TY missing directory leaves picker empty");
        check(ty.isNativeSaveFile("system-profile.dat") && ty.isNativeSaveFile("slot1.dc4sav.png"),
                "TY backup includes progress and thumbnails");
        check(!ty.isNativeSaveFile("DC2PC02.dat"), "TY excludes another game's saves");
        check(ty.isNativeSaveFile("dc2ty02.dat.arisa") && ty.isNativeSaveFile("DC2TY00.dat"),
                "TY archives native saves and extended companions");
        check(ty.extractSlotNumber("dc2ty02.dat.arisa") == -1, "TY companion is not a separate save slot");
        check(!ty.isNativeSaveFile("dc2ty02.dat.arisa.tmp"), "TY excludes incomplete companion writes");
        Path movie = Files.createDirectories(data.resolve("MOVIE")).resolve("DC2TY_OP.mpg");
        Files.write(movie, new byte[]{3});
        check(ty.resolveMovieFile(data.toFile(), "jp", "DC2TY_OP").toPath().equals(movie), "TY movie resolver adds extension");
        mes(data, 0x5E69, 24);
        check(!ty.matches(data.toFile(), "DC2TY"), "TY neighboring signature overrides name fallback");
        Files.write(data.resolve("mes/MAIN.MES"), new byte[]{24,0,0,0,0x69,0x5F});
        check(!ty.matches(data.toFile(), "DC2TY"), "TY truncated label table rejected");
    }

    private static void checkKirikiriRejection(Path folder, String title) throws java.io.IOException {
        try {
            GameLibrary.dataRoot(folder.toFile(), false);
            throw new AssertionError("Accepted KiriKiri game folder: " + folder);
        } catch (GameLibrary.UnsupportedEngineException expected) {
            check(title.equals(expected.title), "KiriKiri title for " + folder);
            check((title + " uses KiriKiri. Arisa32 supports ADV32 games.").equals(expected.getMessage()),
                    "KiriKiri engine error for " + folder);
        }
    }

    private static void checkKirikiriGame(Path root, String title, String... aliases) throws Exception {
        for (String name : aliases) {
            Path game = Files.createDirectories(root.resolve(name));
            Files.write(game.resolve("data.xp3"), new byte[]{'X','P','3',13,10,32,10,26,(byte)139,103,1});
            GameLibrary.Entry entry = new GameLibrary.Entry();
            entry.path = game.toString();
            entry.title = GameLibrary.detectTitle(game.toFile());
            check(title.equals(entry.title), "Library title for " + name);
            check(!GameLibrary.isNativeEnglish(entry), "Native English detection for " + name);
            check(!GameProfileRegistry.getProfileById("dc4").matches(null, name), "D.C.4 profile for " + name);
            check("circus_generic".equals(GameProfileRegistry.resolveProfile(game.toFile(), title).getId()),
                    "Profile fallback for " + name);
            checkKirikiriRejection(game, title);

            Path data = Files.createDirectories(game.resolve("AdvData"));
            Files.write(Files.createDirectories(data.resolve("MES")).resolve("start.mes"), new byte[]{0});
            checkKirikiriRejection(game, title);
            checkKirikiriRejection(data, title);
        }
    }

    private static void checkEngineMarkers(Path root) throws Exception {
        Path collection = Files.createDirectories(root.resolve("collection"));
        Path renamed = Files.createDirectories(collection.resolve("renamed"));
        Path data = Files.createDirectories(renamed.resolve("AdvData"));
        Files.write(Files.createDirectories(data.resolve("MES")).resolve("start.mes"), new byte[]{0});
        Path archive = renamed.resolve("scenario.XP3");
        Files.write(archive, new byte[]{'X', 'P', '3', 13, 10, 32, 10, 26, (byte)139, 103, 1});
        checkKirikiriRejection(renamed, "renamed");
        checkKirikiriRejection(data, "renamed");
        Path neighbor = Files.createDirectories(collection.resolve("supported/AdvData"));
        Files.write(Files.createDirectories(neighbor.resolve("MES")).resolve("start.mes"), new byte[]{1});
        check(GameLibrary.dataRoot(collection.toFile(), false).equals(neighbor.toFile()), "Skip XP3 game in a mixed collection");
        Files.write(archive, new byte[]{'X', 'P', '3'});
        check(GameLibrary.dataRoot(renamed.toFile(), false).equals(data.toFile()), "An extension alone does not identify XP3");
        Files.write(renamed.resolve("startup.tjs"), new byte[]{1});
        checkKirikiriRejection(data, "renamed");
        check(GameLibrary.dataRoot(data.toFile(), true).equals(data.toFile()), "Engine check applies to base game registration");
    }

    private static void checkSupportedTitles(Path root) throws Exception {
        Path game = root.resolve("renamed-title/AdvData");
        mes(game, 0x2163, 3);
        File data = game.toFile();
        GameProfile dcpcProfile = GameProfileRegistry.resolveProfile(data, "Renamed title");
        check("dcpc".equals(dcpcProfile.getId()), "D.C.P.C. script header identifies a renamed game");
        check(dcpcProfile.matches(game.getParent().toFile(), null), "D.C.P.C. is detected from the game folder");
        Path translation = Files.createDirectory(game.getParent().resolve("id_Data"));
        check(dcpcProfile.matches(translation.toFile(), null), "D.C.P.C. overlay inherits the base profile");
        mes(translation, 0x9969, 3);
        check(!dcpcProfile.matches(translation.toFile(), "D.C.P.C."),
                "D.C. II P.C. header takes precedence over a D.C.P.C. path hint");
        Path original = root.resolve("original-dc/AdvData");
        mes(original, 0x2063, 3);
        check(!dcpcProfile.matches(original.toFile(), "D.C.P.C."),
                "another classic script header does not select D.C.P.C.");
        GameLibrary.Entry detected = new GameLibrary.Entry();
        GameLibrary.detectTitle(data, detected);
        check("dcpc".equals(detected.gameTitle.id), "library title follows the D.C.P.C. header");
        File defaultSaves = GameSaveDirectory.resolve(game.getParent().toFile(), data, data);
        check(defaultSaves.equals(game.resolve("SaveData").toFile()) && defaultSaves.isDirectory(),
                "D.C.P.C. creates SaveData under AdvData");
        Path originalSaves = game.resolve("sAvEdAtA");
        Files.move(defaultSaves.toPath(), game.resolve("test-move"));
        Files.move(game.resolve("test-move"), originalSaves);
        Files.write(originalSaves.resolve("system.dat"), new byte[]{1});
        Files.createDirectory(translation.resolve("SaveData"));
        check(GameSaveDirectory.resolve(game.getParent().toFile(), data, data).equals(originalSaves.toFile()),
                "D.C.P.C. reuses the original mixed-case SaveData");
        check(GameSaveDirectory.dcpcSaveDirectory(translation.toFile()).equals(originalSaves.toFile()),
                "D.C.P.C. language pack reuses AdvData saves");
        check(Files.readAllBytes(originalSaves.resolve("system.dat"))[0] == 1,
                "D.C.P.C. directory discovery preserves PC system data");
        check(dcpcProfile.isNativeSaveFile("DCPC-NAME.DAT"), "D.C.P.C. backs up the custom name");
        check(!Files.exists(game.resolve("arisa32-saves")), "D.C.P.C. does not create an alternate folder");

        String[][] fixtures = {
                {"dc4", "dc4_start.mes"}, {"dc4ph", "dc4_asu20190506c.mes"},
                {"dc3", "dc3_fixture.mes"}, {"dc3r", "dc3r_fixture.mes"}, {"dc3pp", "dc3pp_fixture.mes"},
                {"dc3wy", "dc3wy_fixture.mes"}, {"dc3dd", "dc3dd_fixture.mes"}, {"dc2", "dc2_fixture.mes"},
                {"dc2sc", "dc2sc_fixture.mes"}, {"dc2pc", "dc2pc_fixture.mes"}, {"dc2ty", "dc2ty_fixture.mes"},
                {"dc2fl", "dc2fl_fixture.mes"}, {"dc2dm", "dc2dm_fixture.mes"}, {"dc", "dc0_fixture.mes"},
                {"dcpc", "dcpc_fixture.mes"}, {"dcws", "dcws_fixture.mes"}, {"dcsv", "dcsv_fixture.mes"},
                {"dcas", "dcas_fixture.mes"}, {"dcdx", "dcdx_fixture.mes"}, {"dal_segno", "ds_fixture.mes"},
                {"dsif", "dsif_fixture.mes"}
        };
        for (int i = 0; i < fixtures.length; i++) {
            Path mes = Files.createDirectories(root.resolve("title-fixture-" + i).resolve("MES"));
            String[] fixture = fixtures[i];
            Files.write(mes.resolve(fixture[1]), new byte[]{1});
            GameLibrary.Entry entry = new GameLibrary.Entry();
            String displayName = GameLibrary.detectTitle(mes.getParent().toFile(), entry);
            check(entry.gameTitle != null && fixture[0].equals(entry.gameTitle.id),
                    "script marker identifies " + fixture[0]);
            check(displayName.equals(entry.gameTitle.displayName), "title ID provides the canonical display name");
        }
        File dc2pc = Files.createDirectories(root.resolve("Da Capo II Plus Communication")).toFile();
        File dcpc = Files.createDirectories(root.resolve("collection-2026/Da Capo Plus Communication")).toFile();
        GameLibrary.Entry entry = new GameLibrary.Entry();
        GameLibrary.detectTitle(dc2pc, entry);
        check("dc2pc".equals(entry.gameTitle.id), "folder-only hint distinguishes DC2PC");
        GameLibrary.detectTitle(dcpc, entry);
        check("dcpc".equals(entry.gameTitle.id), "folder-only hint distinguishes DCPC");
    }

    private static void checkPresetSearch(Path root) throws Exception {
        Path storage = Files.createDirectory(root.resolve("preset-storage"));
        Path wrong = presetData(storage.resolve("DC3/AdvData"), "dc3r_start.mes");
        Path renamed = presetData(storage.resolve("Collection/Da Capo 3 JP Ver/AdvData"), "start.mes");
        check(renamed.toFile().equals(GameLibrary.findPreset(storage.toFile(), "dc3")),
                "reject another edition in the standard path and accept a renamed base game");
        GameLibrary.Entry dc3Entry = new GameLibrary.Entry();
        dc3Entry.path = renamed.toString();
        GameLibrary.detectTitle(renamed.toFile(), dc3Entry);
        check(!GameLibrary.isNativeEnglish(dc3Entry), "D.C. III ADV32 remains JP base with optional ID/EN patches");
        check(wrong.toFile().equals(GameLibrary.findPreset(storage.toFile(), "dc3r")),
                "a recognized script identifies a renamed D.C. III R");
        Path standard = presetData(storage.resolve("D.C. III/AdvData"), "start.mes");
        check(standard.toFile().equals(GameLibrary.findPreset(storage.toFile(), "dc3")),
                "standard paths retain priority over the recursive search");

        Path original = presetData(storage.resolve("Da Capo Plus Communication 2026/AdvData"), "start.mes");
        Path sequel = presetData(storage.resolve("Da Capo II Plus Communication/AdvData"), "start.mes");
        check(original.toFile().equals(GameLibrary.findPreset(storage.toFile(), "dcpc")),
                "a year in the folder name does not identify the sequel");
        check(sequel.toFile().equals(GameLibrary.findPreset(storage.toFile(), "dc2pc")),
                "the Plus Communication sequel is independently searchable");

        Path ds = presetData(storage.resolve("Library/Dal Segno/AdvData"), "ds_1129b_cm.mes");
        Path future = presetData(storage.resolve("DS/AdvData"), "dsif_start.mes");
        check(ds.toFile().equals(GameLibrary.findPreset(storage.toFile(), "ds")) &&
                ds.toFile().equals(GameLibrary.findPreset(storage.toFile(), "dal_segno")),
                "both Dal Segno preset IDs bypass in Future in the standard path");
        check(future.toFile().equals(GameLibrary.findPreset(storage.toFile(), "dsif")),
                "the in Future script identifies its own preset");
        check(GameLibrary.findPreset(storage.toFile(), "custom") == null,
                "custom search requires a standard path without choosing another preset");
        Path custom = presetData(storage.resolve("Games/AdvData"), "start.mes");
        check(custom.toFile().equals(GameLibrary.findPreset(storage.toFile(), "custom")),
                "custom search accepts the standard generic path");
    }

    private static Path presetData(Path data, String script) throws IOException {
        Files.write(Files.createDirectories(data.resolve("MES")).resolve(script), new byte[]{1});
        return data;
    }

    private static void checkAutomaticOverlays(Path root) throws Exception {
        Path game = Files.createDirectory(root.resolve("overlay-fixture"));
        Path data = Files.createDirectory(game.resolve("AdvData"));
        Path siblingId = Files.createDirectories(game.resolve("id_Data/MES")).getParent();
        Path nestedId = Files.createDirectories(data.resolve("id_Data/MES")).getParent();
        Path nestedEn = Files.createDirectories(data.resolve("en_Data/MES")).getParent();
        Path siblingEn = Files.createDirectories(game.resolve("en/MES")).getParent();
        Files.write(siblingId.resolve("MES/start.mes"), new byte[]{1});
        Files.write(nestedId.resolve("MES/start.mes"), new byte[]{2});
        Files.write(nestedEn.resolve("MES/start.mes"), new byte[]{3});
        Files.write(siblingEn.resolve("MES/start.mes"), new byte[]{4});

        GameLibrary.Entry entry = new GameLibrary.Entry();
        entry.path = data.toString();
        GameLibrary.autoDetectOverlays(entry);
        check(entry.indonesian.equals(siblingId.toString()) &&
                entry.idFingerprint.equals(GameLibrary.fingerprint(siblingId.toFile())),
                "sibling patch wins over nested patch with the same alias");
        check(entry.english.equals(nestedEn.toString()) &&
                entry.enFingerprint.equals(GameLibrary.fingerprint(nestedEn.toFile())),
                "earlier nested English alias retains precedence over a later sibling alias");

        Path movies = Files.createDirectories(game.resolve("eng_Data/MOVIES")).getParent();
        String priorFingerprint = entry.enFingerprint;
        GameLibrary.autoDetectOverlays(entry);
        check(entry.english.equals(movies.toString()) && entry.enFingerprint.equals(priorFingerprint),
                "movie-only patches remain eligible without a script fingerprint");
        entry.path = Files.createDirectory(root.resolve("no-overlays")).toString();
        GameLibrary.autoDetectOverlays(entry);
        check(entry.english.equals(movies.toString()) && entry.indonesian.equals(siblingId.toString()),
                "existing paths are retained when there are no auto-detected overlays");
    }

    private static void checkCatalogueProfiles(Path root, File dalSegnoData, File futureData, GameProfile dalSegno)
            throws Exception {
        Path catalogue = Files.createDirectory(root.resolve("profile-catalogue"));
        String dalSegnoId = "a".repeat(64);
        String futureId = "b".repeat(64);
        Properties legacy = new Properties();
        legacy.setProperty("ids", dalSegnoId + "," + futureId);
        legacy.setProperty(dalSegnoId + ".path", dalSegnoData.getPath());
        legacy.setProperty(dalSegnoId + ".title", "Favorite Visual Novel");
        legacy.setProperty(dalSegnoId + ".language", "jp");
        legacy.setProperty(futureId + ".path", futureData.getPath());
        legacy.setProperty(futureId + ".title", "Another Visual Novel");
        legacy.setProperty(futureId + ".profile", "unrecognized-profile");
        try (java.io.OutputStream out = Files.newOutputStream(catalogue.resolve("library.properties"))) {
            legacy.store(out, "");
        }

        GameLibrary library = new GameLibrary(catalogue.toFile());
        GameLibrary.Entry main = library.find(dalSegnoId);
        GameLibrary.Entry future = library.find(futureId);
        check(main.profile() == dalSegno && main.language.equals("en"),
                "old catalogue resolves renamed Dal Segno from files and defaults to English");
        check(future.profile().getId().equals(DalSegnoInFutureProfile.ID) && future.language.equals("jp"),
                "unrecognized saved ID falls back to detection and keeps DSIF in dedicated profile");
        check(main.gameTitle != null && main.gameTitle.id.equals("dal_segno") &&
                future.gameTitle != null && future.gameTitle.id.equals("dsif"),
                "migration identifies both titles even when both have custom labels");

        main.title = "D.S. i.F. Personal Collection";
        check(GameLibrary.isNativeEnglish(main), "editing the display title does not change the base language");
        library.save();
        library.reload();
        main = library.find(dalSegnoId);
        check(main.profile() == dalSegno && main.language.equals("en") &&
                main.title.equals("D.S. i.F. Personal Collection") &&
                main.gameTitle != null && main.gameTitle.id.equals("dal_segno"),
                "catalogue reload retains the resolved profile, language and custom title");

        main.path = futureData.getPath();
        main.title = "Another Visual Novel";
        main.refreshProfile();
        check(!GameLibrary.isNativeEnglish(main), "registering new data refreshes the saved profile");
    }

    public static void main(String[] args) throws Exception {
        Path root = Files.createTempDirectory("arisa32-profile-check-");
        try {
            checkSupportedTitles(root);
            checkDc1FandiskProfiles(root);
            checkPresetSearch(root);
            checkAutomaticOverlays(root);
            scenarioMetadata(root);
            dearestMarriage(root);
            toYou(root);
            checkKirikiriGame(root, "D.C.4 Sweet Harmony", "DC4_SH", "DC4SH", "Da Capo 4 Sweet Harmony");
            checkKirikiriGame(root, "D.C.4 Fortunate Departures", "DC4_FD", "DC4FD", "Da Capo 4 Fortunate Departures");
            checkEngineMarkers(root);
            Path data = root.resolve("renamed-game/AdvData");
            mes(data, 0x9969, 2);
            GameProfile dc2pc = GameProfileRegistry.resolveProfile(data.toFile(), "unknown");
            check(dc2pc.getId().equals("dc2pc"), "detect DC2PC by MES header after labels");
            check(GameLibrary.detectTitle(data.toFile()).equals(dc2pc.getDisplayName()), "library title uses detected profile");
            check(dc2pc.getSaveSubdir().equals("SaveData"), "DC2PC native save directory default");
            int casingIndex = 0;
            for (String casing : new String[]{"SaveData", "Savedata", "savedata", "SAVEDATA", "sAvEdAtA"}) {
                Path fixture = root.resolve("case-" + casingIndex++ + "/AdvData");
                mes(fixture, 0x9969, 0);
                Path existing = Files.createDirectories(fixture.resolve(casing));
                check(GameSaveDirectory.resolve(fixture.getParent().toFile(), fixture.toFile(), fixture.toFile()).toPath().equals(existing),
                        "reuse actual folder casing: " + casing);
                check(!Files.exists(fixture.resolve("arisa32-saves")), "do not recreate former namespace: " + casing);
            }
            File created = GameSaveDirectory.resolve(data.getParent().toFile(), data.toFile(), data.toFile());
            check(created.toPath().equals(data.resolve("SaveData")) && created.isDirectory(), "create missing AdvData/SaveData");
            Files.delete(created.toPath());
            check(dc2pc.resolveSlotSaveFile(root.toFile(), 0).getName().equals("DC2PC02.dat"), "first regular slot avoids latest-copy 01");
            check(dc2pc.extractSlotNumber("SLOT12.DC4SAV") == 12, "case insensitive slot parsing");
            check(dc2pc.extractSlotNumber("quicksave.dc4sav") == 0, "quick slot");
            check(dc2pc.extractSlotNumber("DC2PC08.DAT") == 4, "PC page stride");
            check(dc2pc.extractSlotNumber("DC2PC01.dat") == -1, "latest-copy record excluded from regular slots");
            check(dc2pc.extractSlotNumber("DC2PC05.dat") == -1, "unused PC page rows excluded");
            check(dc2pc.saveTarget(root.toFile(),23).getName().equals("DC2PC40.dat"), "PC page 6 first row");
            for(int logical=0;logical<=100;++logical)
                check(dc2pc.extractSlotNumber(dc2pc.saveTarget(root.toFile(),logical-1).getName())==logical,"native page mapping round trip "+logical);
            Path nativeSaves = Files.createDirectories(data.resolve("sAvEdAtA"));
            Path saveDir = GameSaveDirectory.resolve(data.getParent().toFile(), data.toFile(), data.toFile()).toPath();
            check(saveDir.equals(nativeSaves), "selected directory reuses mixed-case native folder");
            Path pcSlot = nativeSaves.resolve("dc2pc02.DAT");
            Path pcQuick = nativeSaves.resolve("DC2PC00.dat");
            Files.write(pcSlot, new byte[]{1}); Files.write(pcQuick, new byte[]{1});
            check(dc2pc.resolveLatestSaveCopy(saveDir.toFile())==null, "missing PC latest-copy stays empty");
            Path pcLatest=saveDir.resolve("dc2pc01.DAT");Files.write(pcLatest,new byte[]{1});
            check(dc2pc.resolveLatestSaveCopy(saveDir.toFile()).toPath().equals(pcLatest), "native latest-copy uses actual filename casing");
            check(new Dc4Profile().resolveLatestSaveCopy(saveDir.toFile())==null, "classic latest-copy isolated from modern profile");
            check(dc2pc.resolveSlotSaveFile(saveDir.toFile(), 0).toPath().equals(pcSlot), "mixed-case PC SaveData discovery");
            check(dc2pc.resolveQuickSaveFile(saveDir.toFile()).toPath().equals(pcQuick), "native PC quick save");
            check(dc2pc.resolveSlotSaveFile(saveDir.toFile(), 1).getParentFile().equals(saveDir.toFile()), "empty slots target native save folder");
            Path androidSlot = saveDir.resolve("SLOT1.DC4SAV");
            Files.write(androidSlot, new byte[]{2});
            check(dc2pc.resolveSlotSaveFile(saveDir.toFile(), 0).toPath().equals(pcSlot), "native PC save takes priority");
            directoryReads.clear();
            File[] picker = dc2pc.resolveSaveFiles(new CountedFile(saveDir.toString()),100);
            check(picker.length == 101 && picker[0].toPath().equals(pcQuick), "batch includes native quicksave");
            check(picker[1].toPath().equals(pcSlot), "batch preserves native priority");
            check(picker[100].getName().equals("DC2PC161.dat"), "batch empty slot target");
            check(directoryReads.values().stream().allMatch(n -> n == 1), "picker scans each directory only once");
            Files.delete(androidSlot);
            picker = dc2pc.resolveSaveFiles(saveDir.toFile(),100);
            check(picker[1].toPath().equals(pcSlot), "fresh batch detects snapshot removed outside app");
            Path newPcSlot = nativeSaves.resolve("DC2PC03.DAT");
            Files.write(newPcSlot,new byte[]{1});
            picker = dc2pc.resolveSaveFiles(saveDir.toFile(),100);
            check(picker[2].toPath().equals(newPcSlot), "fresh batch detects newly imported PC slot");
            for(int i=0;i<100;++i)
                check(picker[i+1].equals(dc2pc.resolveSlotSaveFile(saveDir.toFile(),i)), "batch keeps resolution order for slot " + (i+1));
            check(Files.readAllBytes(pcSlot)[0] == 1, "PC saves are never replaced");
            Files.move(nativeSaves, data.getParent().resolve("Savedata"));
            check(GameSaveDirectory.resolve(data.getParent().toFile(), data.toFile(), data.toFile()).toPath().equals(data.getParent().resolve("Savedata")),
                    "reuse existing saves in game root");
            check(!Files.exists(data.resolve("SaveData")) && !Files.exists(data.resolve("arisa32-saves")),
                    "outer saves do not create a duplicate folder");
            Path migrated = data.getParent().resolve("Savedata");
            Path legacy = Files.createDirectories(data.resolve("arisa32-saves/dc2pc"));
            Files.write(legacy.resolve("slot3.dc4sav"), new byte[]{3});
            Files.write(legacy.resolve("slot3.dc4sav.icon"), new byte[]{4});
            Files.write(legacy.resolve("slot3.dc4sav.png"), new byte[]{5});
            Files.write(legacy.resolve("read-lines.txt"), new byte[]{6});
            Files.write(legacy.resolve("system-profile.dat"), new byte[]{7});
            Files.write(legacy.resolve("system.dat"), new byte[]{8});
            Files.write(legacy.resolve("slot4.dc4sav"), new byte[]{9});
            Files.write(migrated.resolve("SLOT4.DC4SAV"), new byte[]{10});
            GameSaveDirectory.migrateDc2pcSnapshots(data.toFile(), migrated.toFile());
            check(Files.readAllBytes(migrated.resolve("slot3.dc4sav"))[0] == 3, "legacy snapshot copied to selected SaveData");
            check(Files.readAllBytes(migrated.resolve("slot3.dc4sav.icon"))[0] == 4, "legacy character icon retained");
            check(Files.readAllBytes(migrated.resolve("slot3.dc4sav.png"))[0] == 5, "legacy preview retained");
            check(Files.readAllBytes(migrated.resolve("read-lines.txt"))[0] == 6, "legacy read progress retained");
            check(Files.readAllBytes(migrated.resolve("system-profile.dat"))[0] == 7, "legacy system profile retained");
            check(!Files.exists(migrated.resolve("system.dat")), "migration does not copy original PC system.dat");
            check(Files.readAllBytes(migrated.resolve("SLOT4.DC4SAV"))[0] == 10, "migration preserves existing case-insensitive snapshot");
            check(Files.readAllBytes(legacy.resolve("slot3.dc4sav"))[0] == 3, "legacy source remains available");
            GameSaveDirectory.migrateDc2pcSnapshots(data.toFile(), migrated.toFile());
            check(Files.readAllBytes(migrated.resolve("SLOT4.DC4SAV"))[0] == 10, "repeat migration is harmless");
            try (var entries = Files.list(migrated)) {
                check(entries.noneMatch(p -> p.getFileName().toString().endsWith(".tmp")), "migration cleans temporary files");
            }
            GameProfile dc4=GameProfileRegistry.getProfileById("dc4");
            GameProfile ph=GameProfileRegistry.getProfileById("dc4ph");
            check(dc4.saveTarget(root.toFile(),-1).getName().equals("DC402.dat"),"DC4 quick physical 02");
            check(dc4.saveTarget(root.toFile(),0).getName().equals("DC403.dat"),"DC4 first slot physical 03");
            check(dc4.extractSlotNumber("DC400.dat")==-1 && dc4.extractSlotNumber("DC401.dat")==-1,"reserved DC4 files excluded");
            check(dc4.extractSlotNumber("dc402.DAT")==0 && dc4.extractSlotNumber("DC403.dat")==1,"DC4 slot mapping");
            check(ph.saveTarget(root.toFile(),0).getName().equals("DC4PHDL03.dat"),"PH first slot physical 03");
            check(ph.extractSlotNumber("DC4PHDL02.dat")==0 && ph.extractSlotNumber("DC4PHDL03.dat")==1,"PH slot mapping");
            check(dc2pc.saveTarget(migrated.toFile(),0).getName().equals("dc2pc02.DAT"),"reuse native filename casing");
            check(dc2pc.isNativeSaveFile("DC2PC01.dat.arisa"),"archive includes checksum companion");
            check(dc2pc.extractSlotNumber("slot99999999999999999999.dc4sav") == -1, "slot overflow");
            check(dc2pc.isNativeSaveFile("system-profile.dat"), "progress file retained");
            check(dc2pc.isNativeSaveFile("system.dat"), "archive includes PC system progress");
            check(!dc2pc.isNativeSaveFile("DC400.dat"), "other game save kept separate");
            check(GameProfileRegistry.getProfileById("DC2PC") == dc2pc, "profile ID lookup");
            check(GameProfileRegistry.getProfileById(null).getId().equals("circus_generic"), "null ID fallback");
            check(GameProfileRegistry.getProfileById("missing").getId().equals("circus_generic"), "unknown ID fallback");
            check(GameProfileRegistry.resolveProfile(null, "DC4 Plus Harmony").getId().equals("dc4ph"), "Plus Harmony precedence");
            check(GameProfileRegistry.resolveProfile(null, "DC4").getId().equals("dc4"), "DC4 retained");
            check(GameProfileRegistry.resolveProfile(null, "DC2PC").getId().equals("dc2pc"), "DC2PC name fallback");
            check(GameProfileRegistry.resolveProfile(null, "Da Capo II Spring Celebration").getId().equals("dc2sc"), "DC2SC name fallback");
            check(GameProfileRegistry.resolveProfile(null, "D.C. III ~Da Capo III~").getId().equals("circus_generic"), "other titles retain generic profile");
            for (String title : new String[]{"D.C. II ~Da Capo II~",
                    "D.C. II Spring Celebration ~Da Capo II Spring Celebration~",
                    "D.C. II To You ~Da Capo II To You~",
                    "D.C. II Fall in Love ~Da Capo II Fall in Love~",
                    "D.C. II Dearest Marriage ~Da Capo II Dearest Marriage~"})
                check(!dc2pc.matches(null, title), "other Da Capo II variants cannot select DC2PC: " + title);
            check(dc2pc.matches(null, "D.C. II P.C. ~Da Capo II Plus Communication~"), "full PC variant title recognized");
            mes(data, 0x9869, 0);
            check(!dc2pc.matches(data.toFile(), "DC2PC"), "neighboring classic MES version cannot select DC2PC");
            Files.write(data.resolve("mes/MAIN.MES"), new byte[]{-1,-1,-1,127});
            check(!dc2pc.matches(data.toFile(), null), "truncated label table rejected");
            Path dsData = Files.createDirectories(root.resolve("mangagamer/AdvData"));
            Path dsMes = Files.createDirectories(dsData.resolve("MES"));
            ByteBuffer dsBytes = ByteBuffer.allocate(14).order(ByteOrder.LITTLE_ENDIAN);
            dsBytes.putInt(1).putInt(3).putShort((short) 0);
            dsBytes.put(new byte[]{(byte) 0x9A, (byte) 0x9F, 0, 0});
            Files.write(dsMes.resolve("main.mes"), dsBytes.array());
            Files.write(dsMes.resolve("DS_1129B_CM.mes"), dsBytes.array());
            Files.write(Files.createDirectories(dsData.resolve("GRP")).resolve("NAMES.DAT"), new byte[70000]);
            GameProfile ds = GameProfileRegistry.resolveProfile(dsData.toFile(), null);
            check(ds.getId().equals("dal_segno"), "Dal Segno fingerprint wins over large Plus Harmony names table");
            check(GameLibrary.detectTitle(dsData.toFile()).equals(ds.getDisplayName()), "Dal Segno library title in neutral directory");
            check(GameProfileRegistry.getProfileById("DAL_SEGNO") == ds, "Dal Segno profile ID lookup");
            check(!ds.matches(null, "D.S. i.F. -Dal Segno- in Future"), "Dal Segno in Future keeps its separate profile");
            check(!ds.matches(data.toFile(), "DC4 Plus Harmony"), "Dal Segno cannot replace Plus Harmony");
            check(!ds.matches(null, "D.C.4 ~Da Capo 4~"), "Dal Segno cannot replace DC4");
            check(!ds.matches(null, "D.C. II in the Dal Segno collection"),
                    "Da Capo title wins over a shared folder name in the Dal Segno fallback");
            GameLibrary.Entry dsEntry = new GameLibrary.Entry();
            dsEntry.id = ds.getId();
            dsEntry.path = dsData.toString();
            dsEntry.title = ds.getDisplayName();
            check(GameLibrary.isNativeEnglish(dsEntry), "MangaGamer Dal Segno accepts base English content");
            check(ds.getStandardScanPaths().contains("Gamehub/[MangaGamer] D.S. -Dal Segno-/AdvData"), "MangaGamer phone scan path");
            check(ds.resolveSlotSaveFile(root.toFile(),0).getName().equals("DSAO03.dat"), "Dal Segno first regular slot");
            check(ds.resolveQuickSaveFile(root.toFile()).getName().equals("DSAO02.dat"), "Dal Segno quick record");
            check(ds.resolveAutoSaveFile(root.toFile()).getName().equals("DSAO01.dat"), "Dal Segno automatic record");
            Path dsSaves=Files.createDirectories(dsData.resolve("savedata"));
            Files.write(dsSaves.resolve("DSAO00.dat"),new byte[]{0});
            check(ds.resolveLatestSaveCopy(dsSaves.toFile()).getName().equals("DSAO00.dat"), "Dal Segno latest record");
            check(ds.extractSlotNumber("DSAO03.DAT")==1 && ds.extractSlotNumber("DSAO02.dat")==0, "Dal Segno regular and quick numbering");
            check(ds.extractSlotNumber("DSAO00.dat")==-1 && ds.extractSlotNumber("DSAO01.dat")==-1, "Dal Segno reserved records excluded from regular slots");
            check(ds.isNativeSaveFile("DSAO03.arisa.dat") && ds.isNativeSaveFile("DSAO03.DAT.ARISA"), "Dal Segno canonical and legacy companion names");
            check(ds.extractSlotNumber("DSAO03.arisa.dat")==-1, "Dal Segno companion never occupies a slot");
            check(ds.extractSlotNumber("DSAO99.dat")==97 && ds.extractSlotNumber("DSAO100.dat")==-1, "Dal Segno last page ends at native 99");
            File[] dsSlots = ds.resolveSaveFiles(root.toFile(),100);
            check(dsSlots.length==101 && dsSlots[97].getName().equals("DSAO99.dat") && dsSlots[98]==null, "Dal Segno host cache keeps bounded native slots");
            check(ds.saveTarget(root.toFile(),97)==null && ds.resolveSlotSaveFile(root.toFile(),97)==null, "out of range Dal Segno writes rejected");
            Path renamed = Files.createDirectories(root.resolve("My Novels/archive 2026/Favorite Story/aDvDaTa/mEs"));
            Files.write(renamed.resolve("MAIN.MES"), dsBytes.array());
            Files.write(renamed.resolve("DS_1129B_CM.mES"), dsBytes.array());
            File renamedData=renamed.getParent().toFile();
            check(ds.matches(renamedData,null), "Dal Segno content recognized in arbitrary folder with mixed case");
            check(ds.matches(renamedData,"future collection/da capo shelf"), "content fingerprint wins over unrelated parent folder names");
            check(GameProfileRegistry.resolveProfile(renamedData,null).getId().equals("dal_segno"), "renamed game selects Dal Segno profile");
            check(GameLibrary.detectTitle(renamedData).equals(ds.getDisplayName()), "renamed game keeps authored library title");
            check(ds.matches(renamed.getParent().getParent().toFile(),null), "Dal Segno game parent folder also recognized");
            Path separate=Files.createDirectories(root.resolve("Another Novel/AdvData/MES"));
            Files.write(separate.resolve("main.mes"),dsBytes.array());
            check(!ds.matches(separate.getParent().toFile(),null), "engine version alone cannot select Dal Segno");
            check(!ds.matches(separate.getParent().toFile(),"Dal Segno"), "folder name cannot override incomplete game data");
            Path ambiguous = Files.createDirectories(root.resolve("unknown-game"));
            Files.write(ambiguous.resolve("DS.exe"),new byte[]{0});
            check(!ds.matches(ambiguous.toFile(),null), "ambiguous DS executable cannot select Dal Segno");
            Files.write(separate.resolve("DSIF_0101.mes"),dsBytes.array());
            Files.write(separate.resolve("ds_1129b_cm.mes"),dsBytes.array());
            File futureData=separate.getParent().toFile();
            check(!ds.matches(futureData,null), "DSIF script marker excludes Dal Segno even with shared header");
            check(GameProfileRegistry.resolveProfile(futureData,null).getId().equals(DalSegnoInFutureProfile.ID), "DSIF resolves to dedicated DSIF profile outside Dal Segno");
            check(GameLibrary.detectTitle(futureData).equals("D.S. i.F. -Dal Segno- in Future"), "renamed DSIF keeps separate title");
            checkDalSegnoInFutureProfile(root, ds);
            checkCatalogueProfiles(root, renamedData, futureData, ds);
            checkDalSegnoEditions(root, dsData);
            for (String title:new String[]{"D.S. i.F. -Dal Segno- in Future","Dal Segno In Future","DSIF","D.S.i.F."})
                check(!ds.matches(dsData.toFile(),title), "explicit DSIF identity cannot select main game: " + title);
            Map<String,String> dsTitles=Map.of("ds_1129b_cm","Welcome to Paradise");
            for (String language:new String[]{"en","id","jp"}) check(ds.resolveScenarioTitle("DS_1129B_CM.MES",language,dsTitles,null).equals("Welcome to Paradise"), "Dal Segno authored title " + language);
            byte[] dsSave=new byte[0x11AF8];
            System.arraycopy("DS_1129B_CM".getBytes(StandardCharsets.US_ASCII),0,dsSave,8,11);
            int[] dsDate={11,21,14,7,26,0}; for(int i=0;i<dsDate.length;++i)dsSave[0x4566+i]=(byte)dsDate[i];
            Path dsSaveFile=dsSaves.resolve("DSAO03.dat");Files.write(dsSaveFile,dsSave);
            java.util.Calendar dsTimestamp=java.util.Calendar.getInstance();dsTimestamp.clear();dsTimestamp.set(2026,10,21,14,7,0);
            check(SaveMetadata.timestamp(dsSaveFile.toFile())==dsTimestamp.getTimeInMillis(), "Dal Segno native embedded date");
            check(SaveMetadata.script(dsSaveFile.toFile(),false).equals("DS_1129B_CM"), "Dal Segno native scenario identity");
            String dsExe=System.getenv("DALSEGNO_EXE");
            if(dsExe!=null) {
                Map<String,String> actual=ScenarioTitles.readExe(new File(dsExe));
                check(actual.size()==280,"all Dal Segno native scenario titles");
                check("Welcome to Paradise".equals(actual.get("ds_1129b_cm")), "real Dal Segno scenario title");
            }
            Path fonts = Files.createDirectories(root.resolve("font-choice/grp"));
            Path nativeFont = fonts.resolve("MPLUS-1C-HEAVY.TTF");
            Path fallbackFont = root.resolve("MSGOTHIC.TTC");
            Files.write(nativeFont,new byte[]{1}); Files.write(fallbackFont,new byte[]{2});
            File fontData = fonts.getParent().toFile();
            check(ds.resolveDefaultFont(fontData).equals(nativeFont.toFile()), "Dal Segno native font with case differences");
            check(new File(GameFonts.resolve(ds,fontData,"",fallbackFont.toFile())).equals(nativeFont.toFile()), "Dal Segno default uses authored font");
            check(GameFonts.resolve(ds,fontData,fallbackFont.toString(),null).equals(fallbackFont.toString()), "explicit imported font preserved");
            check(GameFonts.resolve(ds,fontData,"SYSTEM_DEFAULT",fallbackFont.toFile()).isEmpty(), "explicit system font preserved");
            check(new File(GameFonts.resolve(ds,fontData,"missing.ttf",fallbackFont.toFile())).equals(nativeFont.toFile()), "missing override falls back to game font");
            check(GameFonts.resolve(new Dc4Profile(),fontData,"",fallbackFont.toFile()).equals(fallbackFont.toString()), "other profiles keep their default");
            Files.delete(nativeFont);
            Path outerData = Files.createDirectories(root.resolve("font-game/AdvData/GRP")).getParent();
            Path outerGrp = Files.createDirectory(outerData.getParent().resolve("GRP"));
            Path outerFont = Files.write(outerGrp.resolve("mplus-1c-heavy.ttf"), new byte[]{4});
            check(ds.resolveDefaultFont(outerData.toFile()).equals(outerFont.toFile()),
                    "Dal Segno fallback finds native font in the outer game directory");
            check(GameFonts.resolve(ds,fontData,"",fallbackFont.toFile()).equals(fallbackFont.toString()), "missing native font keeps MS Gothic fallback");
            check(GameProfileRegistry.getAllProfiles().size() == 18, "all eighteen profiles registered");
            check(GameProfileRegistry.getAllStandardScanPaths().contains("Gamehub/DSIF/AdvData"), "DSIF scan path");
            check(GameProfileRegistry.getAllStandardScanPaths().contains("Gamehub/DC3PP/AdvData"), "DC3PP scan path");
            check(GameProfileRegistry.getAllStandardScanPaths().contains("Gamehub/DC3WY/AdvData"), "DC3WY scan path");
            check(GameProfileRegistry.getAllStandardScanPaths().contains("Gamehub/DC3DD/AdvData"), "DC3DD scan path");
            check(GameProfileRegistry.getAllStandardScanPaths().contains("DC2PC/AdvData"), "DC2PC scan path");
            check(GameProfileRegistry.getAllStandardScanPaths().contains("Games/DC2DM/AdvData"), "DC2DM scan path");
            check(GameProfileRegistry.getAllStandardScanPaths().contains("Games/DC2TY/AdvData"), "DC2TY scan path");
            check(GameProfileRegistry.getAllStandardScanPaths().contains("Games/DC2FL/AdvData"), "DC2FL scan path");
            check(GameProfileRegistry.getAllStandardScanPaths().contains("Games/DC2SC/AdvData"), "DC2SC scan path");
            checkMovieAndTitleResolution(root);
            checkDc2FallInLoveProfile(root);
            checkDc2SpringCelebrationProfile(root);
            checkJapaneseTitlesAndExes(root);
            checkDc3Profiles(root);
            checkLocalizedUiTitles();
            System.out.println("PASS: " + assertions + " profile checks");
        } finally {
            try (var paths = Files.walk(root)) {
                for (Path path : paths.sorted(Comparator.reverseOrder()).toArray(Path[]::new))
                    Files.delete(path);
            }
        }
    }

    private static void checkMovieAndTitleResolution(Path root) throws Exception {
        Path game = Files.createDirectories(root.resolve("movie-fixture"));
        Path advData = Files.createDirectories(game.resolve("AdvData"));
        Path advMovie = Files.createDirectories(advData.resolve("Movie"));
        Path idMovie = Files.createDirectories(game.resolve("id_Data/Movie"));
        Path enMovie = Files.createDirectories(game.resolve("eng_Data/Movie"));

        Path jpOpMpg = Files.write(advMovie.resolve("op.mpg"), new byte[]{1, 2});
        Files.write(advMovie.resolve("op.mp4"), new byte[]{3, 4});
        Path idOpMpg = Files.write(idMovie.resolve("op.mpg"), new byte[]{5, 6});
        Path enOpMp4 = Files.write(enMovie.resolve("op.mp4"), new byte[]{7, 8});
        Files.createFile(enMovie.resolve("op.mpg")); // empty .mpg must be skipped
        Path fallbackOnly = Files.write(advMovie.resolve("ed.mpg"), new byte[]{9, 10});
        Path customExt = Files.write(advMovie.resolve("clip.webm"), new byte[]{11, 12});

        for (GameProfile profile : new GameProfile[]{
                new Dc4Profile(), new Dc4PlusHarmonyProfile(), new GenericCircusProfile()}) {
            File data = advData.toFile();
            check(jpOpMpg.toFile().equals(profile.resolveMovieFile(data, "jp", "MOVIE\\op.mp4")),
                    profile.getId() + " JP prioritizes AdvData .mpg over .mp4");
            check(idOpMpg.toFile().equals(profile.resolveMovieFile(data, "id", "movie/op")),
                    profile.getId() + " ID prioritizes id_Data/Movie");
            check(enOpMp4.toFile().equals(profile.resolveMovieFile(data, "en", "Movie/op.mpg")),
                    profile.getId() + " EN skips empty .mpg and uses eng_Data .mp4");
            check(fallbackOnly.toFile().equals(profile.resolveMovieFile(data, "id", "ed.mpg")),
                    profile.getId() + " ID falls back to AdvData/Movie");
            check(fallbackOnly.toFile().equals(profile.resolveMovieFile(data, "en", "ed")),
                    profile.getId() + " EN falls back to AdvData/Movie");
            check(customExt.toFile().equals(profile.resolveMovieFile(data, "jp", "clip.webm")),
                    profile.getId() + " exact extension fallback preserved");
        }

        Path dsMovie = Files.createDirectories(root.resolve("ds-movie-fixture/AdvData/MOVIE"));
        Path dsWmv = Files.write(dsMovie.resolve("ds_op.wmv"), new byte[]{1});
        DalSegnoProfile ds = new DalSegnoProfile();
        check(dsWmv.toFile().equals(ds.resolveMovieFile(dsMovie.getParent().toFile(), "en", "MOVIE\\DS_OP.mpg")),
                "Dal Segno retains lowercase stem and .wmv resolution");

        Map<String, String> exeTitles = Map.of("ep01", "Ｄ．Ｃ．", "ep02", "序章");
        Map<String, String> idMap = Map.of("Ｄ．Ｃ．", "D.C. / D.C.", "序章", "Prolog");
        check("D.C.".equals(new Dc4Profile().resolveScenarioTitle("ep01.mes", "id", exeTitles, idMap)),
                "DC4 normalizes repeated D.C. Indonesian title");
        check("D.C.".equals(new Dc4PlusHarmonyProfile().resolveScenarioTitle("ep01.mes", "id", exeTitles, idMap)),
                "DC4PH normalizes repeated D.C. Indonesian title");
        check("Prolog".equals(new GenericCircusProfile().resolveScenarioTitle("EP02.MES", "id", exeTitles, idMap)),
                "GenericCircusProfile translates scenario title");
        check("Prolog".equals(ds.resolveScenarioTitle("EP02.MES", "id", exeTitles, idMap)),
                "DalSegnoProfile shares standard scenario title translation");
    }

    private static void checkDc2FallInLoveProfile(Path root) throws Exception {
        Path advData = Files.createDirectories(root.resolve("dc2fl-fixture/AdvData"));
        Path mes = Files.createDirectories(advData.resolve("MES"));
        Files.write(mes.resolve("main.mes"), new byte[]{1, 0, 0, 0, 2, 0, 0, 0, 0x69, (byte) 0x9C, 0});
        Files.write(mes.resolve("sce_sel.mes"), new byte[]{0, 0, 0, 0, 0x69, (byte) 0x9C, 0});

        GameProfile resolved = GameProfileRegistry.resolveProfile(advData.toFile(), "Unknown Folder");
        check("dc2fl".equals(resolved.getId()), "0x9C69 + sce_sel.mes resolves Dc2FallInLoveProfile");
        check("SaveData".equals(resolved.getSaveSubdir()), "DC2FL uses SaveData subdir");
        check("DC2FL".equals(resolved.getSaveFilePrefix()), "DC2FL save prefix");
        check(resolved.extractSlotNumber("DC2FL00.dat") == 0, "DC2FL00.dat is quicksave");
        check(resolved.extractSlotNumber("DC2FL01.dat") == -1, "DC2FL01.dat is latest-copy");
        check(resolved.extractSlotNumber("DC2FL02.dat") == 1, "DC2FL02.dat is slot 1");
        check(resolved.extractSlotNumber("DC2FL08.dat") == 4, "DC2FL08.dat is page 2 slot 4");
        check(resolved.isNativeSaveFile("DC2FL01.dat.arisa"), "DC2FL companion accepted");
        check(SaveArchive.isSaveFile("DC2FL01.dat.arisa"), "SaveArchive accepts DC2FL .arisa companion");
        check(SaveArchive.isSaveFile("DC2FL02.dat.icon"), "SaveArchive accepts DC2FL .icon companion");

        // Existing library entry saved with profile=circus_generic + titleId=dc2fl must auto-upgrade to dc2fl.
        Path libDir = Files.createDirectories(root.resolve("dc2fl-lib-upgrade"));
        String id = "131c7513d21cc7a13e51fdddbad71d02ba1036208c4ab2da39f7bf7613cfadd2";
        Files.writeString(libDir.resolve("library.properties"),
                "ids=" + id + "\n"
                        + id + ".path=" + advData.toString().replace("\\", "\\\\") + "\n"
                        + id + ".title=D.C. II Fall in Love ~Da Capo II Fall in Love~\n"
                        + id + ".titleId=dc2fl\n"
                        + id + ".profile=circus_generic\n");
        GameLibrary upgradedLib = new GameLibrary(libDir.toFile());
        GameLibrary.Entry upgradedEntry = upgradedLib.find(id);
        check(upgradedEntry != null && "dc2fl".equals(upgradedEntry.profile().getId()),
                "Legacy circus_generic DC2FL library entry auto-upgrades to dc2fl profile");
    }

    private static void checkDc2SpringCelebrationProfile(Path root) throws Exception {
        Path advData = Files.createDirectories(root.resolve("dc2sc-fixture/AdvData"));
        Path mes = Files.createDirectories(advData.resolve("MES"));
        Files.write(mes.resolve("title_01.mes"), new byte[]{1, 0, 0, 0, 2, 0, 0, 0, 0x69, 0x3B, 0});
        Files.write(mes.resolve("story_select.mes"), new byte[]{0, 0, 0, 0, 0x69, 0x3B, 0});
        Files.write(mes.resolve("scr_bgm.mes"), new byte[]{0, 0, 0, 0, 0x69, 0x3B, 0});

        GameProfile resolved = GameProfileRegistry.resolveProfile(advData.toFile(), "Unknown Folder");
        check("dc2sc".equals(resolved.getId()), "0x3B69 + story_select/scr_bgm resolves Dc2SpringCelebrationProfile");
        check("SaveData".equals(resolved.getSaveSubdir()), "DC2SC uses SaveData subdir");
        check("DC2SC".equals(resolved.getSaveFilePrefix()), "DC2SC save prefix");
        check(resolved.extractSlotNumber("DC2SC00.dat") == 0, "DC2SC00.dat is quicksave");
        check(resolved.extractSlotNumber("DC2SC01.dat") == -1, "DC2SC01.dat is latest-copy");
        check(resolved.extractSlotNumber("DC2SC02.dat") == 1, "DC2SC02.dat is slot 1");
        check(resolved.extractSlotNumber("DC2SC08.dat") == 4, "DC2SC08.dat is page 2 slot 4");
        check(resolved.isNativeSaveFile("DC2SC01.dat.arisa"), "DC2SC companion accepted");
        check(SaveArchive.isSaveFile("DC2SC01.dat.arisa"), "SaveArchive accepts DC2SC .arisa companion");
        check(SaveArchive.isSaveFile("DC2SC02.dat.icon"), "SaveArchive accepts DC2SC .icon companion");

        Path libDir = Files.createDirectories(root.resolve("dc2sc-lib-upgrade"));
        String id = "242d8624e32dd8b24f62feeecbe82e13cb2147319d5bc3eb40f8cf8724dfbee3";
        Files.writeString(libDir.resolve("library.properties"),
                "ids=" + id + "\n"
                        + id + ".path=" + advData.toString().replace("\\", "\\\\") + "\n"
                        + id + ".title=D.C. II Spring Celebration ~Da Capo II Spring Celebration~\n"
                        + id + ".titleId=dc2sc\n"
                        + id + ".profile=circus_generic\n");
        GameLibrary upgradedLib = new GameLibrary(libDir.toFile());
        GameLibrary.Entry upgradedEntry = upgradedLib.find(id);
        check(upgradedEntry != null && "dc2sc".equals(upgradedEntry.profile().getId()),
                "Legacy circus_generic DC2SC library entry auto-upgrades to dc2sc profile");
    }

    private static void checkJapaneseTitlesAndExes(Path root) throws Exception {
        String[][] jpFolders = {
                {"dc4ph", "D.C.4 Plus Harmony \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd4\uff5e \u30d7\u30e9\u30b9\u30cf\u30fc\u30e2\u30cb\u30fc"},
                {"dc4", "D.C.4 \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd4\uff5e"},
                {"dc3pp", "D.C.III P.P. \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\uff5e \u30d7\u30e9\u30c1\u30ca\u30d1\u30fc\u30c8\u30ca\u30fc"},
                {"dc3wy", "D.C.III With You \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\uff5e \u30a6\u30a3\u30ba\u30e6\u30fc"},
                {"dc3dd", "D.C.III DreamDays \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\uff5e \u30c9\u30ea\u30fc\u30e0\u30c7\u30a4\u30ba"},
                {"dc3r", "D.C.III R \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\u30a2\u30fc\u30eb\uff5e"},
                {"dc3r", "D.C.\u2162 R \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\u2162\u30a2\u30fc\u30eb\uff5eX-rated"},
                {"dc3", "D.C.III \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddIII\uff5e"},
                {"dc3", "\uff24\uff0e\uff23\uff0e\u2162 \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\u2162\uff5e"},
                {"dc2sc", "D.C.II Spring Celebration \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30b9\u30d7\u30ea\u30f3\u30b0 \u30bb\u30ec\u30d6\u30ec\u30a4\u30b7\u30e7\u30f3"},
                {"dc2pc", "D.C.II P.C. \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30d7\u30e9\u30b9\u30b3\u30df\u30e5\u30cb\u30b1\u30fc\u30b7\u30e7\u30f3"},
                {"dc2pc", "\u30c0\u30fb\u30ab\u30fc\u30dd\u2161 \u30d7\u30e9\u30b9\u30b3\u30df\u30e5\u30cb\u30b1\u30fc\u30b7\u30e7\u30f3"},
                {"dc2ty", "D.C.II To You \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30c8\u30a5\u30fc\u30e6\u30fc"},
                {"dc2fl", "D.C.II Fall in Love \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30d5\u30a9\u30fc\u30ea\u30f3\u30e9\u30d6"},
                {"dc2fl", "\u30c0\u30fb\u30ab\u30fc\u30ddII \u30d5\u30a9\u30fc\u30a4\u30f3\u30e9\u30d6"},
                {"dc2dm", "D.C.II Dearest Marriage \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30c7\u30a3\u30a2\u30ec\u30b9\u30c8\u30de\u30ea\u30c3\u30b8"},
                {"dc2", "D.C.II \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e"},
                {"dc2", "\uff24\uff0e\uff23\uff0e\u2161 \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\u2161\uff5e"},
                {"dcws", "D.C. White Season \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd \u30db\u30ef\u30a4\u30c8\u30b7\u30fc\u30ba\u30f3\uff5e"},
                {"dcsv", "D.C. Summer Vacation \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd \u30b5\u30de\u30fc\u30d0\u30b1\u30fc\u30b7\u30e7\u30f3\uff5e"},
                {"dcas", "D.C. After Seasons \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\uff5e \u30a2\u30d5\u30bf\u30fc\u30b7\u30fc\u30ba\u30f3\u30ba"},
                {"dcdx", "D.C. Dream X'mas \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\uff5e \u30c9\u30ea\u30fc\u30e0\u30af\u30ea\u30b9\u30de\u30b9"},
                {"dcpc", "D.C.P.C. \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\uff5e \u30d7\u30e9\u30b9\u30b3\u30df\u30e5\u30cb\u30b1\u30fc\u30b7\u30e7\u30f3"},
                {"dc", "D.C. \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\uff5e"},
                {"dsif", "\u30c0\u30eb\u30bb\u30fc\u30cb\u30e7 \u30a4\u30f3 \u30d5\u30e5\u30fc\u30c1\u30e3\u30fc"},
                {"dal_segno", "\u30c0\u30eb\u30bb\u30fc\u30cb\u30e7"}
        };
        Path jpBase = Files.createDirectories(root.resolve("jp-titles"));
        for (int i = 0; i < jpFolders.length; ++i) {
            Path adv = Files.createDirectories(jpBase.resolve("slot-" + i).resolve(jpFolders[i][1]).resolve("AdvData"));
            GameTitle detected = GameTitle.detect(adv.toFile());
            check(detected != null && jpFolders[i][0].equals(detected.id),
                    "JP folder detects " + jpFolders[i][0] + " for " + jpFolders[i][1]
                            + " (got " + (detected == null ? "null" : detected.id) + ")");
        }

        String[][] exes = {
                {"dc4ph", "DC4PHDL.exe"}, {"dc4", "DC4.exe"}, {"dc3pp", "DC3PP.exe"},
                {"dc3wy", "DC3WY.exe"}, {"dc3dd", "DC3DD.exe"}, {"dc3r", "DC3R.exe"},
                {"dc3r", "DC3RX.exe"}, {"dc3", "DC3.exe"}, {"dc2sc", "DC2SC.exe"},
                {"dc2pc", "DC2PC.exe"}, {"dc2ty", "DC2TY.exe"}, {"dc2fl", "DC2FL.exe"},
                {"dc2dm", "DC2DM.exe"}, {"dc2", "DC2.exe"}, {"dcws", "DCWS.exe"},
                {"dcsv", "DCSV.exe"}, {"dcas", "DCAS.exe"}, {"dcdx", "DCDX.exe"},
                {"dcpc", "DCPC.exe"}, {"dc", "DC.exe"}, {"dsif", "DSIF.exe"},
                {"dal_segno", "DSAO.exe"}, {"dalsegno_all_age", "DST.exe"}
        };
        Path exeBase = Files.createDirectories(root.resolve("exe-titles"));
        for (int i = 0; i < exes.length; ++i) {
            Path gameDir = Files.createDirectories(exeBase.resolve("neutral-" + i));
            Path adv = Files.createDirectories(gameDir.resolve("AdvData"));
            Files.write(gameDir.resolve(exes[i][1]), new byte[]{0x4D, 0x5A});
            GameTitle detected = GameTitle.detect(adv.toFile());
            check(detected != null && exes[i][0].equals(detected.id),
                    "Original EXE detects " + exes[i][0] + " from " + exes[i][1]
                            + " (got " + (detected == null ? "null" : detected.id) + ")");
        }
        check(GameTitle.byId("dc3r").displayName.equals(
                GameTitle.legacyDisplayName("D.C.\u2162 R \uff5e\u30c0\u30fb\u30ab\u30fc\u30dd\u2162\u30a2\u30fc\u30eb\uff5e")),
                "legacyDisplayName resolves Japanese DC3R with Unicode Roman numeral");
        check(GameTitle.byId("dc2fl").displayName.equals(
                GameTitle.legacyDisplayName("D.C.II \uff5e\u30c0\u30fb\u30ab\u30fc\u30ddII\uff5e \u30d5\u30a9\u30fc\u30ea\u30f3\u30e9\u30d6")),
                "legacyDisplayName resolves Japanese DC2FL");
    }

    private static void checkLocalizedUiTitles() {
        GameTitle[] all = GameTitle.all();
        check(all.length == 23, "GameTitle.all exposes all Dal Segno editions alongside the other titles");
        for (GameTitle item : all) {
            check(item.japaneseTitle.equals(GameTitle.localizedDisplayName(item.displayName, item.id, "jp")),
                    "JP UI localizes " + item.id);
            check(item.displayName.equals(GameTitle.localizedDisplayName(item.japaneseTitle, item.id, "id")),
                    "ID UI restores canonical displayName from JP stored title for " + item.id);
            check(item.displayName.equals(GameTitle.localizedDisplayName(item.displayName, item.id, "en")),
                    "EN UI keeps displayName for " + item.id);
        }
        check("My Custom Mod".equals(GameTitle.localizedDisplayName("My Custom Mod", "dc2fl", "jp")),
                "Custom user-renamed title stays intact in JP UI");
        check(GameTitle.byPresetId("ds") == GameTitle.byId("dal_segno"),
                "byPresetId maps legacy ds preset to dal_segno");
    }

    private static void checkDalSegnoEditions(Path root, Path uncensored) throws Exception {
        Path storage = root.resolve("edition-storage");
        Path allAge = storage.resolve("Gamehub/Dal Segno All Age Edition");
        Path adv = Files.createDirectories(allAge.resolve("AdvData/MES")).getParent();
        Path patch = Files.createDirectories(allAge.resolve("id_Data/MES")).getParent();
        byte[] script = Files.readAllBytes(uncensored.resolve("MES/main.mes"));
        script[11] = (byte) 0xA2;
        Files.write(adv.resolve("MES/main.mes"), script);
        Files.write(adv.resolve("MES/DS_1129B_CM.mes"), script);
        Files.write(patch.resolve("MES/config.mes"), script);
        Files.write(allAge.resolve("DSAO.exe"), new byte[] {0});
        File game = adv.toFile();
        GameProfile allAgeProfile = GameProfileRegistry.resolveProfile(game, "D.S. i.F. -Dal Segno- in Future");
        check(DalSegnoProfile.ALL_AGE_ID.equals(allAgeProfile.getId()), "original MES wins over stale title and EXE");
        check(GameLibrary.detectTitle(game).equals(allAgeProfile.getDisplayName()), "library displays All Age");
        check(game.equals(GameLibrary.findPreset(storage.toFile(), DalSegnoProfile.ALL_AGE_ID)) &&
                GameLibrary.findPreset(storage.toFile(), DalSegnoProfile.ID) == null, "the two presets stay distinct");
        check(allAgeProfile.saveTarget(allAge.toFile(), 0).getName().equals("DST03.dat") &&
                allAgeProfile.resolveQuickSaveFile(allAge.toFile()).getName().equals("DST02.dat") &&
                allAgeProfile.isNativeSaveFile("DST03.arisa.dat") && !allAgeProfile.isNativeSaveFile("DSAO03.dat"),
                "All Age uses its native DST save family");
        check(GameSaveDirectory.dalSegnoAllAgeSaveDirectory(game, patch.toFile(), "id")
                .equals(adv.resolve("savedata").toFile()), "Indonesian uses the unified AdvData save folder");
        check(GameSaveDirectory.dalSegnoAllAgeSaveDirectory(game, patch.toFile(), "en")
                .equals(adv.resolve("savedata").toFile()), "English uses the unified AdvData save folder");
        check(GameSaveDirectory.dalSegnoAllAgeSaveDirectory(game, patch.toFile(), "jp")
                .equals(adv.resolve("savedata").toFile()), "Japanese uses the unified AdvData save folder");
        check(GameSaveDirectory.legacyDalSegnoAllAgePatchSaveDirectory(game, patch.toFile())
                .equals(patch.resolve("savedata").toFile()), "legacy patch save folder helper still locates old id_Data/savedata");
        check(DalSegnoProfile.isOverlayCompatible(game, patch.toFile()) &&
                !DalSegnoProfile.isOverlayCompatible(uncensored.toFile(), patch.toFile()),
                "a shared UI script cannot cross editions");

        // Steam Adult (0xA29A + T Adult marker / adult-only CG) stays distinct from Steam All Age and MG AO
        Path steamAdult = storage.resolve("Gamehub/D.S. -Dal Segno- Steam Adult");
        Path steamAdultAdv = Files.createDirectories(steamAdult.resolve("AdvData/MES")).getParent();
        Files.write(steamAdultAdv.resolve("MES/main.mes"), script);
        Files.write(steamAdultAdv.resolve("MES/DS_1129B_CM.mes"), script);
        byte[] startBody = "\u005B1.02\0\u005B!D.S. -Dal Segno- T Adult Version\0".getBytes(java.nio.charset.StandardCharsets.ISO_8859_1);
        byte[] startMes = new byte[4 + 3 + startBody.length];
        startMes[4] = (byte) 0x9A; startMes[5] = (byte) 0xA2; startMes[6] = 0;
        System.arraycopy(startBody, 0, startMes, 7, startBody.length);
        Files.write(steamAdultAdv.resolve("MES/start.mes"), startMes);
        Files.write(steamAdult.resolve("DST.exe"), new byte[] {0});
        GameProfile steamAdultProfile = GameProfileRegistry.resolveProfile(steamAdultAdv.toFile(), "D.S. -Dal Segno-");
        check(DalSegnoProfile.STEAM_ADULT_ID.equals(steamAdultProfile.getId()),
                "Steam Adult 0xA29A with start.mes marker classifies as dalsegno_steam_adult");
        check(steamAdultProfile.saveTarget(steamAdult.toFile(), 0).getName().equals("DST03.dat") &&
                DalSegnoProfile.matchesNativeSaveEdition(DalSegnoProfile.STEAM_ADULT_ID, DalSegnoProfile.nativeSaveEdition("DST03.dat")) &&
                !DalSegnoProfile.matchesNativeSaveEdition(DalSegnoProfile.STEAM_ADULT_ID, DalSegnoProfile.nativeSaveEdition("DSAO03.dat")),
                "Steam Adult uses DST saves and rejects DSAO saves");
        check(steamAdultAdv.toFile().equals(GameLibrary.findPreset(storage.toFile(), DalSegnoProfile.STEAM_ADULT_ID)),
                "Steam Adult preset finds its own edition without colliding with All Age");
        // Fallback detection via adult-only CG when start.mes has no marker
        Files.delete(steamAdultAdv.resolve("MES/start.mes"));
        check(DalSegnoProfile.ALL_AGE_ID.equals(DalSegnoProfile.detectedEditionId(steamAdultAdv.toFile())),
                "0xA29A without start marker or adult CG falls back to All Age");
        Files.createDirectories(steamAdultAdv.resolve("GRP/BG"));
        Files.write(steamAdultAdv.resolve("GRP/BG/ev_am11c.crx"), new byte[] {1});
        check(DalSegnoProfile.STEAM_ADULT_ID.equals(DalSegnoProfile.detectedEditionId(steamAdultAdv.toFile())),
                "0xA29A with adult-only CG classifies as Steam Adult");

        // Dynamic scenario title resolution for Dal Segno / DSIF (direct script key, EN->ID, JP->ID, section key, caption cleanup)
        Path iniFile = patch.resolve("scenario_titles.ini");
        Files.writeString(iniFile,
                "[ScenarioTitles_ID]\n" +
                "DS_1129B_CM=Selamat Datang di Surga\n" +
                "Welcome to Paradise=Selamat Datang di Surga\n" +
                "\n" +
                "[fd_cm1221a]\n" +
                "jp=あれから１年\n" +
                "en=One Year Later\n" +
                "id=Satu Tahun Berlalu\n");
        java.util.Map<String, String> baseTitles = new java.util.HashMap<>();
        baseTitles.put("ds_1129b_cm", "Welcome to Paradise");
        baseTitles.put("fd_cm1221a", "あれから１年");
        java.util.Map<String, String> idMap = new java.util.HashMap<>();
        ScenarioTitles.parseScenarioIni(iniFile.toFile(), "id", idMap);
        check("Selamat Datang di Surga".equals(allAgeProfile.resolveScenarioTitle("DS_1129B_CM", "id", baseTitles, idMap)),
                "Dal Segno ID resolves direct script-stem INI title");
        check("Welcome to Paradise".equals(allAgeProfile.resolveScenarioTitle("DS_1129B_CM", "jp", baseTitles, idMap)),
                "JP mode ignores ID translations map");
        GameProfile dsifProfile = GameProfileRegistry.getProfileById(DalSegnoInFutureProfile.ID);
        check("Satu Tahun Berlalu".equals(dsifProfile.resolveScenarioTitle("FD_CM1221A", "id", baseTitles, idMap)),
                "DSIF ID resolves sectioned script INI title");
        check("あれから１年".equals(dsifProfile.resolveScenarioTitle("FD_CM1221A", "jp", baseTitles, idMap)),
                "DSIF JP resolves original Japanese title");
        check("Ame's Heart".equals(ScenarioTitles.cleanDecodedCaption("Ame's_Heart")),
                "cleanDecodedCaption normalizes underscores in Latin titles");
        check("明日と真実".equals(ScenarioTitles.cleanDecodedCaption("明日と真実")),
                "cleanDecodedCaption preserves CJK characters cleanly");

        Path catalogue = Files.createDirectories(root.resolve("editions-catalogue"));
        String stock = "1".repeat(64), custom = "2".repeat(64);
        Properties stale = new Properties();
        stale.setProperty("ids", stock + "," + custom);
        for (String id : new String[]{stock, custom}) {
            stale.setProperty(id + ".path", adv.toString());
            stale.setProperty(id + ".titleId", DalSegnoProfile.ID);
            stale.setProperty(id + ".profile", DalSegnoProfile.ID);
            stale.setProperty(id + ".language", "jp");
            stale.setProperty(id + ".id", uncensored.toString());
        }
        stale.setProperty(stock + ".title", "D.S. -Dal Segno-");
        stale.setProperty(custom + ".title", "My Dal Segno");
        try (java.io.OutputStream out = Files.newOutputStream(catalogue.resolve("library.properties"))) {
            stale.store(out, null);
        }
        GameLibrary library = new GameLibrary(catalogue.toFile());
        GameLibrary.Entry migrated = library.find(stock);
        check(migrated.profile() == allAgeProfile && migrated.title.equals(allAgeProfile.getDisplayName()) &&
                migrated.language.equals("en"), "stale preset migrates to All Age and defaults to English");
        check(migrated.indonesian.equals(patch.toString()), "stale patch is replaced by the compatible local sibling");
        check(library.find(custom).title.equals("My Dal Segno"), "migration keeps custom title");
    }

    private static void checkDalSegnoInFutureProfile(Path root, GameProfile dalSegno) throws Exception {
        GameProfile dsif = GameProfileRegistry.getProfileById(DalSegnoInFutureProfile.ID);
        check(dsif instanceof DalSegnoInFutureProfile, "DSIF profile registered by id");
        check(DalSegnoInFutureProfile.DISPLAY_NAME.equals(dsif.getDisplayName()), "DSIF display name");
        check("savedata".equals(dsif.getSaveSubdir()), "DSIF save subdir");
        check("DSIF".equals(dsif.getSaveFilePrefix()), "DSIF save prefix");

        Path dsifMes = Files.createDirectories(root.resolve("arbitrary-dsif/AdvData/MES"));
        ByteBuffer a1a1 = ByteBuffer.allocate(7).order(ByteOrder.LITTLE_ENDIAN)
                .putInt(0).putShort((short) 0xA1A1).put((byte) 0);
        Files.write(dsifMes.resolve("main.mes"), a1a1.array());
        File dsifData = dsifMes.getParent().toFile();

        check(dsif.matches(dsifData, null), "DSIF matches 0xA1A1 script in renamed folder");
        check(!dalSegno.matches(dsifData, null), "Dal Segno strictly rejects 0xA1A1 DSIF folder");
        check(GameProfileRegistry.resolveProfile(dsifData, null).getId().equals(DalSegnoInFutureProfile.ID),
                "Registry selects dedicated DSIF profile for 0xA1A1 folder");
        check(GameLibrary.detectTitle(dsifData).equals(DalSegnoInFutureProfile.DISPLAY_NAME),
                "GameLibrary detects DSIF title for 0xA1A1 folder");
        check(dsif.resolveDefaultFont(dsifData) == null, "DSIF does not force MangaGamer English font");

        Path dsifSaves = Files.createDirectories(root.resolve("dsif-saves"));
        Files.write(dsifSaves.resolve("DSIF00.dat"), new byte[]{1});
        Files.write(dsifSaves.resolve("DSIF01.dat"), new byte[]{1});
        Files.write(dsifSaves.resolve("DSIF02.dat"), new byte[]{1});
        Files.write(dsifSaves.resolve("DSIF03.dat"), new byte[]{1});
        check(dsif.extractSlotNumber("DSIF02.dat") == 0, "DSIF02 is quicksave");
        check(dsif.extractSlotNumber("DSIF03.dat") == 1, "DSIF03 is slot 1");
        check(dsif.extractSlotNumber("DSIF99.dat") == 97, "DSIF99 is slot 97");
        check(dsif.extractSlotNumber("DSIF100.dat") == -1, "DSIF caps at 97 regular slots");
        check(dsif.resolveQuickSaveFile(dsifSaves.toFile()).getName().equals("DSIF02.dat"), "DSIF quick save path");
        check(dsif.resolveAutoSaveFile(dsifSaves.toFile()).getName().equals("DSIF01.dat"), "DSIF auto save path");
        check(dsif.resolveLatestSaveCopy(dsifSaves.toFile()).getName().equals("DSIF00.dat"), "DSIF latest copy path");
        check(dsif.saveTarget(dsifSaves.toFile(), 0).getName().equals("DSIF03.dat"), "DSIF slot 0 target");
        check(dsif.isNativeSaveFile("DSIF03.dat") && dsif.isNativeSaveFile("DSIF03.arisa.dat")
                && dsif.isNativeSaveFile("system-profile.dat"), "DSIF native save files accepted");
        check(!dsif.isNativeSaveFile("DSAO03.dat"), "DSIF rejects Dal Segno saves");

        Path dsifMovies = Files.createDirectories(dsifData.toPath().resolve("MOVIE"));
        Path opMovie = dsifMovies.resolve("DSIF_OP.mpg");
        Files.write(opMovie, new byte[]{0});
        check(opMovie.toFile().equals(dsif.resolveMovieFile(dsifData, "jp", "MOVIE\\DSIF_OP")),
                "DSIF resolves opening movie");

        String dsifExe = System.getenv("DSIF_EXE");
        if (dsifExe != null) {
            Map<String, String> actual = ScenarioTitles.readExe(new File(dsifExe));
            check(actual.size() == 103, "all 103 DSIF native scenario titles");
            check("\u3042\u308c\u304b\u3089\uff11\u5e74".equals(actual.get("fd_cm1221a")),
                    "real DSIF opening scenario title");
        }

        // Legacy library entry saved before DSIF profile existed (profile=dc4, titleId=dsif) auto-upgrades to dsif.
        Path legacyLibDir = Files.createDirectories(root.resolve("dsif-legacy-lib"));
        String legacyId = "c".repeat(64);
        Properties legacyProps = new Properties();
        legacyProps.setProperty("ids", legacyId);
        legacyProps.setProperty(legacyId + ".path", dsifData.getPath());
        legacyProps.setProperty(legacyId + ".title", DalSegnoInFutureProfile.DISPLAY_NAME);
        legacyProps.setProperty(legacyId + ".titleId", DalSegnoInFutureProfile.ID);
        legacyProps.setProperty(legacyId + ".profile", "dc4");
        try (java.io.OutputStream out = Files.newOutputStream(legacyLibDir.resolve("library.properties"))) {
            legacyProps.store(out, "");
        }
        GameLibrary migrated = new GameLibrary(legacyLibDir.toFile());
        GameLibrary.Entry migratedEntry = migrated.find(legacyId);
        check(migratedEntry != null && DalSegnoInFutureProfile.ID.equals(migratedEntry.profile().getId()),
                "legacy DSIF entry saved with profile=dc4 auto-upgrades to dsif");
    }

    private static void checkDc3Profiles(Path root) throws Exception {
        Dc3Profile pp = new Dc3Profile(Dc3Profile.Edition.PLATINUM_PARTNER);
        Dc3Profile wy = new Dc3Profile(Dc3Profile.Edition.WITH_YOU);
        Dc3Profile dd = new Dc3Profile(Dc3Profile.Edition.DREAM_DAYS);
        DalSegnoProfile ds = new DalSegnoProfile();
        DalSegnoInFutureProfile dsif = new DalSegnoInFutureProfile();

        check(Dc3Profile.PLATINUM_PARTNER_ID.equals(pp.getId()), "DC3PP profile id");
        check("DC3PP".equals(pp.getSaveFilePrefix()), "DC3PP save prefix");
        check("SaveData".equals(pp.getSaveSubdir()), "DC3PP save subdir");

        Path ppMes = Files.createDirectories(root.resolve("arbitrary-pp/AdvData/MES"));
        ByteBuffer v9872 = ByteBuffer.allocate(7).order(ByteOrder.LITTLE_ENDIAN)
                .putInt(0).putShort((short) 0x9872).put((byte) 0);
        Files.write(ppMes.resolve("main.mes"), v9872.array());
        File ppData = ppMes.getParent().toFile();

        check(pp.matches(ppData, null), "DC3PP matches 0x9872 in arbitrary folder");
        check(!wy.matches(ppData, null) && !dd.matches(ppData, null), "WY/DD reject 0x9872");
        check(!ds.matches(ppData, null) && !dsif.matches(ppData, null), "Dal Segno profiles reject DC3PP");
        check(Dc3Profile.PLATINUM_PARTNER_ID.equals(GameProfileRegistry.resolveProfile(ppData, null).getId()),
                "Registry selects dc3pp for 0x9872");
        check(pp.getDisplayName().equals(GameLibrary.detectTitle(ppData)),
                "GameLibrary detects DC3PP title");

        Path ppOverlayMes = Files.createDirectories(root.resolve("pp-overlay/MES"));
        Files.write(ppOverlayMes.resolve("main.mes"), v9872.array());
        check(Dc3Profile.isOverlayCompatible(ppData, ppOverlayMes.getParent().toFile()), "DC3PP overlay accepted for DC3PP");

        Path ppSaves = Files.createDirectories(root.resolve("dc3pp-saves"));
        Files.write(ppSaves.resolve("DC3PP01.dat"), new byte[]{1});
        Files.write(ppSaves.resolve("DC3PP02.dat"), new byte[]{1});
        Files.write(ppSaves.resolve("DC3PP03.dat"), new byte[]{1});
        Files.write(ppSaves.resolve("DC3PP04.dat"), new byte[]{1});
        check(pp.extractSlotNumber("DC3PP01.dat") == 0, "DC3PP01 is quicksave");
        check(pp.extractSlotNumber("DC3PP02.dat") == -1, "DC3PP02 autosave is not manual slot");
        check(pp.extractSlotNumber("DC3PP03.dat") == -1, "DC3PP03 latest copy is not manual slot");
        check(pp.extractSlotNumber("DC3PP04.dat") == 1, "DC3PP04 is slot 1");
        check(pp.extractSlotNumber("DC3PP103.dat") == 100, "DC3PP103 is slot 100");
        check(pp.extractSlotNumber("DC3PP104.dat") == -1, "DC3PP caps at 100 slots");
        check("DC3PP01.dat".equals(pp.resolveQuickSaveFile(ppSaves.toFile()).getName()), "DC3PP quicksave path");
        check("DC3PP02.dat".equals(pp.resolveAutoSaveFile(ppSaves.toFile()).getName()), "DC3PP autosave path");
        check("DC3PP03.dat".equals(pp.resolveLatestSaveCopy(ppSaves.toFile()).getName()), "DC3PP latest copy path");
        check("DC3PP04.dat".equals(pp.saveTarget(ppSaves.toFile(), 0).getName()), "DC3PP slot 0 target");
        check(pp.isNativeSaveFile("DC3PP04.dat") && pp.isNativeSaveFile("DC3PP04.arisa.dat"), "DC3PP accepts own saves");
        check(!pp.isNativeSaveFile("DC3WY03.dat") && !pp.isNativeSaveFile("DC3DD03.dat"), "DC3PP rejects foreign saves");

        String ppExe = System.getenv("DC3PP_EXE");
        if (ppExe != null) {
            Map<String, String> actual = ScenarioTitles.readExe(new File(ppExe));
            check(actual.size() == 307, "all 307 DC3PP native scenario titles");
        }

        check(Dc3Profile.WITH_YOU_ID.equals(wy.getId()), "DC3WY profile id");
        check(Dc3Profile.DREAM_DAYS_ID.equals(dd.getId()), "DC3DD profile id");
        check("DC3WY".equals(wy.getSaveFilePrefix()), "DC3WY save prefix");
        check("DC3DD".equals(dd.getSaveFilePrefix()), "DC3DD save prefix");
        check("Savegame".equals(wy.getSaveSubdir()), "DC3WY save subdir");
        check("savedata".equals(dd.getSaveSubdir()), "DC3DD save subdir");

        Path wyMes = Files.createDirectories(root.resolve("arbitrary-wy/AdvData/MES"));
        ByteBuffer a09f = ByteBuffer.allocate(7).order(ByteOrder.LITTLE_ENDIAN)
                .putInt(0).putShort((short) 0xA09F).put((byte) 0);
        Files.write(wyMes.resolve("main.mes"), a09f.array());
        File wyData = wyMes.getParent().toFile();

        Path ddMes = Files.createDirectories(root.resolve("arbitrary-dd/AdvData/MES"));
        ByteBuffer a5a8 = ByteBuffer.allocate(7).order(ByteOrder.LITTLE_ENDIAN)
                .putInt(0).putShort((short) 0xA5A8).put((byte) 0);
        Files.write(ddMes.resolve("main.mes"), a5a8.array());
        File ddData = ddMes.getParent().toFile();

        check(wy.matches(wyData, null), "DC3WY matches 0xA09F in arbitrary folder");
        check(!dd.matches(wyData, null), "DC3DD rejects 0xA09F");
        check(!ds.matches(wyData, null) && !dsif.matches(wyData, null), "Dal Segno profiles reject DC3WY");
        check(Dc3Profile.WITH_YOU_ID.equals(GameProfileRegistry.resolveProfile(wyData, null).getId()),
                "Registry selects dc3wy for 0xA09F");
        check(wy.getDisplayName().equals(GameLibrary.detectTitle(wyData)),
                "GameLibrary detects DC3WY title");

        check(dd.matches(ddData, null), "DC3DD matches 0xA5A8 in arbitrary folder");
        check(!wy.matches(ddData, null), "DC3WY rejects 0xA5A8");
        check(!ds.matches(ddData, null) && !dsif.matches(ddData, null), "Dal Segno profiles reject DC3DD");
        check(Dc3Profile.DREAM_DAYS_ID.equals(GameProfileRegistry.resolveProfile(ddData, null).getId()),
                "Registry selects dc3dd for 0xA5A8");
        check(dd.getDisplayName().equals(GameLibrary.detectTitle(ddData)),
                "GameLibrary detects DC3DD title");

        // Overlay compatibility enforces strict edition isolation
        Path wyOverlayMes = Files.createDirectories(root.resolve("wy-overlay/MES"));
        Files.write(wyOverlayMes.resolve("main.mes"), a09f.array());
        Path ddOverlayMes = Files.createDirectories(root.resolve("dd-overlay/MES"));
        Files.write(ddOverlayMes.resolve("main.mes"), a5a8.array());
        check(Dc3Profile.isOverlayCompatible(wyData, wyOverlayMes.getParent().toFile()), "DC3WY overlay accepted for DC3WY");
        check(!Dc3Profile.isOverlayCompatible(wyData, ddOverlayMes.getParent().toFile()), "DC3DD overlay rejected for DC3WY");
        check(Dc3Profile.isOverlayCompatible(ddData, ddOverlayMes.getParent().toFile()), "DC3DD overlay accepted for DC3DD");
        check(!Dc3Profile.isOverlayCompatible(ddData, wyOverlayMes.getParent().toFile()), "DC3WY overlay rejected for DC3DD");

        // Save slot conventions and cross-profile rejection
        Path wySaves = Files.createDirectories(root.resolve("dc3wy-saves"));
        Files.write(wySaves.resolve("DC3WY00.dat"), new byte[]{1});
        Files.write(wySaves.resolve("DC3WY01.dat"), new byte[]{1});
        Files.write(wySaves.resolve("DC3WY02.dat"), new byte[]{1});
        Files.write(wySaves.resolve("DC3WY03.dat"), new byte[]{1});
        check(wy.extractSlotNumber("DC3WY02.dat") == 0, "DC3WY02 is quicksave");
        check(wy.extractSlotNumber("DC3WY03.dat") == 1, "DC3WY03 is slot 1");
        check(wy.extractSlotNumber("DC3WY99.dat") == 97, "DC3WY99 is slot 97");
        check(wy.extractSlotNumber("DC3WY100.dat") == -1, "DC3WY caps at 97 slots");
        check("DC3WY02.dat".equals(wy.resolveQuickSaveFile(wySaves.toFile()).getName()), "DC3WY quicksave path");
        check("DC3WY01.dat".equals(wy.resolveAutoSaveFile(wySaves.toFile()).getName()), "DC3WY autosave path");
        check("DC3WY00.dat".equals(wy.resolveLatestSaveCopy(wySaves.toFile()).getName()), "DC3WY latest copy path");
        check("DC3WY03.dat".equals(wy.saveTarget(wySaves.toFile(), 0).getName()), "DC3WY slot 0 target");
        check(wy.isNativeSaveFile("DC3WY03.dat") && wy.isNativeSaveFile("DC3WY03.arisa.dat"), "DC3WY accepts own saves");
        check(!wy.isNativeSaveFile("DC3DD03.dat") && !wy.isNativeSaveFile("DSIF03.dat"), "DC3WY rejects foreign saves");

        Path ddSaves = Files.createDirectories(root.resolve("dc3dd-saves"));
        Files.write(ddSaves.resolve("DC3DD00.dat"), new byte[]{1});
        Files.write(ddSaves.resolve("DC3DD01.dat"), new byte[]{1});
        Files.write(ddSaves.resolve("DC3DD02.dat"), new byte[]{1});
        Files.write(ddSaves.resolve("DC3DD03.dat"), new byte[]{1});
        check(dd.extractSlotNumber("DC3DD02.dat") == 0, "DC3DD02 is quicksave");
        check(dd.extractSlotNumber("DC3DD03.dat") == 1, "DC3DD03 is slot 1");
        check(dd.extractSlotNumber("DC3DD99.dat") == 97, "DC3DD99 is slot 97");
        check(dd.extractSlotNumber("DC3DD100.dat") == -1, "DC3DD caps at 97 slots");
        check("DC3DD02.dat".equals(dd.resolveQuickSaveFile(ddSaves.toFile()).getName()), "DC3DD quicksave path");
        check("DC3DD01.dat".equals(dd.resolveAutoSaveFile(ddSaves.toFile()).getName()), "DC3DD autosave path");
        check("DC3DD00.dat".equals(dd.resolveLatestSaveCopy(ddSaves.toFile()).getName()), "DC3DD latest copy path");
        check("DC3DD03.dat".equals(dd.saveTarget(ddSaves.toFile(), 0).getName()), "DC3DD slot 0 target");
        check(dd.isNativeSaveFile("DC3DD03.dat") && dd.isNativeSaveFile("DC3DD03.arisa.dat"), "DC3DD accepts own saves");
        check(!dd.isNativeSaveFile("DC3WY03.dat") && !dd.isNativeSaveFile("DSIF03.dat"), "DC3DD rejects foreign saves");

        // Optional real EXE title checks when environment variables are set
        String wyExe = System.getenv("DC3WY_EXE");
        if (wyExe != null) {
            Map<String, String> actual = ScenarioTitles.readExe(new File(wyExe));
            check(actual.size() == 189, "all 189 DC3WY native scenario titles");
        }
        String ddExe = System.getenv("DC3DD_EXE");
        if (ddExe != null) {
            Map<String, String> actual = ScenarioTitles.readExe(new File(ddExe));
            check(actual.size() == 190, "all 190 DC3DD native scenario titles");
        }

        // Legacy library entries saved under circus_generic auto-upgrade to dc3wy / dc3dd
        Path legacyLib = Files.createDirectories(root.resolve("dc3-legacy-lib"));
        String wyId = "d".repeat(64);
        String ddId = "e".repeat(64);
        Properties props = new Properties();
        props.setProperty("ids", wyId + "," + ddId);
        props.setProperty(wyId + ".path", wyData.getPath());
        props.setProperty(wyId + ".title", "DC3WY");
        props.setProperty(wyId + ".profile", GenericCircusProfile.ID);
        props.setProperty(ddId + ".path", ddData.getPath());
        props.setProperty(ddId + ".title", "DC3DD");
        props.setProperty(ddId + ".profile", GenericCircusProfile.ID);
        try (java.io.OutputStream out = Files.newOutputStream(legacyLib.resolve("library.properties"))) {
            props.store(out, "");
        }
        GameLibrary migrated = new GameLibrary(legacyLib.toFile());
        check(Dc3Profile.WITH_YOU_ID.equals(migrated.find(wyId).profile().getId()),
                "legacy circus_generic DC3WY entry auto-upgrades to dc3wy");
        check(Dc3Profile.DREAM_DAYS_ID.equals(migrated.find(ddId).profile().getId()),
                "legacy circus_generic DC3DD entry auto-upgrades to dc3dd");
    }

    private static void checkDc1FandiskProfiles(Path root) throws Exception {
        Path wsData = root.resolve("renamed-ws/AdvData");
        mes(wsData, 0x656C, 4);
        GameProfile ws = GameProfileRegistry.resolveProfile(wsData.toFile(), "unknown");
        check(DcwsProfile.ID.equals(ws.getId()), "DCWS 0x656C detected in renamed folder");
        check("DCWS".equals(ws.getSaveFilePrefix()), "DCWS save prefix");
        check("SaveData".equals(ws.getSaveSubdir()), "DCWS save subdir");
        check(DcPlusCommunicationProfile.isFamily(ws.getId()), "DCWS belongs to DC1 family");
        check(!GameProfileRegistry.getProfileById(DcPlusCommunicationProfile.ID).matches(wsData.toFile(), null),
                "DCPC rejects DCWS folder");
        check(ws.extractSlotNumber("DCWS01.dat") == 0 && ws.extractSlotNumber("DCWS02.dat") == 1,
                "DCWS slot numbering");
        check(ws.extractSlotNumber("DCWS49.dat") == 48 && ws.extractSlotNumber("DCWS50.dat") == -1,
                "DCWS 48 manual slot cap");
        check(ws.isNativeSaveFile("dcws-name.dat") && ws.isNativeSaveFile("dcws-system-voice.dat")
                        && ws.isNativeSaveFile("DCWS02.dat.arisa") && ws.isNativeSaveFile("system01.dat"),
                "DCWS accepts name, system voice, companion, and system01.dat");
        check(!ws.isNativeSaveFile("DCSV02.dat"), "DCWS rejects DCSV saves");

        Path svData = root.resolve("renamed-sv/AdvData");
        mes(svData, 0x636C, 4);
        GameProfile sv = GameProfileRegistry.resolveProfile(svData.toFile(), "unknown");
        check(DcsvProfile.ID.equals(sv.getId()), "DCSV 0x636C detected in renamed folder");
        check("DCSV".equals(sv.getSaveFilePrefix()), "DCSV save prefix");
        check(DcPlusCommunicationProfile.isFamily(sv.getId()), "DCSV belongs to DC1 family");
        check(!ws.matches(svData.toFile(), null), "DCWS rejects DCSV folder");
        Path svMovie = Files.write(svData.resolve("dcsvop.mpg"), new byte[]{1});
        check(svMovie.toFile().equals(sv.resolveMovieFile(svData.toFile(), "jp", "dcsvop.mpg")),
                "DCSV resolves root AdvData/dcsvop.mpg");
        check(sv.isNativeSaveFile("dcsv-name.dat") && sv.isNativeSaveFile("DCSV02.dat")
                        && sv.isNativeSaveFile("DCSV02.dat.arisa") && sv.isNativeSaveFile("system01.dat"),
                "DCSV accepts own save files, companion, and system01.dat");
        check(!sv.isNativeSaveFile("DCWS02.dat"), "DCSV rejects DCWS saves");
        File svSaves = GameSaveDirectory.resolve(svData.getParent().toFile(), svData.toFile(), svData.toFile());
        check(svSaves.equals(svData.resolve("SaveData").toFile()) && svSaves.isDirectory(),
                "DCSV creates AdvData/SaveData");

        byte[] fdSave = new byte[0x292C];
        fdSave[0] = 1;
        System.arraycopy("ms_a_0726_01".getBytes(StandardCharsets.US_ASCII), 0, fdSave, 4, 12);
        fdSave[0x1388] = 4;
        fdSave[0x1389] = 12; fdSave[0x138A] = 24; fdSave[0x138B] = 18; fdSave[0x138C] = 45; fdSave[0x138D] = 26;
        Path fdSaveFile = svSaves.toPath().resolve("DCSV02.dat");
        Files.write(fdSaveFile, fdSave);
        java.util.Calendar fdCal = java.util.Calendar.getInstance();
        fdCal.clear();
        fdCal.set(2026, 11, 24, 18, 45, 0);
        check(SaveMetadata.timestamp(fdSaveFile.toFile()) == fdCal.getTimeInMillis(),
                "DCWS/DCSV 0x292C native timestamp");
        check(SaveMetadata.characterIcon(fdSaveFile.toFile()) == 4,
                "DCWS/DCSV 0x292C native icon");
        check("ms_a_0726_01".equals(SaveMetadata.script(fdSaveFile.toFile(), false)),
                "DCWS/DCSV 0x292C native scenario name");
    }
}
