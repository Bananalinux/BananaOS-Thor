package android.graphics;

/** android.graphics.Picture on SkPicture: record once, draw many times. */
public class Picture {
    private org.jetbrains.skia.PictureRecorder recorder;
    private org.jetbrains.skia.Picture picture;
    private Canvas recording;
    private int width, height;

    public Picture() {}
    public Picture(Picture src) { if (src != null) { picture = src.picture; width = src.width; height = src.height; } }

    public Canvas beginRecording(int width, int height) {
        if (recording != null) throw new IllegalStateException("Picture already recording, must call #endRecording()");
        recorder = new org.jetbrains.skia.PictureRecorder();
        org.jetbrains.skia.Canvas c = recorder.beginRecording(org.jetbrains.skia.Rect.Companion.makeWH(width, height), null);
        this.width = width; this.height = height;
        recording = new Canvas(c, width, height);
        return recording;
    }

    public void endRecording() {
        if (recording == null) return;
        picture = recorder.finishRecordingAsPicture();
        recorder.close();
        recorder = null;
        recording = null;
    }

    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public boolean requiresHardwareAcceleration() { return false; }

    public void draw(Canvas canvas) {
        if (recording != null) endRecording();
        if (picture != null) canvas.skia().drawPicture(picture, null, null);
    }
}
