package lj.eq;

/** Parametric magnitude response, using Robert Bristow-Johnson's Audio EQ Cookbook.
 *  https://www.w3.org/TR/audio-eq-cookbook/ */
record Biquad(double b0, double b1, double b2, double a0, double a1, double a2) {
    private static final Biquad UNITY = new Biquad(1, 0, 0, 1, 0, 0);

    static Biquad from(Equalizer.Band b, double sampleRate) {
        if (b.gain == 0) return UNITY;
        double w = 2 * Math.PI * b.hz / sampleRate;
        double c = Math.cos(w), s = Math.sin(w), a = Math.pow(10, b.gain / 40);
        if (b.bell()) {
            double alpha = s / (2 * b.q);
            return new Biquad(1 + alpha * a, -2 * c, 1 - alpha * a,
                              1 + alpha / a, -2 * c, 1 - alpha / a);
        }
        double beta = Math.sqrt(a) * s * Math.sqrt((a + 1 / a) * (1 / b.slope - 1) + 2);
        double plus = a + 1, minus = a - 1;
        if (b.kind == Equalizer.Kind.LOW) {
            return new Biquad(a * (plus - minus * c + beta), 2 * a * (minus - plus * c), a * (plus - minus * c - beta),
                              plus + minus * c + beta, -2 * (minus + plus * c), plus + minus * c - beta);
        }
        return new Biquad(a * (plus + minus * c + beta), -2 * a * (minus + plus * c), a * (plus + minus * c - beta),
                          plus - minus * c + beta, 2 * (minus - plus * c), plus - minus * c - beta);
    }

    /** Multiplying numerator and denominator by e^jw gives a stable, compact magnitude evaluation. */
    double db(double cos, double sin) {
        if (this == UNITY) return 0;
        double nr = (b0 + b2) * cos + b1, ni = (b0 - b2) * sin;
        double dr = (a0 + a2) * cos + a1, di = (a0 - a2) * sin;
        return 10 * Math.log10((nr * nr + ni * ni) / (dr * dr + di * di));
    }
}
