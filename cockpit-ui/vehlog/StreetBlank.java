package local.vehlog;

import org.osgi.framework.BundleContext;

/**
 * Portable no-op StreetBlank stub for non-A6/A7 MHI2 trains (e.g. Audi RS3/S3/A3 8V AU37x)
 * where de.audi.tghu.navi.app.cluster.DSIKOMOManager does not exist.
 */
final class StreetBlank {
    private StreetBlank() {
    }

    static boolean start(BundleContext bc) {
        return true;
    }

    static String stats() {
        return "streetblank: disabled on this platform";
    }
}
