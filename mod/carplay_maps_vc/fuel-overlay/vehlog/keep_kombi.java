    /** KombiListener methods kept by gen_listener.py for AU37x_P5169 + AU57x. */
    public void updateBCOilTemperatureValue(org.dsi.ifc.global.CarBCTemperature t, int validFlag) {
        try {
            VehLog.oilCount++;
            VehLog.oil = t == null ? "null/v" + validFlag
                    : t.temperatureValue + "(s" + t.state + ",u" + t.temperatureUnit + ",v" + validFlag + ")";
            VehLog.oilTempNow(t, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "oil: " + e;
        }
    }

    public void updateBCCoolantTemperature(org.dsi.ifc.global.CarBCTemperature t, int validFlag) {
        try {
            VehLog.coolantCount++;
            VehLog.coolant = t == null ? "null/v" + validFlag
                    : t.temperatureValue + "(s" + t.state + ",u" + t.temperatureUnit + ",v" + validFlag + ")";
            VehLog.coolantNow(t, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "coolant: " + e;
        }
    }

    public void asyncException(int a0, String a1, int a2) {
        VehLog.lastError = "kombi asyncException " + a0 + " " + a1 + " " + a2;
    }

    public void updateBCViewOptions(org.dsi.ifc.carkombi.BCViewOptions v, int validFlag) {
        try {
            VehLog.viewCount++;
            VehLog.oilView = v == null ? "null/v" + validFlag
                    : "oilTemp" + opt(v.oilTemperature) + " oilTempValue" + opt(v.oilTemperatureValue) + " v" + validFlag;
            // Which values the cockpit offers the head unit: tells whether a
            // missing coolant value is unsupported (state 0) or just not sent.
            VehLog.line("kombi offers: coolantTemp" + (v == null ? "-" : opt(v.coolantTemperature)) + " outsideTemp"
                    + (v == null ? "-" : opt(v.outsideTemperature)) + " " + VehLog.oilView);
            VehLog.line("kombi view options: " + v);
        } catch (Throwable e) {
            VehLog.lastError = "view: " + e;
        }
    }

    public void updateBCOilTemperature(boolean on, int validFlag) {
        VehLog.oilSetting = (on ? "on" : "off") + "/v" + validFlag;
    }

    private static String opt(org.dsi.ifc.global.CarViewOption o) {
        return o == null ? "(null)" : "(st" + o.state + ",r" + o.reason + ")";
    }

    public void updateBCCurrentRange1(org.dsi.ifc.global.CarBCCurrentRange r, int validFlag) {
        try {
            VehLog.rangeNow(r, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "range: " + e;
        }
    }

    public void updateBCLongTermAverageConsumption1(org.dsi.ifc.global.CarBCConsumption c, int validFlag) {
        try {
            VehLog.consNow(c, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "consumption: " + e;
        }
    }

    public void updateBCShortTermAverageConsumption1(org.dsi.ifc.global.CarBCConsumption c, int validFlag) {
        try {
            VehLog.shortNow(c, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "short consumption: " + e;
        }
    }

    public void updateBCRefuelVolume1(org.dsi.ifc.carkombi.BCRefuelVolume r, int validFlag) {
        try {
            VehLog.refuelNow(1, r, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "refuel1: " + e;
        }
    }

    public void updateBCRefuelVolume2(org.dsi.ifc.carkombi.BCRefuelVolume r, int validFlag) {
        try {
            VehLog.refuelNow(2, r, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "refuel2: " + e;
        }
    }

    public void updateBCTankLevel1(org.dsi.ifc.carkombi.BCTankLevel t, int validFlag) {
        try {
            VehLog.tankNow(1, t, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "tank1: " + e;
        }
    }

    public void updateBCTankLevel2(org.dsi.ifc.carkombi.BCTankLevel t, int validFlag) {
        try {
            VehLog.tankNow(2, t, validFlag);
        } catch (Throwable e) {
            VehLog.lastError = "tank2: " + e;
        }
    }
