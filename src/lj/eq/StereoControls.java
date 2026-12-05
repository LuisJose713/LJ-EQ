package lj.eq;

/** Peak-bounded stereo matrix. Width over 100% attenuates the mid component. */
record StereoControls(int balance, int width) {
    StereoControls {
        if (balance < -100 || balance > 100 || width < 0 || width > 150) throw new IllegalArgumentException("Invalid stereo controls");
    }
    double route(Equalizer.Channels mode, int channel, int outputs, double l, double r) {
        double a = mode.route(channel, l, r);
        if (outputs == 1) return a; // no balance or width for a physical mono output
        if (mode == Equalizer.Channels.STEREO || mode == Equalizer.Channels.SWAP) {
            if (width != 100) {
                double w = width / 100.0;
                double other = mode.route(1-channel, l, r);
                a = ((1+w)*a + (1-w)*other) / (2*Math.max(1,w));
            }
        }
        return a * (channel == 0 ? 1-Math.max(0,balance)/100.0 : 1-Math.max(0,-balance)/100.0);
    }
}
