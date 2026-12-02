    /** VehicleListener methods kept by gen_listener.py for AU37x_P5169 + AU57x. */
    public void updateDynamicVehicleInfoHighFrequent(org.dsi.ifc.carvehiclestates.DynamicVehicleInfoHighFrequent d, int validFlag) {
        try {
            VehLog.dynCount++;
            if (d == null) {
                return;
            }
            VehLog.speed = speed(d.vehicleSpeed);
            VehLog.realSpeed = speed(d.realVehicleSpeed);
            VehLog.rpm = d.engineSpeed;
            VehLog.speedNow(d.vehicleSpeed);
            VehLog.dynHighNow(d, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "dyn: " + e;
        }
    }

    public void updateDynamicVehicleInfoMidFrequent(org.dsi.ifc.carvehiclestates.DynamicVehicleInfoMidFrequent d, int validFlag) {
        try {
            if (d != null && validFlag == 1) {
                VehLog.dynMidNow(d);
            }
        } catch (Throwable e) {
            VehLog.lastError = "dynMid: " + e;
        }
    }

    public void updateSemiStaticVehicleData(org.dsi.ifc.carvehiclestates.SemiStaticVehicleData d, int validFlag) {
        try {
            VehLog.semiStaticNow(d, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "semiStatic: " + e;
        }
    }

    public void updateOilLevelData(org.dsi.ifc.carvehiclestates.OilLevelData d, int validFlag) {
        try {
            VehLog.oilLevelNow(d, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "oilLevel: " + e;
        }
    }

    private static String speed(org.dsi.ifc.global.CarBCSpeed s) {
        if (s == null) {
            return "null";
        }
        return s.speedValue + "(s" + s.speedValueState + ",u" + s.speedUnit + ")";
    }

    public void asyncException(int a0, String a1, int a2) {
        VehLog.lastError = "vehicle asyncException " + a0 + " " + a1 + " " + a2;
    }
