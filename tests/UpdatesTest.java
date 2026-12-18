package local.vicephone.companion;

import org.json.*;

// Run under Android app_process with the app and test dex on the classpath.
public class UpdatesTest {
    static JSONObject release(String version,boolean pre)throws Exception {
        String tag="v"+version,name="VicePhone-"+version+".apk";
        JSONObject file=new JSONObject().put("name",name).put("size",123).put("state","uploaded")
            .put("digest","sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef")
            .put("browser_download_url","https://github.com/ethanfel/Vice-Phone/releases/download/"+tag+"/"+name);
        return new JSONObject().put("tag_name",tag).put("prerelease",pre)
            .put("draft",false).put("assets",new JSONArray().put(file));
    }
    static void expect(boolean ok){if(!ok)throw new AssertionError();}
    public static void main(String[] args)throws Exception{
        JSONArray list=new JSONArray().put(release("0.4.7-dev.3",true)).put(release("0.4.7-dev.12",true))
            .put(release("0.4.6",false)).put(release("1.2.3",false).put("draft",true));
        JSONObject bad=release("5.0.0",false);
        bad.getJSONArray("assets").getJSONObject(0).put("browser_download_url","https://invalid.invalid/unknown.apk");
        list.put(bad);
        expect(Updates.select(list,"0.4.6-dev.1",false).name.equals("0.4.6"));
        expect(Updates.select(list,"0.4.6",true).name.equals("0.4.7-dev.12"));
        expect(Updates.select(list,"0.4.6",false)==null);
        expect(Updates.select(list,"0.4.7",true)==null);
        System.out.println("Release, Dev, draft, download allowlist and downgrade checks passed");
    }
}
