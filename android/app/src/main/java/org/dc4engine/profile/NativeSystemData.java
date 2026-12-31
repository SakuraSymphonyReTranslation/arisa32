package org.dc4engine.profile;

import java.io.DataInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.util.Arrays;
import java.util.Collections;
import java.util.LinkedHashSet;
import java.util.Set;

final class NativeSystemData {
    private static final class Layout {
        final int size, flags, flagsEnd, voices;
        final String filename;
        final Set<String> profiles;

        Layout(int size, String filename, int flags, int flagsEnd, int voices, String... profiles) {
            this.size = size;
            this.filename = filename;
            this.flags = flags;
            this.flagsEnd = flagsEnd;
            this.voices = voices;
            this.profiles = Collections.unmodifiableSet(new LinkedHashSet<>(Arrays.asList(profiles)));
        }

        boolean accepts(byte[] bytes) {
            for (int offset = 0; offset < 0x48; offset += 4) {
                int value = integer(bytes, offset);
                if (value < 0 || value > 1000000) return false;
            }
            for (int offset = flags; offset < flagsEnd; offset++) {
                if ((bytes[offset] & 255) > 1) return false;
            }
            if (voices == 0) return true;
            for (int offset = voices; offset < voices + 51 * 40; offset += 40) {
                int enabled = integer(bytes, offset);
                int volume = integer(bytes, offset + 4);
                if (enabled < 0 || enabled > 1 || volume < 0 || volume > 100) return false;
            }
            return true;
        }
    }

    // Layouts follow the native readers, with DSIF checked against its PC executable.
    private static final Layout[] LAYOUTS = {
            new Layout(0x6D4, "system.dat", 0xD4, 0x6D4, 0, "dcpc"),
            new Layout(0x714, "system01.dat", 0xD4, 0x714, 0, "dcws", "dcsv"),
            new Layout(0x724, "system.dat", 0xD4, 0x724, 0, "dcas"),
            new Layout(0x738, "system.dat", 0xD4, 0x738, 0, "dc2ty"),
            new Layout(0x7F0, "system.dat", 0xD4, 0x7F0, 0, "dc2fl"),
            new Layout(0x928, "system.dat", 0xD8, 0x928, 0, "dc2sc"),
            new Layout(0xCF4, "system.dat", 0xD8, 0xCF4, 0, "dc2pc"),
            new Layout(0x3C8C, "system.dat", 0, 0, 0, "dc3pp"),
            new Layout(0x3D64, "system.dat", 0, 0, 0, "dc2dm"),
            new Layout(0x4D18, "system.dat", 0x160, 0xA2A, 0x4520,
                    DalSegnoProfile.ID, DalSegnoProfile.STEAM_ADULT_ID, DalSegnoProfile.ALL_AGE_ID),
            new Layout(0x4D20, "system.dat", 0x168, 0xA32, 0x4528, "dc3wy"),
            new Layout(0x5364, "system.dat", 0, 0, 0x4B6C, "dsif"),
            new Layout(0x536C, "system.dat", 0x174, 0xA3E, 0x4B74, "dc3dd"),
            new Layout(0x5378, "system.dat", 0x180, 0xA4A, 0x4B80, "dc4", "dc4ph")
    };

    static Set<String> compatibleProfiles(File file) throws IOException {
        if (!file.isFile()) return Collections.emptySet();
        long size = file.length();
        for (Layout layout : LAYOUTS) {
            if (size != layout.size || !file.getName().equalsIgnoreCase(layout.filename)) continue;
            byte[] bytes = new byte[layout.size];
            try (DataInputStream input = new DataInputStream(new FileInputStream(file))) {
                input.readFully(bytes);
                if (input.read() != -1) return Collections.emptySet();
            }
            return layout.accepts(bytes) ? layout.profiles : Collections.emptySet();
        }
        return Collections.emptySet();
    }

    private static int integer(byte[] bytes, int offset) {
        return (bytes[offset] & 255) | ((bytes[offset + 1] & 255) << 8)
                | ((bytes[offset + 2] & 255) << 16) | ((bytes[offset + 3] & 255) << 24);
    }

    private NativeSystemData() {}
}
