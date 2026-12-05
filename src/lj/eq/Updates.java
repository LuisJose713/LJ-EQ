package lj.eq;
import javax.swing.*;
import java.awt.*;
import java.net.*;
import java.net.http.*;
import java.time.Duration;
import java.util.prefs.Preferences;
import java.util.regex.*;
final class Updates {
    static final String VERSION="0.4.11";
    private static final String DEFAULT_REPO="LuisJose713/LJ-EQ";
    private static final String REPO_PATTERN="[A-Za-z0-9][A-Za-z0-9-]{0,38}/[A-Za-z0-9_.-]{1,100}";
    private static Preferences prefs(){return Preferences.userRoot().node("lj-audio/lj-eq");}
    static final class LimitedBody implements HttpResponse.BodySubscriber<byte[]> {
        private final HttpResponse.BodySubscriber<byte[]> delegate=HttpResponse.BodySubscribers.ofByteArray();
        private java.util.concurrent.Flow.Subscription subscription;
        private long received;
        public java.util.concurrent.CompletionStage<byte[]> getBody(){return delegate.getBody();}
        public void onSubscribe(java.util.concurrent.Flow.Subscription s){subscription=s;delegate.onSubscribe(s);}
        public void onNext(java.util.List<java.nio.ByteBuffer> buffers){
            for(var b:buffers) received+=b.remaining();
            if(received>262144){subscription.cancel();delegate.onError(new java.io.IOException("Respuesta excesiva"));return;}
            delegate.onNext(buffers);
        }
        public void onError(Throwable e){delegate.onError(e);}
        public void onComplete(){delegate.onComplete();}
    }
    static int compare(String a,String b){String[] x=a.replaceFirst("^[vV]","").split("\\."),y=b.replaceFirst("^[vV]","").split("\\.");if(x.length!=3||y.length!=3)throw new IllegalArgumentException();for(int i=0;i<3;i++){int c=Integer.compare(Integer.parseInt(x[i]),Integer.parseInt(y[i]));if(c!=0)return c;}return 0;}
    static void configure(Component parent){String repo=JOptionPane.showInputDialog(parent,"Repositorio público GitHub (usuario/repositorio). Vacío para desactivar.",prefs().get("updateRepo",DEFAULT_REPO));if(repo==null)return;repo=repo.trim();if(repo.isEmpty()){prefs().put("updateRepo","");return;}if(!repo.matches(REPO_PATTERN)||repo.endsWith("/.")||repo.endsWith("/..")){JOptionPane.showMessageDialog(parent,"Formato inválido.");return;}prefs().put("updateRepo",repo);check(parent,true);}
    private static boolean checking;
    private static long lastAttempt;
    private static String lastRepo="";
    static void check(Component parent,boolean manual){
        String repo=prefs().get("updateRepo",DEFAULT_REPO);
        if(!repo.matches(REPO_PATTERN)||repo.endsWith("/.")||repo.endsWith("/.."))return;
        long now=System.nanoTime();
        if(checking || (repo.equals(lastRepo)&&now-lastAttempt<30_000_000_000L)){
            if(manual)JOptionPane.showMessageDialog(parent,"Ya hay una consulta reciente. Abre GitHub para comprobar la Release directamente.","Actualizaciones · LJ-EQ",JOptionPane.INFORMATION_MESSAGE);
            return;
        }
        checking=true;lastAttempt=now;lastRepo=repo;
        new SwingWorker<String,Void>(){
            protected String doInBackground()throws Exception{return ReleaseLookup.lookup(repo,prefs());}
            protected void done(){
                checking=false;
                if(!parent.isDisplayable())return;
                try{
                    String tag=get();int order=compare(tag,VERSION);
                    if(order>0){if(JOptionPane.showConfirmDialog(parent,"LJ-EQ "+tag+" disponible. ¿Abrir Release en GitHub?","Nueva versión",JOptionPane.YES_NO_OPTION)==JOptionPane.YES_OPTION)openRelease(repo);}
                    else if(manual)JOptionPane.showMessageDialog(parent,"Instalada: "+VERSION+" · Publicada: "+tag+". No hay una versión superior publicada.","Actualizaciones · LJ-EQ",JOptionPane.INFORMATION_MESSAGE);
                }catch(Exception e){if(manual){Throwable cause=e.getCause()==null?e:e.getCause();String detail=cause instanceof java.io.IOException&&cause.getMessage()!=null?cause.getMessage():"Comprueba conexión y repositorio.";if(JOptionPane.showConfirmDialog(parent,new Object[]{"No se pudo comprobar la actualización.",detail,"¿Abrir GitHub directamente?"},"Actualizaciones · LJ-EQ",JOptionPane.YES_NO_OPTION,JOptionPane.WARNING_MESSAGE)==JOptionPane.YES_OPTION)openRelease(repo);}}
            }
        }.execute();
    }
    private static void openRelease(String repo){try{if(Desktop.isDesktopSupported()&&Desktop.getDesktop().isSupported(Desktop.Action.BROWSE))Desktop.getDesktop().browse(URI.create("https://github.com/"+repo+"/releases/latest"));}catch(Exception ignored){}}
}
