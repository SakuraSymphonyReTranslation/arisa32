package org.dc4engine;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.*;
import java.util.zip.*;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import static org.junit.Assert.*;

public final class CloudSavePackagerTest {
    @Rule public final TemporaryFolder files = new TemporaryFolder();

    @Test public void manifestWithoutOriginRemainsReadable() throws Exception {
        GameProfile profile = GameProfileRegistry.getProfileById("dcas");
        File source = files.newFolder();
        Files.write(profile.saveTarget(source, 0).toPath(), new byte[]{7});
        byte[] packed = CloudSavePackager.packEncrypted(source, "dcas", profile, "jp",
                CloudSaveCrypto.MODE_AUTO, null, CloudSaveTarget.REMOTE_PLAY).encryptedBytes;
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipInputStream in = new ZipInputStream(new ByteArrayInputStream(CloudSaveCrypto.decrypt(packed, null)));
             ZipOutputStream out = new ZipOutputStream(bytes)) {
            ZipEntry entry;
            while ((entry = in.getNextEntry()) != null) {
                out.putNextEntry(new ZipEntry(entry.getName()));
                if (entry.getName().equals("cloud-manifest.properties")) {
                    Properties manifest = new Properties();
                    manifest.load(in);
                    manifest.remove("origin");
                    manifest.store(out, null);
                } else {
                    out.write(in.readAllBytes());
                }
                out.closeEntry();
            }
        }
        CloudSavePackager.UnpackedArchive legacy = CloudSavePackager.unpackEncrypted(
                CloudSaveCrypto.encrypt(bytes.toByteArray(), CloudSaveCrypto.MODE_AUTO, null), null);
        assertEquals(CloudSaveTarget.UNKNOWN, legacy.snapshot.origin);
        File destination = files.newFolder();
        assertEquals(1, CloudSavePackager.applyUnpacked(legacy, destination, profile, false));
        assertArrayEquals(new byte[]{7}, Files.readAllBytes(profile.saveTarget(destination, 0).toPath()));
    }

    @Test public void summerVacationSystem01IsIncludedWithoutRenaming() throws Exception {
        GameProfile profile = GameProfileRegistry.getProfileById("dcsv");
        File source = files.newFolder(), destination = files.newFolder();
        byte[] system = new byte[0x714];
        system[0x70] = 1;
        Files.write(new File(source, "system01.dat").toPath(), system);
        CloudSavePackager.PackedArchive packed = CloudSavePackager.packEncrypted(source, "dcsv", profile, "jp",
                CloudSaveCrypto.MODE_AUTO, null, CloudSaveTarget.REMOTE_PLAY);
        CloudSavePackager.UnpackedArchive archive = CloudSavePackager.unpackEncrypted(packed.encryptedBytes, null);
        assertEquals(1, CloudSavePackager.applyUnpacked(archive, destination, profile, false));
        assertArrayEquals(system, Files.readAllBytes(new File(destination, "system01.dat").toPath()));
        assertFalse(new File(destination, "system.dat").exists());
    }

    @Test public void blockedDestinationPreservesEveryOriginalFile() throws Exception {
        GameProfile profile = GameProfileRegistry.getProfileById("dcas");
        File source = files.newFolder(), destination = files.newFolder();
        String first = profile.saveTarget(source, 0).getName(), second = profile.saveTarget(source, 1).getName();
        Files.write(new File(source, first).toPath(), new byte[]{1});
        Files.write(new File(source, second).toPath(), new byte[]{2});
        Files.write(new File(destination, first).toPath(), new byte[]{9});
        assertTrue(new File(destination, second).mkdir());
        CloudSavePackager.UnpackedArchive archive = CloudSavePackager.unpackEncrypted(
                CloudSavePackager.packEncrypted(source, "dcas", profile, "jp", CloudSaveCrypto.MODE_AUTO, null).encryptedBytes, null);
        assertThrows(IOException.class, () -> CloudSavePackager.applyUnpacked(archive, destination, profile, false));
        assertArrayEquals(new byte[]{9}, Files.readAllBytes(new File(destination, first).toPath()));
        assertTrue(new File(destination, second).isDirectory());
        assertEquals(2, Objects.requireNonNull(destination.list()).length);
    }

    @Test public void slotRestoreRemovesStaleCompanionsAndMergesReadHistory() throws Exception {
        GameProfile profile = GameProfileRegistry.getProfileById("dcas");
        File source = files.newFolder(), destination = files.newFolder();
        String name = profile.saveTarget(source, 0).getName();
        Files.write(new File(source, name).toPath(), new byte[]{1});
        Files.write(new File(source, "read-lines.txt").toPath(), "scene-a\nscene-b\n".getBytes(StandardCharsets.UTF_8));
        Files.write(new File(destination, name).toPath(), new byte[]{9});
        Files.write(new File(destination, name + ".arisa").toPath(), new byte[]{9});
        Files.write(new File(destination, name + ".preview.bmp").toPath(), new byte[]{9});
        Files.write(new File(destination, "read-lines.txt").toPath(), "scene-b\nscene-c\n".getBytes(StandardCharsets.UTF_8));
        CloudSavePackager.UnpackedArchive archive = CloudSavePackager.unpackEncrypted(
                CloudSavePackager.packEncrypted(source, "dcas", profile, "jp", CloudSaveCrypto.MODE_AUTO, null).encryptedBytes, null);
        assertEquals(2, CloudSavePackager.applyUnpacked(archive, destination, profile, true));
        assertFalse(new File(destination, name + ".arisa").exists());
        assertFalse(new File(destination, name + ".preview.bmp").exists());
        String read = new String(Files.readAllBytes(new File(destination, "read-lines.txt").toPath()), StandardCharsets.UTF_8);
        assertEquals(new HashSet<>(Arrays.asList("scene-a", "scene-b", "scene-c")), new HashSet<>(Arrays.asList(read.trim().split("\n"))));
    }
}
