package local.vehlog;

/** Host test of the roller zoom message and its setting. */
public final class CarPlayZoomTest {
    private static void check(boolean ok, String what) {
        if (!ok) {
            throw new RuntimeException("FAILED: " + what);
        }
    }

    public static void main(String[] a) {
        byte[] m = CarPlayZoom.message(1);
        check(m.length == 8 && m[0] == 'M' && m[1] == 'Z' && m[2] == '0' && m[3] == '1', "header MZ01");
        check(m[4] == 0 && m[5] == 0 && m[6] == 0 && m[7] == 1, "+1 big-endian");
        m = CarPlayZoom.message(-1);
        check(m[4] == (byte) 0xff && m[5] == (byte) 0xff && m[6] == (byte) 0xff && m[7] == (byte) 0xff, "-1 big-endian");
        m = CarPlayZoom.message(300);
        check(m[6] == 1 && m[7] == 44, "300 big-endian");
        check(CarPlayZoom.parseSetting("").equals("on"), "default on");
        check(CarPlayZoom.parseSetting("mirror_layout=on\ncarplay_zoom=reverse\n").equals("reverse"), "reverse");
        check(CarPlayZoom.parseSetting("carplay_zoom=off").equals("off"), "off");
        check(CarPlayZoom.parseSetting("carplay_zoom=0\n").equals("off"), "0 is off");
        check(CarPlayZoom.parseSetting("#carplay_zoom=off\n").equals("on"), "commented line ignored");
        check(CarPlayZoom.parseSetting("carplay_zoom=off\ncarplay_zoom=on\n").equals("on"), "last line wins");
        // Off the car there is no /tmp/clustermap_mode saying carplay: the car's map keeps the step.
        check(!CarPlayZoom.forward(1, 0) || new java.io.File("/tmp/clustermap_mode").exists(), "no CarPlay screen, no forward");
        check(!CarPlayZoom.forward(0, 0), "0 steps never forwarded");
        System.out.println("CarPlayZoomTest: ALL TESTS PASSED");
    }
}
