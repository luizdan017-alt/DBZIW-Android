# HANDOFF - DBZ Infinite World Android (atualizado em 27/12/2026, versão 1.2)

## Como falar com o usuário
Toda resposta começa com `[KS NEXUS]`; chamá-lo de «бро»; sempre português do Brasil; começar pelo resultado; sem sermão. Relatório em 4 partes: arquivos, build, checagens isoladas, comportamento no aparelho. Nunca inventar offsets; nunca dizer que funciona sem ter observado.

## Onde está tudo
- Repositório PRIVADO: github.com/luizdan017-alt/DBZIW-Android (código, `ci/build.sh`, `.github/workflows/build.yml`; em `inputs/`: SLUS_218.42, arte-privada.zip, debug.keystore). Cada push em `main` gera o APK (artefato DBZIW-apk). O log do build fica no ramo `build-log`.
- **Termux não é mais usado.** Para publicar, o assistente precisa de um token classic (escopos repo e workflow) enviado pelo usuário; o token usado até aqui foi exposto no chat e deve ser revogado.
- Sem o token: `git clone` falha (repo privado) → pedir um novo.
- Runtime: clonado no build de github.com/arielxflores/DBZ-Infinite-World-Vita, commit 679fb72 (tag v1.1). Referência: dfdx047/Tenkaichi3DecompAndroid.
- Aparelho: Moto G9 Play (Adreno 610, Android 11). Só H.264 por hardware (OMX.qcom.video.decoder.avc); MPEG-2: nenhum.

## Feito
- Vulkan (vkgl) ligado ao jogo como opção; OpenGL ES é o padrão; volta sozinho se falhar. Autoteste no aparelho: 19/19 com driver do sistema e com Turnip ARMSX2 axfl3-012.
- 1.1: cache de pipelines (`files/vulkan_pipelines.bin`), linha `vk: N quadros, ...` a cada 600 quadros no log.
- Launcher retrato com banner, quatro abas fixas embaixo (JOGAR, VÍDEO, CONTROLES, SOBRE; 1.2), letras brancas em botões vermelhos, sem sons, editor de controles.
- 1.1: botão MENU translúcido; segurar 2 s para arrastar (posição salva em menu_x/menu_y).
- 1.1: JOGAR > Luta > Dificuldade da CPU (pref `cpu_level`: -1, 0, 3, 7, 11, 15).

## Dificuldade da CPU: fatos medidos no SLUS e suposições
- Medido (desmontagem): função 0x26EC50 calcula o nível por lutador; tabela de IA em 0x54FF00, passo 0xB8; `+0x17` = base do modo (`+0x16`) + halfword cfg+0x6A2+2*i, limitado a 15 em 0x26EEBC; `+0x17` indexa o ponteiro de parâmetros em script+0x1B4 (16 blocos).
- `tools/patch_ai.py` intercepta 0x26EEBC (6 cópias) → `native/iw_ai.c`, que registra `ai: lutador i: nivel do jogo N, usado M` (40 linhas no máximo).
- Suposição: número maior = mais difícil (o jogo mapeia escolhas crescentes para valores crescentes). NÃO confirmado em jogo.
- O candidato antigo (`+0x20` de cada lutador, em BattleAI_LoadScripts) vai para `+0x14`; não é o nível usado nos parâmetros principais.

## Vídeos
- São MPEG-2 (SFD), decodificados por software. Um decodificador H.264 não lê MPEG-2.
- O usuário NÃO quer importar vídeos (removido da tela).
- O tocador MediaCodec (`native/video/movie_android.inc`, via `tools/patch_movie.py`) está compilado e só age se existir `<files>/movies/NOME.mp4`; nunca testado.
- Opções sem importação: (a) converter no GitHub e embutir os MP4 no APK (24 SFD, 1,16 GB, precisam ser enviados uma vez ao repositório como release; o APK cresce muito); (b) converter dentro do app na primeira execução (precisa de um decodificador MPEG-2 em software, ex. libmpeg2, + codificador H.264 do aparelho); (c) otimizar o caminho atual. Aguardando escolha.

## Pendências (ordem)
1. Testar no aparelho: botão MENU, dificuldade (linhas `ai:`, uma luta em Muito fácil e outra em Máxima), Vulkan numa luta (mandar o log com linhas `vk:`), launcher.
2. Vulkan: comparar FPS com OpenGL na mesma luta; depois otimizar passes (STORE/LOAD da profundidade, quebras de passe). Um log de 27/12 mostrou 58,6 quadros/s numa luta, sem indicar o renderizador.
3. Vídeos: escolher (a), (b) ou (c).

## Testes (no computador)
`IW_RT=<runtime> IW_GS_GLES=<gs_gles.c ajustado por tools/patch_gles.py> bash dev/tests/rodar_testes.sh` — todos passaram em 27/12 (inclui renderizador real GL x Vulkan no x86).

## Armadilhas
- Não copiar arquivos antigos por cima de `ci/build.sh` (já apagou uma correção).
- Em `ci/build.sh` não usar `nm | grep -q` com pipefail.
