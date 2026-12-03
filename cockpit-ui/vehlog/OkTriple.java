package local.vehlog;

/**
 * Counts presses of the steering-wheel OK button for the triple press that
 * opens the instrument menu. Each press arrives as its own "pressed" event,
 * even three inside one second (vehlog.log 02-03, RS3 8V2), so presses are
 * counted when they go down. A long press or a gap longer than WINDOW_MS
 * starts the count again. No car classes, so the host test can run it.
 * Java 1.2 level for J9.
 */
final class OkTriple {
    static final int PRESSES = 3;
    static final long WINDOW_MS = 1500L;

    private final long[] times = new long[PRESSES];
    private int count;

    /** One press went down at now; true when it is the third inside WINDOW_MS. */
    boolean press(long now) {
        if (count > 0 && now - times[count - 1] > WINDOW_MS) {
            count = 0;
        }
        if (count == PRESSES) {
            for (int i = 1; i < PRESSES; i++) {
                times[i - 1] = times[i];
            }
            count--;
        }
        times[count++] = now;
        if (count == PRESSES && now - times[0] <= WINDOW_MS) {
            count = 0;
            return true;
        }
        return false;
    }

    /** Forgets the presses so far (a long press, or a press that closed the menu). */
    void reset() {
        count = 0;
    }
}
