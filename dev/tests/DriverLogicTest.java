package com.dbziw.game;

import com.sun.net.httpserver.HttpServer;

import java.io.*;
import java.net.InetSocketAddress;
import java.nio.file.Files;
import java.util.*;
import java.util.zip.*;

/** Testa no computador (JVM) a logica dos drivers: GpuDrivers, DriverCatalog, DriverDownloader. Uso: ver dev/tests/rodar_testes.sh */
public class DriverLogicTest {
    static int bad;

    static void check(String n, boolean ok) { System.out.println("[" + (ok ? "OK" : "FALHA") + "] " + n); if (!ok) bad++; }

    static byte[] elf(int machine, int cls, int type) {
        byte[] b = new byte[4096];
        b[0] = 0x7F; b[1] = 'E'; b[2] = 'L'; b[3] = 'F'; b[4] = (byte) cls; b[5] = 1;
        b[16] = (byte) type; b[17] = (byte) (type >> 8); b[18] = (byte) machine; b[19] = (byte) (machine >> 8);
        return b;
    }

    static byte[] zip(Object... kv) throws IOException {
        ByteArrayOutputStream bo = new ByteArrayOutputStream();
        ZipOutputStream z = new ZipOutputStream(bo);
        for (int i = 0; i < kv.length; i += 2) {
            z.putNextEntry(new ZipEntry((String) kv[i]));
            byte[] d = kv[i + 1] instanceof String ? ((String) kv[i + 1]).getBytes("UTF-8") : (byte[]) kv[i + 1];
            z.write(d);
            z.closeEntry();
        }
        z.close();
        return bo.toByteArray();
    }

    static GpuDrivers.Result imp(GpuDrivers g, byte[] z) { return g.importStream(new ByteArrayInputStream(z)); }

    public static void main(String[] a) throws Exception {
        File root = Files.createTempDirectory("drvtest").toFile();
        GpuDrivers g = new GpuDrivers(root);
        String meta = "{\"schemaVersion\":1,\"name\":\"Turnip Teste\",\"driverVersion\":\"Vulkan 1.3.300\",\"libraryName\":\"vulkan.ad07XX.so\"}";
        check("sem drivers: lista vazia, selecionado nulo", g.list().isEmpty() && g.selected() == null);

        GpuDrivers.Result r = imp(g, zip("meta.json", meta, "vulkan.ad07XX.so", elf(183, 2, 3)));
        check("importa pacote valido", r.driver != null && r.error == null && r.driver.name.equals("Turnip Teste") && r.driver.library.equals("vulkan.ad07XX.so") && r.driver.version.equals("Vulkan 1.3.300"));
        check("id seguro e arquivo na pasta do driver", r.driver.id.equals("turnip_teste-vulkan_1.3.300") && new File(r.driver.dir, "vulkan.ad07XX.so").isFile());
        check("lista traz 1", g.list().size() == 1);
        g.select(r.driver.id);
        check("selecionar e ler", g.selected() != null && g.selected().id.equals(r.driver.id));
        g.select(null);
        check("selecionar null volta ao sistema", g.selected() == null);
        g.select("nao-existe");
        check("id selecionado que sumiu -> sistema", g.selected() == null);

        r = imp(g, zip("vulkan.so", elf(62, 2, 3)));
        check("recusa ELF x86-64", r.driver == null && r.error.contains("arm64"));
        r = imp(g, zip("vulkan.so", elf(183, 1, 3)));
        check("recusa ELF de 32 bits", r.driver == null && r.error.contains("32 bits"));
        r = imp(g, zip("vulkan.so", elf(183, 2, 2)));
        check("recusa executavel (nao .so)", r.driver == null && r.error.contains("compartilhada"));
        r = imp(g, zip("vulkan.so", "texto qualquer que nao e ELF, mas tem mais de vinte bytes de comprimento"));
        check("recusa arquivo que nao e ELF", r.driver == null && r.error.contains("não é uma biblioteca"));
        r = imp(g, zip("leiame.txt", "oi"));
        check("recusa pacote sem .so", r.driver == null && r.error.contains("não tem um driver"));
        r = imp(g, "isto nao e zip".getBytes());
        check("recusa arquivo que nao e zip", r.driver == null && r.error != null);
        r = imp(g, zip("../../evil.so", elf(183, 2, 3), "meta.json", "{\"name\":\"Evil\",\"libraryName\":\"../../evil.so\"}"));
        check("zip com ../ nao escreve fora (so o nome-base)", !new File(root.getParentFile(), "evil.so").exists() && !new File(root, "evil.so").exists());
        check("... e o libraryName com / e ignorado: usa o .so extraido", r.driver != null && r.driver.library.equals("evil.so") && r.driver.dir.getParentFile().equals(new File(root, "drivers")));
        check("importacao ruim nao deixa lixo (.import)", !new File(root, "drivers/.import").exists());
        r = imp(g, zip("pasta/sub/outro.so", elf(183, 2, 3)));
        check("sem meta.json: usa o .so e seu nome", r.driver != null && r.driver.name.equals("outro") && r.driver.version.isEmpty());
        r = imp(g, zip("meta.json", "{quebrado", "x.so", elf(183, 2, 3)));
        check("meta.json quebrado: cai para o .so", r.driver != null && r.driver.library.equals("x.so"));
        byte[] again = zip("meta.json", meta, "vulkan.ad07XX.so", elf(183, 2, 3));
        int n0 = g.list().size();
        imp(g, again);
        check("reimportar o mesmo nao duplica", g.list().size() == n0);
        GpuDrivers.Driver d = g.list().get(0);
        g.select(d.id);
        check("apagar o escolhido volta ao sistema", g.delete(d) && g.selected() == null && !d.dir.exists());
        check("safeId", GpuDrivers.safeId("A b/C..").equals("a_b_c..") && GpuDrivers.safeId("...").equals("driver") && GpuDrivers.safeId("").equals("driver"));

        /* catalogo */
        String json = "[{\"tag_name\":\"v1\",\"name\":\"Rel 1\",\"published_at\":\"2026-05-01T10:00:00Z\",\"draft\":false,\"assets\":["
            + "{\"name\":\"drv-android.zip\",\"size\":5000000,\"browser_download_url\":\"https://x/drv-android.zip\"},"
            + "{\"name\":\"drv-android.zip.sha256\",\"size\":90,\"browser_download_url\":\"https://x/drv-android.zip.sha256\"},"
            + "{\"name\":\"drv-linux.tar.gz\",\"size\":5,\"browser_download_url\":\"https://x/drv.tar.gz\"},"
            + "{\"name\":\"symbols-1.tsv.gz\",\"size\":5,\"browser_download_url\":\"https://x/s.gz\"},"
            + "{\"name\":\"mr.adpkg.zip\",\"size\":7,\"browser_download_url\":\"http://x/mr.adpkg.zip\"}]},"
            + "{\"tag_name\":\"v0\",\"name\":\"\",\"published_at\":\"2026-04-01T10:00:00Z\",\"assets\":[{\"name\":\"a.tar.gz\",\"size\":1,\"browser_download_url\":\"https://x/a.tar.gz\"}]},"
            + "{\"tag_name\":\"d\",\"draft\":true,\"assets\":[{\"name\":\"d.zip\",\"size\":1,\"browser_download_url\":\"https://x/d.zip\"}]}]";
        List<DriverCatalog.Release> rels = DriverCatalog.parseReleases(json);
        check("releases: so a que tem pacote Android (sem draft, sem so tar.gz)", rels.size() == 1 && rels.get(0).tag.equals("v1") && rels.get(0).date.equals("2026-05-01"));
        check("assets: so .zip/.adpkg https, sem symbols/linux", rels.get(0).assets.size() == 1 && rels.get(0).assets.get(0).name.equals("drv-android.zip"));
        check("sha256 ligado ao pacote", "https://x/drv-android.zip.sha256".equals(rels.get(0).assets.get(0).shaUrl));
        check("forGpu: cada GPU so com as suas fontes; outra = nenhuma", DriverCatalog.forGpu("Adreno (TM) 610").size() == 5 && DriverCatalog.forGpu("Mali-G52").size() == 2
                && DriverCatalog.forGpu("PowerVR Rogue GE8320").size() == 2 && DriverCatalog.forGpu("").size() == 9 && DriverCatalog.forGpu("Xclipse 920").isEmpty());
        check("firstHex le 'hash  arquivo'", DriverDownloader.firstHex("E3B0C44298FC1C149AFBF4C8996FB92427AE41E4649B934CA495991B7852B855  x.zip\n").equals("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") && DriverDownloader.firstHex("curto") == null);

        /* rede local */
        final byte[] payload = zip("meta.json", meta, "vulkan.ad07XX.so", elf(183, 2, 3));
        final String good = DriverDownloader.hex(java.security.MessageDigest.getInstance("SHA-256").digest(payload));
        HttpServer s = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
        s.createContext("/ok.zip", ex -> { ex.sendResponseHeaders(200, payload.length); ex.getResponseBody().write(payload); ex.close(); });
        s.createContext("/ok.zip.sha256", ex -> { byte[] t = (good + "  ok.zip\n").getBytes(); ex.sendResponseHeaders(200, t.length); ex.getResponseBody().write(t); ex.close(); });
        s.createContext("/bad.sha256", ex -> { byte[] t = (good.replace('a', 'b').replace('0', '1') + "  x\n").getBytes(); ex.sendResponseHeaders(200, t.length); ex.getResponseBody().write(t); ex.close(); });
        s.createContext("/404", ex -> { ex.sendResponseHeaders(404, -1); ex.close(); });
        s.createContext("/limit", ex -> { ex.getResponseHeaders().add("X-RateLimit-Remaining", "0"); ex.getResponseHeaders().add("X-RateLimit-Reset", String.valueOf(System.currentTimeMillis() / 1000 + 600)); ex.sendResponseHeaders(403, -1); ex.close(); });
        s.createContext("/403plain", ex -> { ex.sendResponseHeaders(403, -1); ex.close(); });
        s.createContext("/short", ex -> { ex.getResponseHeaders().add("Content-Length", "1000"); ex.sendResponseHeaders(200, 1000); ex.getResponseBody().write(new byte[100]); ex.close(); });
        s.start();
        String base = "http://127.0.0.1:" + s.getAddress().getPort();
        File cache = new File(root, "cache");
        DriverDownloader.allowHttp = false;
        try { DriverDownloader.download(cache, base + "/ok.zip", null, null, null); check("http recusado em producao", false); } catch (IOException e) { check("http recusado em producao", true); }
        DriverDownloader.allowHttp = true;
        final long[] last = {0, 0};
        File f = DriverDownloader.download(cache, base + "/ok.zip", base + "/ok.zip.sha256", (dn, tt) -> { last[0] = dn; last[1] = tt; }, null);
        check("baixa e confere o SHA-256", f.length() == payload.length && last[0] == payload.length && last[1] == payload.length && !new File(cache, "driver.zip.part").exists());
        check("o baixado importa como driver", new GpuDrivers(root).importFile(f).driver != null);
        try { DriverDownloader.download(cache, base + "/ok.zip", base + "/bad.sha256", null, null); check("SHA errado e recusado", false); }
        catch (IOException e) { check("SHA errado e recusado e o arquivo some", e.getMessage().contains("SHA-256") && !new File(cache, "driver.zip.part").exists() && !new File(cache, "driver.zip.part").exists()); }
        try { DriverDownloader.download(cache, base + "/404", null, null, null); check("404", false); } catch (IOException e) { check("404 vira mensagem", e.getMessage().contains("404")); }
        try { DriverDownloader.download(cache, base + "/short", null, null, null); check("download incompleto", false); } catch (IOException e) { check("download incompleto e recusado", true); }
        DriverDownloader.Cancel c = new DriverDownloader.Cancel(); c.flag = true;
        try { DriverDownloader.download(cache, base + "/ok.zip", null, null, c); check("cancelar", false); } catch (IOException e) { check("cancelar para e apaga o parcial", e.getMessage().contains("Cancelado") && !new File(cache, "driver.zip.part").exists()); }
        try { DriverCatalog.getText(base + "/limit"); check("limite do GitHub", false); } catch (DriverCatalog.RateLimitException e) { check("limite do GitHub vira RateLimitException com minutos", e.getMessage().contains("60 por hora") && e.getMessage().contains("min")); }
        try { DriverCatalog.getText(base + "/403plain"); check("403 comum", false); } catch (DriverCatalog.RateLimitException e) { check("403 comum nao e limite", false); } catch (IOException e) { check("403 comum e erro comum", e.getMessage().contains("403")); }
        s.stop(0);
        System.out.println(bad == 0 ? "RESULTADO: TUDO CERTO" : "RESULTADO: " + bad + " FALHA(S)");
        System.exit(bad == 0 ? 0 : 1);
    }
}
