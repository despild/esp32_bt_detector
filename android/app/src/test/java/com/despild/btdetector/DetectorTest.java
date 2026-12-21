package com.despild.btdetector;

import org.junit.Test;
import java.util.Arrays;
import static org.junit.Assert.*;
import static com.despild.btdetector.Detector.Type.*;

public class DetectorTest {
    @Test public void classifyOnlyFromPublicRadioFields() {
        Detector d = new Detector(true);
        d.recordBle("a", -78, new byte[]{3, 25, 0x45, 9}, false);
        d.recordBle("b", -72, new byte[]{3, 25, 0x46, 9}, true);
        d.recordBle("c", -61, new byte[]{5, 3, 0x0f, 0x18, 0x4e, 0x18}, false);
        d.recordBle("d", -62, new byte[]{5, 0x16, 0x50, 0x18, 0, 0}, false);
        d.recordBle("e", -63, new byte[]{3, 2, 0x53, 0x18, 3, 25, (byte)0xc2, 0}, false);
        d.recordBle("f", -40, new byte[]{5, 0x16, 0x0f, 0x18, 0x53, 0x18}, false);
        d.recordBle("g", -20, new byte[]{3, -1, (byte)0x8e, 5}, false);
        d.recordBle("h", -20, new byte[]{4, 3, 0x50, 0x18, 0}, false);
        assertEquals(2, d.sorted(EARBUD).size());
        assertEquals(2, d.sorted(AUDIO).size());
        assertEquals(1, d.sorted(WATCH).size());
        assertEquals(4, d.sorted(null, true).size());
        assertEquals(3, d.sorted(UNKNOWN).size());
        assertEquals(0, d.sorted(GLASSES).size());
    }

    @Test public void discoveryMergesWithoutDroppingEarlierSignals() {
        Detector d = new Detector(true);
        d.recordBle("a", -43, new byte[]{3, 25, (byte)0xc0, 1}, true);
        d.recordDiscovery("A", -81, 0x418, null, true, true, 0);
        d.recordBle("a", -74, new byte[]{3, 25, 0, 0}, false);
        assertEquals(1, d.size());
        Detector.Device item = d.sorted(GLASSES).get(0);
        assertEquals(-43, item.rssi);
        assertEquals(3, item.reports);
        assertEquals("확장 BLE + Classic", item.source());
    }
    @Test public void classificationMatchesFirmware() {
        int[] appearances = {0x1c0,0x941,0xa02,0x942,0x943,0x841,0xa01,0x140,
                0x40,0x80,0xc0,0x3c1,0x3c2,0x3c3,0,0x940,0x540,0x200,0x180,0};
        for (int i = 0; i < appearances.length; i++)
            assertEquals(values()[i], classify(appearances[i], i == CAMERA.ordinal() ? 0x430 : 0));
        for (int i = 0; i <= 0xffff; i++)
            assertEquals(i >= 0x1c0 && i <= 0x1ff, classify(i, 0) == GLASSES);
        for (int i = 0; i <= 0x1fff; i++)
            assertEquals((i & 0x1ffc) == 0x714, classify(0, i) == GLASSES);
        assertEquals(GLASSES, classify(0x941, 0x200714));
        assertEquals(EARBUD, classify(0x941, 0x438));
        assertEquals(MONITOR, classify(0x40, 0x438));
        assertEquals(WATCH, classify(0, 0x704));
        assertEquals(HEADPHONES, classify(0, 0x240418));
        assertEquals(HEADSET, classify(0, 0x240404));
        assertEquals(MOUSE, classify(0, 0x580));
        assertEquals(KEYBOARD, classify(0, 0x540));
    }

    @Test public void extendedAndClassicAreMergedByAddress() {
        byte[] packet = new byte[43];
        packet[0] = 38;
        packet[1] = 9;
        Arrays.fill(packet, 2, 39, (byte) 'A');
        packet[39] = 3;
        packet[40] = 0x19;
        packet[41] = (byte) 0xc0;
        packet[42] = 1;
        Detector d = new Detector(true);
        d.recordBle("aa", -83, packet, true);
        d.recordClassic("AA", -51, 0x404, "B");
        d.recordBle("aa", -95, null, false);
        Detector.Device item = d.sorted(GLASSES).get(0);
        assertEquals(1, d.size());
        assertEquals(3, item.reports);
        assertTrue(item.classic && item.ble && item.extended);
        assertTrue(item.name.startsWith("A"));
        assertEquals(-51, item.rssi);
        assertEquals(4, item.bars());
        assertEquals(1, d.counts()[GLASSES.ordinal()]);
    }

    @Test public void malformedAndShortenedReports() {
        Detector d = new Detector(false);
        d.recordBle("a", -50, new byte[]{3,-1,-114,5,2,-1,0,3,0x19,-64}, false);
        assertEquals("Meta 058E", d.sorted(UNKNOWN).get(0).title());
        d.recordBle("a", -50, new byte[]{2,8,'A',4,9,-22,-80,-128,2,8,'B'}, false);
        assertEquals("가", d.sorted(UNKNOWN).get(0).title());
        d.recordBle("a", -50, new byte[]{-1,9,1}, false);
        assertEquals(0, d.sorted(null).get(0).appearance);
    }

    @Test public void peakStrengthTiesAndUnknownSignal() {
        Detector d = new Detector(true);
        d.recordClassic("C", Detector.NO_RSSI, 0, null);
        d.recordBle("B", -70, null, false);
        d.recordBle("A", -70, null, false);
        assertEquals("A", d.sorted(null).get(0).address);
        assertEquals(0, d.sorted(null).get(2).bars());
        Detector.Device item = d.sorted(null).get(0);
        for (int i = -110; i < 0; i++) {
            item.rssi = i;
            assertEquals(i < -85 ? 1 : i < -70 ? 2 : i < -55 ? 3 : 4, item.bars());
        }
    }

    @Test public void compareCompletedSameModeOnly() {
        Detector a = new Detector(false), b = new Detector(false), c = new Detector(false);
        a.recordBle("A", -55, null, false);
        a.recordBle("B", -44, null, false);
        b.recordBle("B", -65, null, false);
        b.recordBle("C", -35, null, false);
        a.compare(null);
        b.compare(a);
        c.compare(b);
        assertFalse(a.compared);
        assertTrue(b.compared && b.added == 1 && b.missing == 1);
        assertTrue(b.sorted(null).get(0).isNew);
        assertEquals(2, c.missing);
        c.compare(new Detector(true));
        assertFalse(c.compared);
    }

    @Test public void overflowSuppressesTwoComparisons() {
        Detector d = new Detector(true), empty = new Detector(true);
        for (int i = 0; i < 256; i++) d.recordBle(String.valueOf(i), -83, null, false);
        assertFalse(d.overflow);
        d.recordBle("overflow", -44, null, false);
        d.recordClassic("1", -22, 0x714, null);
        assertTrue(d.overflow);
        assertEquals(256, d.size());
        assertEquals(-22, d.sorted(GLASSES).get(0).rssi);
        d.compare(empty);
        empty.compare(d);
        assertFalse(d.compared || empty.compared);
    }
}
