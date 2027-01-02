package org.dc4engine;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

public final class DiagTrailLogTest {
    @Test public void productionPackageKeepsShareableDownloadsLog() {
        assertTrue(DiagTrailLog.usesSharedDownloads("org.dc4engine"));
    }

    @Test public void isolatedPackagesNeverUseSharedDownloads() {
        for (String packageName : new String[]{"org.dc4engine.updateqa", "org.dc4engine.test",
                "org.dc4engine.qa", "org.example", "", null}) {
            assertFalse(String.valueOf(packageName), DiagTrailLog.usesSharedDownloads(packageName));
        }
    }
}
