package lj.eq;

/** Audio-worker counters. Measures DSP time, not physical or round-trip latency. */
final class ProcessingStats {
    record Snapshot(long frames, long blocks, long lateBlocks, double maxMs, double loadPercent) {
        String summary() {
            return "Bloques DSP: " + blocks + " · muestras por canal: " + frames
                + "\nCarga DSP media: " + Equalizer.fmt(loadPercent, 2) + "%"
                + " · máximo por bloque: " + Equalizer.fmt(maxMs, 3) + " ms"
                + "\nBloques que exceden su duración PCM: " + lateBlocks
                + " (no equivale a pérdidas de audio).";
        }
    }
    private long frames, blocks, late, totalNanos, maxNanos;
    private double audioNanos;
    private volatile Snapshot snapshot = new Snapshot(0, 0, 0, 0, 0);
    void record(int count, int rate, long nanos) {
        if (count <= 0 || rate <= 0 || nanos < 0) throw new IllegalArgumentException("Invalid measurement");
        double budget = count * 1e9 / rate;
        frames += count; blocks++; totalNanos += nanos; audioNanos += budget;
        maxNanos = Math.max(maxNanos, nanos);
        if (nanos > budget) late++;
        // Publish at most every 16 blocks (and the first), avoiding per-block allocation.
        if (blocks == 1 || blocks % 16 == 0) publish();
    }
    void publish() { snapshot = new Snapshot(frames, blocks, late, maxNanos / 1e6, audioNanos == 0 ? 0 : 100 * totalNanos / audioNanos); }
    Snapshot snapshot() { return snapshot; }
}
