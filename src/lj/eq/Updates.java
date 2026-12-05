package lj.eq;
import javax.swing.*;
import java.awt.*;
import java.net.*;
import java.net.http.*;
import java.time.Duration;
import java.util.prefs.Preferences;
import java.util.regex.*;
final class Updates {
    static final String VERSION="0.4.6";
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
    static void check(Component parent,boolean manual){String repo=prefs().get("updateRepo",DEFAULT_REPO);if(!repo.matches(REPO_PATTERN)||repo.endsWith("/.")||repo.endsWith("/.."))return;
        new SwingWorker<String,Void>(){protected String doInBackground()throws Exception{HttpClient c=HttpClient.newBuilder().followRedirects(HttpClient.Redirect.NEVER).connectTimeout(Duration.ofSeconds(5)).build();HttpRequest r=HttpRequest.newBuilder(URI.create("https://api.github.com/repos/"+repo+"/releases/latest")).header("Accept","application/vnd.github+json").header("User-Agent","LJ-EQ-Studio/"+VERSION).timeout(Duration.ofSeconds(8)).build();var response=c.<byte[]>sendAsync(r,info -> new LimitedBody()).orTimeout(8, java.util.concurrent.TimeUnit.SECONDS).get();if(response.statusCode()==404)throw new java.io.IOException("No hay una release pública disponible.");if(response.statusCode()!=200)throw new java.io.IOException("GitHub HTTP "+response.statusCode());String body=new String(response.body(),java.nio.charset.StandardCharsets.UTF_8);Matcher m=Pattern.compile("\"tag_name\"\\s*:\\s*\"([vV]?[0-9]{1,6}\\.[0-9]{1,6}\\.[0-9]{1,6})\"").matcher(body);if(!m.find())throw new java.io.IOException("La release tiene un tag incompatible. Usa vX.Y.Z, sin punto después de v.");return m.group(1);}
        protected void done(){try{String tag=get();if(compare(tag,VERSION)>0){if(JOptionPane.showConfirmDialog(parent,"LJ-EQ "+tag+" disponible. ¿Abrir release oficial en GitHub?","Nueva versión",JOptionPane.YES_NO_OPTION)==JOptionPane.YES_OPTION)Desktop.getDesktop().browse(URI.create("https://github.com/"+repo+"/releases/latest"));}else if(manual)JOptionPane.showMessageDialog(parent,"Tienes la última versión publicada ("+VERSION+").");}catch(Exception e){if(manual){Throwable cause=e.getCause()==null?e:e.getCause();String detail=cause instanceof java.io.IOException&&cause.getMessage()!=null?cause.getMessage():"Comprueba la conexión y el repositorio.";JOptionPane.showMessageDialog(parent,new Object[]{"No se pudo comprobar la actualización.",detail},"Actualizaciones · LJ-EQ",JOptionPane.WARNING_MESSAGE);}}}}.execute();
    }
}
