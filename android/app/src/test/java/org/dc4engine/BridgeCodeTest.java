package org.dc4engine;

import java.security.GeneralSecurityException;
import java.nio.charset.StandardCharsets;
import java.util.Base64;
import javax.crypto.Cipher;
import javax.crypto.spec.GCMParameterSpec;
import javax.crypto.spec.SecretKeySpec;
import org.junit.Test;
import static org.junit.Assert.*;

public class BridgeCodeTest {
    private static final String CODE = "YCUGIBAAAEBAGBAFAYDQQCIKBMGA2DQPCAIREEYU";

    private static byte[] fixture() {
        String data = "01010101010101010101010101010101020202020202020202020202"
                + "a6288217144feea093d4921b741f497cca0e3d95c517498d8af0a42c90594845"
                + "86757ece06d01918eec67cf260ae0d76cf2e6685b999c782";
        byte[] bytes = new byte[data.length() / 2];
        for (int i = 0; i < bytes.length; i++) bytes[i] = (byte) Integer.parseInt(data.substring(2*i, 2*i+2), 16);
        return bytes;
    }

    @Test public void desktopFixtureMatchesScanAndTyping() throws Exception {
        BridgeCode qr = BridgeCode.scan("ARISA32:1:" + CODE);
        assertEquals("192.168.100.4", qr.ip);
        for (int i = 0; i < 16; i++) assertEquals(i, qr.pin[i]);
        assertEquals("CAIREEYU", qr.invite);
        BridgeCode typed = BridgeCode.manual("0123 4567 8901 2345", fixture(), qr.ip);
        assertEquals(qr.ip, typed.ip);
        assertArrayEquals(qr.pin, typed.pin);
        assertEquals(qr.invite, typed.invite);
    }

    @Test public void refuseUrlsOtherVersionsAndNonPrivateHosts() {
        for (String value : new String[] {null, "https://example.org", CODE, "ARISA32:2:" + CODE,
                "ARISA32:1:" + CODE + "X", "ARISA32:1:AAAAAAAA" + CODE.substring(8),
                "ARISA32:1:BAEAQCAA" + CODE.substring(8)}) {
            assertThrows(IllegalArgumentException.class, () -> BridgeCode.scan(value));
        }
    }

    @Test public void manualCodeIsFourGroupsOfFour() {
        assertEquals("2345787834343435", BridgeCode.digits("2345 7878 3434 3435"));
        assertEquals("0000000100020003", BridgeCode.digits("0000-0001-0002-0003"));
        for (String entry : new String[]{null, "", CODE, "123456789012345", "12345678901234567", "123456789012345X"})
            assertThrows(IllegalArgumentException.class, () -> BridgeCode.digits(entry));
    }

    @Test public void manualCodeMustMatchTheReplyAndHost() {
        String good = "0123456789012345";
        String ip = "192.168.100.4";
        assertThrows(GeneralSecurityException.class, () -> BridgeCode.manual("0123456789012340", fixture(), ip));
        assertThrows(IllegalArgumentException.class, () -> BridgeCode.manual(good, fixture(), "192.168.100.5"));
        byte[] bad = fixture();
        bad[39] ^= 4;
        assertThrows(GeneralSecurityException.class, () -> BridgeCode.manual(good, bad, ip));
        assertThrows(IllegalArgumentException.class, () -> BridgeCode.manual(good, new byte[0], ip));
    }

    @Test public void refuseOtherGoogleProjectsAndMalformedNonces() {
        String nonce = "a".repeat(43);
        String web = "330590725602-qos8hna04tam3d80fihas0brmc896sp5.apps.googleusercontent.com";
        assertTrue(BridgeCode.validChallenge(web, nonce));
        assertFalse(BridgeCode.validChallenge(web, ""));
        assertFalse(BridgeCode.validChallenge("330590725602-vlmt462qq62bo365ns289dvtvjhsp9t3.apps.googleusercontent.com", nonce));
        assertFalse(BridgeCode.validChallenge("330590725602-other.apps.googleusercontent.com", nonce));
        assertFalse(BridgeCode.validChallenge("1234-other.apps.googleusercontent.com", nonce));
        assertFalse(BridgeCode.validChallenge("330590725602-test.apps.googleusercontent.com", ""));
        assertFalse(BridgeCode.validChallenge("330590725602-62dnq9i6espjp5uft96mucgatq9hvno4.apps.googleusercontent.com", nonce));
    }

    @Test public void accountProofMatchesTheDesktopFormat() throws Exception {
        byte[] challenge = Base64.getUrlDecoder().decode("AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8");
        byte[] fixture = Base64.getUrlDecoder().decode("AJOzwNANyRKv83tqY8Xf8QSVZ1vu39yRPbtmTpuZdgxfN_vlY-_WouD6adCOH1vK");
        String payload = "test.android.payload";
        for (byte[] envelope : new byte[][]{fixture, BridgeCode.seal(payload, challenge)}) {
            Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.DECRYPT_MODE, new SecretKeySpec(challenge, "AES"), new GCMParameterSpec(128, envelope, 0, 12));
            cipher.updateAAD("ARISA32:CLOUD:1".getBytes(StandardCharsets.US_ASCII));
            assertArrayEquals(payload.getBytes(StandardCharsets.US_ASCII), cipher.doFinal(envelope, 12, envelope.length - 12));
        }
        assertThrows(GeneralSecurityException.class, () -> BridgeCode.seal("", challenge));
        assertThrows(GeneralSecurityException.class, () -> BridgeCode.seal(payload, new byte[31]));
    }
}
