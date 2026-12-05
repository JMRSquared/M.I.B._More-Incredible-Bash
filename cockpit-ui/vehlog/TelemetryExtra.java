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
 * DSIKeyPanel (steering-wheel OK and BACK buttons). Three quick OK presses
 * open the instrument menu (OkTriple, ScrollPeek.open). With the menu open a
 * short press of OK or one press of BACK closes it and a long OK press moves
 * it to the next cockpit view. Three quick BACK presses with the menu shut
 * switch the cockpit between the car's map and CarPlay. Also keeps
 * the view file in step with the cockpit's VIEW button (cockpitPresentation).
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
    /* The BACK button (Constants.KEY_MFW_CANCEL); each press arrives as st=1, even five in one second (vehlog.log 03-x). */
    private static final int KEY_MFW_CANCEL = 41;
    private static final int KST_RELEASED = 0;
    private static final int KST_PRESSED = 1;
    private static final int KST_LONGPRESSED = 3;

    /* The cockpit view the menu and the CarPlay picture lay out for (cluster_view.h). */
    private static final String VIEW_FILE = "/mnt/persist/clustermap_view";
    private static final String VIEW_TMP = "/mnt/persist/clustermap_view.tmp";
    private static final String SMALL_VIEW_FILE = "/mnt/persist/clustermap_view_small";
    private static final String SMALL_VIEW_TMP = "/mnt/persist/clustermap_view_small.tmp";

    /* cluster_screen.sh shows the screen named in MODE_FILE: native or carplay. */
    private static final String MODE_FILE = "/tmp/clustermap_mode";
    private static final String CARPLAY_UP = "/tmp/clustermap_carplay_up";
    private static final long TOGGLE_DEBOUNCE_MS = 1500L;

    private static boolean powerDone;
    private static boolean keyDone;
    private static long lastToggleMs;
    private static int keyEvents;
    private static final OkTriple triple = new OkTriple();
    private static final OkTriple backTriple = new OkTriple();
    /* The press that opened the menu: its own release must not close it again. */
    private static boolean openedByThisPress;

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
        if (valid != 1 || (kbd != KBD_MFW && kbd != KBD_MFW_3GP)) {
            return;
        }
        if (key == KEY_MFW_CANCEL) {
            if (state == KST_PRESSED) {
                backPressed(System.currentTimeMillis());
            }
            return;
        }
        if (key != KEY_MFW_ROLLER_LEFT) {
            return;
        }
        int press = okPress(state);
        if (state == KST_PRESSED) {
            openedByThisPress = false;
            if (!ScrollPeek.isOpen() && triple.press(System.currentTimeMillis())) {
                openedByThisPress = ScrollPeek.open();
            }
            return;
        }
        if (press == OK_SHORT) {
            if (openedByThisPress) {
                openedByThisPress = false;
                return;
            }
            // A short press closes the instrument menu (always written, see ScrollPeek.close).
            if (ScrollPeek.close()) {
                triple.reset();
            }
            return;
        }
        if (press != OK_LONG) {
            return;
        }
        triple.reset();
        long now = System.currentTimeMillis();
        if (now - lastToggleMs < TOGGLE_DEBOUNCE_MS) {
            return;
        }
        lastToggleMs = now;
        if (ScrollPeek.isOpen()) {
            cycleView();
        }
    }

    /**
     * BACK closes the menu when it shows. With the menu shut, three quick
     * presses switch the cockpit between the car's map and CarPlay; the press
     * that closed the menu does not count towards them.
     */
    private static void backPressed(long now) {
        if (ScrollPeek.isOpen()) {
            if (ScrollPeek.close()) {
                VehLog.line("BACK pressed: menu closed");
            }
            backTriple.reset();
            triple.reset();
            return;
        }
        if (backTriple.press(now)) {
            cycleScreen("BACK pressed 3 times");
        }
    }

    static final int OK_NONE = 0;
    static final int OK_SHORT = 1;
    static final int OK_LONG = 2;
    private static boolean okDown;
    private static boolean okLong;

    /**
     * The OK button sends st=1 (pressed), st=3 once when held (long press),
     * then 4/5 while held, and st=0 on release (vehlog.log, RS3 8V2). A short
     * press is a release with no long press since the press.
     */
    static int okPress(int state) {
        if (state == KST_PRESSED) {
            okDown = true;
            okLong = false;
            return OK_NONE;
        }
        if (state == KST_LONGPRESSED) {
            okLong = true;
            return OK_LONG;
        }
        if (state == KST_RELEASED) {
            boolean shortPress = okDown && !okLong;
            okDown = false;
            okLong = false;
            return shortPress ? OK_SHORT : OK_NONE;
        }
        if (state > KST_LONGPRESSED) {
            okLong = true;
        }
        return OK_NONE;
    }

    /** The cockpit view after cur, for the long press while the menu shows. */
    static String nextView(String cur) {
        if (cur.equals("large")) {
            return "sport";
        }
        if (cur.equals("sport")) {
            return "classic";
        }
        return "large";
    }

    static String readView() {
        try {
            java.io.FileInputStream in = new java.io.FileInputStream(VIEW_FILE);
            try {
                byte[] buf = new byte[16];
                int len = in.read(buf);
                String v = len > 0 ? new String(buf, 0, len, "ISO-8859-1").trim() : "";
                if (v.startsWith("sport")) {
                    return "sport";
                }
                if (v.startsWith("classic")) {
                    return "classic";
                }
            } finally {
                in.close();
            }
        } catch (Throwable ignored) {
        }
        return "large";
    }

    /** The small view (sport or classic) the menu takes when the cockpit leaves its large map. */
    static String readSmallView() {
        try {
            java.io.FileInputStream in = new java.io.FileInputStream(SMALL_VIEW_FILE);
            try {
                byte[] buf = new byte[16];
                int len = in.read(buf);
                String v = len > 0 ? new String(buf, 0, len, "ISO-8859-1").trim() : "";
                if (v.startsWith("classic")) {
                    return "classic";
                }
            } finally {
                in.close();
            }
        } catch (Throwable ignored) {
        }
        return "sport";
    }

    /** The view file's value for the cockpit's map presentation. */
    static String viewFor(boolean largeMap, String small) {
        return largeMap ? "large" : small;
    }

    /**
     * The cockpit reports each VIEW press over BAP (NavSD Map_Presentation):
     * the navigation listener gets setMapPresentation(largeMapView,
     * leftSideMenuOpen, rightSideMenuOpen), only when it changes (vehlog.log
     * 02-02, RS3 8V2). Large map: the large view. Otherwise sport or classic,
     * which the cockpit does not tell apart: the one last chosen in GEM or by
     * holding OK (sport if never chosen). The file stays in /mnt/persist, so
     * the view is right after a restart as long as the cockpit keeps it.
     */
    static void cockpitPresentation(boolean largeMap, boolean leftMenu, boolean rightMenu) {
        try {
            String cur = readView();
            String next = viewFor(largeMap, readSmallView());
            VehLog.line("cockpit view: largeMap=" + largeMap + " leftMenu=" + leftMenu + " rightMenu=" + rightMenu
                    + ", menu view " + cur + " -> " + next);
            if (!next.equals(cur)) {
                writeAtomic(VIEW_FILE, VIEW_TMP, next);
            }
        } catch (Throwable t) {
            VehLog.line("cockpit view failed: " + t);
        }
    }

    /**
     * Holding OK while the menu shows moves it to the next view's visible
     * area, for when the cockpit's report is missed (it comes only on change).
     * A small view chosen this way is also kept as the one for the next VIEW
     * press. vehlog-dash and the CarPlay picture read the file within a second.
     */
    private static void cycleView() {
        try {
            String cur = readView();
            String next = nextView(cur);
            writeAtomic(VIEW_FILE, VIEW_TMP, next);
            if (!next.equals("large")) {
                writeAtomic(SMALL_VIEW_FILE, SMALL_VIEW_TMP, next);
            }
            VehLog.line("OK long press: menu view " + cur + " -> " + next);
        } catch (Throwable t) {
            VehLog.line("view switch failed: " + t);
        }
    }

    private static void writeAtomic(String path, String tmp, String value) throws java.io.IOException {
        FileOutputStream out = new FileOutputStream(tmp);
        try {
            out.write((value + "\n").getBytes("ISO-8859-1"));
        } finally {
            out.close();
        }
        File f = new File(path);
        if (!new File(tmp).renameTo(f)) {
            f.delete();
            new File(tmp).renameTo(f);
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

    /*
     * Asks cluster_screen.sh to switch between the car's map and CarPlay: it
     * owns MODE_FILE. A rename in /tmp fails on the car (/tmp is shared
     * memory), which left MODE_FILE missing and so always "native" (03-7), so
     * the request is a counter written in place, as PEEK_FILE is.
     */
    private static final String SWITCH_FILE = "/tmp/clustermap_switch";
    private static int switchCount;

    static void cycleScreen(String why) {
        if (switchCount == 0) {
            switchCount = (int) (System.currentTimeMillis() % 100000L) * 10;
        }
        switchCount++;
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(SWITCH_FILE);
            out.write((switchCount + "\n").getBytes("ISO-8859-1"));
            VehLog.line(why + ": screen switch asked (now " + readMode()
                    + (new File(CARPLAY_UP).exists() ? ", CarPlay connected)" : ", CarPlay not connected)"));
        } catch (Throwable t) {
            VehLog.line("screen switch failed: " + t);
        } finally {
            if (out != null) {
                try {
                    out.close();
                } catch (Throwable ignored) {
                }
            }
        }
    }

    static String stats() {
        return "extra: power=" + powerDone + " keypanel=" + keyDone + " screen=" + readMode() + " keyEvents=" + keyEvents
                + " pwr=" + VehLog.powerState + " bem=" + VehLog.bemState;
    }
}
