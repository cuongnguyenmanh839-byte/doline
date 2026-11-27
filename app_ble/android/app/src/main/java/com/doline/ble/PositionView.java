package com.doline.ble;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.View;

import java.util.ArrayDeque;

/** Scrolling position history from BLE telemetry, normalized to -1500..1500. */
public final class PositionView extends View {
    private static final int CAPACITY = 120;
    private final ArrayDeque<Integer> values = new ArrayDeque<>();
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final float dp;

    public PositionView(Context context) {
        super(context);
        dp = context.getResources().getDisplayMetrics().density;
        setBackgroundColor(0xFF0F172A);
    }

    public void addSample(int position, boolean found) {
        synchronized (values) {
            values.addLast(found ? Math.max(-1500, Math.min(1500, position)) : Integer.MIN_VALUE);
            while (values.size() > CAPACITY) values.removeFirst();
        }
        postInvalidate();
    }

    public int sampleCount() {
        synchronized (values) { return values.size(); }
    }

    public double rms() {
        synchronized (values) {
            double sum = 0;
            int n = 0;
            for (int v : values) if (v != Integer.MIN_VALUE) { sum += (double) v * v; n++; }
            return n == 0 ? 0 : Math.sqrt(sum / n);
        }
    }

    public int reversals() {
        synchronized (values) {
            int lastSign = 0, count = 0;
            for (int v : values) {
                if (v == Integer.MIN_VALUE || Math.abs(v) < 100) continue;
                int sign = v < 0 ? -1 : 1;
                if (lastSign != 0 && sign != lastSign) count++;
                lastSign = sign;
            }
            return count;
        }
    }

    @Override protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float left = 12 * dp, right = getWidth() - 12 * dp;
        float top = 20 * dp, bottom = getHeight() - 20 * dp;
        paint.setColor(0xFF334155);
        paint.setStrokeWidth(dp);
        for (int i = 0; i <= 4; i++) {
            float y = top + (bottom - top) * i / 4f;
            canvas.drawLine(left, y, right, y, paint);
        }
        paint.setColor(0xFF94A3B8);
        paint.setTextSize(10 * dp);
        canvas.drawText("+1500", left, top - 5 * dp, paint);
        canvas.drawText("0", left, (top + bottom) / 2 - 3 * dp, paint);
        canvas.drawText("-1500", left, bottom + 13 * dp, paint);
        ArrayDeque<Integer> snapshot;
        synchronized (values) { snapshot = new ArrayDeque<>(values); }
        if (snapshot.size() < 2) {
            canvas.drawText("Line position history", left + 48 * dp, (top + bottom) / 2, paint);
            return;
        }
        Path path = new Path();
        boolean started = false;
        int index = 0, n = snapshot.size();
        for (int value : snapshot) {
            float x = left + (right - left) * index++ / (CAPACITY - 1f);
            if (value == Integer.MIN_VALUE) { started = false; continue; }
            float y = (top + bottom) / 2f - (value / 3000f) * (bottom - top);
            if (!started) { path.moveTo(x, y); started = true; }
            else path.lineTo(x, y);
        }
        paint.setColor(0xFF38BDF8);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(2 * dp);
        canvas.drawPath(path, paint);
        paint.setStyle(Paint.Style.FILL);
    }
}
