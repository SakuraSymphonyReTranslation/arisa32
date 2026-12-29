package org.dc4engine;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.os.SystemClock;
import android.view.Gravity;
import android.widget.FrameLayout;
import android.widget.TextView;

final class BridgePingMeter extends TextView {
    static final String PREFERENCE = "showBridgePing";
    private static final int GREEN = 0xff63e6a2, ORANGE = 0xffffad52, RED = 0xffff727a;
    private final Paint signal = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Arisa32Activity host;
    private final BridgePing ping;
    private final Runnable refresh = this::refresh;
    private int displayed = Integer.MIN_VALUE;

    BridgePingMeter(Arisa32Activity host, BridgePing ping) {
        super(host);
        this.host = host;
        this.ping = ping;
        signal.setStrokeCap(Paint.Cap.ROUND);
        signal.setStrokeWidth(1.8f * getResources().getDisplayMetrics().density);
        setVisibility(GONE);
        setBackground(ArisaUi.shape(host, 0xf00c121c, 5));
        setTextDirection(TEXT_DIRECTION_LTR);
        setTextColor(ArisaUi.TEXT);
        setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        setTextSize(12);
        setFontFeatureSettings("tnum");
        setIncludeFontPadding(false);
        setSingleLine();
        setGravity(Gravity.CENTER_VERTICAL | Gravity.RIGHT);
        setMinHeight(dp(24));
        setPadding(dp(29), dp(4), dp(7), dp(4));
        setMinWidth(dp(36) + (int) Math.ceil(getPaint().measureText("888 ms")));
        setLayoutParams(new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.RIGHT));
    }

    private int dp(int value) { return ArisaUi.dp(host, value); }

    void position(int right, int bottom) {
        FrameLayout.LayoutParams p = (FrameLayout.LayoutParams) getLayoutParams();
        if (p.rightMargin == right && p.bottomMargin == bottom) return;
        p.rightMargin = right;
        p.bottomMargin = bottom;
        setLayoutParams(p);
    }

    void setActive(boolean active) {
        if (active == (getVisibility() == VISIBLE)) return;
        ping.setVisible(active, SystemClock.elapsedRealtime());
        setVisibility(active ? VISIBLE : GONE);
        removeCallbacks(refresh);
        if (active) refresh();
    }

    @Override protected void onDetachedFromWindow() {
        setActive(false);
        super.onDetachedFromWindow();
    }

    private void refresh() {
        int ms = ping.reading(SystemClock.elapsedRealtime());
        if (displayed != ms) {
            displayed = ms;
            String label = ms >= 0 ? ms + " ms" : ms == BridgePing.STALE ? "-- ms" : "… ms";
            setText(label);
            setContentDescription(ms == BridgePing.STALE
                    ? host.tr("PC not responding", "PC belum merespons", "PCの応答がありません")
                    : ms == BridgePing.WAITING ? host.tr("Measuring ping", "Mengukur ping", "Pingを測定中")
                    : "Ping " + label);
        }
        postDelayed(refresh, 500);
    }

    @Override protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        int bars = BridgePing.bars(displayed);
        int color = bars == 3 ? GREEN : bars == 2 ? ORANGE : RED;
        float unit = getResources().getDisplayMetrics().density;
        float x = 15 * unit, y = getHeight() / 2f + 5 * unit;
        signal.setStyle(Paint.Style.FILL);
        signal.setColor(bars == 0 ? ArisaUi.MUTED : color);
        canvas.drawCircle(x, y, 1.45f * unit, signal);
        signal.setStyle(Paint.Style.STROKE);
        for (int i = 0; i < 3; ++i) {
            float radius = (4.1f + 3.45f * i) * unit;
            signal.setColor(i < bars ? color : ArisaUi.MUTED);
            canvas.drawArc(x - radius, y - radius, x + radius, y + radius, 225, 90, false, signal);
        }
        if (displayed == BridgePing.STALE) {
            signal.setColor(RED);
            canvas.drawLine(x - 7 * unit, y, x + 7 * unit, y - 12 * unit, signal);
        }
    }
}
