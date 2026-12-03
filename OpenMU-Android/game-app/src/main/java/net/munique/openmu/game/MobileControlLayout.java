package net.munique.openmu.game;

/** Geometry in pixels of the current Android content view, never of the physical panel. */
final class MobileControlLayout {
    final int left, top, right, bottom; // native surface margins
    final int railX, railY, button;

    private MobileControlLayout(int left, int top, int right, int bottom, int railX, int railY, int button) {
        this.left = left;
        this.top = top;
        this.right = right;
        this.bottom = bottom;
        this.railX = railX;
        this.railY = railY;
        this.button = button;
    }

    static MobileControlLayout fit(int width, int height, int safePercent,
            int insetLeft, int insetTop, int insetRight, int insetBottom, boolean leftHanded,
            int requestedButton, int gap, int minOuterX, int minOuterY) {
        width = Math.max(1, width);
        height = Math.max(1, height);
        int p = Math.max(0, Math.min(8, safePercent));
        int mx = Math.round(width * (p / 100f)), my = Math.round(height * (p / 100f));
        int l = Math.min(width - 1, Math.max(mx, insetLeft));
        int r = Math.min(width - 1 - l, Math.max(mx, insetRight));
        int t = Math.min(height - 1, Math.max(my, insetTop));
        int b = Math.min(height - 1 - t, Math.max(my, insetBottom));
        int railY = Math.max(t, minOuterY);
        int edge = Math.max(leftHanded ? l : r, minOuterX);
        int spacing = Math.max(0, gap);
        // Leave at least one pixel of drawable surface in a transitory tiny window.
        int roomX = width - (leftHanded ? r : l) - edge - spacing - 1;
        int roomY = (height - b - railY) / 2;
        int side = Math.max(0, Math.min(requestedButton, Math.min(roomX, roomY)));
        if (side == 0)
            return new MobileControlLayout(l, t, r, b, 0, 0, 0);
        int railX = leftHanded ? edge : width - edge - side;
        int strip = edge + side + spacing;
        return new MobileControlLayout(leftHanded ? strip : l, t, leftHanded ? r : strip, b, railX, railY, side);
    }
}
