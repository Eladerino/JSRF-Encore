package io.github.eladerino.jsrfencore;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** The floating joystick's area: its two edges, and what is kept of them. */
public class StickAreaTest {
    private static final float E = 0.001f;

    private static StickArea area(float l, float r) {
        final StickArea a = new StickArea();
        a.suit(l, r);
        return a;
    }

    @Test
    public void followsThePictureUntilThePlayerChooses() {
        final StickArea a = area(0f, 0.2f);
        assertNull(a.text());
        a.suit(0f, 0.3f);
        assertEquals(0.3f, a.right(), E);
        a.drag(StickArea.RIGHT, 0.5f);
        a.suit(0f, 0.2f);
        assertEquals(0.5f, a.right(), E);
        a.reset();
        a.suit(0f, 0.2f);
        assertEquals(0.2f, a.right(), E);
        assertNull(a.text());
    }

    @Test
    public void aFingerTakesTheNearerEdge() {
        final StickArea a = area(0.2f, 0.6f);
        assertEquals(StickArea.LEFT, a.edgeAt(0f));
        assertEquals(StickArea.LEFT, a.edgeAt(0.35f));
        assertEquals(StickArea.RIGHT, a.edgeAt(0.45f));
        assertEquals(StickArea.RIGHT, a.edgeAt(1f));
    }

    @Test
    public void theEdgesStayInTheWindowAndApart() {
        final StickArea a = area(0.2f, 0.6f);
        a.drag(StickArea.LEFT, -1f);
        assertEquals(0f, a.left(), E);
        a.drag(StickArea.LEFT, 0.9f);
        assertEquals(0.6f - StickArea.LEAST, a.left(), E);
        a.drag(StickArea.RIGHT, 0f);
        assertEquals(0.6f, a.right(), E);
        a.drag(StickArea.RIGHT, 2f);
        assertEquals(1f, a.right(), E);
        assertTrue(a.contains(0.5f) && a.contains(1f));
        assertFalse(a.contains(0.4f));
    }

    @Test
    public void mirrored() {
        final StickArea a = new StickArea();
        a.load("0.1,0.4");
        a.mirror();
        assertEquals(0.6f, a.left(), E);
        assertEquals(0.9f, a.right(), E);
    }

    @Test
    public void keptAndReadBack() {
        final StickArea a = area(0f, 0.2f);
        a.drag(StickArea.RIGHT, 0.1f);  // (the narrowest)
        final StickArea b = new StickArea();
        b.load(a.text());
        assertEquals(a.text(), b.text());
        for (String bad : new String[] {null, "", "0.1", "a,b", "0.5,0.4", "-1,0.5", "0,2", "NaN,1"}) {
            b.load(bad);
            assertNull(bad, b.text());
        }
    }
}
