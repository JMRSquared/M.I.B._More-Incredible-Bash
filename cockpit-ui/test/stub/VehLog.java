package local.vehlog;

/** Stand-in for the host tests: VehLog itself needs the car's classes. */
final class VehLog {
    static void line(String s) {
        System.out.println("log: " + s);
    }
}
