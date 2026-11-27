package com.doline.ble;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.View;

/** Ve 4 mat cam bien (DEN/TRANG, ADC, nguong T) va thanh vi tri line -1500..+1500. */
public class SensorView extends View {
    private final int[] raw = new int[4];
    private final int[] thr = {1800, 1800, 1800, 1800};
    private final boolean[] isBlack = new boolean[4];
    private int position = 0;
    private boolean found = false;

    private final Paint pBg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pBar = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pThr = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pBadge = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pSmall = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pBorder = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final float dp;
    private static final String[] NAMES = {"S1 Trái", "S2 Giữa", "S3 Giữa", "S4 Phải"};

    public SensorView(Context ctx) {
        super(ctx);
        dp = ctx.getResources().getDisplayMetrics().density;
        pThr.setColor(0xFFF59E0B);
        pThr.setStrokeWidth(2.5f * dp);

        pText.setColor(0xFFF8FAFC);
        pText.setTextSize(14 * dp);
        pText.setFakeBoldText(true);
        pText.setTextAlign(Paint.Align.CENTER);

        pBadge.setTextSize(11 * dp);
        pBadge.setFakeBoldText(true);
        pBadge.setTextAlign(Paint.Align.CENTER);

        pSmall.setColor(0xFF94A3B8);
        pSmall.setTextSize(11 * dp);
        pSmall.setTextAlign(Paint.Align.CENTER);

        pBorder.setStyle(Paint.Style.STROKE);
        pBorder.setStrokeWidth(2 * dp);
    }

    public void update(int[] r, int[] t, boolean[] blk, int pos, boolean f) {
        System.arraycopy(r, 0, raw, 0, 4);
        System.arraycopy(t, 0, thr, 0, 4);
        System.arraycopy(blk, 0, isBlack, 0, 4);
        position = pos;
        found = f;
        invalidate();
    }

    @Override
    protected void onMeasure(int w, int h) {
        int width = MeasureSpec.getSize(w);
        setMeasuredDimension(width, (int) (235 * dp));
    }

    @Override
    protected void onDraw(Canvas c) {
        float w = getWidth();
        float gap = 8 * dp;
        float colW = (w - gap * 5) / 4f;
        float top = 22 * dp;
        float barH = 98 * dp;

        for (int i = 0; i < 4; i++) {
            float x = gap + i * (colW + gap);
            RectF box = new RectF(x, 0, x + colW, top + barH + 56 * dp);
            pBg.setColor(isBlack[i] ? 0xFF052E16 : 0xFF0F172A);
            c.drawRoundRect(box, 12 * dp, 12 * dp, pBg);
            pBorder.setColor(isBlack[i] ? 0xFF22C55E : 0xFF334155);
            c.drawRoundRect(box, 12 * dp, 12 * dp, pBorder);

            c.drawText(NAMES[i], x + colW / 2, 15 * dp, pSmall);

            RectF bar = new RectF(x + 9 * dp, top, x + colW - 9 * dp, top + barH);
            pBg.setColor(0xFF1E293B);
            c.drawRoundRect(bar, 6 * dp, 6 * dp, pBg);

            float hRaw = Math.min(1f, Math.max(0f, raw[i] / 4095f)) * barH;
            pBar.setColor(isBlack[i] ? 0xFF22C55E : 0xFF38BDF8);
            c.drawRect(bar.left, bar.bottom - hRaw, bar.right, bar.bottom, pBar);

            float yThr = bar.bottom - Math.min(1f, Math.max(0f, thr[i] / 4095f)) * barH;
            c.drawLine(bar.left - 3 * dp, yThr, bar.right + 3 * dp, yThr, pThr);

            // Hien thi nhan DEN / TRANG
            pBadge.setColor(isBlack[i] ? 0xFF4ADE80 : 0xFFE2E8F0);
            c.drawText(isBlack[i] ? "ĐEN" : "TRẮNG", x + colW / 2, top + barH + 17 * dp, pBadge);
            c.drawText(String.valueOf(raw[i]), x + colW / 2, top + barH + 34 * dp, pText);
            c.drawText("T:" + thr[i], x + colW / 2, top + barH + 49 * dp, pSmall);
        }

        // Thanh vi tri tam line
        float py = top + barH + 70 * dp;
        RectF track = new RectF(gap, py, w - gap, py + 14 * dp);
        pBg.setColor(0xFF1E293B);
        c.drawRoundRect(track, 7 * dp, 7 * dp, pBg);
        float cx = track.centerX();
        pThr.setColor(0xFF475569);
        c.drawLine(cx, track.top - 4 * dp, cx, track.bottom + 4 * dp, pThr);
        pThr.setColor(0xFFF59E0B);

        if (found) {
            float px = cx + (position / 1500f) * (track.width() / 2f - 10 * dp);
            pBar.setColor(Math.abs(position) < 320 ? 0xFF22C55E : 0xFFF59E0B);
            c.drawCircle(px, track.centerY(), 10 * dp, pBar);
            c.drawText("Vị trí line ĐEN: " + position, w / 2, py + 34 * dp, pText);
        } else {
            pSmall.setColor(0xFFFBBF24);
            c.drawText("TOÀN TRẮNG / KHÔNG THẤY LINE ĐEN", w / 2, py + 34 * dp, pSmall);
            pSmall.setColor(0xFF94A3B8);
        }
    }
}
