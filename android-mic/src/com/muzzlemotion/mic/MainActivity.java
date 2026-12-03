package com.muzzlemotion.mic;

import android.Manifest;
import android.app.Activity;
import android.content.Context;
import android.content.pm.PackageManager;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioRecord;
import android.media.MediaRecorder;
import android.os.Bundle;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.IOException;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

public final class MainActivity extends Activity {
    private static final int MIC_PERMISSION = 101, RATE = 16000;
    private volatile boolean running = false;
    private Thread worker;
    private AudioRecord recorder;
    private EditText address;
    private TextView status;
    private Button toggle;
    private Bars bars;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().setStatusBarColor(Color.rgb(8, 13, 23));
        getWindow().setNavigationBarColor(Color.rgb(8, 13, 23));
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setPadding(28, 32, 28, 24);
        page.setBackgroundColor(Color.rgb(8, 13, 23));
        TextView heading = label("MUZZLE MOTION · MIC", 23, 0xFF67E8F9);
        page.addView(heading);
        page.addView(label("Frequency bars from your phone microphone", 15, Color.WHITE));
        page.addView(label("ESP32 IP address (same Wi-Fi as this phone)", 14, 0xFFAABCCA));
        address = new EditText(this);
        address.setText(getPreferences(0).getString("ip", "192.168.4.1"));
        address.setSingleLine(true);
        address.setTextColor(Color.WHITE);
        address.setHintTextColor(0xFF9AB2C5);
        page.addView(address);
        toggle = new Button(this);
        toggle.setText("Start microphone spectrum");
        toggle.setOnClickListener(v -> { if (running) stop(); else requestStart(); });
        page.addView(toggle);
        bars = new Bars(this);
        page.addView(bars, new LinearLayout.LayoutParams(-1, 180));
        status = label("Mic off. Set Audio spectrum to Phone mic in the ESP32 dashboard.", 15, 0xFFB8F5FC);
        page.addView(status);
        page.addView(label(
            "This app sends only 16 volume bands, never recordings. Music can keep playing " +
            "through your phone speaker, though Android may change routing or suppress " +
            "speaker sound in the mic on some devices. Keep this app visible while active. " +
            "For online music, connect both phone and ESP32 to your home Wi-Fi.", 14, 0xFFAABCCA));
        setContentView(page);
    }

    private TextView label(String text, int size, int color) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(size);
        view.setTextColor(color);
        view.setPadding(0, 10, 0, 10);
        return view;
    }

    // Restrict cleartext HTTP to private IPv4 addresses chosen by the user.
    private static String privateIp(String input) {
        String[] parts = input.trim().split("\\.", -1);
        if (parts.length != 4) return null;
        int[] p = new int[4];
        for (int i = 0; i < 4; i++) {
            if (!parts[i].matches("[0-9]{1,3}")) return null;
            p[i] = Integer.parseInt(parts[i]);
            if (p[i] > 255) return null;
        }
        if (!(p[0] == 10 || p[0] == 172 && p[1] >= 16 && p[1] <= 31 ||
              p[0] == 192 && p[1] == 168)) return null;
        return p[0] + "." + p[1] + "." + p[2] + "." + p[3];
    }

    private void requestStart() {
        if (privateIp(address.getText().toString()) == null) {
            status.setText("Enter a private IPv4 address, such as 192.168.4.1.");
            return;
        }
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, MIC_PERMISSION);
            return;
        }
        start();
    }

    @Override public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(request, permissions, results);
        if (request == MIC_PERMISSION && results.length > 0 &&
            results[0] == PackageManager.PERMISSION_GRANTED) start();
        else status.setText("Microphone permission is needed for phone-mic bars.");
    }

    private void start() {
        if (running) return;
        final String ip = privateIp(address.getText().toString());
        if (ip == null) { status.setText("Invalid private IP address."); return; }
        getPreferences(0).edit().putString("ip", ip).apply();
        running = true;
        toggle.setText("Stop microphone");
        status.setText("Connecting to ESP32…");
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        worker = new Thread(() -> capture("http://" + ip + "/api/"), "muzzle-mic");
        worker.start();
    }

    private void capture(String base) {
        try {
            post(base + "state", "{\"audioMode\":4}");
            AudioManager manager = (AudioManager) getSystemService(AUDIO_SERVICE);
            boolean raw = "true".equals(manager.getProperty(
                AudioManager.PROPERTY_SUPPORT_AUDIO_SOURCE_UNPROCESSED));
            int source = raw ? MediaRecorder.AudioSource.UNPROCESSED : MediaRecorder.AudioSource.MIC;
            int minimum = AudioRecord.getMinBufferSize(RATE, AudioFormat.CHANNEL_IN_MONO,
                AudioFormat.ENCODING_PCM_16BIT);
            recorder = new AudioRecord(source, RATE, AudioFormat.CHANNEL_IN_MONO,
                AudioFormat.ENCODING_PCM_16BIT, Math.max(minimum * 2, 4096));
            if (recorder.getState() != AudioRecord.STATE_INITIALIZED)
                throw new IOException("Microphone could not initialize");
            recorder.startRecording();
            short[] pcm = new short[Spectrum.SAMPLES];
            int offset = 0, frame = 0;
            while (running) {
                int read = recorder.read(pcm, offset, pcm.length - offset, AudioRecord.READ_BLOCKING);
                if (read < 0) throw new IOException("Microphone read failed: " + read);
                offset += read;
                if (offset < pcm.length) continue;
                offset = 0;
                if (++frame % 3 != 0) continue; // ~10 updates per second
                int[] levels = Spectrum.analyze(pcm, RATE);
                StringBuilder json = new StringBuilder("[");
                for (int i = 0; i < levels.length; i++) {
                    if (i != 0) json.append(',');
                    json.append(levels[i]);
                }
                json.append(']');
                post(base + "audio", json.toString());
                runOnUiThread(() -> {
                    bars.setLevels(levels);
                    status.setText("Streaming 16 frequency bands to " + base.substring(7, base.length() - 5));
                });
            }
        } catch (Exception error) {
            if (running) runOnUiThread(() -> status.setText("Stopped: " + error.getMessage()));
        } finally {
            if (recorder != null) {
                try { recorder.stop(); } catch (IllegalStateException ignored) {}
                recorder.release();
                recorder = null;
            }
            running = false;
            runOnUiThread(() -> {
                toggle.setText("Start microphone spectrum");
                getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            });
        }
    }

    private static void post(String address, String json) throws IOException {
        HttpURLConnection conn = (HttpURLConnection) new URL(address).openConnection();
        try {
            conn.setConnectTimeout(1500);
            conn.setReadTimeout(1500);
            conn.setInstanceFollowRedirects(false);
            conn.setRequestMethod("POST");
            conn.setRequestProperty("Content-Type", "application/json");
            conn.setDoOutput(true);
            byte[] payload = json.getBytes(StandardCharsets.UTF_8);
            conn.setFixedLengthStreamingMode(payload.length);
            try (OutputStream out = conn.getOutputStream()) { out.write(payload); }
            int code = conn.getResponseCode();
            if (code != 200) throw new IOException("ESP32 returned HTTP " + code);
        } finally { conn.disconnect(); }
    }

    private void stop() {
        running = false;
        if (recorder != null) {
            try { recorder.stop(); } catch (IllegalStateException ignored) {}
        }
        status.setText("Mic off. No audio data is being sent.");
        bars.setLevels(new int[Spectrum.BANDS]);
    }

    @Override protected void onStop() {
        stop(); // no background recording or foreground-service permission
        super.onStop();
    }

    private static final class Bars extends View {
        private final Paint paint = new Paint();
        private int[] levels = new int[Spectrum.BANDS];
        Bars(Context context) { super(context); }
        void setLevels(int[] next) { levels = next.clone(); invalidate(); }
        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            canvas.drawColor(Color.rgb(12, 22, 35));
            float width = getWidth() / (float) Spectrum.BANDS;
            for (int i = 0; i < levels.length; i++) {
                paint.setColor(i < 8 ? 0xFF22D3EE : 0xFFF472B6);
                float height = getHeight() * levels[i] / 100f;
                canvas.drawRect(i * width + 2, getHeight() - height,
                    (i + 1) * width - 2, getHeight(), paint);
            }
        }
    }
}
