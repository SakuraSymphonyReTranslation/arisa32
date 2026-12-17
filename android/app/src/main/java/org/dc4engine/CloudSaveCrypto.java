package org.dc4engine;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.SecureRandom;
import java.util.Arrays;
import javax.crypto.AEADBadTagException;
import javax.crypto.Cipher;
import javax.crypto.SecretKeyFactory;
import javax.crypto.spec.GCMParameterSpec;
import javax.crypto.spec.PBEKeySpec;
import javax.crypto.spec.SecretKeySpec;

/**
 * Authenticated AES-256-GCM envelope for Arisa32 cloud save bundles.
 * Supports Automatic mode (default, zero-password restore across devices)
 * and Custom Passphrase mode (optional full user-key E2EE).
 */
final class CloudSaveCrypto {
    static final int MODE_AUTO = 0;
    static final int MODE_PASSPHRASE = 1;

    private static final byte[] MAGIC = {'A', 'R', 'I', 'S', 'A', 'E', 'N', 'C'};
    private static final byte VERSION = 1;
    private static final int SALT_LEN = 16;
    private static final int IV_LEN = 12;
    private static final int HEADER_LEN = MAGIC.length + 2 + SALT_LEN + IV_LEN;
    private static final int GCM_TAG_BITS = 128;
    private static final int AUTO_ITERATIONS = 10_000;
    private static final int PASSPHRASE_ITERATIONS = 65_536;
    private static final String AUTO_SECRET_PARTS = "org.dc4engine|arisa32|cloud-envelope-v1|adv32";

    static final class PassphraseRequiredException extends IOException {
        PassphraseRequiredException(String message) { super(message); }
    }

    static final class WrongPassphraseException extends IOException {
        WrongPassphraseException(String message, Throwable cause) { super(message, cause); }
    }

    private static final SecureRandom RNG = new SecureRandom();

    static int inspectMode(byte[] blob) throws IOException {
        if (blob == null || blob.length < HEADER_LEN + 16) {
            throw new IOException("Cloud archive is truncated or corrupted.");
        }
        for (int i = 0; i < MAGIC.length; i++) {
            if (blob[i] != MAGIC[i]) throw new IOException("Unrecognized cloud archive header.");
        }
        if (blob[MAGIC.length] != VERSION) {
            throw new IOException("Unsupported cloud archive version: " + (blob[MAGIC.length] & 0xFF));
        }
        int mode = blob[MAGIC.length + 1] & 0xFF;
        if (mode != MODE_AUTO && mode != MODE_PASSPHRASE) {
            throw new IOException("Unsupported cloud encryption mode: " + mode);
        }
        return mode;
    }

    static byte[] encrypt(byte[] plaintext, int mode, char[] passphrase) throws IOException {
        if (plaintext == null) throw new IOException("Nothing to encrypt.");
        if (mode != MODE_AUTO && mode != MODE_PASSPHRASE) {
            throw new IOException("Invalid encryption mode.");
        }
        if (mode == MODE_PASSPHRASE && (passphrase == null || passphrase.length == 0)) {
            throw new PassphraseRequiredException("Custom passphrase cannot be empty.");
        }
        byte[] salt = new byte[SALT_LEN];
        byte[] iv = new byte[IV_LEN];
        RNG.nextBytes(salt);
        RNG.nextBytes(iv);

        byte[] header = new byte[HEADER_LEN];
        System.arraycopy(MAGIC, 0, header, 0, MAGIC.length);
        header[MAGIC.length] = VERSION;
        header[MAGIC.length + 1] = (byte) mode;
        System.arraycopy(salt, 0, header, MAGIC.length + 2, SALT_LEN);
        System.arraycopy(iv, 0, header, MAGIC.length + 2 + SALT_LEN, IV_LEN);

        try {
            SecretKeySpec key = deriveKey(mode, passphrase, salt);
            Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.ENCRYPT_MODE, key, new GCMParameterSpec(GCM_TAG_BITS, iv));
            cipher.updateAAD(header);
            byte[] cipherText = cipher.doFinal(plaintext);
            byte[] out = new byte[header.length + cipherText.length];
            System.arraycopy(header, 0, out, 0, header.length);
            System.arraycopy(cipherText, 0, out, header.length, cipherText.length);
            return out;
        } catch (GeneralSecurityException e) {
            throw new IOException("Failed to encrypt cloud save archive: " + e.getMessage(), e);
        }
    }

    static byte[] decrypt(byte[] blob, char[] passphrase) throws IOException {
        int mode = inspectMode(blob);
        if (mode == MODE_PASSPHRASE && (passphrase == null || passphrase.length == 0)) {
            throw new PassphraseRequiredException("This cloud backup requires your custom passphrase.");
        }
        byte[] header = Arrays.copyOfRange(blob, 0, HEADER_LEN);
        byte[] salt = Arrays.copyOfRange(blob, MAGIC.length + 2, MAGIC.length + 2 + SALT_LEN);
        byte[] iv = Arrays.copyOfRange(blob, MAGIC.length + 2 + SALT_LEN, HEADER_LEN);
        try {
            SecretKeySpec key = deriveKey(mode, passphrase, salt);
            Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
            cipher.init(Cipher.DECRYPT_MODE, key, new GCMParameterSpec(GCM_TAG_BITS, iv));
            cipher.updateAAD(header);
            return cipher.doFinal(blob, HEADER_LEN, blob.length - HEADER_LEN);
        } catch (AEADBadTagException e) {
            if (mode == MODE_PASSPHRASE) {
                throw new WrongPassphraseException("Incorrect passphrase or corrupted cloud archive.", e);
            }
            throw new IOException("Cloud archive failed integrity check.", e);
        } catch (GeneralSecurityException e) {
            throw new IOException("Failed to decrypt cloud save archive: " + e.getMessage(), e);
        }
    }

    private static SecretKeySpec deriveKey(int mode, char[] passphrase, byte[] salt)
            throws GeneralSecurityException {
        char[] material = mode == MODE_PASSPHRASE ? passphrase : AUTO_SECRET_PARTS.toCharArray();
        int iterations = mode == MODE_PASSPHRASE ? PASSPHRASE_ITERATIONS : AUTO_ITERATIONS;
        PBEKeySpec spec = new PBEKeySpec(material, salt, iterations, 256);
        try {
            SecretKeyFactory factory = SecretKeyFactory.getInstance("PBKDF2WithHmacSHA256");
            byte[] keyBytes = factory.generateSecret(spec).getEncoded();
            return new SecretKeySpec(keyBytes, "AES");
        } finally {
            spec.clearPassword();
        }
    }

    static String sha256Hex(byte[] data) throws IOException {
        try {
            java.security.MessageDigest digest = java.security.MessageDigest.getInstance("SHA-256");
            byte[] hash = digest.digest(data);
            StringBuilder sb = new StringBuilder(hash.length * 2);
            for (byte b : hash) {
                sb.append(Character.forDigit((b >>> 4) & 0xF, 16));
                sb.append(Character.forDigit(b & 0xF, 16));
            }
            return sb.toString();
        } catch (GeneralSecurityException e) {
            throw new IOException("SHA-256 unavailable", e);
        }
    }

    static byte[] utf8(String text) {
        return text.getBytes(StandardCharsets.UTF_8);
    }
}
