package local.vehlog;

/**
 * The roller gesture that switches the cockpit between the car's map and
 * CarPlay: four single ticks in alternating directions, up-down-up-down (or
 * down-up-down-up: which sign the cockpit sends for up was not measured, and
 * either order is just as deliberate). Each tick must be one step and come
 * within GAP_MS of the one before; anything else starts the count again, so
 * ordinary zooming never switches. The map zooms in and out once each on the
 * way, which leaves it where it was. No car classes, so the host test can run
 * it. Java 1.2 level for J9.
 */
final class RollerWiggle {
    static final int TICKS = 4;
    static final long GAP_MS = 800L;

    private int count;
    private int lastSign;
    private long lastMs;

    /** One roller event of n steps at now; true when it completes the gesture. */
    boolean roll(int n, long now) {
        // The cockpit also sends 0-step events (vehlog.log: 530 of 807); they are not ticks.
        if (n == 0) {
            return false;
        }
        if (n != 1 && n != -1) {
            count = 0;
            return false;
        }
        if (count > 0 && (now - lastMs > GAP_MS || n == lastSign)) {
            count = 0;
        }
        count++;
        lastSign = n;
        lastMs = now;
        if (count == TICKS) {
            count = 0;
            return true;
        }
        return false;
    }

    /** Forgets the ticks so far (the menu took the roller). */
    void reset() {
        count = 0;
    }
}
