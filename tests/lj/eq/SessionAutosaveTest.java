package lj.eq;
import java.util.*;
import java.util.concurrent.*;
public final class SessionAutosaveTest {
    public static void main(String[] args)throws Exception {
        List<String> saved=new CopyOnWriteArrayList<>();
        SessionAutosave a=new SessionAutosave(s->{saved.add(s);return true;});
        a.changed("first");a.changed("second");a.changed("last");a.close();
        if(!a.await(3,TimeUnit.SECONDS)||!saved.equals(List.of("last"))||a.failed())throw new AssertionError(saved);
        a.changed("closed");if(saved.size()!=1)throw new AssertionError("closed writer accepted data");
        CountDownLatch started=new CountDownLatch(1),release=new CountDownLatch(1);
        SessionAutosave b=new SessionAutosave(s->{if(s.equals("old")){started.countDown();try{release.await(3,TimeUnit.SECONDS);}catch(InterruptedException e){Thread.currentThread().interrupt();}}saved.add(s);return true;});
        b.changed("old");if(!started.await(3,TimeUnit.SECONDS))throw new AssertionError("no background save");b.changed("new");b.close();release.countDown();
        if(!b.await(3,TimeUnit.SECONDS)||!saved.subList(1,saved.size()).equals(List.of("old","new")))throw new AssertionError(saved);
        SessionAutosave c=new SessionAutosave(s->false);c.changed("failure");c.close();if(!c.await(3,TimeUnit.SECONDS)||!c.failed())throw new AssertionError("failure lost");
        System.out.println("OK: debounced settings, close flush, ordered writes and failure detection");
    }
}
