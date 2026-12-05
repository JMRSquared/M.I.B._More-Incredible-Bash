package local.vehlog;

/** Host test of the up-down-up-down roller gesture that switches the cockpit screen. */
public final class RollerWiggleTest {
    private static void check(boolean ok, String what) {
        if (!ok) {
            throw new RuntimeException("FAILED: " + what);
        }
    }

    public static void main(String[] a) {
        RollerWiggle w = new RollerWiggle();
        check(!w.roll(1, 0) && !w.roll(-1, 300) && !w.roll(1, 600) && w.roll(-1, 900), "up-down-up-down");
        check(!w.roll(-1, 5000) && !w.roll(1, 5300) && !w.roll(-1, 5600) && w.roll(1, 5900), "down-up-down-up");
        // 0-step events between ticks do not count and do not break the gesture.
        check(!w.roll(1, 10000) && !w.roll(0, 10100) && !w.roll(-1, 10300) && !w.roll(0, 10400)
                && !w.roll(1, 10600) && w.roll(-1, 10900), "with 0-step events");
        // Zooming one way never switches.
        w.reset();
        for (long ms = 20000; ms < 22000; ms += 200) {
            check(!w.roll(1, ms), "ticks up at " + ms);
        }
        // A tick in the same direction starts again; that tick is the first of a new gesture.
        w.reset();
        check(!w.roll(1, 30000) && !w.roll(-1, 30300) && !w.roll(-1, 30600), "repeat breaks it");
        check(!w.roll(1, 30900) && !w.roll(-1, 31200) && w.roll(1, 31500), "new gesture from the repeat");
        // A gap over 800 ms starts again.
        w.reset();
        check(!w.roll(1, 40000) && !w.roll(-1, 40300) && !w.roll(1, 41200), "gap breaks it");
        check(!w.roll(-1, 41500) && !w.roll(1, 41800) && w.roll(-1, 42100), "new gesture after the gap");
        // A fast two-step roll starts again.
        w.reset();
        check(!w.roll(1, 50000) && !w.roll(-1, 50200) && !w.roll(2, 50400) && !w.roll(-1, 50600), "two steps break it");
        // After a switch the count starts from nothing.
        w.reset();
        check(!w.roll(1, 60000) && !w.roll(-1, 60200) && !w.roll(1, 60400) && w.roll(-1, 60600), "switch");
        check(!w.roll(1, 60800), "no second switch from one more tick");
        System.out.println("RollerWiggleTest: ALL TESTS PASSED");
    }
}
