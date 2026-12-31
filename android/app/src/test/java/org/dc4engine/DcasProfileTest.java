package org.dc4engine;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

import org.dc4engine.profile.DcPlusCommunicationProfile;
import org.dc4engine.profile.DcasProfile;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GameTitle;
import org.dc4engine.profile.ScenarioTitles;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.util.Map;

public final class DcasProfileTest {
    @Rule public final TemporaryFolder temp = new TemporaryFolder();

    @Test
    public void detectsDcasByClassicMesVersionAndSaveNaming() throws Exception {
        File gameRoot = temp.newFolder("Da Capo After Season");
        File advData = new File(gameRoot, "AdvData");
        File mes = new File(advData, "MES");
        assertTrue(mes.mkdirs());
        try (FileOutputStream out = new FileOutputStream(new File(mes, "MAIN.mes"))) {
            out.write(new byte[]{0, 0, 0, 0, 0x69, 0x4E, 0, 0, 0});
        }

        GameProfile profile = GameProfileRegistry.resolveProfile(advData, null);
        assertEquals(DcasProfile.ID, profile.getId());
        assertEquals("DCAS", profile.getSaveFilePrefix());
        assertTrue(DcPlusCommunicationProfile.isFamily(profile.getId()));
        assertEquals(GameTitle.byId("dcas"), GameTitle.detect(advData));

        assertEquals(0, profile.extractSlotNumber("DCAS01.dat"));
        assertEquals(1, profile.extractSlotNumber("DCAS02.dat"));
        assertEquals(48, profile.extractSlotNumber("DCAS49.dat"));
        assertEquals(-1, profile.extractSlotNumber("DCAS00.dat"));
        assertEquals("dcas", GameProfileRegistry.nativeSaveProfileId("DCAS02.dat"));
        assertEquals("dcas", GameProfileRegistry.nativeSaveProfileId("dcas-name.dat"));
        assertEquals("DCAS02.dat", profile.saveTarget(advData, 0).getName());
    }

    @Test
    public void extractsFixedStrideScenarioTitlesFromExe() throws Exception {
        File exe = temp.newFile("DCAS.exe");
        byte[] pe = new byte[1024];
        pe[0] = 'M'; pe[1] = 'Z';
        pe[60] = 64;
        pe[64] = 'P'; pe[65] = 'E';
        int recordOffset = 256;
        byte[] script = "as_ktr_0318_01".getBytes(StandardCharsets.US_ASCII);
        byte[] title = "\u6625\u4f11\u307f\u306e\u904e\u3054\u3057\u65b9".getBytes(Charset.forName("windows-31j"));
        System.arraycopy(script, 0, pe, recordOffset, script.length);
        System.arraycopy(title, 0, pe, recordOffset + 60, title.length);
        try (FileOutputStream out = new FileOutputStream(exe)) {
            out.write(pe);
        }

        Map<String, String> titles = ScenarioTitles.readExe(exe);
        assertNotNull(titles.get("as_ktr_0318_01"));
        assertEquals("\u6625\u4f11\u307f\u306e\u904e\u3054\u3057\u65b9", titles.get("as_ktr_0318_01"));
    }

    @Test
    public void registersAdditionalFandiskAndCollabAltTitles() {
        assertEquals("Circus Disk Christmas Days 2", GameTitle.byId("cdcd2").localizedTitle("en"));
        assertEquals("C.D.C.D.2 \uff5e\u30b7\u30fc\u30c7\u30a3\u30fc\u30b7\u30fc\u30c7\u30a3\u30fc2\uff5e", GameTitle.byId("cdcd2").localizedTitle("jp"));
        assertEquals("D.C. II ~Featuring Yun2!~", GameTitle.byId("dc2fy").localizedTitle("en"));
        assertEquals("D.C. II ~Featuring Yun2!~", GameTitle.byId("dc2fy").localizedTitle("jp"));
        assertEquals("T.P. Sakura ~Time Paladin Sakura~", GameTitle.byId("tpsakura").localizedTitle("id"));
        assertEquals("T.P.\u3055\u304f\u3089\uff5e\u30bf\u30a4\u30e0\u30d1\u30e9\u30c7\u30a3\u30f3\u3055\u304f\u3089\uff5e", GameTitle.byId("tpsakura").localizedTitle("jp"));
        assertEquals("C.D. Christmas Days ~Circus Disc Christmas Days~", GameTitle.byId("cdcd").localizedTitle("en"));
        assertEquals("C.D. Christmas Days \uff5e\u30b5\u30fc\u30ab\u30b9\u30c7\u30a3\u30b9\u30af \u30af\u30ea\u30b9\u30de\u30b9\u30c7\u30a4\u30ba\uff5e", GameTitle.byId("cdcd").localizedTitle("jp"));
        assertEquals("D.C. ~Da Capo~ Onsen Hen", GameTitle.byId("dconsen").localizedTitle("id"));
        assertEquals("D.C.~\u30c0\u30fb\u30ab\u30fc\u30dd~\u6e29\u6cc9\u7de8", GameTitle.byId("dconsen").localizedTitle("jp"));
        assertEquals("Circus Disk Christmas Days 2", GameTitle.legacyDisplayName("Circus Disk Christmas Days 2"));
        assertEquals("C.D. Christmas Days ~Circus Disc Christmas Days~", GameTitle.legacyDisplayName("C.D. Christmas Days"));
    }
}
