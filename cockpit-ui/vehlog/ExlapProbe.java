package local.vehlog;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.Socket;
import java.util.Enumeration;
import java.util.Hashtable;
import java.util.Vector;

/**
 * Read-only look at what the head unit's ExLAP server offers. ExLAP is the
 * VW Group in-car data protocol (XML over TCP) that phone apps use for values
 * such as boost, oil temperature and engine speed; rdiserver serves it on this
 * unit (sloginfo 02-02: domain exlap, /eso/bin/apps/librdiserver_exlap_plugin.so).
 * Which values a car actually sends is not known in advance, so this writes
 * it down: /mnt/persist/vehlog_exlap.log.
 *
 * Once per boot, START_AFTER_MS after VehLog starts, for each of the four
 * public ExLAP credentials (from the exlap crate, MIT/Apache-2.0; they come
 * from aa-proxy-rs): log in, log the URL directory, subscribe to every data
 * URL no earlier credential took, and log the values for LISTEN_MS (the first
 * value of each URL, then changes at most every THROTTLE_MS). Then it says
 * goodbye and stops.
 *
 * Only Protocol, Authenticate, Dir, Subscribe, Alive and Bye are sent. No
 * <Call> and no <Interface>: nothing is switched or changed in the car.
 * /mnt/persist/vehlog_exlap_off stops it. Java 1.2 level for J9; the unit has
 * no SHA-256 provider, so the hash is here.
 */
final class ExlapProbe implements Runnable {
    static String OUT = "/mnt/persist/vehlog_exlap.log";   /* not final: the test points them elsewhere */
    static String OFF = "/mnt/persist/vehlog_exlap_off";
    private static final String HOST = "127.0.0.1";
    static int PORT = 25010;
    static final long START_AFTER_MS = 120000L;
    static long LISTEN_MS = 600000L;
    private static final long THROTTLE_MS = 5000L;
    private static final long MAX_BYTES = 768L * 1024L;
    private static final int READ_TIMEOUT_MS = 2000;
    private static final int MAX_MSG = 256 * 1024;
    private static final int SHOW = 600;

    private static final String[] USERS = { "Test_TB-105000", "RSE_L-CA2000", "RSE_3-DE1400", "ML_74-125000" };
    private static final String[] PASSWORDS = {
        "s4T2K6BAv0a7LQvrv3vdaUl17xEl2WJOpTmAThpRZe0==",
        "T53Facvq51jO8vQJrBNx3MqLWmPcHf/hkow7yLu7SuA==",
        "KozPo8iE0j72pkbWXKcP0QihpxgML3Opp8fNJZ0wN24==",
        "Fo7arEpPhAgMMznzxRlV8B7eeZgNDIYQcy0Gr7Ad1Fg==",
    };
    /** The order the exlap crate prefers: one credential holds most URLs. */
    private static final int[] ORDER = { 2, 1, 3, 0 };

    private static boolean started;
    private static int nextId;
    private static long written;
    private static boolean full;
    private static String state = "not started";
    private static int urlsSeen;
    private static int datCount;
    private static final Object LOG_LOCK = new Object();

    /** url -> first value; url -> time last written; url -> last value text. */
    private static final Hashtable first = new Hashtable();
    private static final Hashtable lastAt = new Hashtable();
    private static final Hashtable lastVal = new Hashtable();
    private static final Hashtable counts = new Hashtable();

    private ExlapProbe() {
    }

    /** For the test: runs the probe in this thread. */
    static void runNow() {
        new ExlapProbe().run();
    }

    static void maybeStart(long sinceStartMs) {
        synchronized (LOG_LOCK) {
            if (started || sinceStartMs < START_AFTER_MS) {
                return;
            }
            started = true;
        }
        try {
            if (new File(OFF).exists()) {
                state = "off (" + OFF + ")";
                return;
            }
            Thread t = new Thread(new ExlapProbe(), "VehLogExlap");
            t.setDaemon(true);
            t.setPriority(Thread.MIN_PRIORITY);
            t.start();
        } catch (Throwable t) {
            state = "could not start: " + t;
        }
    }

    static String stats() {
        return "exlap: " + state + " urls=" + urlsSeen + " values=" + datCount;
    }

    public void run() {
        try {
            File f = new File(OUT);
            if (f.exists()) {
                File old = new File(OUT + ".old");
                old.delete();
                f.renameTo(old);
            }
            log("ExLAP probe (VehLog), " + HOST + ":" + PORT + ", read-only, listening " + LISTEN_MS / 1000L + " s");
            Vector sessions = new Vector();
            Hashtable taken = new Hashtable();
            for (int i = 0; i < ORDER.length; i++) {
                if (new File(OFF).exists()) {
                    break;
                }
                Session s = Session.open(ORDER[i]);
                if (s == null) {
                    continue;
                }
                Vector mine = s.directory(taken);
                if (mine.size() == 0) {
                    s.close();
                    continue;
                }
                s.subscribe(mine);
                sessions.addElement(s);
                Thread t = new Thread(s, "VehLogExlap" + ORDER[i]);
                t.setDaemon(true);
                t.setPriority(Thread.MIN_PRIORITY);
                t.start();
            }
            if (sessions.size() == 0) {
                state = "no session (see " + OUT + ")";
                log("no usable session; stopped");
                return;
            }
            state = "listening (" + sessions.size() + " sessions)";
            long end = System.currentTimeMillis() + LISTEN_MS;
            while (System.currentTimeMillis() < end && !new File(OFF).exists()) {
                sleep(2000L);
            }
            for (int i = 0; i < sessions.size(); i++) {
                ((Session) sessions.elementAt(i)).close();
            }
            summary();
            state = "done";
        } catch (Throwable t) {
            state = "failed: " + t;
            log("failed: " + t);
        }
    }

    /** One line per URL: how often it came, its first and its last value. */
    private static void summary() {
        log("summary: " + counts.size() + " URLs sent values, " + datCount + " values in all");
        synchronized (counts) {
            Enumeration en = counts.keys();
            while (en.hasMoreElements()) {
                String url = (String) en.nextElement();
                log("summary " + url + " count=" + counts.get(url) + " first=" + first.get(url) + " last="
                        + lastVal.get(url));
            }
        }
    }

    static void data(int cred, String msg) {
        String url = attr(msg, "url");
        if (url == null) {
            log("cred " + cred + " other: " + cut(compact(msg)));
            return;
        }
        datCount++;
        String v = compact(msg);
        long now = System.currentTimeMillis();
        synchronized (counts) {
            Integer c = (Integer) counts.get(url);
            counts.put(url, new Integer(c == null ? 1 : c.intValue() + 1));
            if (first.get(url) == null) {
                first.put(url, cut(v));
            }
            String prev = (String) lastVal.get(url);
            lastVal.put(url, cut(v));
            Long t = (Long) lastAt.get(url);
            if (prev != null && (v.equals(prev) || (t != null && now - t.longValue() < THROTTLE_MS))) {
                return;
            }
            lastAt.put(url, new Long(now));
        }
        log("dat " + cut(v));
    }

    /** One ExLAP connection with one credential. */
    static final class Session implements Runnable {
        final int cred;
        final Socket sock;
        final InputStream in;
        final OutputStream out;
        volatile boolean closed;
        int dirId = -1;

        private Session(int cred, Socket sock) throws java.io.IOException {
            this.cred = cred;
            this.sock = sock;
            this.in = sock.getInputStream();
            this.out = sock.getOutputStream();
        }

        static Session open(int cred) {
            Socket sock = null;
            try {
                sock = new Socket(HOST, PORT);
                sock.setSoTimeout(READ_TIMEOUT_MS * 5);
                Session s = new Session(cred, sock);
                String init = s.read();
                log("cred " + cred + " connected: " + cut(compact(init)));
                if (init.indexOf("Init") < 0) {
                    log("cred " + cred + ": no Init, giving up on it");
                    s.close();
                    return null;
                }
                int id = s.send("<Protocol version=\"1\" returnCapabilities=\"true\"/>");
                log("cred " + cred + " protocol: " + cut(compact(s.reply(id))));
                id = s.send("<Authenticate phase=\"challenge\" useHash=\"sha256\"/>");
                String ch = s.reply(id);
                int at = ch.indexOf("<Challenge");
                String nonce = at < 0 ? null : attr(ch.substring(at), "nonce");
                if (nonce == null) {
                    log("cred " + cred + ": no challenge: " + cut(compact(ch)));
                    s.close();
                    return null;
                }
                String cn = cnonce();
                String digest = b64(sha256((t44(USERS[cred]) + ":" + t44(PASSWORDS[cred]) + ":" + t44(nonce) + ":"
                        + t44(cn)).getBytes("ISO-8859-1")));
                id = s.send("<Authenticate phase=\"response\" user=\"" + USERS[cred] + "\" cnonce=\"" + cn
                        + "\" digest=\"" + digest + "\"/>");
                String res = s.reply(id);
                if (res.indexOf("ailed") >= 0 || res.indexOf("AILED") >= 0 || res.indexOf("<Error") >= 0) {
                    log("cred " + cred + " (" + USERS[cred] + ") login refused: " + cut(compact(res)));
                    s.close();
                    return null;
                }
                log("cred " + cred + " (" + USERS[cred] + ") logged in");
                sock.setSoTimeout(READ_TIMEOUT_MS);
                return s;
            } catch (java.net.ConnectException e) {
                log("cred " + cred + ": nothing listens on " + HOST + ":" + PORT + " (" + e.getMessage() + ")");
            } catch (Throwable t) {
                log("cred " + cred + ": " + t);
            }
            if (sock != null) {
                try {
                    sock.close();
                } catch (Throwable ignored) {
                }
            }
            return null;
        }

        /** Logs the whole directory; returns the data URLs no earlier credential took. */
        Vector directory(Hashtable taken) throws java.io.IOException {
            int id = send("<Dir urlPattern=\"*\" fromEntry=\"1\" numOfEntries=\"999999999\"/>");
            String dir = reply(id);
            Vector mine = new Vector();
            int n = 0, functions = 0;
            int at = 0;
            while ((at = dir.indexOf("<Match", at)) >= 0) {
                int end = dir.indexOf('>', at);
                if (end < 0) {
                    break;
                }
                String elem = dir.substring(at, end + 1);
                at = end;
                String url = attr(elem, "url");
                if (url == null) {
                    continue;
                }
                n++;
                String type = attr(elem, "type");
                boolean fn = "function".equals(type);
                if (fn) {
                    functions++;
                }
                log("dir cred " + cred + " " + url + " type=" + type);
                if (!fn && taken.get(url) == null) {
                    taken.put(url, url);
                    mine.addElement(url);
                }
            }
            urlsSeen += n;
            log("cred " + cred + " directory: " + n + " URLs (" + functions + " functions, never called), "
                    + mine.size() + " new data URLs to listen to");
            if (n == 0) {
                log("cred " + cred + " directory answer: " + cut(compact(dir)));
            }
            return mine;
        }

        void subscribe(Vector urls) throws java.io.IOException {
            for (int i = 0; i < urls.size(); i++) {
                send("<Subscribe url=\"" + urls.elementAt(i) + "\" ival=\"1000\" timeStamp=\"false\"/>");
            }
        }

        public void run() {
            long lastAlive = System.currentTimeMillis();
            while (!closed) {
                try {
                    String msg = read();
                    if (msg.startsWith("<Status")) {
                        if (msg.indexOf("Alive") >= 0) {
                            send("<Alive/>");
                        } else if (msg.indexOf("Bye") >= 0) {
                            log("cred " + cred + ": server said bye");
                            break;
                        }
                        continue;
                    }
                    if (msg.indexOf("<Dat ") >= 0) {
                        data(cred, msg);
                    } else if (msg.indexOf("<Error") >= 0 || msg.indexOf("rror") >= 0) {
                        log("cred " + cred + " reply: " + cut(compact(msg)));
                    }
                } catch (java.io.InterruptedIOException timeout) {
                    // quiet line
                } catch (Throwable t) {
                    if (!closed) {
                        log("cred " + cred + " connection ended: " + t);
                    }
                    break;
                }
                long now = System.currentTimeMillis();
                if (now - lastAlive >= 2000L) {
                    lastAlive = now;
                    try {
                        send("<Alive/>");
                    } catch (Throwable t) {
                        break;
                    }
                }
            }
            closed = true;
        }

        void close() {
            if (closed) {
                return;
            }
            closed = true;
            try {
                send("<Bye/>");
            } catch (Throwable ignored) {
            }
            try {
                sock.close();
            } catch (Throwable ignored) {
            }
        }

        synchronized int send(String body) throws java.io.IOException {
            int id;
            synchronized (LOG_LOCK) {
                id = ++nextId;
            }
            out.write(("<Req id=\"" + id + "\">" + body + "</Req>").getBytes("ISO-8859-1"));
            out.flush();
            return id;
        }

        /** Reads until the reply to request id; data and status in between are handled as usual. */
        String reply(int id) throws java.io.IOException {
            for (int i = 0; i < 200; i++) {
                String msg = read();
                if (String.valueOf(id).equals(attr(msg, "id"))) {
                    return msg;
                }
                if (msg.startsWith("<Status") && msg.indexOf("Alive") >= 0) {
                    send("<Alive/>");
                } else if (msg.indexOf("<Dat ") >= 0) {
                    data(cred, msg);
                }
            }
            throw new java.io.IOException("no reply to request " + id);
        }

        /** One complete top-level element (the exlap crate's framing: depth count, quotes skipped). */
        String read() throws java.io.IOException {
            StringBuffer b = new StringBuffer(256);
            int depth = 0, lt = -1;
            boolean startedEl = false, inq = false;
            while (true) {
                int c = in.read();
                if (c < 0) {
                    throw new java.io.EOFException("closed by the server");
                }
                if (b.length() == 0 && c != '<') {
                    continue;   /* whitespace or a stray byte between messages */
                }
                b.append((char) c);
                if (b.length() > MAX_MSG) {
                    throw new java.io.IOException("message over " + MAX_MSG + " bytes");
                }
                if (c == '"') {
                    inq = !inq;
                    continue;
                }
                if (inq) {
                    continue;
                }
                if (c == '<') {
                    lt = b.length() - 1;
                    continue;
                }
                if (c != '>' || lt < 0) {
                    continue;
                }
                char firstCh = b.charAt(lt + 1);
                char prev = b.charAt(b.length() - 2);
                if (firstCh == '?' || firstCh == '!') {
                    // declaration
                } else if (firstCh == '/') {
                    depth--;
                    startedEl = true;
                } else if (prev == '/') {
                    startedEl = true;
                } else {
                    depth++;
                    startedEl = true;
                }
                if (startedEl && depth <= 0) {
                    return b.toString();
                }
            }
        }
    }

    // ---------------------------------------------------------------- helpers

    static String attr(String xml, String name) {
        String key = name + "=\"";
        int at = 0;
        while ((at = xml.indexOf(key, at)) >= 0) {
            char before = at > 0 ? xml.charAt(at - 1) : ' ';
            if (before == ' ' || before == '\t' || before == '\n' || before == '\r') {
                int s = at + key.length();
                int e = xml.indexOf('"', s);
                return e < 0 ? null : xml.substring(s, e);
            }
            at += key.length();
        }
        return null;
    }

    private static String compact(String s) {
        StringBuffer b = new StringBuffer(s.length());
        boolean space = false;
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
                space = true;
                continue;
            }
            if (space && b.length() > 0 && b.charAt(b.length() - 1) != '>' && c != '<') {
                b.append(' ');
            }
            space = false;
            b.append(c);
        }
        return b.toString();
    }

    private static String cut(String s) {
        return s.length() <= SHOW ? s : s.substring(0, SHOW) + "...(" + s.length() + " chars)";
    }

    private static String t44(String s) {
        return s.length() <= 44 ? s : s.substring(0, 44);
    }

    private static String cnonce() {
        long t = System.currentTimeMillis() ^ (((long) new Object().hashCode()) << 21);
        byte[] b = new byte[16];
        for (int i = 0; i < 16; i++) {
            t = t * 6364136223846793005L + 1442695040888963407L;
            b[i] = (byte) (t >>> 56);
        }
        return b64(b);
    }

    static void log(String s) {
        synchronized (LOG_LOCK) {
            if (full) {
                return;
            }
            try {
                byte[] b = (System.currentTimeMillis() / 1000L + " " + s + "\n").getBytes("ISO-8859-1");
                if (written + b.length > MAX_BYTES) {
                    full = true;
                    b = (System.currentTimeMillis() / 1000L + " log full, stopped writing\n").getBytes("ISO-8859-1");
                }
                FileOutputStream f = new FileOutputStream(OUT, true);
                try {
                    f.write(b);
                } finally {
                    f.close();
                }
                written += b.length;
            } catch (Throwable ignored) {
            }
        }
    }

    private static void sleep(long ms) {
        try {
            Thread.sleep(ms);
        } catch (InterruptedException ignored) {
        }
    }

    static String b64(byte[] in) {
        String a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        StringBuffer o = new StringBuffer();
        for (int i = 0; i < in.length; i += 3) {
            int b0 = in[i] & 255;
            int b1 = i + 1 < in.length ? in[i + 1] & 255 : 0;
            int b2 = i + 2 < in.length ? in[i + 2] & 255 : 0;
            int n = (b0 << 16) | (b1 << 8) | b2;
            o.append(a.charAt((n >> 18) & 63)).append(a.charAt((n >> 12) & 63));
            o.append(i + 1 < in.length ? a.charAt((n >> 6) & 63) : '=');
            o.append(i + 2 < in.length ? a.charAt(n & 63) : '=');
        }
        return o.toString();
    }

    private static final int[] K = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
    };

    static byte[] sha256(byte[] msg) {
        int[] h = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
        int padLen = ((msg.length + 9 + 63) / 64) * 64;
        byte[] p = new byte[padLen];
        System.arraycopy(msg, 0, p, 0, msg.length);
        p[msg.length] = (byte) 0x80;
        long bits = (long) msg.length * 8L;
        for (int i = 0; i < 8; i++) {
            p[padLen - 1 - i] = (byte) (bits >>> (8 * i));
        }
        int[] w = new int[64];
        for (int blk = 0; blk < padLen; blk += 64) {
            for (int i = 0; i < 16; i++) {
                int j = blk + i * 4;
                w[i] = ((p[j] & 255) << 24) | ((p[j + 1] & 255) << 16) | ((p[j + 2] & 255) << 8) | (p[j + 3] & 255);
            }
            for (int i = 16; i < 64; i++) {
                int s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >>> 3);
                int s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >>> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }
            int a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; i++) {
                int t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
                int t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
                hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
        }
        byte[] out = new byte[32];
        for (int i = 0; i < 8; i++) {
            out[i * 4] = (byte) (h[i] >>> 24);
            out[i * 4 + 1] = (byte) (h[i] >>> 16);
            out[i * 4 + 2] = (byte) (h[i] >>> 8);
            out[i * 4 + 3] = (byte) h[i];
        }
        return out;
    }

    private static int rotr(int x, int n) {
        return (x >>> n) | (x << (32 - n));
    }
}
