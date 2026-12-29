package org.dc4engine;

import org.junit.Test;
import static org.junit.Assert.*;

public class BridgePingTest {
    @Test public void signalStrengthAndThresholds() {
        assertEquals(0, BridgePing.bars(BridgePing.WAITING));
        assertEquals(0, BridgePing.bars(BridgePing.STALE));
        assertEquals(3, BridgePing.bars(1));
        assertEquals(3, BridgePing.bars(50));
        assertEquals(2, BridgePing.bars(51));
        assertEquals(2, BridgePing.bars(150));
        assertEquals(1, BridgePing.bars(151));
        assertEquals(1, BridgePing.bars(5000));
    }

    @Test public void expireAndRecoverWithoutInventingAPing() {
        BridgePing p = new BridgePing();
        p.setVisible(true, 10000);
        assertEquals(BridgePing.WAITING, p.reading(10000));
        assertEquals(BridgePing.STALE, p.reading(13000));
        p.received(13500, 13500);
        assertEquals(1, p.reading(13500));
        p.received(14000, 14201);
        assertEquals(201, p.reading(17200));
        assertEquals(BridgePing.STALE, p.reading(17201));
        p.received(18000, 18011);
        assertEquals(11, p.reading(18012));
    }

    @Test public void hiddenOrPausedUsesLibraryRateAndRejectsPreviousSamples() {
        BridgePing p = new BridgePing();
        p.received(10000, 10023);
        assertFalse(p.due(17022));
        assertTrue(p.due(17023));
        p.setVisible(true, 18000);
        p.received(18010, 18020);
        assertTrue(p.due(19020));
        p.setVisible(false, 19100);
        assertFalse(p.due(20100));
        assertEquals(BridgePing.WAITING, p.reading(20100));
        p.setVisible(true, 20200);
        p.received(19050, 20300);
        assertEquals(BridgePing.WAITING, p.reading(20300));
        p.received(21000, 21007);
        assertEquals(7, p.reading(21007));
    }
}
