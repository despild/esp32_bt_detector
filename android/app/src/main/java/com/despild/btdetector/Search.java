package com.despild.btdetector;

import android.annotation.SuppressLint;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothClass;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanRecord;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;

import java.util.List;

/** Single-use search on the main thread. The activity checks permissions before start. */
@SuppressLint("MissingPermission")
final class Search {
    interface Listener {
        void progress(Detector current, boolean classic, int percent);
        void end(Detector complete, String failure);
    }

    static final int QUICK_MS = 6000, BLE_MS = 12000, DISCOVERY_LIMIT_MS = 18000;
    private final Handler timer = new Handler(Looper.getMainLooper());
    private final Context context;
    private final BluetoothAdapter adapter;
    private final Listener listener;
    private final Detector current;
    private final int bleDuration;
    private BluetoothLeScanner scanner;
    private ScanCallback callback;
    private boolean closed, registered, discovering, classicStarted;
    private long started;
    private long bleStartNanos;

    Search(Context context, BluetoothAdapter adapter, boolean includeClassic, Listener listener) {
        this.context = context;
        this.adapter = adapter;
        this.current = new Detector(includeClassic);
        this.bleDuration = includeClassic ? BLE_MS : QUICK_MS;
        this.listener = listener;
    }

    void start() {
        try {
            IntentFilter filter = new IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED);
            filter.addAction(BluetoothDevice.ACTION_FOUND);
            filter.addAction(BluetoothAdapter.ACTION_DISCOVERY_STARTED);
            filter.addAction(BluetoothAdapter.ACTION_DISCOVERY_FINISHED);
            // Bluetooth broadcasts are protected by Android and sent by the Bluetooth system app.
            if (Build.VERSION.SDK_INT >= 33)
                context.registerReceiver(receiver, filter, Context.RECEIVER_EXPORTED);
            else context.registerReceiver(receiver, filter);
            registered = true;
            scanner = adapter.getBluetoothLeScanner();
            if (scanner == null) {
                finish("BLE를 사용할 수 없습니다. 블루투스 설정을 확인해 주세요.");
                return;
            }
            startBle(adapter.isLeExtendedAdvertisingSupported());
        } catch (SecurityException | IllegalStateException e) {
            finish("블루투스 권한과 설정을 확인한 뒤 다시 검색해 주세요.");
        }
    }

    private void startBle(boolean extended) {
        started = SystemClock.elapsedRealtime();
        bleStartNanos = SystemClock.elapsedRealtimeNanos();
        callback = new ScanCallback() {
            @Override public void onScanResult(int type, ScanResult result) {
                if (closed || callback != this || result == null || result.getDevice() == null) return;
                if (result.getTimestampNanos() > 0 && result.getTimestampNanos() < bleStartNanos) return;
                try {
                    ScanRecord record = result.getScanRecord();
                    current.recordBle(result.getDevice().getAddress(), result.getRssi(),
                            record == null ? null : record.getBytes(), !result.isLegacy());
                } catch (SecurityException e) {
                    finish("주변 기기 권한을 확인해 주세요.");
                }
            }

            @Override public void onBatchScanResults(List<ScanResult> results) {
                for (ScanResult r : results) onScanResult(0, r);
            }

            @Override public void onScanFailed(int code) {
                if (closed || callback != this) return;
                if (extended && code == SCAN_FAILED_FEATURE_UNSUPPORTED) {
                    retryLegacy();
                } else {
                    finish("BLE 검색을 시작하지 못했습니다 (" + code + "). 30초 후 다시 시도해 주세요.");
                }
            }
        };
        try {
            ScanSettings.Builder settings = new ScanSettings.Builder()
                    .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY);
            if (extended) settings.setLegacy(false).setPhy(ScanSettings.PHY_LE_ALL_SUPPORTED);
            scanner.startScan(null, settings.build(), callback);
            timer.post(tick);
            timer.postDelayed(this::afterBle, bleDuration);
        } catch (IllegalArgumentException | UnsupportedOperationException e) {
            if (extended) retryLegacy();
            else finish("이 휴대폰에서 BLE 검색을 시작할 수 없습니다.");
        } catch (SecurityException | IllegalStateException e) {
            finish("블루투스 권한과 설정을 확인해 주세요.");
        }
    }

    private void retryLegacy() {
        timer.removeCallbacksAndMessages(null);
        stopBle();
        startBle(false);
    }

    private final Runnable tick = new Runnable() {
        @Override public void run() {
            if (closed) return;
            long elapsed = SystemClock.elapsedRealtime() - started;
            int total = bleDuration + (current.includeClassic ? DISCOVERY_LIMIT_MS : 0);
            int percent = (int) Math.min(99, 100 * elapsed / total);
            listener.progress(current, discovering, percent);
            timer.postDelayed(this, 250);
        }
    };

    private void afterBle() {
        if (closed) return;
        stopBle();
        if (!current.includeClassic) {
            finish(null);
            return;
        }
        try {
            // Never interrupt another app's discovery session.
            if (adapter.isDiscovering() || !adapter.startDiscovery()) {
                partial("시스템 검색을 시작하지 못해 BLE 결과만 표시합니다.");
                return;
            }
            discovering = true;
            timer.postDelayed(() -> {
                if (closed) return;
                partial("시스템 검색 종료를 확인하지 못해 수신한 결과만 표시합니다.");
            }, DISCOVERY_LIMIT_MS);
        } catch (SecurityException | IllegalStateException e) {
            partial("시스템 검색을 실행할 수 없어 BLE 결과만 표시합니다.");
        }
    }

    private final BroadcastReceiver receiver = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent intent) {
            if (closed) return;
            String action = intent.getAction();
            if (BluetoothAdapter.ACTION_STATE_CHANGED.equals(action)) {
                int state = intent.getIntExtra(BluetoothAdapter.EXTRA_STATE, BluetoothAdapter.ERROR);
                if (state == BluetoothAdapter.STATE_TURNING_OFF || state == BluetoothAdapter.STATE_OFF)
                    finish("블루투스가 꺼져 검색을 중단했습니다.");
                return;
            }
            if (!discovering) return;
            if (BluetoothAdapter.ACTION_DISCOVERY_STARTED.equals(action)) {
                classicStarted = true;
            } else if (BluetoothAdapter.ACTION_DISCOVERY_FINISHED.equals(action) && classicStarted) {
                discovering = false;
                finish(null);
            } else if (BluetoothDevice.ACTION_FOUND.equals(action)) {
                classicStarted = true;
                try {
                    recordFound(intent);
                } catch (SecurityException e) {
                    finish("주변 기기 권한을 확인해 주세요.");
                }
            }
        }
    };

    @SuppressWarnings("deprecation")
    private void recordFound(Intent intent) {
        BluetoothDevice device = intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE);
        if (device == null) return;
        // Android 36.1+ identifies the transport of this specific inquiry result.
        // Earlier releases may also return BLE-only devices during classic discovery.
        int transport = intent.getIntExtra("android.bluetooth.device.extra.DISCOVERY_RESULT_TYPE",
                BluetoothDevice.DEVICE_TYPE_UNKNOWN);
        int appearance = intent.getIntExtra("android.bluetooth.device.extra.LE_APPEARANCE", 0);
        BluetoothClass cls = intent.getParcelableExtra(BluetoothDevice.EXTRA_CLASS);
        int cod = cls == null ? 0 : cls.getDeviceClass();
        boolean le = transport == BluetoothDevice.DEVICE_TYPE_LE || transport == BluetoothDevice.DEVICE_TYPE_DUAL;
        boolean classic = transport == BluetoothDevice.DEVICE_TYPE_CLASSIC || transport == BluetoothDevice.DEVICE_TYPE_DUAL;
        if (transport == BluetoothDevice.DEVICE_TYPE_UNKNOWN) {
            // Old releases don't identify the response transport. Keep the observation
            // without consulting the bond list, device cache or connection state.
            le = appearance > 0 && appearance <= 0xffff;
            classic = !le && cod != 0 && cod != BluetoothClass.Device.Major.UNCATEGORIZED;
        }
        current.recordDiscovery(device.getAddress(), intent.getShortExtra(BluetoothDevice.EXTRA_RSSI,
                (short) Detector.NO_RSSI), cod, intent.getStringExtra(BluetoothDevice.EXTRA_NAME),
                le, classic, appearance);
    }

    private void partial(String reason) {
        current.partialReason = reason;
        finish(null);
    }

    private void stopBle() {
        if (callback == null) return;
        ScanCallback active = callback;
        callback = null;
        try {
            scanner.stopScan(active);
        } catch (SecurityException | IllegalStateException ignored) {
            // The user can disable Bluetooth or revoke access during a search.
        }
    }

    void close() {
        if (closed) return;
        closed = true;
        timer.removeCallbacksAndMessages(null);
        stopBle();
        if (discovering) {
            try { adapter.cancelDiscovery(); }
            catch (SecurityException | IllegalStateException ignored) { }
        }
        if (registered) context.unregisterReceiver(receiver);
    }

    private void finish(String failure) {
        if (closed) return;
        close();
        listener.end(failure == null ? current : null, failure);
    }
}
