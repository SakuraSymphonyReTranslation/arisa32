package org.dc4engine;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;

public final class CloudSaveChecks {
    private static int failures;

    private static void check(boolean cond, String label) {
        if (!cond) {
            System.err.println("FAIL: " + label);
            failures++;
        }
    }

    private static void writeBytes(File f, byte[] data) throws IOException {
        try (FileOutputStream out = new FileOutputStream(f)) { out.write(data); }
    }

    private static byte[] readBytes(File f) throws IOException {
        return Files.readAllBytes(f.toPath());
    }

    private static boolean containsSubarray(byte[] haystack, byte[] needle) {
        outer:
        for (int i = 0; i <= haystack.length - needle.length; i++) {
            for (int j = 0; j < needle.length; j++) {
                if (haystack[i + j] != needle[j]) continue outer;
            }
            return true;
        }
        return false;
    }

    public static void main(String[] args) throws Exception {
        File tmp = Files.createTempDirectory("arisa32-cloud-check-").toFile();
        try {
            // 1. Crypto Mode Auto: round-trip + randomized ciphertext + tamper detection
            byte[] sampleBmp = new byte[4096];
            sampleBmp[0] = 'B'; sampleBmp[1] = 'M';
            for (int i = 2; i < sampleBmp.length; i++) sampleBmp[i] = (byte) ((i * 31) & 0xFF);
            byte[] encA = CloudSaveCrypto.encrypt(sampleBmp, CloudSaveCrypto.MODE_AUTO, null);
            byte[] encB = CloudSaveCrypto.encrypt(sampleBmp, CloudSaveCrypto.MODE_AUTO, null);
            check(!Arrays.equals(encA, encB), "Auto mode uses unique random salt/IV");
            check(CloudSaveCrypto.inspectMode(encA) == CloudSaveCrypto.MODE_AUTO, "Auto mode header detected");
            check(Arrays.equals(sampleBmp, CloudSaveCrypto.decrypt(encA, null)), "Auto mode round-trip exact");
            byte[] tampered = Arrays.copyOf(encA, encA.length);
            tampered[tampered.length - 1] ^= 0x01;
            boolean tamperRejected = false;
            try { CloudSaveCrypto.decrypt(tampered, null); } catch (IOException expected) { tamperRejected = true; }
            check(tamperRejected, "Tampered ciphertext rejected by GCM tag");

            // 2. Crypto Mode Passphrase: round-trip + empty/wrong passphrase errors
            char[] pass = "SakuraSecret!2026".toCharArray();
            byte[] encPass = CloudSaveCrypto.encrypt(sampleBmp, CloudSaveCrypto.MODE_PASSPHRASE, pass);
            check(CloudSaveCrypto.inspectMode(encPass) == CloudSaveCrypto.MODE_PASSPHRASE, "Passphrase mode header detected");
            check(Arrays.equals(sampleBmp, CloudSaveCrypto.decrypt(encPass, pass)), "Passphrase mode round-trip exact");
            boolean emptyRejected = false;
            try { CloudSaveCrypto.decrypt(encPass, null); }
            catch (CloudSaveCrypto.PassphraseRequiredException expected) { emptyRejected = true; }
            check(emptyRejected, "Missing passphrase raises PassphraseRequiredException");
            boolean wrongRejected = false;
            try { CloudSaveCrypto.decrypt(encPass, "wrong-pass".toCharArray()); }
            catch (CloudSaveCrypto.WrongPassphraseException expected) { wrongRejected = true; }
            check(wrongRejected, "Wrong passphrase raises WrongPassphraseException");

            // 3. Packager: includes *.preview.bmp, hides raw BMP marker inside ciphertext, restores & merges read-lines
            File srcDir = new File(tmp, "src");
            File dstDir = new File(tmp, "dst");
            File backupDir = new File(tmp, "backups");
            srcDir.mkdirs(); dstDir.mkdirs();
            GameProfile dc3 = GameProfileRegistry.getProfileById("dc3wy");
            writeBytes(new File(srcDir, "DC3WY01.dat"), "SAVE_SLOT_1_PAYLOAD".getBytes(StandardCharsets.UTF_8));
            writeBytes(new File(srcDir, "DC3WY01.dat.arisa"), "ARISA_COMPANION_1".getBytes(StandardCharsets.UTF_8));
            writeBytes(new File(srcDir, "DC3WY01.preview.bmp"), sampleBmp);
            writeBytes(new File(srcDir, "system.dat"), "SYS_DATA".getBytes(StandardCharsets.UTF_8));
            writeBytes(new File(srcDir, "read-lines.txt"), "sceneA:1\nsceneA:2\n".getBytes(StandardCharsets.UTF_8));

            CloudSavePackager.PackedArchive packed = CloudSavePackager.packEncrypted(
                    srcDir, "dc3wy", dc3, "id", CloudSaveCrypto.MODE_AUTO, null);
            check(packed.snapshot.files.size() == 5, "All 5 files including preview.bmp packed");
            check(packed.snapshot.files.containsKey("DC3WY01.preview.bmp"), "preview.bmp present in manifest");
            check(!containsSubarray(packed.encryptedBytes, "DC3WY01.preview.bmp".getBytes(StandardCharsets.UTF_8)),
                    "Filenames not leaked in plaintext inside encrypted blob");

            // Simulate pre-existing local save & read-lines on Phone B before restore
            writeBytes(new File(dstDir, "DC3WY01.dat"), "OLD_LOCAL_SLOT".getBytes(StandardCharsets.UTF_8));
            writeBytes(new File(dstDir, "read-lines.txt"), "sceneA:2\nsceneB:9\n".getBytes(StandardCharsets.UTF_8));

            CloudSavePackager.UnpackedArchive unpacked = CloudSavePackager.unpackEncrypted(packed.encryptedBytes, null);
            CloudSavePackager.validateTarget(unpacked.snapshot, "dc3wy", dc3, "id");
            CloudSavePackager.validateTarget(unpacked.snapshot, "dc3wy", dc3, "jp", true);
            boolean strictLangRejected = false;
            try { CloudSavePackager.validateTarget(unpacked.snapshot, "dc3wy", dc3, "jp", false); }
            catch (IOException expected) { strictLangRejected = true; }
            check(strictLangRejected, "Strict language check rejects id->jp when allowDifferentLanguage=false");
            boolean mismatchRejected = false;
            try { CloudSavePackager.validateTarget(unpacked.snapshot, "dc3dd", dc3, "id"); }
            catch (IOException expected) { mismatchRejected = true; }
            check(mismatchRejected, "Wrong titleId rejected on restore");
            // Dal Segno All Age vs Uncensored strictly rejected even when allowDifferentLanguage=true
            GameProfile dsUncensored = GameProfileRegistry.getProfileById("dal_segno");
            GameProfile dsAllAgeCheck = GameProfileRegistry.getProfileById("dalsegno_all_age");
            CloudSavePackager.Snapshot dsAllAgeSnap = new CloudSavePackager.Snapshot(
                    "dalsegno_all_age", "dalsegno_all_age", "id", 1L, "h", java.util.Collections.emptyMap());
            boolean dsCrossEditionRejected = false;
            try { CloudSavePackager.validateTarget(dsAllAgeSnap, "dal_segno", dsUncensored, "en", true); }
            catch (IOException expected) { dsCrossEditionRejected = true; }
            check(dsCrossEditionRejected, "Dal Segno All Age backup rejected for Uncensored even cross-language");
            CloudSavePackager.validateTarget(dsAllAgeSnap, "dalsegno_all_age", dsAllAgeCheck, "en", true);

            File backup = CloudSavePackager.backupLocalBeforeRestore(dstDir, backupDir, "dc3wy_id", dc3);
            check(backup != null && backup.isFile() && backup.length() > 0, "Pre-restore safety backup created");

            int restored = CloudSavePackager.applyUnpacked(unpacked, dstDir, dc3, true);
            check(restored == 5, "All 5 files restored");
            check(Arrays.equals(sampleBmp, readBytes(new File(dstDir, "DC3WY01.preview.bmp"))),
                    "Restored preview.bmp is bit-exact");
            String mergedLines = new String(readBytes(new File(dstDir, "read-lines.txt")), StandardCharsets.UTF_8);
            check(mergedLines.contains("sceneA:1") && mergedLines.contains("sceneA:2") && mergedLines.contains("sceneB:9"),
                    "read-lines.txt union merged cleanly");

            // 4. Clean local save deletion: Dal Segno All Age vs Uncensored isolation + AdvData safety guard
            File dsDir = new File(tmp, "ds_savedata");
            dsDir.mkdirs();
            writeBytes(new File(dsDir, "DST01.dat"), "ALL_AGE_SAVE".getBytes(StandardCharsets.UTF_8));
            writeBytes(new File(dsDir, "DST01.preview.bmp"), sampleBmp);
            writeBytes(new File(dsDir, "DSAO01.dat"), "UNCENSORED_SAVE".getBytes(StandardCharsets.UTF_8));
            writeBytes(new File(dsDir, ".arisa32-pause-jp.dc4save"), "PAUSE".getBytes(StandardCharsets.UTF_8));
            GameProfile dsAllAge = GameProfileRegistry.getProfileById("dalsegno_all_age");
            int removedDs = CloudSavePackager.deleteLocalSaveFiles(dsDir, dsAllAge);
            check(removedDs == 3, "Dal Segno All Age delete removes DST* + pause only (got " + removedDs + ")");
            check(!new File(dsDir, "DST01.dat").exists(), "DST01.dat deleted");
            check(new File(dsDir, "DSAO01.dat").exists(), "DSAO01.dat untouched when cleaning All Age");

            // Refuses to touch AdvData / MES directory
            File advDir = new File(tmp, "AdvData");
            new File(advDir, "MES").mkdirs();
            writeBytes(new File(advDir, "NAMES.DAT"), "ASSETS".getBytes(StandardCharsets.UTF_8));
            int removedAdv = CloudSavePackager.deleteLocalSaveFiles(advDir, dc3);
            check(removedAdv == 0 && new File(advDir, "NAMES.DAT").exists(), "AdvData safety guard protects game files");
        } finally {
            SaveArchive.removeTree(tmp);
        }
        System.out.println("CloudSaveChecks failures=" + failures);
        if (failures > 0) System.exit(1);
    }
}
