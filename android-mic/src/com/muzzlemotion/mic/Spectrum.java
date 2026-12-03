package com.muzzlemotion.mic;

// No Android dependencies: can be tested with an ordinary Java compiler.
public final class Spectrum {
    public static final int SAMPLES = 512;
    public static final int BANDS = 16;
    private Spectrum() {}

    public static int[] analyze(short[] pcm, int sampleRate) {
        if (pcm.length != SAMPLES || sampleRate < 8000)
            throw new IllegalArgumentException("Expected 512 PCM samples at >= 8 kHz");
        double[] re = new double[SAMPLES], im = new double[SAMPLES];
        for (int i = 0; i < SAMPLES; i++)
            re[i] = pcm[i] * (0.5 - 0.5 * Math.cos(2 * Math.PI * i / (SAMPLES - 1)));
        for (int i = 1, j = 0; i < SAMPLES; i++) {
            int bit = SAMPLES >> 1;
            for (; (j & bit) != 0; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) {
                double tmp = re[i]; re[i] = re[j]; re[j] = tmp;
            }
        }
        for (int len = 2; len <= SAMPLES; len <<= 1) {
            for (int base = 0; base < SAMPLES; base += len)
                for (int j = 0; j < len / 2; j++) {
                    double phase = -2 * Math.PI * j / len;
                    double wr = Math.cos(phase), wi = Math.sin(phase);
                    int a = base + j, b = a + len / 2;
                    double tr = wr * re[b] - wi * im[b], ti = wr * im[b] + wi * re[b];
                    re[b] = re[a] - tr; im[b] = im[a] - ti;
                    re[a] += tr; im[a] += ti;
                }
        }
        int[] bands = new int[BANDS];
        double upper = Math.min(7000, sampleRate * 0.46);
        for (int b = 0; b < BANDS; b++) {
            double lo = 60 * Math.pow(upper / 60, b / (double) BANDS);
            double hi = 60 * Math.pow(upper / 60, (b + 1) / (double) BANDS);
            double peak = 0;
            for (int k = 1; k < SAMPLES / 2; k++) {
                double freq = k * sampleRate / SAMPLES;
                if (freq < lo || freq >= hi) continue;
                peak = Math.max(peak, 2 * Math.hypot(re[k], im[k]) / SAMPLES);
            }
            if (peak == 0) {
                int nearest = Math.max(1, Math.min(SAMPLES / 2 - 1,
                    (int) Math.round(Math.sqrt(lo * hi) * SAMPLES / sampleRate)));
                peak = 1.4 * Math.hypot(re[nearest], im[nearest]) / SAMPLES;
            }
            bands[b] = (int) Math.round(Math.max(0, Math.min(1,
                (20 * Math.log10(peak + 1) - 40) / 40)) * 100);
        }
        return bands;
    }
}
