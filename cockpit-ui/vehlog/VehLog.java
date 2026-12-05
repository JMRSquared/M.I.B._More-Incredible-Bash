package local.vehlog;

import java.io.File;
import java.io.FileOutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;

import org.dsi.ifc.base.DSIBase;
import org.osgi.framework.BundleContext;
import org.osgi.framework.ServiceReference;

/**
 * VehLog 1.2-au37x: read-only vehicle telemetry logger & key listener for MHI2.
 * Supports Audi AU37x (P5169) and AU57x via multi-source BundleContext lookup.
 * Writes /tmp/vehlog_telemetry (raw candidate values) for vehlog-dash.
 * Java 1.2 level for J9: no StringBuilder, no boxing, no class literals.
 */
public final class VehLog implements Runnable {
    static final String VERSION = "1.2-au37x";
    private static final long LISTEN_TRY_MS = 15L * 60L * 1000L;
    private static final String FLAG_PENDING = "/mnt/persist/vehlog_pending";
    private static final String FLAG_LOADED = "/mnt/persist/vehlog_loaded";
    private static final String OFF = "/tmp/vehlog-off";
    private static final String LOG = "/mnt/persist/vehlog.log";
    private static final String SPEED_FILE = "/tmp/vehlog_speed";
    private static final String TELEMETRY_FILE = "/tmp/vehlog_telemetry";
    private static final long MAX_BYTES = 524288L;
    private static final long CONFIRM_AFTER_MS = 90000L;
    private static final long FIRST_WAIT_MS = 20000L;

    private static final String DSI_KOMBI = "org.dsi.ifc.carkombi.DSICarKombi";
    private static final String DSI_VEHICLE = "org.dsi.ifc.carvehiclestates.DSICarVehicleStates";
    private static final int ATTR_BCVIEWOPTIONS = 4;
    private static final int ATTR_BCCURRENTRANGE1 = 8;
    private static final int ATTR_BCSHORTTERMAVERAGECONSUMPTION1 = 11;
    private static final int ATTR_BCLONGTERMAVERAGECONSUMPTION1 = 14;
    private static final int ATTR_BCTANKLEVEL1 = 23;
    private static final int ATTR_BCTANKLEVEL2 = 24;
    private static final int ATTR_BCREFUELVOLUME1 = 25;
    private static final int ATTR_BCREFUELVOLUME2 = 26;
    private static final int ATTR_BCOILTEMPERATURE = 30;
    private static final int ATTR_BCCOOLANTTEMPERATURE = 63;
    private static final int ATTR_BCOILTEMPERATUREVALUE = 64;

    private static final int ATTR_OILLEVELDATA = 2;
    private static final int ATTR_DYNAMICVEHICLEINFOHIGHFREQUENT = 14;
    private static final int ATTR_DYNAMICVEHICLEINFOMIDFREQUENT = 15;
    private static final int ATTR_SEMISTATICVEHICLEDATA = 17;

    private static final Object LOCK = new Object();
    private static boolean started;
    private static String bcSource = null;

    static volatile String oil = "-";
    static volatile String coolant = "-";
    static volatile String speed = "-";
    static volatile String realSpeed = "-";
    static volatile int rpm = -1;
    static volatile String oilView = "-";
    static volatile String oilSetting = "-";
    static volatile String tankText = "-";
    static volatile String oilLevelText = "-";
    static volatile String clampText = "-";
    static volatile String battVText = "-";
    static volatile int powerState = -1;
    static volatile int bemState = -1;
    static volatile int viewCount;
    static volatile int oilCount;
    static volatile int coolantCount;
    static volatile int dynCount;
    static volatile String lastError = null;

    private static final StringBuffer pending = new StringBuffer();
    private static long written;
    private static boolean full;

    private VehLog() {
    }

    public static void kick() {
        try {
            synchronized (LOCK) {
                if (started) {
                    return;
                }
                started = true;
            }
            if (new File(OFF).exists()) {
                return;
            }
            Thread t = new Thread(new VehLog(), "VehLog");
            t.setDaemon(true);
            t.setPriority(Thread.MIN_PRIORITY);
            t.start();
        } catch (Throwable t) {
            // nothing, HMI goes on as stock
        }
    }

    public void run() {
        try {
            long t0 = System.currentTimeMillis();
            sleep(FIRST_WAIT_MS);
            line("start VehLog " + VERSION);
            boolean kombi = false;
            boolean vehicle = false;
            boolean confirmed = false;
            int tries = 0;
            int catalogTries = 0;
            int streetTries = 0;
            boolean streetStarted = false;
            String last = "";
            long lastLine = 0L;
            long lastStats = 0L;
            while (true) {
                if (new File(OFF).exists()) {
                    line("off switch found, stopping");
                    Catalog.write(true);
                    Trace.tick(Long.MAX_VALUE);
                    Listen.shutdown();
                    flush();
                    return;
                }
                long now = System.currentTimeMillis();
                if (!confirmed && now - t0 >= CONFIRM_AFTER_MS) {
                    confirmed = true;
                    confirm();
                }
                BundleContext bc = null;
                if ((!kombi || !vehicle || TelemetryExtra.needsContext()) && tries < 90) {
                    tries++;
                    bc = bundleContext();
                    if (bc != null) {
                        if (!kombi) {
                            kombi = subscribe(bc, DSI_KOMBI,
                                    new int[] {ATTR_BCVIEWOPTIONS, ATTR_BCOILTEMPERATURE, ATTR_BCCOOLANTTEMPERATURE,
                                            ATTR_BCOILTEMPERATUREVALUE, ATTR_BCCURRENTRANGE1,
                                            ATTR_BCLONGTERMAVERAGECONSUMPTION1, ATTR_BCSHORTTERMAVERAGECONSUMPTION1,
                                            ATTR_BCTANKLEVEL1, ATTR_BCTANKLEVEL2,
                                            ATTR_BCREFUELVOLUME1, ATTR_BCREFUELVOLUME2},
                                    new KombiListener());
                        }
                        if (!vehicle) {
                            vehicle = subscribe(bc, DSI_VEHICLE,
                                    new int[] {ATTR_OILLEVELDATA, ATTR_DYNAMICVEHICLEINFOHIGHFREQUENT,
                                            ATTR_DYNAMICVEHICLEINFOMIDFREQUENT, ATTR_SEMISTATICVEHICLEDATA},
                                    new VehicleListener());
                        }
                        TelemetryExtra.tick(bc);
                    }
                    if (tries == 90 && (!kombi || !vehicle)) {
                        line("gave up subscribing: kombi=" + kombi + " vehicle=" + vehicle);
                    }
                }
                if (kombi && vehicle && catalogTries < 30) {
                    catalogTries++;
                    if (bc == null) {
                        bc = bundleContext();
                    }
                    if (bc != null && Catalog.subscribeAll(bc) >= Catalog.SERVICES.length) {
                        catalogTries = 30;
                    }
                }
                if (kombi && vehicle && !streetStarted && streetTries < 30) {
                    streetTries++;
                    if (bc == null) {
                        bc = bundleContext();
                    }
                    if (bc != null) {
                        streetStarted = StreetBlank.start(bc);
                    }
                }
                ExlapProbe.maybeStart(now - t0);
                if (ScrollPeek.due(now)) {
                    if (bc == null) {
                        bc = bundleContext();
                    }
                    ScrollPeek.tick(bc, now);
                }
                if (kombi && vehicle) {
                    BundleContext lbc = (Listen.needsContext() && now - t0 < LISTEN_TRY_MS)
                            ? (bc != null ? bc : bundleContext()) : null;
                    Listen.tick(lbc, now);
                }
                Catalog.write(false);
                Trace.tick(now);
                String err = lastError;
                if (err != null) {
                    lastError = null;
                    line("listener error: " + err);
                }
                String values = "oil=" + oil + " oilX10=" + oilTempX10 + " oilLvl=" + oilLevelText
                        + " batt=" + battVText + " pwr=" + powerState
                        + " speed=" + speed + " rpm=" + rpm
                        + " | range=" + rangeKm + " cons=" + consTenths
                        + " | coolant=" + coolant + " gbx=" + gearboxRaw;
                if (!values.equals(last) || now - lastLine >= 30000L) {
                    last = values;
                    lastLine = now;
                    line(values);
                }
                if (now - lastStats >= 60000L) {
                    lastStats = now;
                    line("updates so far: oil=" + oilCount + " coolant=" + coolantCount + " dyn=" + dynCount + " view=" + viewCount);
                    line(TelemetryExtra.stats());
                    line(ScrollPeek.stats());
                    line(CarPlayZoom.stats());
                    line(ExlapProbe.stats());
                    line(Listen.stats());
                    line(Fuel.stats());
                    line("dyn raw: " + dynRaw);
                    line("dyn mid raw: " + dynMidRaw);
                    flush();
                }
                writeSpeed();
                writeTelemetry();
                if (pending.length() > 2048) {
                    flush();
                }
                sleep(2000L);
            }
        } catch (Throwable t) {
            try {
                line("stopped: " + t);
                flush();
            } catch (Throwable ignored) {
            }
        }
    }

    /** Multi-firmware OSGi BundleContext discovery (AU37x_P5169 + AU57x). */
    private static BundleContext bundleContext() {
        BundleContext bc;
        bc = bcFromFrameworkMethod("de.audi.tuner.app.Utilities", "getFramework");
        if (bc != null) {
            return bc;
        }
        bc = bcFromFrameworkMethod("de.audi.app.car.MenuCtrl", "getFramework");
        if (bc != null) {
            return bc;
        }
        bc = bcFromDirectField("de.esolutions.fw.dsi.AdapterActivator", "bundleContext");
        if (bc != null) {
            return bc;
        }
        bc = bcFromFrameworkField("de.audi.atip.timer.TimerDispatcher", "framework");
        if (bc != null) {
            return bc;
        }
        bc = bcFromFrameworkField("de.esolutions.hmi.widgets.audi.base.AbstractWidget", "framework");
        if (bc != null) {
            return bc;
        }
        bc = bcFromFrameworkField("de.audi.app.combi.bap.fw.CombiModelAccess", "frameworkAccess");
        if (bc != null) {
            return bc;
        }
        note("no framework yet (tried Utilities, MenuCtrl, AdapterActivator, TimerDispatcher, AbstractWidget, CombiModelAccess)");
        return null;
    }

    private static BundleContext bcFromFrameworkMethod(String className, String methodName) {
        try {
            Class cls = Class.forName(className);
            Object fw = cls.getMethod(methodName, new Class[0]).invoke(null, new Object[0]);
            return bcFromFrameworkObj(fw, className + "." + methodName + "()");
        } catch (Throwable ignored) {
            return null;
        }
    }

    private static BundleContext bcFromFrameworkField(String className, String fieldName) {
        try {
            Class cls = Class.forName(className);
            Field f = cls.getDeclaredField(fieldName);
            f.setAccessible(true);
            Object fw = f.get(null);
            return bcFromFrameworkObj(fw, className + "." + fieldName);
        } catch (Throwable ignored) {
            return null;
        }
    }

    private static BundleContext bcFromDirectField(String className, String fieldName) {
        try {
            Class cls = Class.forName(className);
            Field f = cls.getDeclaredField(fieldName);
            f.setAccessible(true);
            Object obj = f.get(null);
            if (obj instanceof BundleContext) {
                if (bcSource == null) {
                    bcSource = className + "." + fieldName;
                    line("bundleContext acquired from " + bcSource);
                }
                return (BundleContext) obj;
            }
        } catch (Throwable ignored) {
        }
        return null;
    }

    private static BundleContext bcFromFrameworkObj(Object fw, String label) {
        if (fw == null) {
            return null;
        }
        try {
            Class access = Class.forName("de.audi.atip.base.IFrameworkAccess");
            Method m = access.getMethod("getBundleCxt", new Class[0]);
            Object bc = m.invoke(fw, new Object[0]);
            if (bc instanceof BundleContext) {
                if (bcSource == null) {
                    bcSource = label;
                    line("bundleContext acquired from " + bcSource);
                }
                return (BundleContext) bc;
            }
        } catch (Throwable ignored) {
        }
        return null;
    }

    private static boolean subscribe(BundleContext bc, String name, int[] attrs, Object listener) {
        try {
            ServiceReference ref = bc.getServiceReference(name);
            if (ref == null) {
                return false;
            }
            Object service = bc.getService(ref);
            if (!(service instanceof DSIBase)) {
                return false;
            }
            ((DSIBase) service).setNotification(attrs, (org.dsi.ifc.base.DSIListener) listener);
            line("subscribed " + name);
            return true;
        } catch (Throwable t) {
            line("subscribe " + name + " failed: " + t);
            return false;
        }
    }

    private static void confirm() {
        try {
            new File(FLAG_PENDING).delete();
            FileOutputStream out = new FileOutputStream(FLAG_LOADED);
            out.close();
            line("boot guard confirmed");
        } catch (Throwable t) {
            line("boot guard confirm failed: " + t);
        }
        rearm("TOUCHCURSOR", "/mnt/persist/touchcursor", TC_REARMS);
        rearm("JOKERBTN", "/mnt/persist/jokerbtn", JB_REARMS);
    }

    private static final String TC_REARMS = "/mnt/persist/vehlog_tc_rearms";
    private static final String JB_REARMS = "/mnt/persist/vehlog_jb_rearms";
    private static final int MAX_REARMS = 3;

    private static void rearm(String name, String flag, String countFile) {
        try {
            String disabledFlag = flag + "_disabled";
            boolean disabled = new File(disabledFlag).exists();
            int n = readInt(countFile);
            if (!disabled) {
                if (n != 0 && !new File(flag + "_pending").exists()) {
                    writeInt(countFile, 0);
                    line(name + " ok again, re-arm count reset");
                }
                return;
            }
            if (n >= MAX_REARMS) {
                line(name + " is disabled and was re-armed " + n + " times in a row, leaving it off");
                return;
            }
            writeInt(countFile, n + 1);
            if (new File(disabledFlag).delete()) {
                line(name + " was disabled by its boot guard, re-armed (" + (n + 1) + "/" + MAX_REARMS + ")");
            } else {
                line(name + " re-arm failed, could not delete " + disabledFlag);
            }
        } catch (Throwable t) {
            line(name + " re-arm error: " + t);
        }
    }

    private static int readInt(String path) {
        try {
            java.io.FileInputStream in = new java.io.FileInputStream(path);
            try {
                byte[] b = new byte[16];
                int len = in.read(b);
                return len > 0 ? Integer.parseInt(new String(b, 0, len, "ISO-8859-1").trim()) : 0;
            } finally {
                in.close();
            }
        } catch (Throwable t) {
            return 0;
        }
    }

    private static void writeInt(String path, int v) throws java.io.IOException {
        FileOutputStream out = new FileOutputStream(path);
        try {
            out.write(String.valueOf(v).getBytes("ISO-8859-1"));
        } finally {
            out.close();
        }
    }

    private static String lastNote = null;

    private static void note(String s) {
        if (!s.equals(lastNote)) {
            lastNote = s;
            line(s);
        }
    }

    static void line(String s) {
        synchronized (pending) {
            pending.append(System.currentTimeMillis() / 1000L).append(' ').append(s).append('\n');
        }
    }

    private static void flush() {
        String data;
        synchronized (pending) {
            data = pending.toString();
            pending.setLength(0);
        }
        if (full || data.length() == 0) {
            return;
        }
        try {
            byte[] b = data.getBytes("ISO-8859-1");
            if (written == 0L) {
                written = new File(LOG).length();
            }
            if (written + b.length > MAX_BYTES) {
                // Keep the newest boots: the previous half moves to LOG.old.
                File old = new File(LOG + ".old");
                old.delete();
                if (!new File(LOG).renameTo(old)) {
                    full = true;
                    b = (System.currentTimeMillis() / 1000L + " log full, stopped writing\n").getBytes("ISO-8859-1");
                }
                written = 0L;
            }
            FileOutputStream out = new FileOutputStream(LOG, true);
            try {
                out.write(b);
            } finally {
                out.close();
            }
            written += b.length;
        } catch (Throwable t) {
        }
    }

    static volatile int speedKmh = -1;
    private static int speedWritten = -2;
    private static final Object SPEED_LOCK = new Object();

    static void speedNow(org.dsi.ifc.global.CarBCSpeed s) {
        int v = -1;
        if (s != null && s.speedValueState == 1 && s.speedUnit == 0 && s.speedValue >= 0f && s.speedValue < 400f) {
            v = Math.round(s.speedValue);
        }
        speedKmh = v;
        if (v != speedWritten) {
            writeSpeed();
        }
    }

    private static void writeSpeed() {
        try {
            synchronized (SPEED_LOCK) {
                int v = speedKmh;
                if (v < 0) {
                    speedWritten = v;
                    return;
                }
                FileOutputStream out = new FileOutputStream(SPEED_FILE);
                try {
                    speedSeq++;
                    out.write((v + " " + speedSeq + "\n").getBytes("ISO-8859-1"));
                } finally {
                    out.close();
                }
                speedWritten = v;
                if (!speedOk) {
                    speedOk = true;
                    line("speed file written: " + SPEED_FILE + " (" + v + " km/h)");
                }
            }
        } catch (Throwable t) {
            if (!speedErr) {
                speedErr = true;
                line("speed file write failed: " + t);
            }
        }
    }

    private static boolean speedOk;
    private static boolean speedErr;
    private static int speedSeq;
    private static int telemetrySeq;

    private static volatile int rangeKm = -1;
    private static volatile int consTenths = -1;
    private static volatile int consShortTenths = -1;
    private static boolean telemetryOk;
    private static boolean telemetryErr;

    static void tankNow(int idx, org.dsi.ifc.carkombi.BCTankLevel t, int validFlag) {
        Fuel.tankLevelNow(idx, t, validFlag);
    }

    static void refuelNow(int idx, org.dsi.ifc.carkombi.BCRefuelVolume r, int validFlag) {
        Fuel.refuelVolumeNow(idx, r, validFlag);
    }

    /** Raw candidates for the vehicle screen; NA until the car sends a valid value. */
    static final int NA = Integer.MIN_VALUE;
    static volatile int oilTempX10 = NA;
    static volatile int oilLevelRaw = NA;
    static volatile int coolantX10 = NA;
    static volatile int gearboxRaw = NA;

    private static int rawX10(org.dsi.ifc.global.CarBCTemperature t, int validFlag) {
        return t != null && validFlag == 1 ? Math.round(t.temperatureValue * 10f) : NA;
    }

    static void oilTempNow(org.dsi.ifc.global.CarBCTemperature t, int validFlag) {
        oilTempX10 = rawX10(t, validFlag);
    }

    static void coolantNow(org.dsi.ifc.global.CarBCTemperature t, int validFlag) {
        coolantX10 = rawX10(t, validFlag);
    }

    static void oilLevelNow(org.dsi.ifc.carvehiclestates.OilLevelData d, int validFlag) {
        if (d == null) {
            oilLevelText = "null/v" + validFlag;
            oilLevelRaw = NA;
            return;
        }
        oilLevelText = d.level + "(w" + d.warnings + ",v" + validFlag + ")";
        oilLevelRaw = validFlag == 1 ? d.level : NA;
    }

    static void batteryVoltageNow(float v) {
        if (v > 5.0f && v < 20.0f) {
            int tenths = Math.round(v * 10.0f);
            battTenths = tenths;
            battVText = (tenths / 10) + "." + (tenths % 10) + "V";
        }
    }

    static void rangeNow(org.dsi.ifc.global.CarBCCurrentRange r, int validFlag) {
        int v = -1;
        if (r != null && validFlag == 1 && r.state == 1 && r.currentRangeUnit == 0
                && r.currentRangeValue >= 0 && r.currentRangeValue <= 3000) {
            v = r.currentRangeValue;
        }
        rangeKm = v;
    }

    static void consNow(org.dsi.ifc.global.CarBCConsumption c, int validFlag) {
        consTenths = tenths(c, validFlag);
    }

    static void shortNow(org.dsi.ifc.global.CarBCConsumption c, int validFlag) {
        consShortTenths = tenths(c, validFlag);
    }

    private static int tenths(org.dsi.ifc.global.CarBCConsumption c, int validFlag) {
        if (c != null && validFlag == 1 && c.state == 1 && c.consumptionUnit == 0
                && c.consumptionValue >= 1f && c.consumptionValue <= 50f) {
            return Math.round(c.consumptionValue * 10f);
        }
        return -1;
    }

    static volatile int battTenths = -1;
    static volatile String dynRaw = "-";
    static volatile String dynMidRaw = "-";

    static void dynHighNow(org.dsi.ifc.carvehiclestates.DynamicVehicleInfoHighFrequent d, int validFlag) {
        rpm = d.engineSpeed >= 0 && d.engineSpeed < 12000 ? d.engineSpeed : -1;
        dynRaw = "rpm=" + d.engineSpeed + " abs=" + d.absChargingAirPressure + " rel=" + d.relChargingAirPressure
                + " kw=" + d.currentOutputPower + " nm=" + d.currentTorque + " v" + validFlag;
    }

    static void dynMidNow(org.dsi.ifc.carvehiclestates.DynamicVehicleInfoMidFrequent d) {
        batteryVoltageNow(d.batteryVoltage);
        gearboxRaw = d.gearboxOilTemperature;
        dynMidRaw = "batt=" + d.batteryVoltage + " gbx=" + d.gearboxOilTemperature + " gear=" + d.currentGear;
    }

    static void semiStaticNow(org.dsi.ifc.carvehiclestates.SemiStaticVehicleData d, int validFlag) {
        // Kept for the log only.
    }

    private static String raw(int v) {
        return v == NA ? "na" : String.valueOf(v);
    }

    private static void writeTelemetry() {
        try {
            telemetrySeq++;
            String text = "f1=" + raw(Fuel.f1)
                    + " f2=" + raw(Fuel.f2)
                    + " f3=" + raw(Fuel.f3)
                    + " f4=" + raw(Fuel.f4)
                    + " o1_x10=" + raw(oilTempX10)
                    + " o2=" + raw(gearboxRaw)
                    + " o3=" + raw(oilLevelRaw)
                    + " c1_x10=" + raw(coolantX10)
                    + " batt_v10=" + (battTenths > 0 ? String.valueOf(battTenths) : "na")
                    + " rpm=" + (rpm >= 0 ? String.valueOf(rpm) : "na")
                    + " ctr=" + telemetrySeq + "\n";
            FileOutputStream out = new FileOutputStream(TELEMETRY_FILE);
            try {
                out.write(text.getBytes("ISO-8859-1"));
            } finally {
                out.close();
            }
            if (!telemetryOk) {
                telemetryOk = true;
                line("telemetry file written: " + TELEMETRY_FILE + " (" + text.trim() + ")");
            }
        } catch (Throwable t) {
            if (!telemetryErr) {
                telemetryErr = true;
                line("telemetry file write failed: " + t);
            }
        }
    }

    private static void sleep(long ms) {
        try {
            Thread.sleep(ms);
        } catch (Throwable t) {
        }
    }
}
