# HANDOFF - DBZ Infinite World Android (30/12/2026, versão 1.6)

## Feito na 1.6 (não testado no aparelho)
- Capa do launcher com cantos arredondados (LauncherActivity, outline de 16 dp).
- CONTROLES > MAPEAMENTO DOS BOTÕES (MappingActivity, PadMap, ControllerInput): mapa por aparelho em prefs `map_<vendor>_<product>_<hash>`.
  Todos os controles alimentam o jogador 1. A ordem de BUTTON_1..12 dos genéricos é uma suposição (adaptador estilo PS2).
- MENU > MEDIDOR e TAMANHO DO MEDIDOR (MeterView, SysStats): RAM do aparelho, CPU do processo do jogo, GPU por sysfs
  (N/D se o Android negar; caminhos não confirmados no Moto G9 Play). Prefs show_meter, meter_scale, meter_x, meter_y.

## Pendente
1. Mudar a resolução dentro do jogo (hoje: prefs out_size/res_pct lidas em GameActivity ao iniciar).
2. Otimizações seguras de FPS: falta log completo (linhas GPU:, resolução, vk:) da mesma luta em 100% e 50%.
3. DIFFICULTY no menu Dragon Duel do jogo (precisa da listagem da ISO).

## Build e publicação
github.com/luizdan017-alt/DBZIW-Android (privado). Push em main compila (ci/build.sh) e publica em Releases; log no ramo build-log.
Runtime: arielxflores/DBZ-Infinite-World-Vita, commit 679fb72. Não trocar inputs/debug.keystore. Pedir token novo ao usuário.
