package com.despild.btdetector;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.AlertDialog;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothManager;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.location.LocationManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.view.WindowManager;

@SuppressLint("MissingPermission")
public final class MainActivity extends Activity implements Search.Listener {
    private static final int PERMISSION = 1, ENABLE = 2, SETTINGS = 3;
    private static final String[] REQUIRED = Build.VERSION.SDK_INT >= 31
            ? new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT}
            : new String[]{Manifest.permission.ACCESS_FINE_LOCATION};

    static final class Session {
        boolean classic = true;
        boolean denied;
        Detector last, lastComplete;
        Detector.Type filter;
        boolean audioOnly;
        String notice = "";
    }

    private Session session;
    private BluetoothAdapter adapter;
    private DetectorView screen;
    private Search running;
    private boolean pendingStart;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        session = (Session) getLastNonConfigurationInstance();
        if (session == null) {
            session = new Session();
            pendingStart = saved == null && permitted();
        }
        BluetoothManager bt = getSystemService(BluetoothManager.class);
        adapter = bt == null ? null : bt.getAdapter();
        screen = new DetectorView(this, this::performAction, this::selectMode);
        setContentView(screen.root);
    }

    @Override public Object onRetainNonConfigurationInstance() { return session; }

    @Override protected void onResume() {
        super.onResume();
        if (running != null) return;
        boolean auto = pendingStart;
        pendingStart = false;
        if (auto && ready()) begin();
        else showIdle();
    }

    @Override protected void onStop() {
        if (running != null) stop("화면을 벗어나 검색을 중단했습니다.");
        super.onStop();
    }

    private boolean permitted() {
        for (String p : REQUIRED)
            if (checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED) return false;
        return true;
    }

    private boolean needsLocation() {
        if (Build.VERSION.SDK_INT >= 31) return false;
        if (Build.VERSION.SDK_INT >= 28) {
            LocationManager manager = getSystemService(LocationManager.class);
            return manager == null || !manager.isLocationEnabled();
        }
        return Settings.Secure.getInt(getContentResolver(), Settings.Secure.LOCATION_MODE, 0) == 0;
    }

    private boolean enabled() {
        try { return adapter != null && adapter.isEnabled(); }
        catch (SecurityException e) { return false; }
    }

    private boolean ready() {
        return permitted() && enabled() && !needsLocation();
    }

    private boolean blocked() {
        if (!session.denied) return false;
        for (String p : REQUIRED)
            if (checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED &&
                    !shouldShowRequestPermissionRationale(p)) return true;
        return false;
    }

    private void showIdle() {
        String action = session.last == null ? "검색 시작" : "다시 검색";
        String hint = session.notice;
        if (adapter == null || !getPackageManager().hasSystemFeature(PackageManager.FEATURE_BLUETOOTH_LE)) {
            hint = "이 기기에서는 블루투스 LE 검색을 사용할 수 없습니다.";
            action = null;
        } else if (!permitted()) {
            hint = Build.VERSION.SDK_INT >= 31
                    ? "블루투스 신호를 받으려면 ‘근처 기기’ 권한을 허용해 주세요."
                    : "이 Android 버전에서는 블루투스 검색에 위치 권한이 필요합니다. 위치는 수집하지 않습니다.";
            action = blocked() ? "앱 권한 설정 열기" : "권한 허용하고 검색";
        } else if (!enabled()) {
            hint = "주변 기기를 검색하려면 블루투스를 켜 주세요.";
            action = "블루투스 켜기";
        } else if (needsLocation()) {
            hint = "이 Android 버전에서는 위치 서비스를 켜야 검색할 수 있습니다.";
            action = "위치 설정 열기";
        }
        screen.idle(session, action, hint);
    }

    private void performAction() {
        if (running != null) {
            stop("검색을 중단했습니다.");
            return;
        }
        try {
            if (!permitted()) {
                if (blocked()) {
                    startActivityForResult(new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                            Uri.parse("package:" + getPackageName())), SETTINGS);
                } else {
                    requestPermissions(REQUIRED, PERMISSION);
                }
            } else if (!enabled()) {
                startActivityForResult(new Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE), ENABLE);
            } else if (needsLocation()) {
                startActivityForResult(new Intent(Settings.ACTION_LOCATION_SOURCE_SETTINGS), SETTINGS);
            } else begin();
        } catch (ActivityNotFoundException | SecurityException e) {
            new AlertDialog.Builder(this).setTitle("설정을 열 수 없습니다")
                    .setMessage("휴대폰 설정에서 앱 권한과 블루투스를 확인해 주세요.")
                    .setPositiveButton("확인", null).show();
        }
    }

    @Override public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(request, permissions, results);
        if (request == PERMISSION) {
            session.denied = !permitted();
            pendingStart = false;
            if (!session.denied && ready()) begin();
            else showIdle();
        }
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        pendingStart = request == SETTINGS || (request == ENABLE && result == RESULT_OK);
    }

    private void selectMode() {
        if (running != null) return;
        new AlertDialog.Builder(this).setTitle("검색 방식")
                .setSingleChoiceItems(new String[]{"BLE + Classic  ·  최대 30초", "BLE만  ·  6초"},
                        session.classic ? 0 : 1, (dialog, item) -> {
                            dialog.dismiss();
                            if (session.classic != (item == 0)) {
                                session.classic = item == 0;
                                session.notice = "새 검색 방식은 다음 검색부터 적용됩니다.";
                                showIdle();
                            }
                        }).setNegativeButton("닫기", null).show();
    }

    private void begin() {
        if (running != null) return;
        if (!ready() || !getPackageManager().hasSystemFeature(PackageManager.FEATURE_BLUETOOTH_LE)) {
            showIdle();
            return;
        }
        session.notice = "";
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        running = new Search(this, adapter, session.classic, this);
        screen.begin(session.classic);
        running.start();
    }

    private void stop(String reason) {
        running.close();
        end(null, reason);
    }

    @Override public void progress(Detector current, boolean classic, int percent) {
        screen.progress(current, classic, percent);
    }

    @Override public void end(Detector complete, String failure) {
        running = null;
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (complete != null) {
            complete.compare(session.lastComplete);
            if (!complete.partial()) session.lastComplete = complete;
            session.last = complete;
            session.filter = null;
            session.audioOnly = false;
            session.notice = "";
        } else {
            session.notice = failure;
        }
        showIdle();
    }
}
