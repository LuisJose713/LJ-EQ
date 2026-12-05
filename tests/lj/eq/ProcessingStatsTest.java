package lj.eq;

public final class ProcessingStatsTest {
    public static void main(String[] args) {
        ProcessingStats stats = new ProcessingStats();
        stats.record(480, 48000, 2_000_000);
        stats.record(480, 48000, 12_000_000);
        stats.publish();
        var s = stats.snapshot();
        if (s.frames()!=960 || s.blocks()!=2 || s.lateBlocks()!=1 || Math.abs(s.loadPercent()-70)>1e-9 || s.maxMs()!=12)
            throw new AssertionError(s);
        try { stats.record(0,48000,0); throw new AssertionError("accepted invalid block"); }
        catch (IllegalArgumentException expected) {}
        System.out.println("OK: processing load, deadline overruns and invalid input");
    }
}
