package local.vehlog;

import java.io.File;
import java.io.FileOutputStream;
import java.util.Enumeration;
import java.util.Hashtable;

/**
 * Drive trace: every change of every value the catalog receives, with the
 * time, in /mnt/persist/vehlog_trace.log. The catalog keeps only the newest
 * value; this shows how values move while driving (boost, gear, temperatures)
 * so units can be checked against the cockpit.
 *
 * A value is written at most every TRACE_MS per method; a change inside that
 * time is held and written when it is due, so the last value is never lost.
 * At MAX_BYTES the file moves to .old and a new one starts: two files at most.
 */
final class Trace {
    private static final String OUT = "/mnt/persist/vehlog_trace.log";
    private static final long MAX_BYTES = 1048576L;
    private static final long TRACE_MS = 5000L;

    private static final Hashtable last = new Hashtable();     // key -> Long (time written)
    private static final Hashtable pending = new Hashtable();  // key -> String (value to write)
    private static long written = -1L;
    private static boolean off;

    private Trace() {
    }

    static void change(String key, String value) {
        synchronized (pending) {
            pending.put(key, value);
        }
    }

    /** Writes the held values that are due; Long.MAX_VALUE writes all of them. */
    static void tick(long now) {
        if (off) {
            return;
        }
        StringBuffer b = new StringBuffer();
        synchronized (pending) {
            Enumeration en = pending.keys();
            while (en.hasMoreElements()) {
                String key = (String) en.nextElement();
                Long t = (Long) last.get(key);
                if (now != Long.MAX_VALUE && t != null && now - t.longValue() < TRACE_MS) {
                    continue;
                }
                b.append(System.currentTimeMillis() / 1000L).append(' ').append(key).append(' ')
                        .append(pending.get(key)).append('\n');
                last.put(key, new Long(now));
            }
            en = last.keys();
            while (en.hasMoreElements()) {
                Object key = en.nextElement();
                Long t = (Long) last.get(key);
                if (t.longValue() == now || now == Long.MAX_VALUE) {
                    pending.remove(key);
                }
            }
        }
        if (b.length() == 0) {
            return;
        }
        try {
            byte[] data = b.toString().getBytes("ISO-8859-1");
            if (written < 0L) {
                written = new File(OUT).length();
            }
            if (written + data.length > MAX_BYTES) {
                File old = new File(OUT + ".old");
                old.delete();
                if (!new File(OUT).renameTo(old)) {
                    off = true;
                    VehLog.line("trace: could not rotate " + OUT + ", stopped");
                    return;
                }
                written = 0L;
            }
            FileOutputStream out = new FileOutputStream(OUT, true);
            try {
                out.write(data);
            } finally {
                out.close();
            }
            written += data.length;
        } catch (Throwable t) {
            off = true;
            VehLog.line("trace: stopped: " + t);
        }
    }
}
