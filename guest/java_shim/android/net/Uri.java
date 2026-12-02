package android.net;

public final class Uri {
    private final String value;

    private Uri(String value) { this.value = value; }
    public static Uri parse(String uriString) { return new Uri(uriString); }
    @Override
    public String toString() { return value; }
}
