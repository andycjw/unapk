package android.os;

public final class Looper {
    private static final Looper sMain = new Looper();
    public static Looper getMainLooper() { return sMain; }
    public static Looper myLooper() { return sMain; }
    public static void prepare() {}
    public static void loop() {}
}
