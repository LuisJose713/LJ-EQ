package lj.eq;

import java.util.concurrent.*;
import java.util.function.Function;

/** Debounced, serialized persistence. Call on the EDT with immutable snapshots. */
final class SessionAutosave implements AutoCloseable {
    private final ScheduledThreadPoolExecutor worker = new ScheduledThreadPoolExecutor(1, r -> new Thread(r,"LJ-EQ · settings"));
    private final Function<String,Boolean> save;
    private ScheduledFuture<?> pending;
    private String latest;
    private volatile boolean failed;
    private boolean closed;
    SessionAutosave(Function<String,Boolean> save) { this.save=save; worker.setRemoveOnCancelPolicy(true); }
    void changed(String snapshot) {
        if(closed || (snapshot.equals(latest) && !failed)) return;
        latest=snapshot;
        if(pending!=null)pending.cancel(false);
        pending=worker.schedule(()->persist(snapshot),750,TimeUnit.MILLISECONDS);
    }
    private void persist(String snapshot) { try { failed=!save.apply(snapshot); } catch(RuntimeException e) { failed=true; } }
    boolean failed(){return failed;}
    @Override public void close() {
        if(closed)return;closed=true;
        if(pending!=null)pending.cancel(false);
        String snapshot=latest;
        if(snapshot!=null)worker.execute(()->persist(snapshot));
        worker.shutdown();
    }
    boolean await(long time, TimeUnit unit)throws InterruptedException{return worker.awaitTermination(time,unit);}
}
