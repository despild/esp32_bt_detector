package com.despild.btdetector;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanRecord;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.os.Looper;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.TextView;

import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.Robolectric;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

import java.io.File;
import java.io.FileOutputStream;
import java.time.Duration;

import static org.junit.Assert.*;
import static org.robolectric.Shadows.shadowOf;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = 34, qualifiers = "ko-rKR-w360dp-h800dp-xhdpi")
public class AppTest {
    @Before public void configure() {
        shadowOf(RuntimeEnvironment.getApplication().getPackageManager())
                .setSystemFeature(PackageManager.FEATURE_BLUETOOTH_LE, true);
    }

    @Test public void requestOnlyNearbyPermissions() {
        MainActivity activity = Robolectric.buildActivity(MainActivity.class).setup().get();
        activity.findViewById(R.id.action).performClick();
        assertArrayEquals(new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT},
                shadowOf(activity).getLastRequestedPermission().requestedPermissions);
    }

    @Test @Config(sdk = 30) public void olderAndroidRequestsLocation() {
        MainActivity activity = Robolectric.buildActivity(MainActivity.class).setup().get();
        activity.findViewById(R.id.action).performClick();
        assertArrayEquals(new String[]{Manifest.permission.ACCESS_FINE_LOCATION},
                shadowOf(activity).getLastRequestedPermission().requestedPermissions);
    }

    @Test public void stoppedScanPreservesLastCompleteResults() {
        var controller = Robolectric.buildActivity(MainActivity.class).setup();
        MainActivity a = controller.get();
        Detector previous = new Detector(true);
        previous.recordBle("B", -75, null, false);
        a.end(previous, null);
        shadowOf(a.getApplication()).grantPermissions(Manifest.permission.BLUETOOTH_SCAN,
                Manifest.permission.BLUETOOTH_CONNECT);
        shadowOf(BluetoothAdapter.getDefaultAdapter()).setEnabled(true);
        a.findViewById(R.id.action).performClick();
        assertEquals("검색 중단", a.findViewById(R.id.action).getContentDescription());
        controller.pause().stop();
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(31));
        assertEquals("1", ((TextView) a.findViewById(R.id.total)).getText().toString());
    }

    @Test public void bleSearchReceivesPacketsStopsAndIgnoresLateCallbacks() {
        Context c = RuntimeEnvironment.getApplication();
        shadowOf(RuntimeEnvironment.getApplication()).grantPermissions(
                Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT);
        BluetoothAdapter bt = BluetoothAdapter.getDefaultAdapter();
        shadowOf(bt).setEnabled(true);
        Detector[] result = new Detector[1];
        Search search = new Search(c, bt, false, new Search.Listener() {
            public void progress(Detector current, boolean classic, int percent) {
                assertFalse(classic);
            }
            public void end(Detector complete, String failure) {
                assertNull(failure);
                result[0] = complete;
            }
        });
        search.start();
        var scanner = shadowOf(bt.getBluetoothLeScanner());
        var callback = scanner.getScanCallbacks().iterator().next();
        BluetoothDevice device = bt.getRemoteDevice("02:00:00:00:00:01");
        byte[] raw = {2, 1, 6, 3, 25, (byte) 0xc0, 1};
        ScanRecord packet = org.robolectric.util.ReflectionHelpers.callStaticMethod(
                ScanRecord.class, "parseFromBytes",
                org.robolectric.util.ReflectionHelpers.ClassParameter.from(byte[].class, raw));
        long now = android.os.SystemClock.elapsedRealtimeNanos();
        callback.onScanResult(1, new ScanResult(device, packet, -22, now - 1));
        callback.onScanResult(1, new ScanResult(device, packet, -42, now));
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(5999));
        assertNull(result[0]);
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(1));
        assertTrue(scanner.getScanCallbacks().isEmpty());
        assertFalse(bt.isDiscovering());
        callback.onScanResult(1, new ScanResult(device, packet, -10, 2));
        assertEquals(-42, result[0].sorted(Detector.Type.GLASSES).get(0).rssi);
    }

    @Test public void classicBroadcastUsesOriginalClassAndCompletes() {
        Context c = RuntimeEnvironment.getApplication();
        shadowOf(RuntimeEnvironment.getApplication()).grantPermissions(
                Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT);
        BluetoothAdapter bt = BluetoothAdapter.getDefaultAdapter();
        shadowOf(bt).setEnabled(true);
        Detector[] result = new Detector[1];
        Search search = new Search(c, bt, true, new Search.Listener() {
            public void progress(Detector current, boolean classic, int percent) {}
            public void end(Detector complete, String failure) {
                assertNull(failure);
                result[0] = complete;
            }
        });
        search.start();
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(Search.BLE_MS));
        assertTrue(bt.isDiscovering());
        c.sendBroadcast(new Intent(BluetoothAdapter.ACTION_DISCOVERY_STARTED));
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(11));
        assertNull(result[0]);
        BluetoothDevice device = bt.getRemoteDevice("02:00:00:00:00:AB");
        android.bluetooth.BluetoothClass cls = org.robolectric.util.ReflectionHelpers
                .callConstructor(android.bluetooth.BluetoothClass.class,
                        org.robolectric.util.ReflectionHelpers.ClassParameter.from(int.class, 0x714));
        c.sendBroadcast(new Intent(BluetoothDevice.ACTION_FOUND)
                .putExtra(BluetoothDevice.EXTRA_DEVICE, device)
                .putExtra(BluetoothDevice.EXTRA_CLASS, cls)
                .putExtra(BluetoothDevice.EXTRA_RSSI, (short) -48));
        c.sendBroadcast(new Intent(BluetoothDevice.ACTION_FOUND)
                .putExtra(BluetoothDevice.EXTRA_DEVICE, bt.getRemoteDevice("02:00:00:00:00:AC"))
                .putExtra("android.bluetooth.device.extra.DISCOVERY_RESULT_TYPE", BluetoothDevice.DEVICE_TYPE_LE)
                .putExtra("android.bluetooth.device.extra.LE_APPEARANCE", 0x00c2)
                .putExtra(BluetoothDevice.EXTRA_RSSI, (short) -65));
        c.sendBroadcast(new Intent(BluetoothDevice.ACTION_FOUND)
                .putExtra(BluetoothDevice.EXTRA_DEVICE, bt.getRemoteDevice("02:00:00:00:00:AD"))
                .putExtra("android.bluetooth.device.extra.DISCOVERY_RESULT_TYPE", BluetoothDevice.DEVICE_TYPE_LE)
                .putExtra("android.bluetooth.device.extra.LE_APPEARANCE", 0x0946));
        bt.cancelDiscovery();
        c.sendBroadcast(new Intent(BluetoothAdapter.ACTION_DISCOVERY_FINISHED));
        shadowOf(Looper.getMainLooper()).idle();
        assertFalse(bt.isDiscovering());
        assertFalse(result[0].partial());
        assertEquals(3, result[0].size());
        assertEquals("BLE", result[0].sorted(Detector.Type.WATCH).get(0).source());
        assertEquals(1, result[0].sorted(Detector.Type.EARBUD).size());
        assertEquals(-48, result[0].sorted(Detector.Type.GLASSES).get(0).rssi);
    }

    @Test public void noPacketsMeansNoDevicesEvenWithConnectedAudio() {
        shadowOf(RuntimeEnvironment.getApplication()).grantPermissions(
                Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT);
        BluetoothAdapter bt = BluetoothAdapter.getDefaultAdapter();
        shadowOf(bt).setEnabled(true);
        var buds = bt.getRemoteDevice("52:11:22:33:44:55");
        shadowOf(bt).setBondedDevices(java.util.Collections.singleton(buds));
        var audio = org.robolectric.shadow.api.Shadow.newInstanceOf(android.bluetooth.BluetoothA2dp.class);
        shadowOf(audio).addDevice(buds, android.bluetooth.BluetoothProfile.STATE_CONNECTED);
        shadowOf(bt).setProfileProxy(android.bluetooth.BluetoothProfile.A2DP, audio);
        var controller = Robolectric.buildActivity(MainActivity.class).setup();
        MainActivity a = controller.get();
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(Search.BLE_MS));
        a.sendBroadcast(new Intent(BluetoothAdapter.ACTION_DISCOVERY_STARTED));
        a.sendBroadcast(new Intent(BluetoothAdapter.ACTION_DISCOVERY_FINISHED));
        shadowOf(Looper.getMainLooper()).idle();
        assertEquals("검색 완료", ((TextView) a.findViewById(R.id.status)).getText().toString());
        assertEquals("0", ((TextView) a.findViewById(R.id.total)).getText().toString());
        assertEquals(1, ((ListView) a.findViewById(R.id.list)).getCount());
        controller.pause().stop().destroy();
    }

    @Test public void discoveryTimeoutShowsBleSignalsWithoutReplacingBaseline() {
        shadowOf(RuntimeEnvironment.getApplication()).grantPermissions(
                Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT);
        BluetoothAdapter bt = BluetoothAdapter.getDefaultAdapter();
        shadowOf(bt).setEnabled(true);
        var controller = Robolectric.buildActivity(MainActivity.class).setup();
        MainActivity a = controller.get();
        MainActivity.Session session = (MainActivity.Session) a.onRetainNonConfigurationInstance();
        session.lastComplete = new Detector(true);
        session.lastComplete.recordClassic("A", -33, 0x714, null);
        var callback = shadowOf(bt.getBluetoothLeScanner()).getScanCallbacks().iterator().next();
        callback.onScanResult(1, new ScanResult(bt.getRemoteDevice("52:11:22:33:44:55"), null, -72,
                android.os.SystemClock.elapsedRealtimeNanos()));
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(31));
        assertFalse(bt.isDiscovering());
        assertTrue(session.last.partial());
        assertFalse(session.last.compared);
        assertEquals(-72, session.last.sorted(null).get(0).rssi);
        assertEquals("A", session.lastComplete.sorted(null).get(0).address);
        controller.pause().stop().destroy();
    }

    @Test @Config(sdk = 34, qualifiers = "ko-rKR-w320dp-h640dp-night-xhdpi")
    @GraphicsMode(GraphicsMode.Mode.NATIVE)
    public void compactDarkOverflow() throws Exception {
        Activity a = Robolectric.buildActivity(Activity.class).setup().get();
        a.setTheme(R.style.AppTheme);
        DetectorView ui = new DetectorView(a, () -> {}, () -> {});
        a.setContentView(ui.root);
        MainActivity.Session session = new MainActivity.Session();
        session.last = new Detector(true);
        for (int i = 0; i < 257; i++)
            session.last.recordClassic(String.format(java.util.Locale.ROOT,
                    "02:00:00:00:%02X:%02X", i >> 8, i & 255), -103, 0x714, null);
        ui.idle(session, "다시 검색", "");
        draw(ui.root, "compact", 640, 1184);
        assertEquals("256+", ((TextView) a.findViewById(R.id.total)).getText().toString());
    }

    @Test @GraphicsMode(GraphicsMode.Mode.NATIVE)
    public void filterAndInspectResults() throws Exception {
        Activity a = Robolectric.buildActivity(Activity.class).setup().get();
        a.setTheme(R.style.AppTheme);
        DetectorView ui = new DetectorView(a, () -> {}, () -> {});
        a.setContentView(ui.root);
        MainActivity.Session session = new MainActivity.Session();
        Detector d = session.last = new Detector(true);
        d.recordClassic("02:00:00:00:00:01", -39, 0x714, "테스트");
        d.recordBle("02:00:00:00:00:02", -58, new byte[]{3,25,65,9}, false);
        d.recordBle("02:00:00:00:00:03", -69, null, false);
        d.recordClassic("02:00:00:00:00:04", -82, 0x418, "헤드폰");
        d.recordBle("02:00:00:00:00:05", -79, new byte[]{3, 25, (byte)0xc2, 0}, false);
        d.compare(new Detector(true));
        ui.idle(session, "다시 검색", "");
        draw(ui.root, "results", 720, 1512);
        ListView list = a.findViewById(R.id.list);
        assertEquals(6, list.getCount());
        LinearLayout chips = (LinearLayout) ((android.widget.HorizontalScrollView)
                a.findViewById(R.id.filters)).getChildAt(0);
        chips.getChildAt(3).performClick();
        assertTrue(session.audioOnly);
        assertEquals(3, list.getCount());
        chips.getChildAt(2).performClick();
        assertFalse(session.audioOnly);
        assertEquals(Detector.Type.WATCH, session.filter);
        assertEquals(2, list.getCount());
        chips.getChildAt(1).performClick();
        assertEquals(Detector.Type.GLASSES, session.filter);
        assertEquals(2, list.getCount());
        list.performItemClick(null, 1, 0);
        assertNotNull(org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog());
    }

    private static void draw(View root, String name, int width, int height) throws Exception {
        root.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY));
        root.layout(0, 0, width, height);
        Bitmap bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(bitmap);
        canvas.drawColor(root.getContext().getColor(R.color.surface));
        root.draw(canvas);
        File out = new File("build/screens/" + name + ".png");
        out.getParentFile().mkdirs();
        try (FileOutputStream stream = new FileOutputStream(out)) {
            assertTrue(bitmap.compress(Bitmap.CompressFormat.PNG, 100, stream));
        }
    }
}
