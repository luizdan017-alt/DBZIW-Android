# DBZIW Android

Port nativo para Android (arm64) de **Dragon Ball Z: Infinite World** (PlayStation 2, versão USA, SLUS-21842), feito sobre o port do PS Vita. O código do executável do jogo é recompilado para C e roda nativamente, sem emulador.

Este é um projeto de fãs, sem fins lucrativos, **em desenvolvimento**.

## Nenhum arquivo do jogo é distribuído

Este repositório **não contém nem distribui** a ISO, o executável, o código recompilado a partir dele, texturas, modelos, áudio, vídeos, capa, logotipo ou qualquer outro arquivo do jogo. As imagens do launcher aqui são substitutas simples. **Você precisa da sua própria cópia original do jogo.** O APK compilado contém código recompilado do seu executável: é para uso pessoal e não deve ser redistribuído.

## Estado

| Parte | Situação |
|---|---|
| Build no GitHub Actions | simulado em computador, **ainda não executado no GitHub** |
| Launcher (banner, abas, editor de controles, importação de vídeos) | compila; ainda não validado no aparelho |
| Vídeos por hardware (MediaCodec) | compila; **ainda não testado no aparelho** |
| Renderizador OpenGL ES | padrão |
| Renderizador Vulkan | experimental: testado só em computador, **ainda não no aparelho** |
| Drivers de GPU (Turnip) | testados só em computador |
| Controles na tela editáveis | modelo testado; tela não validada |

Aparelho de referência: Moto G9 Play (Adreno 610, Android 11).

## Compilar (tudo no GitHub)

O repositório precisa ser **privado**, porque guarda em `inputs/` o `SLUS_218.42`, a arte oficial (`arte-privada.zip`) e a chave de assinatura (`debug.keystore`). O build recusa repositório público.

Cada envio para `main` compila o APK. Para compilar sem mudar nada: *Actions → APK → Run workflow*. O APK fica no artefato **DBZIW-apk** da execução; o log do último build fica no ramo `build-log`.

A chave em `inputs/debug.keystore` é a mesma do APK já instalado: não a troque, senão o Android exige desinstalar o app, o que apaga os saves.

## Vídeos por hardware

Sem cópias MP4, o port decodifica as cenas do jogo (MPEG-2) por software. Para tocá-las com o decodificador H.264 do aparelho:

1. Extraia da sua ISO os arquivos `.SFD` da pasta `USR` (por exemplo com o ZArchiver).
2. Em *Releases*, crie uma release com a tag `videos` e anexe os `.SFD`.
3. Em *Actions → Videos → Run workflow*. Ao terminar, baixe `movies.zip` da mesma release.
4. No app: *Vídeo → Importar vídeos*.

## Organização

| Pasta | Conteúdo |
|---|---|
| `java/`, `res/`, `AndroidManifest.xml` | launcher, tela do jogo e recursos |
| `native/` | plataforma Android, Vulkan e drivers |
| `tools/` | ajustes no renderizador e backend duplo |
| `ci/build.sh` | o build completo |
| `dev/tests/` | testes que rodam em computador |

## Repositórios usados

| Repositório | Para quê |
|---|---|
| [arielxflores/DBZ-Infinite-World-Vita](https://github.com/arielxflores/DBZ-Infinite-World-Vita) | baixado no build (commit `679fb72`, tag `v1.1`) |
| [dfdx047/Tenkaichi3DecompAndroid](https://github.com/dfdx047/Tenkaichi3DecompAndroid) | referência estudada |
| [bylaws/libadrenotools](https://github.com/bylaws/libadrenotools) | incluído em `native/vkdrv/` |
| [actions/checkout](https://github.com/actions/checkout), [actions/setup-java](https://github.com/actions/setup-java), [actions/upload-artifact](https://github.com/actions/upload-artifact) | workflow |

## Créditos

### O jogo
*Dragon Ball Z: Infinite World* foi desenvolvido pela **Dimps** e publicado pela **Atari / Namco Bandai Games**. *Dragon Ball* e *Dragon Ball Z* pertencem a **Bird Studio / Shueisha** e **Toei Animation**. Todas as marcas pertencem aos seus donos. Este projeto não é afiliado a eles nem endossado por eles.

### Projeto original: DBZ Infinite World Vita
[arielxflores/DBZ-Infinite-World-Vita](https://github.com/arielxflores/DBZ-Infinite-World-Vita) é a base deste port (recompilador e runtime, tag `v1.1`, AGPL-3.0), feito por **arielxflores** com código escrito com o Claude (Anthropic). Pelos créditos dele, o trabalho se apoia em:

- **[z3xox](https://github.com/z3xox)**: [Tenkaichi3Decomp](https://github.com/z3xox/Tenkaichi3Decomp) e a arte da borda dourada;
- **[Rage-lab](https://github.com/Rage-lab)**: [Dragonball-Z-Infinite-World-Decomp](https://github.com/Rage-lab/Dragonball-Z-Infinite-World-Decomp), de onde vêm os nomes de funções;
- **Grognougnou**: os códigos PCSX2 dos extras ([grognougnou.com](https://www.grognougnou.com/dragonballz-infinite-world-cheats.html)).

Os componentes de terceiros do port estão no `THIRD_PARTY.md` dele.

### Tenkaichi 3 Android
[dfdx047/Tenkaichi3DecompAndroid](https://github.com/dfdx047/Tenkaichi3DecompAndroid) (**Dragon Rage**) foi a referência estudada para o renderizador Vulkan, os drivers de GPU e os controles na tela. Créditos a **dfdx047**, **z3xox** e colaboradores, **Regulus CiberSec**, **Androidxxt01**, **jllacchua**, **victorgonl** e aos demais listados lá.

### Bibliotecas e drivers
- [libadrenotools](https://github.com/bylaws/libadrenotools) e liblinkernsbypass, de **Billy Laws** (BSD-2-Clause; licenças em `native/vkdrv/`).
- Drivers Turnip (baixados pelo usuário, não distribuídos aqui): [bmdhacks](https://github.com/bmdhacks/armsx2-turnip), [Mr. Purple](https://github.com/MrPurple666/purple-turnip), [StevenMXZ](https://github.com/StevenMXZ/Adreno-Tools-Drivers), [K11MCH1](https://github.com/K11MCH1/AdrenoToolsDrivers) e [The412Banner](https://github.com/The412Banner/Banners-Turnip), sobre o **Mesa Turnip**.

### Desenvolvimento
Adaptação para Android feita com ajuda do Claude (Anthropic).

## Licença

[GNU AGPL-3.0](LICENSE), a mesma do port original. Os componentes de terceiros mantêm as suas próprias licenças.
