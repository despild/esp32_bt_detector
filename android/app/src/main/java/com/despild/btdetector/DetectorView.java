package com.despild.btdetector;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.os.Build;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.content.res.Configuration;
import android.widget.BaseAdapter;
import android.widget.HorizontalScrollView;
import android.widget.ImageButton;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.util.Collections;
import java.util.List;
import java.util.Locale;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;
import static com.despild.btdetector.Detector.Type;

/** One scrollable results surface with a persistent, thumb-accessible primary action. */
final class DetectorView {
    private static final Object ALL_AUDIO = new Object();
    private static final int PANEL = 0xff112f4c, WHITE = 0xffffffff;
    private static final int MINT = 0xff77efdc, SOFT = 0xffc5d9ec;
    final LinearLayout root;
    private final Activity activity;
    private final int ink, subtle, primary, onPrimary, line, tint;
    private final ListView list;
    private final TextView mode, action, status, total, glasses, comparison, message, empty, heading;
    private final LinearLayout filters;
    private final HorizontalScrollView rail;
    private final ProgressBar progress;
    private final Rows rows = new Rows();
    private List<Detector.Device> devices = Collections.emptyList();

    DetectorView(Activity activity, Runnable onAction, Runnable onMode) {
        this.activity = activity;
        ink = activity.getColor(R.color.ink);
        subtle = activity.getColor(R.color.subtle);
        primary = activity.getColor(R.color.primary);
        onPrimary = activity.getColor(R.color.on_primary);
        line = activity.getColor(R.color.line);
        tint = activity.getColor(R.color.tint);
        root = column();
        if (Build.VERSION.SDK_INT >= 30) {
            activity.getWindow().setDecorFitsSystemWindows(false);
            activity.getWindow().setStatusBarColor(0);
            activity.getWindow().setNavigationBarColor(0);
            root.setOnApplyWindowInsetsListener((v, insets) -> {
                android.graphics.Insets p = insets.getInsets(WindowInsets.Type.systemBars()
                        | WindowInsets.Type.displayCutout());
                int extra = Math.max(0, (v.getWidth() - p.left - p.right - dp(660)) / 2);
                v.setPadding(p.left + extra, p.top, p.right + extra, p.bottom);
                WindowInsetsController controller = v.getWindowInsetsController();
                int ui = activity.getResources().getConfiguration().uiMode;
                if (controller != null && (ui & Configuration.UI_MODE_NIGHT_MASK) != Configuration.UI_MODE_NIGHT_YES) {
                    controller.setSystemBarsAppearance(WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS,
                            WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS);
                }
                return insets;
            });
        }

        LinearLayout bar = row();
        pad(bar, 20, 6, 8, 6);
        TextView title = label("블루투스 탐지기", 21, ink, true);
        bar.addView(title, flex());
        ImageButton info = new ImageButton(activity);
        info.setId(R.id.info);
        info.setImageResource(R.drawable.ic_info);
        info.setBackground(button(0, 24));
        info.setContentDescription("판별 기준과 개인정보 안내");
        info.setOnClickListener(v -> explain());
        bar.addView(info, dp(48), dp(48));
        root.addView(bar);

        list = new ListView(activity);
        list.setId(R.id.list);
        list.setDivider(null);
        list.setVerticalScrollBarEnabled(true);
        list.setHeaderDividersEnabled(false);
        root.addView(list, new LinearLayout.LayoutParams(MATCH_PARENT, 0, 1));
        LinearLayout header = column();
        pad(header, 16, 4, 16, 0);
        list.addHeaderView(header, null, false);

        LinearLayout panel = column();
        panel.setBackground(shape(PANEL, 16));
        pad(panel, 18, 8, 18, 18);
        header.addView(panel);
        LinearLayout top = row();
        status = label("", 14, MINT, true);
        status.setId(R.id.status);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        top.addView(status, flex());
        mode = label("", 13, WHITE, true);
        mode.setId(R.id.mode);
        mode.setBackground(button(0, 12));
        mode.setGravity(Gravity.CENTER);
        mode.setMinHeight(dp(48));
        mode.setOnClickListener(v -> onMode.run());
        top.addView(mode);
        panel.addView(top);

        LinearLayout values = row();
        total = count(values, "수신 주소", R.id.total, WHITE);
        ImageView marker = new ImageView(activity);
        marker.setImageResource(R.drawable.ic_glasses);
        marker.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        values.addView(marker, dp(46), dp(46));
        glasses = count(values, "안경류", R.id.glasses, MINT);
        panel.addView(values);
        progress = new ProgressBar(activity, null, android.R.attr.progressBarStyleHorizontal);
        progress.setId(R.id.progress);
        progress.setProgressTintList(ColorStateList.valueOf(MINT));
        progress.setProgressBackgroundTintList(ColorStateList.valueOf(0xff345371));
        progress.setMax(100);
        panel.addView(progress, MATCH_PARENT, dp(20));
        comparison = label("", 14, SOFT, false);
        comparison.setId(R.id.summary);
        comparison.setGravity(Gravity.CENTER);
        panel.addView(comparison);

        message = label("", 15, ink, false);
        message.setId(R.id.message);
        message.setLineSpacing(dp(3), 1);
        message.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        pad(message, 4, 18, 4, 6);
        header.addView(message);

        rail = new HorizontalScrollView(activity);
        rail.setHorizontalScrollBarEnabled(false);
        rail.setId(R.id.filters);
        filters = row();
        pad(filters, 0, 14, 0, 4);
        rail.addView(filters);
        header.addView(rail);

        heading = label("", 13, subtle, true);
        pad(heading, 4, 12, 4, 8);
        header.addView(heading);
        empty = label("", 15, subtle, false);
        empty.setGravity(Gravity.CENTER);
        empty.setId(R.id.empty);
        empty.setLineSpacing(dp(4), 1);
        pad(empty, 8, 30, 8, 30);
        header.addView(empty);
        list.setAdapter(rows);
        list.setOnItemClickListener((p, v, position, id) -> {
            int index = position - list.getHeaderViewsCount();
            if (index >= 0 && index < devices.size()) details(devices.get(index));
        });

        root.addView(rule(), MATCH_PARENT, dp(1));
        action = label("", 17, onPrimary, true);
        action.setId(R.id.action);
        action.setMinHeight(dp(56));
        action.setGravity(Gravity.CENTER);
        action.setOnClickListener(v -> onAction.run());
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT);
        params.setMargins(dp(16), dp(12), dp(16), dp(14));
        root.addView(action, params);
    }

    private TextView count(LinearLayout parent, String caption, int id, int color) {
        LinearLayout group = column();
        group.setGravity(Gravity.CENTER_HORIZONTAL);
        TextView title = label(caption, 15, SOFT, true);
        title.setGravity(Gravity.CENTER);
        group.addView(title);
        TextView number = label("—", 40, color, true);
        number.setId(id);
        number.setGravity(Gravity.CENTER);
        number.setMaxLines(1);
        number.setIncludeFontPadding(false);
        group.addView(number, MATCH_PARENT, dp(60));
        parent.addView(group, flex());
        return number;
    }

    void idle(MainActivity.Session session, String buttonText, String hint) {
        Detector last = session.last;
        setMode(session.classic, true);
        setAction(buttonText, false);
        boolean partial = last != null && last.partial();
        String note = hint.isEmpty() && partial ? last.partialReason : hint;
        message.setText(note);
        message.setVisibility(note.isEmpty() ? View.GONE : View.VISIBLE);
        status.setText(last == null ? "검색 대기" : partial ? "부분 결과" : hint.isEmpty() ? "검색 완료" : "직전 결과");
        progress.setProgress(last == null ? 0 : 100);
        displayTotals(last);
        if (last == null) {
            comparison.setText(session.classic ? "BLE 12초  ·  시스템 검색 최대 18초" : "BLE 6초");
        } else if (partial) {
            comparison.setText("부분 결과는 이전 검색과 비교하지 않습니다.");
        } else if (last.overflow) {
            comparison.setText("256개 초과로 이번과 다음 검색은 비교를 생략합니다.");
        } else if (last.compared) {
            comparison.setText("새 주소  +" + last.added + "      사라진 주소  −" + last.missing);
        } else {
            comparison.setText("같은 방식으로 다시 검색하면 변화를 표시합니다.");
        }
        rail.setVisibility(last == null ? View.GONE : View.VISIBLE);
        filters.removeAllViews();
        if (last != null) {
            int[] totals = last.counts();
            addFilter(session, null, last.size());
            addFilter(session, Type.GLASSES, totals[Type.GLASSES.ordinal()]);
            addFilter(session, Type.WATCH, totals[Type.WATCH.ordinal()]);
            addFilter(session, ALL_AUDIO, audioTotal(totals));
            for (Type type : Type.values()) {
                if (type == Type.GLASSES || type == Type.WATCH) continue;
                int n = totals[type.ordinal()];
                if (n > 0 || type == Type.EARBUD || type == Type.MONITOR)
                    addFilter(session, type, n);
            }
        }
        displayList(session);
        if (!session.audioOnly && session.filter == null) rail.scrollTo(0, 0);
        list.setSelection(0);
    }

    void begin(boolean classic) {
        setMode(classic, false);
        setAction("검색 중단", true);
        status.setText("BLE 검색 중");
        total.setText("0");
        glasses.setText("0");
        progress.setProgress(0);
        comparison.setText("주소별로 가장 강한 신호를 기록합니다.");
        message.setVisibility(View.GONE);
        rail.setVisibility(View.GONE);
        heading.setVisibility(View.GONE);
        empty.setVisibility(View.VISIBLE);
        empty.setText("이번 검색에서 받은 신호만 집계합니다.");
        devices = Collections.emptyList();
        rows.notifyDataSetChanged();
        list.setSelection(0);
    }

    void progress(Detector current, boolean classic, int percent) {
        if (classic && !"시스템 검색 중".contentEquals(status.getText())) status.setText("시스템 검색 중");
        displayTotals(current);
        int[] counts = current.counts();
        String live = "시계  " + counts[Type.WATCH.ordinal()] + "     오디오 전체  " + audioTotal(counts)
                + "     미분류  " + counts[Type.UNKNOWN.ordinal()];
        if (!live.contentEquals(empty.getText())) empty.setText(live);
        progress.setProgress(percent, true);
    }

    private static int audioTotal(int[] counts) {
        int sum = 0;
        for (Type type : Type.values()) if (type.isAudio()) sum += counts[type.ordinal()];
        return sum;
    }

    private void displayTotals(Detector d) {
        setCount(total, d == null ? "—" : d.size() + (d.overflow ? "+" : ""));
        setCount(glasses, d == null ? "—" : String.valueOf(d.counts()[Type.GLASSES.ordinal()]));
    }

    private void setCount(TextView label, String value) {
        if (value.contentEquals(label.getText())) return;
        float fontScale = activity.getResources().getConfiguration().fontScale;
        float maxSp = value.length() >= 4 ? 30 : value.length() == 3 ? 36 : 40;
        label.setTextSize(Math.min(maxSp, maxSp / fontScale));
        label.setText(value);
    }

    private void setMode(boolean classic, boolean enabled) {
        mode.setEnabled(enabled);
        mode.setText(classic ? "BLE + Classic" : "BLE만");
        mode.setContentDescription("검색 방식 선택, " + mode.getText());
        mode.setCompoundDrawablesRelativeWithIntrinsicBounds(null, null,
                enabled ? icon(R.drawable.ic_down, SOFT) : null, null);
    }

    private void setAction(String text, boolean stop) {
        action.setVisibility(text == null ? View.GONE : View.VISIBLE);
        action.setText(text);
        int fg = stop ? primary : onPrimary;
        action.setTextColor(fg);
        action.setBackground(button(stop ? tint : primary, 16));
        // Keep the glyph and label centered together for both short and long translations.
        action.setCompoundDrawablesRelativeWithIntrinsicBounds(null, null, null, null);
        if (text != null && (stop || text.endsWith("검색") || text.equals("검색 시작"))) {
            android.text.SpannableString decorated = new android.text.SpannableString("   " + text);
            Drawable glyph = icon(stop ? R.drawable.ic_stop : R.drawable.ic_scan, fg);
            glyph.setBounds(0, 0, dp(22), dp(22));
            decorated.setSpan(new android.text.style.ImageSpan(glyph,
                    android.text.style.ImageSpan.ALIGN_BASELINE), 0, 1, 0);
            action.setText(decorated);
        }
        action.setContentDescription(text);
    }

    private void addFilter(MainActivity.Session session, Object filter, int count) {
        String caption = filter == ALL_AUDIO ? "오디오 전체" : filter == null ? "전체" : ((Type) filter).label;
        TextView chip = label(caption + " " + count, 14, ink, true);
        chip.setMinHeight(dp(48));
        pad(chip, 9, 0, 9, 0);
        chip.setGravity(Gravity.CENTER);
        chip.setOnClickListener(v -> {
            session.audioOnly = filter == ALL_AUDIO;
            session.filter = session.audioOnly ? null : (Type) filter;
            displayList(session);
        });
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT);
        params.setMarginEnd(dp(8));
        chip.setTag(filter);
        filters.addView(chip, params);
    }

    private void displayList(MainActivity.Session session) {
        for (int i = 0; i < filters.getChildCount(); i++) {
            TextView chip = (TextView) filters.getChildAt(i);
            boolean selected = chip.getTag() == (session.audioOnly ? ALL_AUDIO : session.filter);
            chip.setSelected(selected);
            chip.setTextColor(selected ? onPrimary : ink);
            chip.setBackground(button(selected ? primary : tint, 14));
        }
        Detector d = session.last;
        devices = d == null ? Collections.emptyList() : d.sorted(session.filter, session.audioOnly);
        rows.notifyDataSetChanged();
        heading.setVisibility(devices.isEmpty() ? View.GONE : View.VISIBLE);
        heading.setText("기기 목록  " + devices.size() + "    ·    신호 강한 순");
        empty.setVisibility(devices.isEmpty() ? View.VISIBLE : View.GONE);
        if (d == null) {
            empty.setText("주변 기기가 보내는 BLE 광고와 검색 응답만 집계합니다.\n연결 목록은 사용하지 않습니다.");
        } else if (session.audioOnly) {
            empty.setText("오디오 분류 코드나 LE Audio 서비스가 확인되지 않았습니다.\n연결 중인 이어폰은 검색에 응답하지 않을 수 있습니다.");
        } else if (session.filter == Type.EARBUD) {
            empty.setText("이어폰 분류 코드를 받지 못했습니다.\n헤드셋이나 헤드폰으로 표시될 수 있어 ‘오디오 전체’도 확인하세요.");
        } else if (session.filter == Type.WATCH) {
            empty.setText("시계 분류 코드를 받지 못했습니다.\n워치가 신호를 보내도 종류가 표시되지 않으면 미분류로 남습니다.");
        } else if (session.filter == Type.GLASSES) {
            empty.setText("안경류 코드를 보낸 기기가 없습니다.\n코드를 보내지 않는 안경은 구분할 수 없습니다.");
        } else if (session.filter != null) {
            empty.setText("이 종류로 분류된 기기가 없습니다.");
        } else {
            empty.setText("이번 검색에서 수신한 신호가 없습니다.\n기기가 있어도 광고나 검색 응답이 없으면 표시되지 않습니다.");
        }
    }

    private final class Rows extends BaseAdapter {
        @Override public int getCount() { return devices.size(); }
        @Override public Detector.Device getItem(int i) { return devices.get(i); }
        @Override public long getItemId(int i) { return i; }
        @Override public View getView(int i, View reuse, ViewGroup parent) {
            DeviceRow item = reuse instanceof DeviceRow ? (DeviceRow) reuse : new DeviceRow();
            item.bind(getItem(i));
            return item;
        }
    }

    private final class DeviceRow extends LinearLayout {
        final TextView name = label("", 17, ink, true);
        final TextView address = label("", 13, subtle, false);
        final TextView source = label("", 13, subtle, false);
        final TextView signal = label("", 14, ink, true);
        final Bars bars = new Bars();

        DeviceRow() {
            super(activity);
            setOrientation(VERTICAL);
            pad(this, 20, 0, 20, 0);
            addView(rule(), MATCH_PARENT, dp(1));
            LinearLayout content = row(), left = column(), right = column();
            pad(content, 0, 13, 0, 13);
            name.setSingleLine(true);
            name.setEllipsize(TextUtils.TruncateAt.END);
            address.setTypeface(Typeface.MONOSPACE);
            pad(address, 0, 3, 0, 2);
            left.addView(name);
            left.addView(address);
            left.addView(source);
            content.addView(left, flex());
            right.setGravity(Gravity.END);
            pad(right, 8, 0, 0, 0);
            right.addView(bars, dp(30), dp(24));
            signal.setSingleLine(true);
            right.addView(signal, WRAP_CONTENT, WRAP_CONTENT);
            content.addView(right, WRAP_CONTENT, WRAP_CONTENT);
            addView(content);
        }

        void bind(Detector.Device d) {
            name.setText(d.title());
            name.setTextColor(d.type() == Type.GLASSES ? primary : ink);
            address.setText(d.address);
            source.setText((d.isNew ? "새 주소  ·  " : "") + d.source());
            source.setTextColor(d.isNew ? primary : subtle);
            bars.strength = d.bars();
            bars.invalidate();
            signal.setText(d.signal());
        }
    }

    private final class Bars extends View {
        int strength;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        Bars() { super(activity); }
        @Override protected void onDraw(Canvas c) {
            for (int i = 0; i < 4; i++) {
                paint.setColor(i < strength ? primary : line);
                c.drawRoundRect(dp(i * 8), dp(15 - i * 4), dp(i * 8 + 5), dp(20), dp(1), dp(1), paint);
            }
        }
    }

    private void details(Detector.Device d) {
        String text = d.address + "\n\n기기 이름    " + (d.name.isEmpty() ? "—" : d.name)
                + "\n분류    " + d.type().label + "\n검색 방식    " + d.source()
                + "\n최대 RSSI    " + d.signal() + "\n수신 횟수    " + d.reports
                + "\n제조사    " + d.companyLabel()
                + "\nBLE Appearance    " + hex(d.appearance)
                + (d.audioService ? "\nLE Audio 서비스 광고 수신" : "")
                + "\nClassic 기기 클래스    " + hex(d.cod);
        if (d.type() == Type.GLASSES)
            text += "\n\n안경류 코드만 확인했습니다. 카메라나 녹화 여부는 알 수 없습니다.";
        dialog(d.title(), text);
    }

    private String hex(int value) {
        return value == 0 ? "—" : String.format(Locale.ROOT, "0x%04X", value);
    }

    private void explain() {
        dialog("검색 결과 읽기", "이번 검색에서 받은 BLE 광고와 시스템 검색 응답만 표시합니다. 다른 휴대폰과의 연결이나 착용·사용 여부는 알 수 없습니다.\n\n"
                + "안경류는 BLE Appearance 0x01C0~0x01FF 또는 Classic 대분류 7·소분류 5를 보낸 주소입니다. 스마트 기능이나 카메라, 녹화 여부는 알 수 없습니다.\n\n"
                + "오디오 전체는 이어폰, 헤드셋, 헤드폰, 스피커, 기타 오디오를 합친 필터입니다. LE Audio 서비스만 확인되면 기타 오디오로 표시합니다.\n\n"
                + "주소가 바뀌면 같은 기기도 여러 개로 보일 수 있습니다. 새 주소와 사라진 주소는 같은 방식으로 완료한 직전 검색과 비교합니다.\n\n"
                + "RSSI는 수신한 가장 강한 신호입니다. −45 dBm이 −80 dBm보다 강합니다. 거리로 환산할 수 없습니다.\n\n"
                + "검색은 이 화면에서만 실행합니다. 결과는 메모리에만 두며 네트워크로 전송하지 않습니다.");
    }

    private void dialog(String title, String text) {
        new AlertDialog.Builder(activity).setTitle(title).setMessage(text)
                .setPositiveButton("닫기", null).show();
    }

    private Drawable icon(int resource, int color) {
        Drawable icon = activity.getDrawable(resource).mutate();
        icon.setTint(color);
        return icon;
    }

    private View rule() {
        View v = new View(activity);
        v.setBackgroundColor(line);
        return v;
    }

    private TextView label(String text, int size, int color, boolean medium) {
        TextView v = new TextView(activity);
        v.setText(text);
        v.setTextSize(size);
        v.setTextColor(color);
        if (medium) v.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        return v;
    }

    private GradientDrawable shape(int color, int radius) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(dp(radius));
        return d;
    }

    private Drawable button(int color, int radius) {
        return new RippleDrawable(ColorStateList.valueOf(0x337f9cc2), shape(color, radius), shape(WHITE, radius));
    }

    private LinearLayout column() {
        LinearLayout v = new LinearLayout(activity);
        v.setOrientation(LinearLayout.VERTICAL);
        return v;
    }

    private LinearLayout row() {
        LinearLayout v = new LinearLayout(activity);
        v.setGravity(Gravity.CENTER_VERTICAL);
        return v;
    }

    private LinearLayout.LayoutParams flex() {
        return new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1);
    }

    private int dp(int value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }

    private void pad(View view, int l, int t, int r, int b) {
        view.setPaddingRelative(dp(l), dp(t), dp(r), dp(b));
    }
}
