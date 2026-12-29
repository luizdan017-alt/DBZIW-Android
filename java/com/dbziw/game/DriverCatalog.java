package com.dbziw.game;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/** As fontes de drivers Vulkan (releases publicas do GitHub; a lista vem do launcher do Tenkaichi 3) e a leitura das releases. */
final class DriverCatalog {
    static final class Asset {
        final String name, url;
        final long size;
        String shaUrl;   /* "<nome>.sha256" na mesma release, se existir */

        Asset(String name, String url, long size) {
            this.name = name;
            this.url = url;
            this.size = size;
        }
    }

    static final class Release {
        final String title, tag, date;
        final List<Asset> assets = new ArrayList<Asset>();

        Release(String title, String tag, String date) {
            this.title = title;
            this.tag = tag;
            this.date = date;
        }
    }

    /** O GitHub recusou por limite de consultas (60 por hora sem login). */
    static final class RateLimitException extends IOException {
        RateLimitException(String m) {
            super(m);
        }
    }

    enum Family { ADRENO, MALI, POWERVR }

    enum Source {
        ARMSX2_TURNIP("Turnip (bmdhacks)", "bmdhacks/armsx2-turnip", Family.ADRENO),
        MR_PURPLE("Turnip (MrPurple)", "MrPurple666/purple-turnip", Family.ADRENO),
        STEVEN("Turnip (StevenMXZ)", "StevenMXZ/Adreno-Tools-Drivers", Family.ADRENO),
        KIMCHI("Turnip (K11MCH1)", "K11MCH1/AdrenoToolsDrivers", Family.ADRENO),
        BANNER("Turnip (The412Banner)", "The412Banner/Banners-Turnip", Family.ADRENO),
        PANVK_JIM("PanVK Mali (JimVulkan)", "JimVulkan/mali-panvk", Family.MALI),
        PANVK_FRIST("PanVK Mali (FristOneRR)", "FristOneRR/FristOneRR-Panvk-Driver", Family.MALI),
        PVR_ROGUE("PowerVR Rogue (JimVulkan)", "JimVulkan/img-pvr", Family.POWERVR),
        PVR_VOLCANIC("FreePVR Volcanic (FreeSilicon)", "freesilicon/mesa", Family.POWERVR);

        final String label, repo;
        final Family family;

        Source(String label, String repo, Family family) {
            this.label = label;
            this.repo = repo;
            this.family = family;
        }

        String page() {
            return "https://github.com/" + repo + "/releases";
        }
    }

    /** Um pacote de driver para Android: .zip ou .adpkg; nunca o .tar.gz (Linux) nem os "symbols-*" de depuracao. */
    static boolean okName(String n) {
        String l = n.toLowerCase(Locale.ROOT);
        if (!(l.endsWith(".zip") || l.endsWith(".adpkg"))) return false;
        if (l.contains("armv7") || l.endsWith("icd.zip")) return false;   /* 32 bits e pacotes de Linux nao servem aqui */
        if (l.startsWith("symbols") || l.contains("-linux") || l.contains("wayland") || l.contains("glibc")) return false;
        return true;
    }

    /** As fontes que servem a GPU (a string do OpenGL, ex.: "Adreno (TM) 610", "Mali-G52", "PowerVR Rogue GE8320").
     *  GPU ainda desconhecida: todas. Outra GPU: nenhuma (da para IMPORTAR um .zip). */
    static List<Source> forGpu(String gpu) {
        String g = gpu == null ? "" : gpu.toLowerCase(Locale.ROOT);
        Family want = g.contains("adreno") ? Family.ADRENO : g.contains("mali") ? Family.MALI : g.contains("powervr") ? Family.POWERVR : null;
        List<Source> out = new ArrayList<Source>();
        for (Source s : Source.values()) if (g.isEmpty() || s.family == want) out.add(s);
        return out;
    }

    static List<Release> parseReleases(String json) throws org.json.JSONException {
        JSONArray arr = new JSONArray(json);
        List<Release> out = new ArrayList<Release>();
        for (int i = 0; i < arr.length(); i++) {
            JSONObject r = arr.getJSONObject(i);
            if (r.optBoolean("draft", false)) continue;
            String tag = r.optString("tag_name", "");
            String title = r.optString("name", "");
            Release rel = new Release(title.isEmpty() ? tag : title, tag, r.optString("published_at", "").split("T")[0]);
            JSONArray as = r.optJSONArray("assets");
            if (as == null) continue;
            Map<String, String> sha = new HashMap<String, String>();
            for (int k = 0; k < as.length(); k++) {
                JSONObject a = as.getJSONObject(k);
                String n = a.optString("name", "");
                if (n.toLowerCase(Locale.ROOT).endsWith(".sha256")) sha.put(n.substring(0, n.length() - 7), a.optString("browser_download_url", ""));
            }
            for (int k = 0; k < as.length(); k++) {
                JSONObject a = as.getJSONObject(k);
                String n = a.optString("name", ""), url = a.optString("browser_download_url", "");
                if (!okName(n) || !url.startsWith("https://")) continue;
                Asset as1 = new Asset(n, url, a.optLong("size", 0));
                String sh = sha.get(n);
                if (sh != null && sh.startsWith("https://")) as1.shaUrl = sh;
                rel.assets.add(as1);
            }
            if (!rel.assets.isEmpty()) out.add(rel);
        }
        return out;
    }

    private static final Map<String, Object[]> cache = new HashMap<String, Object[]>();   /* repo -> {tempo, lista} */
    private static final long TTL_MS = 15 * 60 * 1000L;

    @SuppressWarnings("unchecked")
    static synchronized List<Release> releases(Source s, boolean refresh) throws IOException {
        Object[] c = cache.get(s.repo);
        if (!refresh && c != null && System.currentTimeMillis() - (Long) c[0] < TTL_MS) return (List<Release>) c[1];
        String body = getText("https://api.github.com/repos/" + s.repo + "/releases?per_page=15");
        List<Release> l;
        try {
            l = parseReleases(body);
        } catch (org.json.JSONException e) {
            throw new IOException("Resposta do GitHub ilegível.");
        }
        cache.put(s.repo, new Object[]{System.currentTimeMillis(), l});
        return l;
    }

    /** GET de texto (https). Erros viram IOException com mensagem em portugues; 403/429 sem consultas sobrando: RateLimitException. */
    static String getText(String url) throws IOException {
        if (!url.startsWith("https://") && !DriverDownloader.allowHttp) throw new IOException("Só https.");
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(15000);
        c.setReadTimeout(20000);
        c.setRequestProperty("Accept", "application/vnd.github+json");
        c.setRequestProperty("User-Agent", "DBZIW-Android");
        try {
            int code = c.getResponseCode();
            if (code == 403 || code == 429) {
                String left = c.getHeaderField("X-RateLimit-Remaining");
                if (code == 429 || "0".equals(left)) {
                    long reset = c.getHeaderFieldLong("X-RateLimit-Reset", 0);
                    long min = reset > 0 ? Math.max(1, (reset * 1000 - System.currentTimeMillis()) / 60000) : 0;
                    throw new RateLimitException("O GitHub limitou as consultas (60 por hora sem login)" + (min > 0 ? "; libera em cerca de " + min + " min" : "") + ".");
                }
            }
            if (code != 200) throw new IOException("O servidor respondeu " + code + ".");
            InputStream in = c.getInputStream();
            try {
                ByteArrayOutputStream o = new ByteArrayOutputStream();
                byte[] b = new byte[16384];
                int r;
                while ((r = in.read(b)) > 0) {
                    o.write(b, 0, r);
                    if (o.size() > (4 << 20)) throw new IOException("Resposta grande demais.");
                }
                return o.toString("UTF-8");
            } finally {
                in.close();
            }
        } finally {
            c.disconnect();
        }
    }
}
