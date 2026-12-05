package lj.eq;

import java.io.IOException;
import java.net.URI;
import java.net.http.*;
import java.time.*;
import java.util.concurrent.TimeUnit;
import java.util.prefs.Preferences;
import java.util.regex.*;

/** Discover a published version without following redirects or downloading executables. */
final class ReleaseLookup {
    private static final String TAG="[vV]?[0-9]{1,6}\\.[0-9]{1,6}\\.[0-9]{1,6}";
    static String redirectTag(String repo,String location) throws IOException {
        try {
            URI base=URI.create("https://github.com/"+repo+"/releases/latest");
            URI target=base.resolve(location);
            String prefix="/"+repo+"/releases/tag/", path=target.getRawPath();
            if(!"https".equalsIgnoreCase(target.getScheme()) || !"github.com".equalsIgnoreCase(target.getHost()) || target.getUserInfo()!=null || (target.getPort()!=-1&&target.getPort()!=443) || target.getRawQuery()!=null || target.getRawFragment()!=null || path==null || !path.regionMatches(true,0,prefix,0,prefix.length())) throw new IllegalArgumentException();
            String tag=path.substring(prefix.length());
            if(!tag.matches(TAG))throw new IllegalArgumentException();
            return tag;
        }catch(IllegalArgumentException e){throw new IOException("El enlace de Release no contiene un tag válido del repositorio. Usa vX.Y.Z.");}
    }
    static long retryAt(HttpHeaders headers,long now){
        long delay=60, reset=now;
        try{delay=Math.max(delay,Long.parseLong(headers.firstValue("Retry-After").orElse("0")));}catch(NumberFormatException ignored){}
        if("0".equals(headers.firstValue("X-RateLimit-Remaining").orElse(""))) {
            try{reset=Long.parseLong(headers.firstValue("X-RateLimit-Reset").orElse(""));}catch(NumberFormatException ignored){reset=now+3600;}
        }
        return Math.max(now+Math.min(delay,86400),Math.min(reset,now+86400));
    }
    static String apiTag(String body)throws IOException{
        Matcher m=Pattern.compile("\"tag_name\"\\s*:\\s*\"("+TAG+")\"").matcher(body);
        if(!m.find())throw new IOException("Tag incompatible. Usa vX.Y.Z.");
        return m.group(1);
    }
    private static IOException limited(long until){return new IOException("GitHub limitó las consultas. Próxima consulta a la API después de "+Instant.ofEpochSecond(until).atZone(ZoneId.systemDefault()).toLocalTime().withNano(0)+". Puedes abrir la Release en el navegador.");}
    static String lookup(String repo,Preferences prefs)throws Exception{
        HttpClient c=HttpClient.newBuilder().followRedirects(HttpClient.Redirect.NEVER).connectTimeout(Duration.ofSeconds(5)).build();
        HttpRequest web=HttpRequest.newBuilder(URI.create("https://github.com/"+repo+"/releases/latest")).method("HEAD",HttpRequest.BodyPublishers.noBody()).header("User-Agent","LJ-EQ-Studio/"+Updates.VERSION).timeout(Duration.ofSeconds(8)).build();
        var response=c.sendAsync(web,HttpResponse.BodyHandlers.discarding()).orTimeout(8,TimeUnit.SECONDS).get();
        int status=response.statusCode();
        if(status==301||status==302||status==303||status==307||status==308)return redirectTag(repo,response.headers().firstValue("Location").orElse(""));
        if(status==403||status==429)throw new IOException("GitHub restringió temporalmente la consulta web. Abre la Release en tu navegador.");
        if(status==404)throw new IOException("No se encontró una Release pública.");
        if(status!=200&&status!=405)throw new IOException("GitHub web HTTP "+status);
        long now=Instant.now().getEpochSecond(), blocked=prefs.getLong("updateApiBlockedUntil",0);
        if(blocked>now)throw limited(blocked);
        HttpRequest api=HttpRequest.newBuilder(URI.create("https://api.github.com/repos/"+repo+"/releases/latest")).header("Accept","application/vnd.github+json").header("User-Agent","LJ-EQ-Studio/"+Updates.VERSION).timeout(Duration.ofSeconds(8)).build();
        var result=c.<byte[]>sendAsync(api,info->new Updates.LimitedBody()).orTimeout(8,TimeUnit.SECONDS).get();
        if(result.statusCode()==403||result.statusCode()==429){long until=retryAt(result.headers(),now);prefs.putLong("updateApiBlockedUntil",until);throw limited(until);}
        if(result.statusCode()!=200)throw new IOException("GitHub API HTTP "+result.statusCode());
        return apiTag(new String(result.body(),java.nio.charset.StandardCharsets.UTF_8));
    }
}
