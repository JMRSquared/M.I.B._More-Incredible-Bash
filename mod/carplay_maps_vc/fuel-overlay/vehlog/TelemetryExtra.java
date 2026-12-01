package local.vehlog;

import java.io.File;
import java.io.FileOutputStream;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;

import org.dsi.ifc.base.DSIBase;
import org.dsi.ifc.base.DSIListener;
import org.osgi.framework.BundleContext;
import org.osgi.framework.ServiceReference;

/**
 * Subscribes to DSIPowerManagement (power state + clamp signal + BEM) and
 * DSIKeyPanel (steering-wheel OK long press switches the cockpit between the
 * car's map and CarPlay; the vehicle screen only shows on a roller turn, see
 * ScrollPeek).
 * Uses java.lang.reflect.Proxy so it stays firmware-portable across MIB2 trains.
 * Java 1.2 level for J9.
 */
final class TelemetryExtra implements InvocationHandler {
    private static final String DSI_POWER = "org.dsi.ifc.powermanagement.DSIPowerManagement";
    private static final String DSI_KEYPANEL = "org.dsi.ifc.keypanel.DSIKeyPanel";
    private static final int ATTR_POWERMANAGEMENTSTATE = 1;
    private static final int ATTR_BEMSTATE = 3;
    private static final int ATTR_CLAMPSIGNAL = 4;
    private static final int ATTR_KEY2 = 25;

    private static final int KBD_MFW = 4;
    private static final int KBD_MFW_3GP = 8;
    private static final int KEY_MFW_ROLLER_LEFT = 40;
    private static final int KST_LONGPRESSED = 3;

    /* cluster_screen.sh shows the screen named in MODE_FILE: native or carplay. */
    private static final String MODE_FILE = "/tmp/clustermap_mode";
    private static final String MODE_TMP = "/tmp/clustermap_mode.tmp";
    private static final String CARPLAY_UP = "/tmp/clustermap_carplay_up";
    private static final long TOGGLE_DEBOUNCE_MS = 1500L;

    private static boolean powerDone;
    private static boolean keyDone;
    private static long lastToggleMs;
    private static int keyEvents;

    private final String tag;

    private TelemetryExtra(String tag) {
        this.tag = tag;
    }

    static boolean needsContext() {
        return !powerDone || !keyDone;
    }

    static void tick(BundleContext bc) {
        if (bc == null) {
            return;
        }
        if (!powerDone) {
            powerDone = subscribe(bc, DSI_POWER,
                    new int[] {ATTR_POWERMANAGEMENTSTATE, ATTR_BEMSTATE, ATTR_CLAMPSIGNAL}, "power");
        }
        if (!keyDone) {
            keyDone = subscribe(bc, DSI_KEYPANEL, new int[] {ATTR_KEY2}, "keypanel");
        }

    }

    private static boolean subscribe(BundleContext bc, String ifc, int[] attrs, String tag) {
        try {
            ServiceReference ref = bc.getServiceReference(ifc);
            if (ref == null) {
                return false;
            }
            Object service = bc.getService(ref);
            if (!(service instanceof DSIBase)) {
                return false;
            }
            Class listener = Class.forName(ifc + "Listener");
            Object proxy = Proxy.newProxyInstance(listener.getClassLoader(), new Class[] {listener},
                    new TelemetryExtra(tag));
            ((DSIBase) service).setNotification(attrs, (DSIListener) proxy);
            VehLog.line("extra: subscribed " + tag);
            return true;
        } catch (Throwable t) {
            VehLog.line("extra: " + tag + " failed: " + t);
            return true;
        }
    }

    public Object invoke(Object proxy, Method m, Object[] args) {
        try {
            String method = m.getName();
            if (method.equals("hashCode")) {
                return new Integer(System.identityHashCode(proxy));
            }
            if (method.equals("equals")) {
                return (args != null && args.length == 1 && args[0] == proxy) ? Boolean.TRUE : Boolean.FALSE;
            }
            if (method.equals("toString")) {
                return "TelemetryExtra(" + tag + ")";
            }
            if (tag.equals("power")) {
                handlePower(method, args);
            } else if (tag.equals("keypanel")) {
                handleKey(method, args);
            }
        } catch (Throwable t) {
            VehLog.lastError = "extra(" + tag + "): " + t;
        }
        return null;
    }

    private static void handlePower(String method, Object[] args) {
        if (args == null) {
            return;
        }
        if (method.equals("updatePowerManagementState") && args.length >= 3) {
            int state = ((Integer) args[0]).intValue();
            int valid = ((Integer) args[2]).intValue();
            if (valid == 1) {
                VehLog.powerState = state;
            }
        } else if (method.equals("updateClampSignal") && args.length >= 2) {
            Object cs = args[0];
            int valid = ((Integer) args[1]).intValue();
            if (cs != null && valid == 1) {
                VehLog.clampText = cs.toString();
                if (VehLog.powerState < 0 && cs instanceof org.dsi.ifc.powermanagement.ClampSignal) {
                    org.dsi.ifc.powermanagement.ClampSignal c = (org.dsi.ifc.powermanagement.ClampSignal) cs;
                    VehLog.powerState = c.clamp15 ? 1 : (c.clampS ? 2 : 0);
                }
            }
        } else if (method.equals("updateBEMState") && args.length >= 2) {
            int bem = ((Integer) args[0]).intValue();
            int valid = ((Integer) args[1]).intValue();
            if (valid == 1) {
                VehLog.bemState = bem;
            }
        }
    }

    private static void handleKey(String method, Object[] args) {
        if (!method.equals("updateKey2") || args == null || args.length < 5) {
            return;
        }
        int kbd = ((Integer) args[0]).intValue();
        int key = ((Integer) args[1]).intValue();
        int state = ((Integer) args[2]).intValue();
        int time = ((Integer) args[3]).intValue();
        int valid = ((Integer) args[4]).intValue();
        keyEvents++;
        if (state != 0 || keyEvents <= 30) {
            VehLog.line("key2: kbd=" + kbd + " key=" + key + " st=" + state + " t=" + time + " v=" + valid);
        }
        if (valid == 1 && (kbd == KBD_MFW || kbd == KBD_MFW_3GP)
                && key == KEY_MFW_ROLLER_LEFT && state == KST_LONGPRESSED) {
            long now = System.currentTimeMillis();
            if (now - lastToggleMs >= TOGGLE_DEBOUNCE_MS) {
                lastToggleMs = now;
                cycleScreen();
            }
        }
    }

    static String readMode() {
        try {
            java.io.FileInputStream in = new java.io.FileInputStream(MODE_FILE);
            try {
                byte[] buf = new byte[16];
                int len = in.read(buf);
                String m = len > 0 ? new String(buf, 0, len, "ISO-8859-1").trim() : "";
                if (m.equals("native") || m.equals("carplay")) {
                    return m;
                }
            } finally {
                in.close();
            }
        } catch (Throwable ignored) {
        }
        return "native";
    }

    /** The car's own map and CarPlay (when connected) take turns; the vehicle screen is never a mode. */
    static String nextMode(String cur, boolean carplayUp) {
        if (cur.equals("native") && carplayUp) {
            return "carplay";
        }
        return "native";
    }

    private static void cycleScreen() {
        try {
            String cur = readMode();
            String next = nextMode(cur, new File(CARPLAY_UP).exists());
            if (next.equals(cur)) {
                VehLog.line("OK long press: screen stays " + cur + " (CarPlay not connected)");
                return;
            }
            FileOutputStream out = new FileOutputStream(MODE_TMP);
            try {
                out.write((next + "\n").getBytes("ISO-8859-1"));
            } finally {
                out.close();
            }
            File f = new File(MODE_FILE);
            if (!new File(MODE_TMP).renameTo(f)) {
                f.delete();
                new File(MODE_TMP).renameTo(f);
            }
            VehLog.line("OK long press: screen " + cur + " -> " + next);
        } catch (Throwable t) {
            VehLog.line("screen switch failed: " + t);
        }
    }

    static String stats() {
        return "extra: power=" + powerDone + " keypanel=" + keyDone + " screen=" + readMode() + " keyEvents=" + keyEvents
                + " pwr=" + VehLog.powerState + " bem=" + VehLog.bemState;
    }
}
