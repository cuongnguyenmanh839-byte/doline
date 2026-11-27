package com.doline.ble;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.AlertDialog;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.UUID;

@SuppressLint("MissingPermission")
@SuppressWarnings("deprecation")
public class MainActivity extends Activity {
    private static final UUID NUS_SVC = UUID.fromString("6e400001-b5a3-f393-e0a9-e50e24dcca9e");
    private static final UUID NUS_RX = UUID.fromString("6e400002-b5a3-f393-e0a9-e50e24dcca9e");
    private static final UUID NUS_TX = UUID.fromString("6e400003-b5a3-f393-e0a9-e50e24dcca9e");
    private static final UUID CCCD = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    private static final int REQ_PERM = 1;
    private static final int REQ_BT_ON = 2;

    // Mau nut OFF (khoa/khong bam duoc) ro rang
    private static final int COL_OFF_BG = 0xFF1E293B;
    private static final int COL_OFF_STROKE = 0xFF334155;
    private static final int COL_OFF_TEXT = 0xFF64748B;

    private final Handler ui = new Handler(Looper.getMainLooper());
    private BluetoothAdapter adapter;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic rxChar;
    private final ArrayDeque<String> txQueue = new ArrayDeque<>();
    private boolean writing = false;
    private final StringBuilder rxBuf = new StringBuilder();
    private final List<BluetoothDevice> found = new ArrayList<>();
    private boolean scanning = false;
    private boolean isConnected = false;

    private float dp;
    private TextView tvStatus, tvState, tvCalBanner, tvSpeed, tvSmooth, tvLog;
    private Button btnConnect, btnBlack5s, btnBlackSave, btnWhite5s, btnWhiteSave, btnResetCal;
    private Button btnRun, btnStop, btnTogglePid, btnPidApply, btnPidSave;
    private Button btnEmergency, btnAutoTune;
    private SensorView sensorView;
    private PositionView positionView;
    private SeekBar sbSpeed, sbSmooth;
    private Switch swWhiteStop;
    private EditText etKp, etKi, etKd;
    private LinearLayout pidBox;
    private boolean cfgLoaded = false;
    private boolean draggingSpeed = false, draggingSmooth = false, updatingSwitch = false;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        dp = getResources().getDisplayMetrics().density;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().setStatusBarColor(0xFF0F172A);
        BluetoothManager bm = (BluetoothManager) getSystemService(BLUETOOTH_SERVICE);
        adapter = bm != null ? bm.getAdapter() : null;
        setContentView(buildUi());
        setConnected(false);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        stopScan();
        if (gatt != null) {
            gatt.close();
            gatt = null;
        }
    }

    // ===================== UI HELPERS =====================
    private int px(float v) {
        return (int) (v * dp);
    }

    private GradientDrawable boxBg(int fill, int stroke, float r) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(r * dp);
        g.setStroke(px(2f), stroke);
        return g;
    }

    /** Doi trang thai nut BAT / TAT cuc ro rang (mau dam + vien sang khi BAT, xam mo khi TAT). */
    private void styleBtn(Button btn, boolean enabled, String label, int bgOn, int strokeOn, int textOn) {
        btn.setEnabled(enabled);
        btn.setText(label);
        if (enabled) {
            btn.setBackground(boxBg(bgOn, strokeOn, 12));
            btn.setTextColor(textOn);
            btn.setAlpha(1.0f);
        } else {
            btn.setBackground(boxBg(COL_OFF_BG, COL_OFF_STROKE, 12));
            btn.setTextColor(COL_OFF_TEXT);
            btn.setAlpha(0.75f);
        }
    }

    private LinearLayout card(LinearLayout parent, String title) {
        LinearLayout c = new LinearLayout(this);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setPadding(px(14), px(12), px(14), px(14));
        c.setBackground(boxBg(0xFF1E293B, 0xFF334155, 16));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.bottomMargin = px(12);
        parent.addView(c, lp);
        if (title != null) {
            TextView t = text(title, 15, Color.WHITE, true);
            t.setPadding(0, 0, 0, px(8));
            c.addView(t);
        }
        return c;
    }

    private TextView text(String s, float sp, int color, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    private Button makeBtn(String label, View.OnClickListener l) {
        Button btn = new Button(this);
        btn.setText(label);
        btn.setAllCaps(false);
        btn.setTextSize(13.5f);
        btn.setTypeface(Typeface.DEFAULT_BOLD);
        btn.setOnClickListener(l);
        btn.setPadding(px(6), px(8), px(6), px(8));
        return btn;
    }

    private LinearLayout row(LinearLayout parent, int heightDp, View... views) {
        LinearLayout r = new LinearLayout(this);
        r.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < views.length; i++) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, px(heightDp), 1f);
            if (i > 0) lp.leftMargin = px(8);
            r.addView(views[i], lp);
        }
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(-1, -2);
        rlp.topMargin = px(8);
        parent.addView(r, rlp);
        return r;
    }

    private EditText pidField(String hint) {
        EditText e = new EditText(this);
        e.setHint(hint);
        e.setHintTextColor(0xFF64748B);
        e.setTextColor(Color.WHITE);
        e.setTextSize(15);
        e.setGravity(Gravity.CENTER);
        e.setSingleLine(true);
        e.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL);
        e.setBackground(boxBg(0xFF0F172A, 0xFF475569, 10));
        return e;
    }

    // ===================== LAYOUT =====================
    private View buildUi() {
        ScrollView sv = new ScrollView(this);
        sv.setBackgroundColor(0xFF0F172A);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(px(14), px(14), px(14), px(20));
        sv.addView(root);

        // 1. Header
        LinearLayout head = new LinearLayout(this);
        head.setGravity(Gravity.CENTER_VERTICAL);
        head.addView(text("🚗 DOLINE C3 — BLE", 19, Color.WHITE, true),
                new LinearLayout.LayoutParams(0, -2, 1f));
        tvStatus = text("CHƯA KẾT NỐI", 11, 0xFF94A3B8, true);
        tvStatus.setPadding(px(10), px(5), px(10), px(5));
        tvStatus.setBackground(boxBg(0xFF1E293B, 0xFF475569, 14));
        head.addView(tvStatus);
        LinearLayout.LayoutParams hlp = new LinearLayout.LayoutParams(-1, -2);
        hlp.bottomMargin = px(10);
        root.addView(head, hlp);

        // 2. Ket noi & Trang thai
        LinearLayout cConn = card(root, null);
        btnConnect = makeBtn("📡 KẾT NỐI XE BLE", v -> onConnectClick());
        styleBtn(btnConnect, true, "📡 KẾT NỐI XE BLE", 0xFF0284C7, 0xFF38BDF8, Color.WHITE);
        tvState = text("CHƯA KẾT NỐI", 13, 0xFF94A3B8, true);
        tvState.setGravity(Gravity.CENTER);
        tvState.setBackground(boxBg(0xFF0F172A, 0xFF334155, 12));
        LinearLayout r0 = row(cConn, 50, btnConnect, tvState);
        ((LinearLayout.LayoutParams) r0.getLayoutParams()).topMargin = 0;

        // 3. Cali 2 buoc moi buoc 5 giay + nut Luu ro rang
        LinearLayout cCal = card(root, "🎯 CALI LINE (MỖI BƯỚC 5 GIÂY)");
        tvCalBanner = text("Kết nối xe rồi làm Bước 1 (Đen) → Bước 2 (Trắng)", 12, 0xFFFBBF24, true);
        tvCalBanner.setPadding(px(10), px(8), px(10), px(8));
        tvCalBanner.setBackground(boxBg(0xFF0F172A, 0xFF334155, 10));
        cCal.addView(tvCalBanner);

        // Buoc 1: DEN
        TextView t1 = text("BƯỚC 1: Đặt 4 mắt lên VẠCH ĐEN → Bấm Cali 5s → Đủ 5s bấm Lưu Đen", 12, 0xFFE2E8F0, true);
        t1.setPadding(0, px(10), 0, px(2));
        cCal.addView(t1);
        btnBlack5s = makeBtn("⬛ CALI ĐEN (5s)", v -> send("CAL_BLACK_START"));
        btnBlackSave = makeBtn("💾 LƯU ĐEN", v -> send("CAL_BLACK_SAVE"));
        row(cCal, 54, btnBlack5s, btnBlackSave);

        // Buoc 2: TRANG
        TextView t2 = text("BƯỚC 2: Đưa xe sang VẠCH / NỀN TRẮNG → Bấm Cali 5s → Đủ 5s bấm Lưu Trắng", 12, 0xFFE2E8F0, true);
        t2.setPadding(0, px(12), 0, px(2));
        cCal.addView(t2);
        btnWhite5s = makeBtn("⬜ CALI TRẮNG (5s)", v -> send("CAL_WHITE_START"));
        btnWhiteSave = makeBtn("💾 LƯU TRẮNG", v -> send("CAL_WHITE_SAVE"));
        row(cCal, 54, btnWhite5s, btnWhiteSave);

        btnResetCal = makeBtn("🔄 Xóa cali (về mặc định)", v -> confirm("Xóa toàn bộ cali về mặc định 1800?", "CAL_RESET"));
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(-1, px(42));
        rlp.topMargin = px(10);
        cCal.addView(btnResetCal, rlp);

        // 4. Nut CHAY / DUNG cuc to & ro BAT/TAT
        LinearLayout cRun = card(root, "🏎️ CHẠY XE (ĐI LINE ĐEN — GẶP TRẮNG DỪNG)");
        btnRun = makeBtn("▶ CHẠY (RUN)", v -> send("RUN"));
        btnStop = makeBtn("⏹ DỪNG (STOP)", v -> send("STOP"));
        row(cRun, 60, btnRun, btnStop);
        btnEmergency = makeBtn("EMERGENCY STOP", v -> emergencyStop());
        LinearLayout.LayoutParams emergencyLp = new LinearLayout.LayoutParams(-1, px(58));
        emergencyLp.topMargin = px(8);
        cRun.addView(btnEmergency, emergencyLp);

        LinearLayout spRow = new LinearLayout(this);
        spRow.setGravity(Gravity.CENTER_VERTICAL);
        spRow.addView(text("Tốc độ:", 13, 0xFFCBD5E1, true));
        sbSpeed = new SeekBar(this);
        sbSpeed.setMax(80); // 20..100
        sbSpeed.setProgress(40);
        spRow.addView(sbSpeed, new LinearLayout.LayoutParams(0, px(40), 1f));
        tvSpeed = text("60", 16, Color.WHITE, true);
        spRow.addView(tvSpeed);
        LinearLayout.LayoutParams splp = new LinearLayout.LayoutParams(-1, -2);
        splp.topMargin = px(10);
        cRun.addView(spRow, splp);
        sbSpeed.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean u) {
                tvSpeed.setText(String.valueOf(p + 20));
            }
            @Override public void onStartTrackingTouch(SeekBar s) { draggingSpeed = true; }
            @Override public void onStopTrackingTouch(SeekBar s) {
                draggingSpeed = false;
                send("SPEED " + (s.getProgress() + 20));
            }
        });

        LinearLayout wsRow = new LinearLayout(this);
        wsRow.setGravity(Gravity.CENTER_VERTICAL);
        wsRow.addView(text("Gặp vùng / vạch TRẮNG thì tự dừng lại", 13, 0xFFCBD5E1, false),
                new LinearLayout.LayoutParams(0, -2, 1f));
        swWhiteStop = new Switch(this);
        swWhiteStop.setChecked(true);
        swWhiteStop.setOnCheckedChangeListener((b, ch) -> {
            if (!updatingSwitch) send("WSTOP " + (ch ? 1 : 0));
        });
        wsRow.addView(swWhiteStop);
        LinearLayout.LayoutParams wslp = new LinearLayout.LayoutParams(-1, -2);
        wslp.topMargin = px(6);
        cRun.addView(wsRow, wslp);

        // 5. 4 Mat cam bien real-time
        LinearLayout cSensor = card(root, "📊 4 Mắt Cảm Biến & Vị Trí Đường Line");
        sensorView = new SensorView(this);
        cSensor.addView(sensorView, new LinearLayout.LayoutParams(-1, -2));
        positionView = new PositionView(this);
        LinearLayout.LayoutParams plotLp = new LinearLayout.LayoutParams(-1, px(130));
        plotLp.topMargin = px(8);
        cSensor.addView(positionView, plotLp);

        // 6. PID Chong giut (thu gon)
        LinearLayout cPid = card(root, null);
        btnTogglePid = makeBtn("⚙️ Chỉnh PID & Chống Giật (Bấm để mở ▼)", v -> {
            boolean show = pidBox.getVisibility() != View.VISIBLE;
            pidBox.setVisibility(show ? View.VISIBLE : View.GONE);
            btnTogglePid.setText(show ? "⚙️ Chỉnh PID & Chống Giật (Thu gọn ▲)"
                    : "⚙️ Chỉnh PID & Chống Giật (Bấm để mở ▼)");
        });
        styleBtn(btnTogglePid, true, "⚙️ Chỉnh PID & Chống Giật (Bấm để mở ▼)", 0xFF334155, 0xFF475569, Color.WHITE);
        cPid.addView(btnTogglePid, new LinearLayout.LayoutParams(-1, px(44)));

        pidBox = new LinearLayout(this);
        pidBox.setOrientation(LinearLayout.VERTICAL);
        pidBox.setVisibility(View.GONE);
        cPid.addView(pidBox);

        LinearLayout smRow = new LinearLayout(this);
        smRow.setGravity(Gravity.CENTER_VERTICAL);
        smRow.addView(text("Chống giật:", 13, 0xFFCBD5E1, true));
        sbSmooth = new SeekBar(this);
        sbSmooth.setMax(9);
        sbSmooth.setProgress(5);
        smRow.addView(sbSmooth, new LinearLayout.LayoutParams(0, px(40), 1f));
        tvSmooth = text("6/10", 14, 0xFF38BDF8, true);
        smRow.addView(tvSmooth);
        LinearLayout.LayoutParams smlp = new LinearLayout.LayoutParams(-1, -2);
        smlp.topMargin = px(10);
        pidBox.addView(smRow, smlp);
        sbSmooth.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean u) {
                tvSmooth.setText((p + 1) + "/10");
            }
            @Override public void onStartTrackingTouch(SeekBar s) { draggingSmooth = true; }
            @Override public void onStopTrackingTouch(SeekBar s) {
                draggingSmooth = false;
                send("SMOOTH " + (s.getProgress() + 1));
            }
        });

        etKp = pidField("Kp");
        etKi = pidField("Ki");
        etKd = pidField("Kd");
        LinearLayout lblRow = new LinearLayout(this);
        String[] lbl = {"Kp (Bám cua)", "Ki (0)", "Kd (Chống lắc)"};
        for (int i = 0; i < 3; i++) {
            TextView t = text(lbl[i], 11, 0xFF94A3B8, true);
            t.setGravity(Gravity.CENTER);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, -2, 1f);
            if (i > 0) lp.leftMargin = px(8);
            lblRow.addView(t, lp);
        }
        LinearLayout.LayoutParams lrlp = new LinearLayout.LayoutParams(-1, -2);
        lrlp.topMargin = px(8);
        pidBox.addView(lblRow, lrlp);
        LinearLayout pr = row(pidBox, 46, etKp, etKi, etKd);
        ((LinearLayout.LayoutParams) pr.getLayoutParams()).topMargin = px(2);
        btnPidApply = makeBtn("Áp dụng PID", v -> sendPid());
        btnPidSave = makeBtn("💾 Lưu Flash", v -> { sendPid(); send("PID_SAVE"); });
        row(pidBox, 46, btnPidApply, btnPidSave);
        btnAutoTune = makeBtn("AUTO PID SUGGESTION", v -> autoTuneFromHistory());
        LinearLayout.LayoutParams tuneLp = new LinearLayout.LayoutParams(-1, px(48));
        tuneLp.topMargin = px(8);
        pidBox.addView(btnAutoTune, tuneLp);

        // 7. Nhat ky
        LinearLayout cLog = card(root, "📝 Nhật ký");
        tvLog = text("Bấm 'KẾT NỐI XE BLE' để tìm xe DOLINE_C3.", 11, 0xFF94A3B8, false);
        tvLog.setTypeface(Typeface.MONOSPACE);
        cLog.addView(tvLog);

        return sv;
    }

    private void confirm(String msg, String cmd) {
        new AlertDialog.Builder(this)
                .setMessage(msg)
                .setPositiveButton("Đồng ý", (d, w) -> send(cmd))
                .setNegativeButton("Hủy", null)
                .show();
    }

    private void sendPid() {
        String kp = etKp.getText().toString().trim();
        String ki = etKi.getText().toString().trim();
        String kd = etKd.getText().toString().trim();
        if (!kp.isEmpty()) send("KP " + kp);
        if (!ki.isEmpty()) send("KI " + ki);
        if (!kd.isEmpty()) send("KD " + kd);
    }

    private void emergencyStop() {
        txQueue.clear();
        if (gatt == null || rxChar == null) return;
        txQueue.addFirst("STOP");
        pump();
        log("! Emergency stop: STOP queued");
    }

    private void autoTuneFromHistory() {
        if (positionView == null || positionView.sampleCount() < 24) {
            Toast.makeText(this, "Need at least 4 seconds of line data", Toast.LENGTH_LONG).show();
            return;
        }
        double rms = positionView.rms();
        int reversals = positionView.reversals();
        float kp = parsePid(etKp, 0.055f);
        float kd = parsePid(etKd, 0.550f);
        if (rms > 500 && reversals >= 5) { kp *= 0.88f; kd *= 1.08f; }
        else if (rms < 220 && reversals <= 2) { kp *= 1.05f; kd *= 0.98f; }
        etKp.setText(String.format(Locale.US, "%.3f", Math.max(0.0f, Math.min(0.25f, kp))));
        etKd.setText(String.format(Locale.US, "%.3f", Math.max(0.0f, Math.min(1.5f, kd))));
        Toast.makeText(this, String.format(Locale.US,
                "Suggested from line oscillation (RMS %.0f, %d reversals). Review and tap Apply PID.",
                rms, reversals), Toast.LENGTH_LONG).show();
    }

    private float parsePid(EditText field, float fallback) {
        try { return Float.parseFloat(field.getText().toString().trim()); }
        catch (Exception ignored) { return fallback; }
    }

    private void log(String s) {
        ui.post(() -> {
            String old = tvLog.getText().toString();
            if (old.length() > 700) old = old.substring(0, 700);
            tvLog.setText(s + "\n" + old);
        });
    }

    /** Cap nhat toan bo nut BAT / TAT ro rang theo trang thai ket noi, cali 5s, va RUN/STOP. */
    private void refreshButtons(String state, int calMask, int calPhase, int secLeft) {
        if (!isConnected) {
            styleBtn(btnConnect, true, "📡 KẾT NỐI XE BLE", 0xFF0284C7, 0xFF38BDF8, Color.WHITE);
            styleBtn(btnBlack5s, false, "⬛ CALI ĐEN (5s)", 0, 0, 0);
            styleBtn(btnBlackSave, false, "💾 LƯU ĐEN", 0, 0, 0);
            styleBtn(btnWhite5s, false, "⬜ CALI TRẮNG (5s)", 0, 0, 0);
            styleBtn(btnWhiteSave, false, "💾 LƯU TRẮNG", 0, 0, 0);
            styleBtn(btnResetCal, false, "🔄 Xóa cali (về mặc định)", 0, 0, 0);
            styleBtn(btnRun, false, "▶ CHẠY (RUN)", 0, 0, 0);
            styleBtn(btnStop, false, "⏹ DỪNG (STOP)", 0, 0, 0);
            styleBtn(btnEmergency, false, "EMERGENCY STOP", 0, 0, 0);
            styleBtn(btnPidApply, false, "Áp dụng PID", 0, 0, 0);
            styleBtn(btnPidSave, false, "💾 Lưu Flash", 0, 0, 0);
            styleBtn(btnAutoTune, false, "AUTO PID SUGGESTION", 0, 0, 0);
            sbSpeed.setEnabled(false);
            sbSmooth.setEnabled(false);
            swWhiteStop.setEnabled(false);
            etKp.setEnabled(false);
            etKi.setEnabled(false);
            etKd.setEnabled(false);
            tvState.setText("CHƯA KẾT NỐI");
            tvState.setTextColor(0xFF94A3B8);
            tvState.setBackground(boxBg(0xFF0F172A, 0xFF334155, 12));
            return;
        }

        styleBtn(btnConnect, true, "🔌 NGẮT KẾT NỐI", 0xFF475569, 0xFF94A3B8, Color.WHITE);
        sbSpeed.setEnabled(true);
        sbSmooth.setEnabled(true);
        swWhiteStop.setEnabled(true);
        etKp.setEnabled(true);
        etKi.setEnabled(true);
        etKd.setEnabled(true);
        styleBtn(btnPidApply, true, "Áp dụng PID", 0xFF0284C7, 0xFF38BDF8, Color.WHITE);
        styleBtn(btnPidSave, true, "💾 Lưu Flash", 0xFF16A34A, 0xFF4ADE80, Color.WHITE);
        styleBtn(btnEmergency, true, "EMERGENCY STOP", 0xFFB91C1C, 0xFFF87171, Color.WHITE);
        styleBtn(btnAutoTune, true, "AUTO PID SUGGESTION", 0xFF7C3AED, 0xFFC4B5FD, Color.WHITE);
        styleBtn(btnResetCal, true, "🔄 Xóa cali (về mặc định)", 0xFF334155, 0xFF64748B, 0xFFE2E8F0);

        boolean hasB = (calMask & 1) != 0;
        boolean hasW = (calMask & 2) != 0;
        boolean calOk = (calMask & 4) != 0;
        boolean samplingB = (calPhase == 1);
        boolean readyB = (calPhase == 2);
        boolean samplingW = (calPhase == 3);
        boolean readyW = (calPhase == 4);
        boolean busyCal = samplingB || samplingW;

        // --- NUT BUOC 1: CALI DEN 5s + LUU DEN ---
        if (samplingB) {
            styleBtn(btnBlack5s, false, "⏳ ĐANG ĐỌC ĐEN... " + secLeft + "s", 0xFFD97706, 0xFFFDE047, Color.WHITE);
            btnBlack5s.setBackground(boxBg(0xFFB45309, 0xFFFDE047, 12));
            btnBlack5s.setTextColor(0xFFFEF08A);
            btnBlack5s.setAlpha(1.0f);
            styleBtn(btnBlackSave, false, "🔒 Đợi hết 5s...", 0, 0, 0);
        } else if (readyB) {
            styleBtn(btnBlack5s, true, "🔄 Đọc lại ĐEN (5s)", 0xFF334155, 0xFF64748B, Color.WHITE);
            styleBtn(btnBlackSave, true, "💾 BẤM LƯU ĐEN NGAY!", 0xFF16A34A, 0xFF86EFAC, Color.WHITE);
        } else {
            styleBtn(btnBlack5s, !busyCal, hasB ? "⬛ CALI LẠI ĐEN (5s)" : "⬛ CALI ĐEN (5s)",
                    0xFF0F172A, 0xFF38BDF8, Color.WHITE);
            styleBtn(btnBlackSave, false, hasB ? "✅ ĐÃ LƯU ĐEN" : "🔒 LƯU ĐEN (Tắt)", 0, 0, 0);
            if (hasB) {
                btnBlackSave.setBackground(boxBg(0xFF052E16, 0xFF22C55E, 12));
                btnBlackSave.setTextColor(0xFF86EFAC);
            }
        }

        // --- NUT BUOC 2: CALI TRANG 5s + LUU TRANG ---
        if (samplingW) {
            styleBtn(btnWhite5s, false, "⏳ ĐANG ĐỌC TRẮNG... " + secLeft + "s", 0xFFD97706, 0xFFFDE047, Color.WHITE);
            btnWhite5s.setBackground(boxBg(0xFFB45309, 0xFFFDE047, 12));
            btnWhite5s.setTextColor(0xFFFEF08A);
            btnWhite5s.setAlpha(1.0f);
            styleBtn(btnWhiteSave, false, "🔒 Đợi hết 5s...", 0, 0, 0);
        } else if (readyW) {
            styleBtn(btnWhite5s, true, "🔄 Đọc lại TRẮNG (5s)", 0xFF334155, 0xFF64748B, Color.WHITE);
            styleBtn(btnWhiteSave, true, "💾 BẤM LƯU TRẮNG NGAY!", 0xFF16A34A, 0xFF86EFAC, Color.WHITE);
        } else {
            styleBtn(btnWhite5s, !busyCal, hasW ? "⬜ CALI LẠI TRẮNG (5s)" : "⬜ CALI TRẮNG (5s)",
                    0xFFF1F5F9, 0xFF38BDF8, 0xFF0F172A);
            styleBtn(btnWhiteSave, false, hasW ? "✅ ĐÃ LƯU TRẮNG" : "🔒 LƯU TRẮNG (Tắt)", 0, 0, 0);
            if (hasW) {
                btnWhiteSave.setBackground(boxBg(0xFF052E16, 0xFF22C55E, 12));
                btnWhiteSave.setTextColor(0xFF86EFAC);
            }
        }

        // Banner huong dan trang thai cali
        if (samplingB) {
            tvCalBanner.setText("⏳ Giữ xe trên VẠCH ĐEN trong " + secLeft + " giây...");
            tvCalBanner.setTextColor(0xFFFDE047);
        } else if (readyB) {
            tvCalBanner.setText("✅ Đọc ĐEN đủ 5s! Hãy bấm nút xanh 'BẤM LƯU ĐEN NGAY!'");
            tvCalBanner.setTextColor(0xFF4ADE80);
        } else if (samplingW) {
            tvCalBanner.setText("⏳ Giữ xe trên NỀN / VẠCH TRẮNG trong " + secLeft + " giây...");
            tvCalBanner.setTextColor(0xFFFDE047);
        } else if (readyW) {
            tvCalBanner.setText("✅ Đọc TRẮNG đủ 5s! Hãy bấm nút xanh 'BẤM LƯU TRẮNG NGAY!'");
            tvCalBanner.setTextColor(0xFF4ADE80);
        } else if (calOk) {
            tvCalBanner.setText("🎉 ĐÃ CALI XONG ĐEN & TRẮNG (Lưu Flash) — Bấm CHẠY!");
            tvCalBanner.setTextColor(0xFF4ADE80);
        } else if (hasB && !hasW) {
            tvCalBanner.setText("👉 Đã lưu ĐEN! Giờ đưa xe sang TRẮNG bấm 'CALI TRẮNG (5s)'");
            tvCalBanner.setTextColor(0xFF38BDF8);
        } else {
            tvCalBanner.setText("Chưa cali — Đặt lên ĐEN bấm Bước 1, rồi sang TRẮNG bấm Bước 2");
            tvCalBanner.setTextColor(0xFFFBBF24);
        }

        // --- NUT CHAY / DUNG (BAT/TAT ro rang) ---
        boolean isRunning = state.equals("RUN");
        if (isRunning) {
            styleBtn(btnRun, false, "🟢 XE ĐANG CHẠY", 0, 0, 0);
            btnRun.setBackground(boxBg(0xFF052E16, 0xFF22C55E, 12));
            btnRun.setTextColor(0xFF4ADE80);
            btnRun.setAlpha(1.0f);
            styleBtn(btnStop, true, "⏹ DỪNG KHẨN (STOP)", 0xFFDC2626, 0xFFFCA5A5, Color.WHITE);
        } else {
            styleBtn(btnRun, !busyCal, "▶ CHẠY XE (RUN)", 0xFF16A34A, 0xFF86EFAC, Color.WHITE);
            styleBtn(btnStop, false, "⛔ XE ĐANG DỪNG", 0, 0, 0);
        }

        // Huy hieu trang thai
        String stText = "ĐANG DỪNG";
        int stBg = 0xFF7F1D1D, stStroke = 0xFFEF4444;
        if (state.equals("RUN")) { stText = "🟢 ĐANG CHẠY"; stBg = 0xFF14532D; stStroke = 0xFF22C55E; }
        else if (state.equals("WIN")) { stText = "🏁 DỪNG (GẶP TRẮNG)"; stBg = 0xFF0C4A6E; stStroke = 0xFF38BDF8; }
        else if (state.equals("CAL")) { stText = "🎯 ĐANG CALI"; stBg = 0xFF78350F; stStroke = 0xFFF59E0B; }
        tvState.setText(stText);
        tvState.setTextColor(Color.WHITE);
        tvState.setBackground(boxBg(stBg, stStroke, 12));
    }

    private void setConnected(boolean ok) {
        isConnected = ok;
        ui.post(() -> {
            tvStatus.setText(ok ? "ĐÃ KẾT NỐI" : "CHƯA KẾT NỐI");
            tvStatus.setTextColor(ok ? 0xFF86EFAC : 0xFF94A3B8);
            tvStatus.setBackground(boxBg(ok ? 0xFF14532D : 0xFF1E293B, ok ? 0xFF22C55E : 0xFF475569, 14));
            if (!ok) cfgLoaded = false;
            refreshButtons("STOP", 0, 0, 0);
        });
    }

    // ===================== PERMISSIONS =====================
    private String[] neededPerms() {
        if (Build.VERSION.SDK_INT >= 31) {
            return new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT};
        }
        return new String[]{Manifest.permission.ACCESS_FINE_LOCATION};
    }

    private boolean hasPerms() {
        for (String p : neededPerms()) {
            if (checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED) return false;
        }
        return true;
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] perms, int[] res) {
        super.onRequestPermissionsResult(code, perms, res);
        if (code == REQ_PERM) {
            if (hasPerms()) onConnectClick();
            else Toast.makeText(this, "Cần cấp quyền Bluetooth để kết nối xe", Toast.LENGTH_LONG).show();
        }
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req == REQ_BT_ON && adapter != null && adapter.isEnabled()) onConnectClick();
    }

    // ===================== SCAN & CONNECT =====================
    private void onConnectClick() {
        if (gatt != null) {
            gatt.disconnect();
            return;
        }
        if (adapter == null) {
            Toast.makeText(this, "Máy không hỗ trợ Bluetooth", Toast.LENGTH_LONG).show();
            return;
        }
        if (!hasPerms()) {
            requestPermissions(neededPerms(), REQ_PERM);
            return;
        }
        if (!adapter.isEnabled()) {
            startActivityForResult(new Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE), REQ_BT_ON);
            return;
        }
        startScan();
    }

    private final ScanCallback scanCb = new ScanCallback() {
        @Override
        public void onScanResult(int type, ScanResult r) {
            BluetoothDevice d = r.getDevice();
            String name = r.getScanRecord() != null ? r.getScanRecord().getDeviceName() : null;
            if (name == null) name = d.getName();
            if (name == null || !name.startsWith("DOLINE")) return;
            for (BluetoothDevice e : found) {
                if (e.getAddress().equals(d.getAddress())) return;
            }
            found.add(d);
            log("Tìm thấy: " + name + " (" + d.getAddress() + ")");
        }
    };

    private void startScan() {
        BluetoothLeScanner sc = adapter.getBluetoothLeScanner();
        if (sc == null) return;
        found.clear();
        scanning = true;
        tvStatus.setText("ĐANG QUÉT...");
        log("Đang quét xe DOLINE_C3 (3.5 giây)...");
        ScanSettings st = new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build();
        sc.startScan(null, st, scanCb);
        ui.postDelayed(this::onScanDone, 3500);
    }

    private void stopScan() {
        if (!scanning || adapter == null) return;
        scanning = false;
        BluetoothLeScanner sc = adapter.getBluetoothLeScanner();
        if (sc != null) sc.stopScan(scanCb);
    }

    private void onScanDone() {
        stopScan();
        if (found.isEmpty()) {
            setConnected(false);
            log("Không thấy xe DOLINE_C3. Kiểm tra nguồn xe.");
            Toast.makeText(this, "Không tìm thấy DOLINE_C3", Toast.LENGTH_SHORT).show();
            return;
        }
        if (found.size() == 1) {
            connect(found.get(0));
            return;
        }
        String[] items = new String[found.size()];
        for (int i = 0; i < found.size(); i++) {
            String n = found.get(i).getName();
            items[i] = (n != null ? n : "DOLINE") + "  " + found.get(i).getAddress();
        }
        new AlertDialog.Builder(this)
                .setTitle("Chọn xe")
                .setItems(items, (d, w) -> connect(found.get(w)))
                .show();
    }

    private void connect(BluetoothDevice d) {
        log("Đang kết nối " + d.getAddress() + "...");
        tvStatus.setText("ĐANG KẾT NỐI...");
        if (Build.VERSION.SDK_INT >= 23) {
            gatt = d.connectGatt(this, false, gattCb, BluetoothDevice.TRANSPORT_LE);
        } else {
            gatt = d.connectGatt(this, false, gattCb);
        }
    }

    private final BluetoothGattCallback gattCb = new BluetoothGattCallback() {
        @Override
        public void onConnectionStateChange(BluetoothGatt g, int status, int newState) {
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH);
                if (!g.requestMtu(247)) g.discoverServices();
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                log("Đã ngắt kết nối.");
                g.close();
                ui.post(() -> {
                    gatt = null;
                    rxChar = null;
                    txQueue.clear();
                    writing = false;
                });
                setConnected(false);
            }
        }

        @Override
        public void onMtuChanged(BluetoothGatt g, int mtu, int status) {
            g.discoverServices();
        }

        @Override
        public void onServicesDiscovered(BluetoothGatt g, int status) {
            BluetoothGattService s = g.getService(NUS_SVC);
            if (s == null) {
                log("Không thấy dịch vụ BLE trên xe!");
                g.disconnect();
                return;
            }
            rxChar = s.getCharacteristic(NUS_RX);
            BluetoothGattCharacteristic tx = s.getCharacteristic(NUS_TX);
            if (rxChar == null || tx == null) {
                g.disconnect();
                return;
            }
            g.setCharacteristicNotification(tx, true);
            BluetoothGattDescriptor dsc = tx.getDescriptor(CCCD);
            if (dsc != null) {
                dsc.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
                g.writeDescriptor(dsc);
            }
        }

        @Override
        public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor d, int status) {
            log("Kết nối thành công!");
            setConnected(true);
            send("STATUS");
        }

        @Override
        public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            ui.post(() -> {
                writing = false;
                pump();
            });
        }

        @Override
        public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            onData(c.getValue());
        }

        @Override
        public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c, byte[] value) {
            onData(value);
        }
    };

    // ===================== TX / RX =====================
    private void send(String cmd) {
        ui.post(() -> {
            if (gatt == null || rxChar == null) return;
            txQueue.add(cmd);
            if (!cmd.equals("STATUS")) log("> " + cmd);
            pump();
        });
    }

    private void pump() {
        if (writing || gatt == null || rxChar == null || txQueue.isEmpty()) return;
        String cmd = txQueue.poll();
        rxChar.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
        rxChar.setValue((cmd + "\n").getBytes(StandardCharsets.UTF_8));
        writing = gatt.writeCharacteristic(rxChar);
        if (!writing) {
            txQueue.addFirst(cmd);
            ui.postDelayed(this::pump, 50);
        }
    }

    private void onData(byte[] v) {
        if (v == null) return;
        String s = new String(v, StandardCharsets.UTF_8);
        synchronized (rxBuf) {
            rxBuf.append(s);
            int idx;
            while ((idx = rxBuf.indexOf("\n")) >= 0) {
                String line = rxBuf.substring(0, idx).trim();
                rxBuf.delete(0, idx + 1);
                if (!line.isEmpty()) {
                    final String l = line;
                    ui.post(() -> handleLine(l));
                }
            }
            if (rxBuf.length() > 1024) rxBuf.setLength(0);
        }
    }

    private static int toInt(String s) {
        try {
            return Integer.parseInt(s.trim());
        } catch (Exception e) {
            return 0;
        }
    }

    private void handleLine(String line) {
        if (!line.startsWith("D,")) {
            log("< " + line);
            if (line.equals("OK,BLACK_SAVED")) {
                Toast.makeText(this, "✅ Đã lưu LINE ĐEN! Giờ đưa xe sang TRẮNG bấm Cali Trắng (5s).", Toast.LENGTH_LONG).show();
            } else if (line.equals("OK,WHITE_SAVED")) {
                Toast.makeText(this, "🎉 Đã lưu LINE TRẮNG & tính ngưỡng xong vào Flash!", Toast.LENGTH_LONG).show();
            } else if (line.equals("WARN,CAL_LOW_DIFF")) {
                Toast.makeText(this, "⚠️ Mẫu ĐEN và TRẮNG gần nhau quá! Hãy đặt đúng vạch rồi cali lại.", Toast.LENGTH_LONG).show();
            } else if (line.equals("OK,PID_SAVED")) {
                Toast.makeText(this, "💾 Đã lưu PID & Tốc độ vào Flash!", Toast.LENGTH_SHORT).show();
            }
            return;
        }

        // D,r1,r2,r3,r4,t1,t2,t3,t4,bits,state,calMask,speed,pos,found,kp,ki,kd,smooth,wstop,calPhase,secLeft
        String[] p = line.split(",");
        if (p.length < 22) return;

        int[] raw = {toInt(p[1]), toInt(p[2]), toInt(p[3]), toInt(p[4])};
        int[] thr = {toInt(p[5]), toInt(p[6]), toInt(p[7]), toInt(p[8])};
        String bits = p[9];
        boolean[] blk = new boolean[4];
        for (int i = 0; i < 4 && i < bits.length(); i++) blk[i] = bits.charAt(i) == '1';

        String state = p[10];
        int calMask = toInt(p[11]);
        int spd = toInt(p[12]);
        int pos = toInt(p[13]);
        boolean lf = toInt(p[14]) == 1;
        int kp = toInt(p[15]), ki = toInt(p[16]), kd = toInt(p[17]);
        int smooth = toInt(p[18]);
        boolean wstop = toInt(p[19]) == 1;
        int calPhase = toInt(p[20]);
        int secLeft = toInt(p[21]);

        sensorView.update(raw, thr, blk, pos, lf);
        positionView.addSample(pos, lf);
        refreshButtons(state, calMask, calPhase, secLeft);

        if (!draggingSpeed && spd >= 20 && spd <= 100) {
            sbSpeed.setProgress(spd - 20);
            tvSpeed.setText(String.valueOf(spd));
        }
        if (!draggingSmooth && smooth >= 1 && smooth <= 10) {
            sbSmooth.setProgress(smooth - 1);
            tvSmooth.setText(smooth + "/10");
        }
        if (!cfgLoaded) {
            etKp.setText(fmt(kp));
            etKi.setText(fmt(ki));
            etKd.setText(fmt(kd));
            updatingSwitch = true;
            swWhiteStop.setChecked(wstop);
            updatingSwitch = false;
            cfgLoaded = true;
        }
    }

    private static String fmt(int milli) {
        return String.format(Locale.US, "%.3f", milli / 1000f);
    }
}
