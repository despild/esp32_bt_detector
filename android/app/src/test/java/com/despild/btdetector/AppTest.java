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
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(14));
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
        callback.onScanResult(1, new ScanResult(device, packet, -42, 1));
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
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofSeconds(6));
        assertTrue(bt.isDiscovering());
        BluetoothDevice device = bt.getRemoteDevice("02:00:00:00:00:AB");
        android.bluetooth.BluetoothClass cls = org.robolectric.util.ReflectionHelpers
                .callConstructor(android.bluetooth.BluetoothClass.class,
                        org.robolectric.util.ReflectionHelpers.ClassParameter.from(int.class, 0x714));
        c.sendBroadcast(new Intent(BluetoothDevice.ACTION_FOUND)
                .putExtra(BluetoothDevice.EXTRA_DEVICE, device)
                .putExtra(BluetoothDevice.EXTRA_CLASS, cls)
                .putExtra(BluetoothDevice.EXTRA_RSSI, (short) -48));
        shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(6400));
        assertFalse(bt.isDiscovering());
        assertEquals(-48, result[0].sorted(Detector.Type.GLASSES).get(0).rssi);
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
        d.compare(new Detector(true));
        ui.idle(session, "다시 검색", "");
        draw(ui.root, "results", 720, 1512);
        ListView list = a.findViewById(R.id.list);
        assertEquals(5, list.getCount());
        LinearLayout chips = (LinearLayout) ((android.widget.HorizontalScrollView)
                a.findViewById(R.id.filters)).getChildAt(0);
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
