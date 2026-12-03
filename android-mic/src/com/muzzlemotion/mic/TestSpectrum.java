package com.muzzlemotion.mic;

// java -ea com.muzzlemotion.mic.TestSpectrum
public final class TestSpectrum {
    public static void main(String[] args) {
        short[] low = new short[Spectrum.SAMPLES], high = new short[Spectrum.SAMPLES];
        for (int i = 0; i < low.length; i++) {
            low[i] = (short) (10000 * Math.sin(2 * Math.PI * 300 * i / 16000));
            high[i] = (short) (10000 * Math.sin(2 * Math.PI * 3000 * i / 16000));
        }
        int[] a = Spectrum.analyze(low, 16000), b = Spectrum.analyze(high, 16000);
        int[] quiet = Spectrum.analyze(new short[Spectrum.SAMPLES], 16000);
        int lowPeak = 0, highPeak = 0;
        for (int i = 0; i < Spectrum.BANDS; i++) {
            if (a[i] > a[lowPeak]) lowPeak = i;
            if (b[i] > b[highPeak]) highPeak = i;
            assert quiet[i] == 0;
        }
        assert highPeak > lowPeak + 3 && a[lowPeak] > 30 && b[highPeak] > 30;
        System.out.println("PASS: Android microphone frequency bands distinguish pitches and silence");
    }
}
