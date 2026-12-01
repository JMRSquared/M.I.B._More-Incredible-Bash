package local.vehlog;

import java.io.FileOutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.lang.reflect.Proxy;
import java.util.Vector;

import org.osgi.framework.BundleContext;
import org.osgi.framework.ServiceReference;

/**
 * Turning the steering-wheel roller while the cockpit shows its map: the
 * cockpit sends the steps over BAP (NavSD MapScale), and the BAP navigation
 * module hands them to the navigation's listener as setMapScale(steps)
 * (BAPIndicationHandlerNavi.processMapScaleSetGet on MHI2_ER_AU37x_P5169).
 *
 * The module keeps that listener in AbstractAppConnector.appServiceListener
 * of the CombiBAPServiceNavi service and only ever casts it to
 * CombiBAPServiceNaviListener. This puts a pass-through in front of it: every
 * call goes on to the navigation unchanged, except roller steps while the
 * instrument menu works (cluster_screen.sh keeps MENU_OK while it can show
 * it): those go on as setMapScale(0), so the navigation still answers the
 * cockpit (CombiBAPListener.setMapScale zooms only for n != 0 and always
 * sends the status) but the map behind does not zoom.
 *
 * PEEK_FILE holds "<events> <position>". cluster_screen.sh opens the menu on
 * a new event and closes it MENU_MS after the last; vehlog-dash shows the
 * page at <position>. The first step opens the menu on the page last seen;
 * steps in the next SETTLE_MS (while the menu appears) keep it open without
 * moving; after that each step moves one page in its direction.
 *
 * The field is written directly: the public setter also tells the BAP
 * module the service changed, which would resync the cockpit.
 *
 * Anything unexpected and nothing is changed. Java 1.2 level for J9.
 */
final class ScrollPeek implements InvocationHandler {
    private static final String SERVICE = "de.audi.atip.interapp.combi.bap.navi.CombiBAPServiceNavi";
    private static final String LISTENER = "de.audi.atip.interapp.combi.bap.navi.CombiBAPServiceNaviListener";
    private static final String FIELD = "appServiceListener";
    static final String PEEK_FILE = "/tmp/clustermap_peek";
    static final String MENU_OK = "/tmp/clustermap_menu_ok";
    static final long MENU_MS = 5000L;
    static final long SETTLE_MS = 1200L;

    private static Object installed;
    private static long lastCheck;
    private static int checks;
    private static int wraps;
    private static int steps;
    private static int lastSteps;
    private static int position;
    private static long lastStepMs;
    private static long openedMs;
    private static int swallowed;
    private static String state = "not started";
    private static String lastLogged = "";

    private final Object target;

    private ScrollPeek(Object target) {
        this.target = target;
    }

    /** Every 4 s until wrapped, then every 15 s to see the navigation has not set its listener again. */
    static boolean due(long now) {
        if (checks >= 400 && installed == null) {
            return false;
        }
        return now - lastCheck >= (installed == null ? 4000L : 15000L);
    }

    static void tick(BundleContext bc, long now) {
        lastCheck = now;
        checks++;
        if (bc == null) {
            return;
        }
        try {
            ServiceReference ref = bc.getServiceReference(SERVICE);
            if (ref == null) {
                note("no " + SERVICE + " yet");
                return;
            }
            Object connector = bc.getService(ref);
            if (connector == null) {
                note("service not available yet");
                return;
            }
            Field f = findField(connector.getClass(), FIELD);
            if (f == null) {
                note("no field " + FIELD + " in " + connector.getClass().getName());
                return;
            }
            f.setAccessible(true);
            Object cur = f.get(connector);
            if (cur == null) {
                note("navigation listener not set yet");
                return;
            }
            if (cur == installed) {
                return;
            }
            if (Proxy.isProxyClass(cur.getClass()) && Proxy.getInvocationHandler(cur) instanceof ScrollPeek) {
                installed = cur;
                return;
            }
            Class[] ifs = publicInterfaces(cur.getClass());
            boolean hasListener = false;
            for (int i = 0; i < ifs.length; i++) {
                if (ifs[i].getName().equals(LISTENER)) {
                    hasListener = true;
                }
            }
            if (!hasListener || !f.getType().isAssignableFrom(ifs[0])) {
                note("navigation listener " + cur.getClass().getName() + " is not a " + LISTENER);
                return;
            }
            Object proxy = Proxy.newProxyInstance(cur.getClass().getClassLoader(), ifs, new ScrollPeek(cur));
            f.set(connector, proxy);
            installed = proxy;
            wraps++;
            state = "roller watched";
            VehLog.line("peek: watching the roller (wrap " + wraps + ", " + ifs.length + " interfaces, around "
                    + cur.getClass().getName() + ")");
        } catch (Throwable t) {
            note("failed: " + t);
        }
    }

    private static void note(String s) {
        state = s;
        if (!s.equals(lastLogged)) {
            lastLogged = s;
            VehLog.line("peek: " + s);
        }
    }

    private static Field findField(Class c, String name) {
        for (Class k = c; k != null; k = k.getSuperclass()) {
            Field[] fs = k.getDeclaredFields();
            for (int i = 0; i < fs.length; i++) {
                if (fs[i].getName().equals(name)) {
                    return fs[i];
                }
            }
        }
        return null;
    }

    /** Public interfaces of the class and its superclasses; the BAP listener interface first. */
    private static Class[] publicInterfaces(Class c) {
        Vector v = new Vector();
        for (Class k = c; k != null; k = k.getSuperclass()) {
            addInterfaces(k.getInterfaces(), v);
        }
        Class[] out = new Class[v.size()];
        int n = 0;
        for (int i = 0; i < v.size(); i++) {
            Class ic = (Class) v.elementAt(i);
            if (ic.getName().equals(LISTENER)) {
                out[n++] = ic;
            }
        }
        for (int i = 0; i < v.size(); i++) {
            Class ic = (Class) v.elementAt(i);
            if (!ic.getName().equals(LISTENER)) {
                out[n++] = ic;
            }
        }
        return out;
    }

    private static void addInterfaces(Class[] ifs, Vector v) {
        for (int i = 0; i < ifs.length; i++) {
            if (Modifier.isPublic(ifs[i].getModifiers()) && !v.contains(ifs[i])) {
                v.addElement(ifs[i]);
                addInterfaces(ifs[i].getInterfaces(), v);
            }
        }
    }

    public Object invoke(Object proxy, Method m, Object[] args) throws Throwable {
        if (args != null && args.length == 1 && m.getName().equals("setMapScale")) {
            boolean menu = false;
            try {
                menu = rolled(((Integer) args[0]).intValue(), System.currentTimeMillis(),
                        new java.io.File(MENU_OK).exists());
            } catch (Throwable ignored) {
            }
            if (menu) {
                // The navigation must still answer the cockpit: setMapScale(0)
                // sends the MapScale status without zooming. Dropping the call
                // left the cockpit without a reply; it repeated the request
                // (extra page jumps) and then stopped sending roller steps.
                swallowed++;
                args = new Object[] { new Integer(0) };
            }
        }
        try {
            return m.invoke(target, args);
        } catch (InvocationTargetException e) {
            throw e.getTargetException();
        }
    }

    /** Records one roller event; true when the instrument menu takes it (the map must not zoom). */
    static boolean rolled(int n, long now, boolean menuOk) {
        boolean open = lastStepMs != 0L && now - lastStepMs >= 0L && now - lastStepMs < MENU_MS;
        if (!open) {
            openedMs = now;
            VehLog.line("peek: roller turned (" + n + "), menu " + (menuOk ? "open" : "not available") + " on page "
                    + position);
        } else if (now - openedMs >= SETTLE_MS && n != 0) {
            position += n > 0 ? 1 : -1;
        }
        lastStepMs = now;
        steps++;
        lastSteps = n;
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(PEEK_FILE);
            out.write((steps + " " + position + "\n").getBytes("ISO-8859-1"));
        } catch (Throwable ignored) {
        } finally {
            if (out != null) {
                try {
                    out.close();
                } catch (Throwable ignored) {
                }
            }
        }
        return menuOk;
    }

    static String stats() {
        return "peek: " + state + " wraps=" + wraps + " rollerEvents=" + steps + " lastSteps=" + lastSteps
                + " page=" + position + " answeredWithoutZoom=" + swallowed;
    }
}
