package local.vehlog;

import java.io.File;
import java.io.FileInputStream;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;

/**
 * The steering-wheel roller zooms CarPlay's own cockpit map (an iPhone on the
 * cable) while the cockpit shows it, as it zooms the car's map otherwise.
 * Each roller step goes to the CarPlay hook in dio_manager as one datagram on
 * loopback UDP 19822, "MZ01" and the signed step count big-endian: the format
 * the hook already reads (mib-cluster-map's WheelZoom, after aberbic's
 * altscreen project). The hook turns positive steps into zoom out.
 *
 * Only while the cockpit's screen is carplay (/tmp/clustermap_mode) and the
 * cockpit map streams (/tmp/mibr-carplay111.state). A dongle's mirror cannot
 * zoom, so the roller stays with the car's map then. carplay_zoom= in
 * /mnt/persist/fueloverlay.conf: on (default), reverse or off.
 * Java 1.2 level for J9.
 */
final class CarPlayZoom {
    private static final String STATE = "/tmp/mibr-carplay111.state";
    private static final String MODE = "/tmp/clustermap_mode";
    private static final String CONF = "/mnt/persist/fueloverlay.conf";
    private static final int PORT = 19822;
    private static final int MAX_STEPS = 32;
    private static final long CONF_EVERY_MS = 30000L;

    private static DatagramSocket socket;
    private static InetAddress loopback;
    private static String setting = "on";
    private static long confReadMs = -CONF_EVERY_MS;
    private static int sent;
    private static int failed;
    private static String lastError = "";
    /** Why the last step stayed with the car's map; empty when CarPlay took it. */
    static String why = "";

    private CarPlayZoom() {
    }

    /** One roller event of n steps; true when CarPlay took it and the car's map must not zoom. */
    static synchronized boolean forward(int n, long now) {
        if (n == 0) {
            return false;
        }
        if (now - confReadMs >= CONF_EVERY_MS) {
            confReadMs = now;
            setting = readSetting();
        }
        if (setting.equals("off")) {
            why = "carplay_zoom=off";
            return false;
        }
        String mode = read(MODE, 32);
        if (mode == null || !mode.startsWith("carplay")) {
            why = "screen " + (mode == null ? "unset" : mode.trim());
            return false;
        }
        String state = read(STATE, 32);
        if (state == null || !state.startsWith("streaming")) {
            why = "CarPlay cockpit map " + (state == null ? "not open" : state.trim()) + " (a dongle's mirror cannot zoom)";
            return false;
        }
        why = "";
        int steps = setting.equals("reverse") ? -n : n;
        if (steps > MAX_STEPS) {
            steps = MAX_STEPS;
        }
        if (steps < -MAX_STEPS) {
            steps = -MAX_STEPS;
        }
        try {
            if (socket == null) {
                loopback = InetAddress.getByName("127.0.0.1");
                socket = new DatagramSocket();
            }
            socket.send(new DatagramPacket(message(steps), 8, loopback, PORT));
            sent++;
            if (sent <= 3) {
                VehLog.line("carplay zoom: " + steps + " steps to the CarPlay cockpit map (" + setting + ")");
            }
            return true;
        } catch (Throwable t) {
            failed++;
            lastError = String.valueOf(t);
            if (socket != null) {
                try {
                    socket.close();
                } catch (Throwable ignored) {
                }
                socket = null;
            }
            why = "send failed";
            VehLog.line("carplay zoom: send failed, the car's map zooms: " + t);
            return false;
        }
    }

    /** "MZ01" and the signed step count, big-endian. */
    static byte[] message(int steps) {
        byte[] b = new byte[8];
        b[0] = (byte) 'M';
        b[1] = (byte) 'Z';
        b[2] = (byte) '0';
        b[3] = (byte) '1';
        b[4] = (byte) (steps >> 24);
        b[5] = (byte) (steps >> 16);
        b[6] = (byte) (steps >> 8);
        b[7] = (byte) steps;
        return b;
    }

    /** The carplay_zoom= value of a settings file's text: on, reverse or off. */
    static String parseSetting(String text) {
        String v = "on";
        int at = 0;
        while (at < text.length()) {
            int end = text.indexOf('\n', at);
            if (end < 0) {
                end = text.length();
            }
            String line = text.substring(at, end).trim();
            if (line.startsWith("carplay_zoom=")) {
                String w = line.substring(13).trim();
                if (w.equals("off") || w.equals("0")) {
                    v = "off";
                } else if (w.equals("reverse")) {
                    v = "reverse";
                } else {
                    v = "on";
                }
            }
            at = end + 1;
        }
        return v;
    }

    private static String readSetting() {
        String text = read(CONF, 8192);
        return text == null ? "on" : parseSetting(text);
    }


    private static String read(String path, int max) {
        FileInputStream in = null;
        try {
            if (!new File(path).exists()) {
                return null;
            }
            in = new FileInputStream(path);
            byte[] b = new byte[max];
            int n = in.read(b);
            return n <= 0 ? "" : new String(b, 0, n, "ISO-8859-1");
        } catch (Throwable t) {
            return null;
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Throwable ignored) {
                }
            }
        }
    }

    static String stats() {
        return "carplay zoom: " + setting + " sent=" + sent + " failed=" + failed + (failed > 0 ? " last=" + lastError : "");
    }
}
