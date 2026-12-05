package lj.eq;
import java.io.IOException;
import java.net.http.HttpHeaders;
import java.util.*;
public final class ReleaseLookupTest {
    static void check(boolean value){if(!value)throw new AssertionError();}
    public static void main(String[] args)throws Exception{
        String repo="LuisJose713/LJ-EQ", path="/"+repo+"/releases/tag/v0.4.6";
        check(ReleaseLookup.redirectTag(repo,path).equals("v0.4.6"));
        check(ReleaseLookup.redirectTag(repo,"https://github.com"+path).equals("v0.4.6"));
        for(String invalid:new String[]{"https://evil.example"+path,"http://github.com"+path,"https://github.com:444"+path,"https://user@github.com"+path,path+"?x=1",path+"/extra","/other/repo/releases/tag/v1.0.0","/"+repo+"/releases/tag/V.10.0.1","/login"}){
            try{ReleaseLookup.redirectTag(repo,invalid);throw new AssertionError(invalid);}catch(IOException expected){}
        }
        check(ReleaseLookup.apiTag("{\"tag_name\":\"v0.4.6\"}").equals("v0.4.6"));
        check(ReleaseLookup.retryAt(HttpHeaders.of(Map.of("X-RateLimit-Remaining",List.of("0"),"X-RateLimit-Reset",List.of("1800")),(k,v)->true),1000)==1800);
        check(ReleaseLookup.retryAt(HttpHeaders.of(Map.of("Retry-After",List.of("120")),(k,v)->true),1000)==1120);
        check(ReleaseLookup.retryAt(HttpHeaders.of(Map.of(),(k,v)->true),1000)==1060);
        System.out.println("OK: release redirect validation, API tag, rate-limit cooldown");
    }
}
