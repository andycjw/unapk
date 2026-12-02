package android.hardware;

public class SensorManager {
    public static boolean getRotationMatrix(float[] R, float[] I, float[] gravity, float[] geomagnetic) { return false; }
    public static boolean remapCoordinateSystem(float[] inR, int X, int Y, float[] outR) { return false; }
    public static float[] getOrientation(float[] R, float[] values) { return values; }
}
