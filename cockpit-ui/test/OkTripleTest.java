package local.vehlog;

/** Host test of the triple OK press that opens the instrument menu. */
public final class OkTripleTest {
    private static void check(boolean ok, String what) {
        if (!ok) {
            throw new RuntimeException("FAILED: " + what);
        }
    }

    public static void main(String[] a) {
        OkTriple t = new OkTriple();
        // Three quick presses open; the count then starts again.
        check(!t.press(0) && !t.press(300) && t.press(600), "three presses in 0.6 s");
        check(!t.press(700) && !t.press(900), "the count starts again after opening");
        // Presses spread over more than the window do not open.
        t.reset();
        check(!t.press(10000) && !t.press(11000) && !t.press(12000), "three presses over 2 s");
        // ...but the last three of a run do, when they fit in the window.
        check(t.press(12400), "presses 2 to 4 inside 1.5 s");
        // A long gap starts the count again.
        t.reset();
        check(!t.press(20000) && !t.press(20400) && !t.press(22000) && !t.press(22300), "gap of 1.6 s");
        check(t.press(22600), "three presses after the gap");
        // reset() forgets earlier presses (a long press, or the press that closed the menu).
        check(!t.press(30000) && !t.press(30200), "two presses");
        t.reset();
        check(!t.press(30400) && !t.press(30600), "two presses after reset");
        check(t.press(30800), "third press after reset");
        // Single presses never open.
        t.reset();
        for (long ms = 40000; ms < 60000; ms += 2000) {
            check(!t.press(ms), "single press at " + ms);
        }
        System.out.println("OkTripleTest: ALL TESTS PASSED");
    }
}
