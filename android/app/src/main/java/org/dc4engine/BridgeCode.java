package org.dc4engine;

import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.SecureRandom;
import java.util.Arrays;
import javax.crypto.Cipher;
import javax.crypto.SecretKeyFactory;
import javax.crypto.spec.GCMParameterSpec;
import javax.crypto.spec.PBEKeySpec;
import javax.crypto.spec.SecretKeySpec;

final class BridgeCode {
    static final String DISCOVERY = "ARISA32:DISCOVER:1";
    static final String WEB_CLIENT = "330590725602-qos8hna04tam3d80fihas0brmc896sp5.apps.googleusercontent.com";
    static final String CLOUD_PROOF = "ARISA32:CLOUD:1";
    private static final String PREFIX = "ARISA32:1:";
    private static final String ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    final String ip;
    final byte[] pin;
    final String invite;

    private BridgeCode(String ip, byte[] pin, String invite) {
        this.ip = ip;
        this.pin = pin;
        this.invite = invite;
    }

    static BridgeCode scan(String value) {
        if (value == null || !value.startsWith(PREFIX) || value.length() != PREFIX.length() + 40)
            throw new IllegalArgumentException();
        return parse(value.substring(PREFIX.length()));
    }

    static String digits(String input) {
        if (input == null || input.length() > 32) throw new IllegalArgumentException();
        String digits = input.replaceAll("[\\s-]", "");
        if (!digits.matches("[0-9]{16}")) throw new IllegalArgumentException();
        return digits;
    }

    static BridgeCode manual(String input, byte[] envelope, String peer) throws GeneralSecurityException {
        if (envelope == null || envelope.length != 84) throw new IllegalArgumentException();
        PBEKeySpec spec = new PBEKeySpec(digits(input).toCharArray(), Arrays.copyOf(envelope, 16), 200000, 128);
        byte[] key;
        try { key = SecretKeyFactory.getInstance("PBKDF2WithHmacSHA1").generateSecret(spec).getEncoded(); }
        finally { spec.clearPassword(); }
        Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
        try { cipher.init(Cipher.DECRYPT_MODE, new SecretKeySpec(key, "AES"), new GCMParameterSpec(128, envelope, 16, 12)); }
        finally { Arrays.fill(key, (byte)0); }
        cipher.updateAAD(DISCOVERY.getBytes(StandardCharsets.US_ASCII));
        BridgeCode code = parse(new String(cipher.doFinal(envelope, 28, 56), StandardCharsets.US_ASCII));
        if (!code.ip.equals(peer)) throw new IllegalArgumentException();
        return code;
    }

    private static BridgeCode parse(String code) {
        if (!code.matches("[A-Z2-7]{40}")) throw new IllegalArgumentException();
        byte[] bytes = new byte[20];
        int bits = 0, buffer = 0, pos = 0;
        for (int i = 0; i < 32; ++i) {
            buffer = (buffer << 5) | ALPHABET.indexOf(code.charAt(i));
            bits += 5;
            if (bits < 8) continue;
            bits -= 8;
            bytes[pos++] = (byte) (buffer >>> bits);
        }
        int a = bytes[0] & 255, b = bytes[1] & 255;
        if (a != 10 && !(a == 192 && b == 168) && !(a == 172 && b >= 16 && b <= 31))
            throw new IllegalArgumentException();
        String ip = a + "." + b + "." + (bytes[2] & 255) + "." + (bytes[3] & 255);
        return new BridgeCode(ip, java.util.Arrays.copyOfRange(bytes, 4, 20), code.substring(32));
    }

    static boolean validChallenge(String audience, String nonce) {
        return WEB_CLIENT.equals(audience)
                && nonce != null && nonce.matches("[a-zA-Z0-9_-]{43}");
    }

    // A silent Google ID token can be cached. Seal it for this one pinned Bridge challenge.
    static byte[] seal(String token, byte[] challenge) throws GeneralSecurityException {
        if (challenge.length != 32 || token == null || token.isEmpty() || token.length() > 5500)
            throw new GeneralSecurityException();
        Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
        byte[] iv = new byte[12];
        new SecureRandom().nextBytes(iv);
        cipher.init(Cipher.ENCRYPT_MODE, new SecretKeySpec(challenge, "AES"), new GCMParameterSpec(128, iv));
        cipher.updateAAD(CLOUD_PROOF.getBytes(StandardCharsets.US_ASCII));
        byte[] encrypted = cipher.doFinal(token.getBytes(StandardCharsets.US_ASCII));
        byte[] message = Arrays.copyOf(iv, iv.length + encrypted.length);
        System.arraycopy(encrypted, 0, message, iv.length, encrypted.length);
        return message;
    }
}
