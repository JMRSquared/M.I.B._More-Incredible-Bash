package local.vehlog;

/**
 * Raw fuel candidates exactly as DSICarKombi sends them, for the vehicle
 * screen to list side by side. No unit is assumed and nothing is estimated:
 * the driver compares them with the cockpit and picks the one that matches.
 */
final class Fuel {
    static final int NA = Integer.MIN_VALUE;

    /** f1, f2: BCTankLevel1/2.tankLevelValue. f3, f4: BCRefuelVolume1/2.refuelVolumeValue. */
    static volatile int f1 = NA;
    static volatile int f2 = NA;
    static volatile int f3 = NA;
    static volatile int f4 = NA;
    static volatile String text1 = "-";
    static volatile String text2 = "-";
    static volatile String text3 = "-";
    static volatile String text4 = "-";

    private Fuel() {
    }

    static void tankLevelNow(int idx, org.dsi.ifc.carkombi.BCTankLevel t, int validFlag) {
        int v = t != null && validFlag == 1 ? t.tankLevelValue : NA;
        String txt = t == null ? "null/v" + validFlag : t.tankLevelValue + "(s" + t.state + ",v" + validFlag + ")";
        if (idx == 1) {
            f1 = v;
            text1 = txt;
        } else {
            f2 = v;
            text2 = txt;
        }
    }

    static void refuelVolumeNow(int idx, org.dsi.ifc.carkombi.BCRefuelVolume r, int validFlag) {
        int v = r != null && validFlag == 1 ? r.refuelVolumeValue : NA;
        String txt = r == null ? "null/v" + validFlag
                : r.refuelVolumeValue + "(s" + r.state + ",u" + r.refuelVolumeUnit + ",v" + validFlag + ")";
        if (idx == 1) {
            f3 = v;
            text3 = txt;
        } else {
            f4 = v;
            text4 = txt;
        }
    }

    static String stats() {
        return "fuel raw: tank1=" + text1 + " tank2=" + text2 + " refuel1=" + text3 + " refuel2=" + text4;
    }
}
