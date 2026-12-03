package net.munique.openmu.game;

import org.junit.Test;
import static org.junit.Assert.*;

public class MobileControlLayoutTest {
    @Test public void usesWindowDimensionsInsteadOfFullPanelWhenResized() {
        MobileControlLayout full = MobileControlLayout.fit(2400, 1080, 3, 0, 0, 0, 0, false, 80, 8, 16, 12);
        assertEquals(72, full.left);
        assertEquals(32, full.top);
        assertEquals(160, full.right);
        MobileControlLayout split = MobileControlLayout.fit(1000, 600, 3, 0, 0, 0, 0, false, 80, 8, 16, 12);
        assertEquals(30, split.left);
        assertEquals(18, split.top);
        assertEquals(118, split.right);
    }

    @Test public void asymmetricCutoutAndBarInsetsAreNotDoubledOrMirrored() {
        for (boolean left : new boolean[]{false, true}) {
            MobileControlLayout a = MobileControlLayout.fit(2400, 1080, 0, 115, 50, 20, 65, left, 96, 8, 16, 12);
            assertEquals(50, a.top);
            assertEquals(65, a.bottom);
            assertEquals(96, a.button);
            assertEquals(left ? 219 : 115, a.left);
            assertEquals(left ? 20 : 124, a.right);
            assertEquals(left ? 115 : 2284, a.railX);
            assertEquals(50, a.railY);
        }
    }

    @Test public void railAndSurfaceStayDisjointAcrossDensitiesRatiosAndSmallWindows() {
        int[][] surfaces = {{640,480}, {1280,720}, {2340,1080}, {1080,2340}, {2048,1536}, {3440,1440},
                            {3840,2160}, {640,320}, {250,120}, {70,50}, {1,1}};
        for (int[] v : surfaces) for (int density : new int[]{1,2,3,4})
        for (boolean left : new boolean[]{true,false}) for (int cutout : new int[]{0,32,90})
        for (int margin : new int[]{0,3,8}) {
            MobileControlLayout g = MobileControlLayout.fit(v[0], v[1], margin, cutout, 0, 0, 12, left,
                52*density, 4*density, 8*density, 6*density);
            assertTrue(g.left >= 0 && g.right >= 0 && g.left + g.right < v[0]);
            assertTrue(g.top >= 0 && g.bottom >= 0 && g.top + g.bottom < v[1]);
            if (g.button == 0) continue;
            assertTrue(g.railX >= Math.min(cutout, v[0]-1) && g.railX + g.button <= v[0]);
            assertTrue(g.railY >= g.top && g.railY + 2*g.button <= v[1] - g.bottom);
            assertTrue(left ? g.railX + g.button + 4*density <= g.left
                            : g.railX >= v[0] - g.right + 4*density);
        }
    }
}
