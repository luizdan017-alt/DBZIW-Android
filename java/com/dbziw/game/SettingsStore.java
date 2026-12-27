package com.dbziw.game;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.util.LinkedHashMap;
import java.util.Map;

/** As configuracoes do proprio jogo: o arquivo settings.txt (chave=valor) que o runtime le ao iniciar e que a
 *  tela "segure SELECT" dentro do jogo tambem grava. O launcher mexe no mesmo arquivo. */
final class SettingsStore {
    static final class Item {
        final String key, title, help;
        final String[] words, labels;

        Item(String key, String title, String[] words, String[] labels, String help) {
            this.key = key;
            this.title = title;
            this.words = words;
            this.labels = labels;
            this.help = help;
        }
    }

    static final class Section {
        final String title;
        final Item[] items;

        Section(String title, Item... items) {
            this.title = title;
            this.items = items;
        }
    }

    private static final String[] OFF_ON = {"Desligado", "Ligado"};
    private static final String[] ON_OFF = {"Ligado", "Desligado"};

    private final File file;
    private final Map<String, String> values = new LinkedHashMap<String, String>();
    final Section[] sections;

    SettingsStore(File dir) {
        file = new File(dir, "settings.txt");
        sections = buildSections();
        load();
    }

    private static Item[] player(String p) {
        return new Item[]{
                new Item(p + "_health", "Vida", new String[]{"normal", "infinite", "onehit", "sevenbars"},
                        new String[]{"Normal", "Infinita", "Golpe único", "Até 7 barras"},
                        "Infinita: as barras sempre cheias (7). Golpe único: o primeiro golpe encerra a luta. Até 7 barras: itens de cura e viradas enchem até 7."),
                new Item(p + "_ki", "Ki", new String[]{"normal", "infinite", "none", "nodrain"},
                        new String[]{"Normal", "Infinito", "Nenhum", "Nunca gasta"},
                        "Infinito: sempre cheio. Nenhum: sem ki, e nada carrega. Nunca gasta: fica onde está até um ataque de ki ou uma fuga usar."),
                new Item(p + "_fatigue", "Cansaço", new String[]{"normal", "never", "onehit"},
                        new String[]{"Normal", "Nunca cansa", "Cansa após um golpe"},
                        "Nunca cansa: o medidor de cansaço fica vazio. Cansa após um golpe: um único golpe enche."),
                new Item(p + "_body", "Corpo Supremo", new String[]{"off", "on"}, OFF_ON,
                        "Golpes normais não fazem cambalear: a resistência do Aura Burst o tempo todo."),
                new Item(p + "_speed", "Velocidade", new String[]{"normal", "fast", "veryfast", "ultrafast"},
                        new String[]{"Normal", "Rápida", "Muito rápida", "Ultra rápida"},
                        "Quão rápido o lutador se move: 1,5, 2 ou 2,5 vezes. Os golpes ainda acertam nas três."),
                new Item(p + "_fusion", "Fusão, Aura Burst", new String[]{"normal", "unlimited"},
                        new String[]{"Normal", "Ilimitada"},
                        "Uma fusão (Gogeta, Gotenks) dura até o fim da luta, e o Aura Burst até o lutador cansar; o ki fica cheio nesse tempo.")};
    }

    private static Section[] buildSections() {
        Section display = new Section("Exibição",
                new Item("menus", "Menus", new String[]{"stretched", "border", "black"},
                        new String[]{"Esticado (16:9)", "4:3 com bordas", "4:3 barras pretas"},
                        "Esticado: os menus ocupam a tela 16:9 inteira. 4:3: os menus ficam no meio, com bordas douradas ou barras pretas nas laterais. As lutas e os filmes são sempre 16:9."),
                new Item("hud", "HUD das lutas", new String[]{"edges", "middle", "stretched"},
                        new String[]{"Nas laterais", "No meio", "Esticado"},
                        "Barras de vida, medidores, rostos e relógio da luta sem esticar: cada um na sua lateral, no meio da tela (como numa tela 4:3) ou esticados pela tela 16:9."),
                new Item("fight_pace", "Taxa de quadros nas lutas", new String[]{"fast", "even"},
                        new String[]{"Até 60", "Constante"},
                        "Até 60: o máximo de quadros que o aparelho conseguir, com o ritmo um pouco irregular. Constante: 60 onde o aparelho acompanha, senão 30 estáveis. Alguns acham mais suave."));
        Section extras = new Section("Extras",
                new Item("unlock_all", "Liberar tudo", new String[]{"0", "1"}, OFF_ON,
                        "Todos os lutadores, cenários, trajes e cápsulas, e 9.999.999 Zenni, no save carregado. Salve no jogo para manter. Seus desbloqueios são copiados antes e voltam ao desligar."),
                new Item("aura_glow", "Brilho do Aura Burst", new String[]{"game", "off"}, ON_OFF,
                        "Ligado: o brilho escuro sobre o lutador em Aura Burst, como no jogo. Desligado: sem brilho, só a aura (nos dois lutadores)."),
                new Item("destroyed_stages", "Cenários destruídos", new String[]{"off", "on"}, OFF_ON,
                        "Namek, a Ilha, a Cidade e o Deserto Rochoso são disputados nas versões destruídas, como no Budokai 3."),
                new Item("hidden_characters", "Personagens ocultos", new String[]{"off", "on"}, OFF_ON,
                        "Sete trajes viram personagens que o jogo esconde: Bubbles, Giru, Babidi, Goku com scouter, Gotenks fantasma (dois) e o fantasma de Buuhan."),
                new Item("mission_clock", "Relógio das missões", new String[]{"runs", "stopped"}, ON_OFF,
                        "Ligado: as missões com tempo do Dragon Mission correm no relógio, como no jogo. Desligado: nunca acabam o tempo."));
        return new Section[]{display, extras, new Section("Trapaças: jogador 1 (você)", player("p1")),
                new Section("Trapaças: jogador 2 (o oponente)", player("p2"))};
    }

    void load() {
        values.clear();
        BufferedReader r = null;
        try {
            r = new BufferedReader(new InputStreamReader(new FileInputStream(file), "UTF-8"));
            String line;
            while ((line = r.readLine()) != null) {
                int eq = line.indexOf('=');
                if (line.startsWith("#") || eq <= 0) continue;
                values.put(line.substring(0, eq).trim(), line.substring(eq + 1).trim());
            }
        } catch (Exception e) {
            /* sem arquivo ainda: valem os padroes (a primeira escolha de cada item) */
        } finally {
            if (r != null) {
                try {
                    r.close();
                } catch (Exception e) {
                    /* ignora */
                }
            }
        }
    }

    int index(Item it) {
        String v = values.get(it.key);
        if (v == null) return 0;
        for (int i = 0; i < it.words.length; i++) {
            if (v.startsWith(it.words[i])) return i;
        }
        return 0;
    }

    void set(Item it, int idx) {
        values.put(it.key, it.words[idx]);
        save();
    }

    void resetDefaults() {
        values.clear();
        save();
    }

    void save() {
        File tmp = new File(file.getParentFile(), "settings.txt.tmp");
        Writer w = null;
        try {
            w = new OutputStreamWriter(new FileOutputStream(tmp), "UTF-8");
            w.write("# Infinite World: as configurações do port (pelo launcher, ou no jogo: segure SELECT)\n");
            w.write("# menus=stretched|border|black  hud=edges|middle|stretched  fight_pace=fast|even  resolution=100|90|80|70\n");
            w.write("# l2r2=rear|front  unlock_all=0|1\n");
            StringBuilder known = new StringBuilder();
            for (Section s : sections) {
                for (Item it : s.items) {
                    w.write(it.key + "=" + it.words[index(it)] + "\n");
                    known.append(it.key).append('\n');
                }
            }
            for (Map.Entry<String, String> e : values.entrySet()) {
                if (!known.toString().contains(e.getKey() + "\n")) w.write(e.getKey() + "=" + e.getValue() + "\n");
            }
            w.close();
            w = null;
            if (!tmp.renameTo(file)) {
                file.delete();
                tmp.renameTo(file);
            }
        } catch (Exception e) {
            /* sem espaco ou sem permissao: a escolha vale so nesta tela */
        } finally {
            if (w != null) {
                try {
                    w.close();
                } catch (Exception e) {
                    /* ignora */
                }
            }
        }
    }
}
