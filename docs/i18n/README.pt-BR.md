<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../assets/nue-logo-dark.png">
    <img alt="Logo do NUE Engine" src="../../assets/nue-logo-light.png" width="420">
  </picture>
</p>

<h1 align="center">NUE Engine</h1>

<h3 align="center">Todo jogo está se tornando software nativo.<br>O NUE é o runtime por baixo.</h3>

<p align="center">
  Código de qualquer console, rodando nativo em Windows, Linux, Steam Deck, Android, iOS e macOS.
</p>

<p align="center">
  <a href="../../README.md">English</a> &middot;
  <a href="README.es.md">Español</a> &middot;
  <b>Português</b> &middot;
  <a href="README.zh.md">简体中文</a> &middot;
  <a href="README.ja.md">日本語</a>
</p>

<p align="center">
  <a href="#what-is-nue-engine">O que é</a> &middot;
  <a href="#any-console-in">Consoles</a> &middot;
  <a href="#every-device-out">Dispositivos</a> &middot;
  <a href="#what-does-nue-give-a-game">O runtime</a> &middot;
  <a href="#upscaling-and-frame-generation">Upscaling</a> &middot;
  <a href="#how-is-a-console-layer-written">Camadas</a> &middot;
  <a href="#build">Compilação</a> &middot;
  <a href="#faq">FAQ</a> &middot;
  <a href="#documentation">Documentação</a>
</p>

<p align="center">
  <img alt="Roda em Windows, Linux, Steam Deck, Android, iOS e macOS" src="../../assets/i18n/pt-BR/badge-runs-on.svg" height="28">
  <img alt="API em C com wrapper em C++" src="../../assets/i18n/pt-BR/badge-api.svg" height="28">
  <img alt="Construído sobre SDL3 e bgfx" src="../../assets/i18n/pt-BR/badge-base.svg" height="28">
  <img alt="Licença: AGPL-3.0 ou comercial" src="../../assets/i18n/pt-BR/badge-licence.svg" height="28">
</p>

<p align="center">
  <img alt="Qualquer console na entrada, todo dispositivo na saída: jogos de Xbox, PlayStation, Nintendo, Sega e Windows passam pelo NUE Engine e rodam nativos em Windows, Linux, Steam Deck, Android, iOS e macOS" src="../../assets/i18n/pt-BR/hero.svg" width="860">
</p>

<a name="what-is-nue-engine"></a>

## O que é o NUE Engine?

**O NUE Engine é o runtime sobre o qual rodam os jogos recompilados estaticamente.**

A recompilação estática transforma o código de máquina de um jogo de console em código-fonte que compila para qualquer dispositivo. O que ela deixa para trás
é a própria máquina: seu sistema, seus gráficos, seu som, seus controles e sua memória. O NUE é essa máquina, escrita uma única vez.

Um jogo recompilado é vinculado ao NUE e se torna um programa nativo. Nenhum emulador fica no meio, e o hardware original não é
necessário.

<p align="center">
  <img alt="De um jogo de console a um jogo nativo: o recompilador estático transforma o código de máquina do jogo em C ou C++, que é vinculado ao NUE" src="../../assets/i18n/pt-BR/pipeline.svg" width="860">
</p>

<a name="any-console-in"></a>

## Qualquer console na entrada

O NUE é construído para toda máquina para a qual jogos foram escritos. Cada uma recebe uma única camada legacy que responde às chamadas que seus jogos fazem:
sua API gráfica, seu hardware de áudio, seu sistema e seu mapa de memória. Tudo abaixo dessa camada é compartilhado, então um console novo custa
uma camada.

| Fabricante | Máquinas |
|---|---|
| Microsoft | Windows (Direct3D 9, Win32, DirectSound, DirectInput), Xbox, Xbox 360, Xbox One |
| Sony | PlayStation, PlayStation 2, PlayStation 3, PlayStation 4, PSP |
| Nintendo | Nintendo 64, GameCube, Wii, Wii U, Switch, Game Boy, Game Boy Color, Game Boy Advance, Nintendo DS, Nintendo 3DS |
| Sega | Saturn, Dreamcast |

<p align="center">
  <img alt="A camada legacy muda conforme o console de onde o jogo veio, enquanto a ABI nativa e as camadas de plataforma permanecem as mesmas" src="../../assets/i18n/pt-BR/legacy-layers.svg" width="860">
</p>

Do que uma camada é feita está em [Como escrever uma camada legacy](../LEGACY_LAYERS.md). A ordem do trabalho está no [roadmap](../ROADMAP.md).

<a name="every-device-out"></a>

## Todo dispositivo na saída

O código do jogo é compilado para o dispositivo, e o NUE o encontra ali com o que aquele sistema realmente oferece: Windows, Linux, SteamOS no
Steam Deck, Android, iOS e macOS, em x86-64 e arm64. Um celular recebe seus serviços térmicos e de frame pacing, um Steam Deck recebe
gamescope e GameMode, um PC recebe sua própria pilha de áudio e de exibição. O jogo vê uma única API em toda parte.

<p align="center">
  <img alt="Serviços nativos que o NUE usa em Windows, Linux e SteamOS, Android, iOS e macOS" src="../../assets/i18n/pt-BR/native-systems.svg" width="860">
</p>

<a name="what-does-nue-give-a-game"></a>

## O que o NUE dá a um jogo?

Um console é um processador, um chip gráfico, um chip de som, controles e um sistema. Um jogo recompilado continua esperando cada um deles. O NUE coloca no lugar os do dispositivo.

<p align="center">
  <img alt="A pilha do NUE Engine: o jogo recompilado sobre uma camada legacy por console, a ABI nativa e as camadas de plataforma" src="../../assets/i18n/pt-BR/runtime-stack.svg" width="860">
</p>

| O console tinha | O NUE dá ao jogo |
|---|---|
| **Um processador.** PowerPC, x86, MIPS, ARM, SuperH, o chip de 8 bits do Game Boy. | Seu código recompilado para o dispositivo, dentro da memória que ele espera: 32 bits, big-endian, o mapa próprio do console. |
| **Um chip gráfico.** Direct3D no Windows e em todos os Xbox. A GPU, o GS, o RSX, o GE e o GNM do PlayStation. O RDP, o GX, o GX2 e o NVN da Nintendo e os chips dos seus portáteis. O VDP e o PowerVR da Sega. | Um único renderizador sobre Vulkan, Direct3D 12, Direct3D 11, Metal e OpenGL ES. As chamadas de desenho e os shaders do jogo são traduzidos, e suas texturas são transcodificadas para a GPU do dispositivo. |
| **Um chip de som.** DirectSound e XAudio, XMA, a SPU do PlayStation, o DSP do GameCube e do Wii, os canais do Game Boy, SCSP e AICA. | Um único mixer com som 3D, HRTF e reverberação, e um decodificador para cada formato que os jogos traziam: XMA, WMA, o ADPCM de PlayStation, GameCube, Xbox e EA, Vorbis, Opus, FLAC e MP3. |
| **Controles.** | Qualquer gamepad, teclado, mouse ou tela sensível ao toque, com os glifos de botões do controle que está nas suas mãos. |
| **Um sistema.** Um kernel, um disco, um cartão de memória. | Arquivos, saves, threads, relógios, energia e ciclo de vida, iguais em todos os dispositivos. |
| **Uma tela fixa.** | Qualquer resolução e taxa de atualização, com upscaling por FSR 1, FSR 2, FidelityFX CAS, NVIDIA Image Scaling, Snapdragon GSR ou Arm ASR. |

Jogos e ferramentas novos chegam ao mesmo runtime diretamente, por uma API estável em C com um wrapper em C++. O NUE vem com suas ferramentas (`nue_pack`, `nue_texconv`, `nue_audio`, `nue_x360_recomp`, `nue_replay`) e é instalado como um SDK que um projeto encontra com `find_package(nue)`.

É assim que uma chamada atravessa tudo isso:

<p align="center">
  <img alt="Uma chamada Direct3D 9 indo do jogo recompilado, pela ABI legacy, pela ABI nativa e pela camada de plataforma, até a GPU" src="../../assets/i18n/pt-BR/flow.svg" width="860">
</p>

<a name="upscaling-and-frame-generation"></a>

## Upscaling e geração de quadros

Um jogo no NUE desenha em um tamanho e é exibido em outro. O upscaler preenche a tela, o gerador de quadros preenche o tempo entre dois quadros, e os dois ficam atrás de uma única API e de uma única chave no menu do jogo. O NUE pergunta ao dispositivo o que ele consegue rodar e escolhe o mais forte.

<p align="center">
  <img alt="Uma única API de upscaling e geração de quadros à frente de AMD FSR, NVIDIA DLSS e RTX Remix, Intel XeSS, Qualcomm Snapdragon GSR, Arm ASR e Apple MetalFX" src="../../assets/i18n/pt-BR/upscaling.svg" width="860">
</p>

| De | Upscaling | Geração de quadros e além |
|---|---|---|
| NUE | Bilinear, bicúbico e Lanczos | |
| AMD | FidelityFX CAS, FSR 1, FSR 2, FSR 3, FSR 3.1, FSR 4 e FSR Redstone | FSR Frame Generation, FSR Ray Regeneration, FSR Radiance Caching e Anti-Lag 2 |
| NVIDIA | NVIDIA Image Scaling, DLSS 1, DLSS 2, DLAA, DLSS 4 e DLSS 4.5 | DLSS 3 Frame Generation, DLSS 3.5 Ray Reconstruction, DLSS 4 Multi Frame Generation, DLSS 4.5 Dynamic Multi Frame Generation, DLSS 5, Reflex 2 e RTX Remix |
| Intel | XeSS 1, XeSS 2 e XeSS 3 | XeSS Frame Generation, XeSS 3 Multi-Frame Generation e Xe Low Latency |
| Qualcomm | Snapdragon GSR 1, Snapdragon GSR 2 e Adreno Neural Fusion | |
| Arm | Accuracy Super Resolution | |
| Apple | MetalFX espacial e temporal | Interpolação de quadros do MetalFX |

Todos aceitam os mesmos modos de qualidade, da resolução nativa com antialiasing até um terço da saída, e geração de quadros em 2x, 3x e 4x. O jogo nunca fala com o SDK de um fabricante: ele entrega ao NUE o quadro, e a profundidade e o movimento quando os tem.

**RTX Remix.** O Remix reconstrói um jogo clássico com path tracing a partir das suas chamadas de desenho de Direct3D 9. A camada de Direct3D 9 do NUE tem exatamente aquilo com que o Remix trabalha, cada desenho, textura, luz e câmera do jogo, e isso faz de um jogo de Direct3D 9 recompilado um alvo do Remix.

Os detalhes estão em [Upscaling](../UPSCALING.md).

<a name="how-is-a-console-layer-written"></a>

## Como se escreve uma camada de console?

Uma camada só é tão fiel quanto aquilo que sabe sobre os jogos que a chamam. O NUE é construído em torno de um ciclo que descobre isso rápido:
gravar as chamadas que um jogo faz, mantê-las em um trace versionado, reproduzi-las sem nenhum jogo rodando e comparar o resultado com a
plataforma original. Uma diferença volta ao início do ciclo.

<p align="center">
  <img alt="O ciclo de engenharia reversa: gravação, trace, reprodução, comparação, e uma diferença volta ao início" src="../../assets/i18n/pt-BR/reverse-engineering.svg" width="860">
</p>

As ferramentas e o fluxo de trabalho estão em [Engenharia reversa com o NUE](../REVERSE_ENGINEERING.md).

<a name="build"></a>

## Compilação

```
git clone https://github.com/leonardo-ferioli/NUE-Engine.git
cd NUE-Engine
git submodule update --init --depth 1 third_party/SDL
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --preset windows-x64
```

Presets: `windows-x64`, `windows-x86`, `linux-x64`, `android-arm64`, `ios-arm64` e `host-debug`. Os presets terminados em `-gfx`
(`windows-x64-gfx`, `android-arm64-gfx`, `ios-arm64-gfx`) adicionam gráficos:

```
git submodule update --init --depth 1 third_party/nue_bgfx
cmake --preset windows-x64-gfx
cmake --build --preset windows-x64-gfx
```

| Opção | O que adiciona |
|---|---|
| `NUE_WITH_GFX` | O módulo de gráficos e os upscalers |
| `NUE_WITH_LEGACY_D3D9` | A camada Direct3D 9, e a `d3d9.dll` no Windows |
| `NUE_WITH_LEGACY_DSOUND` | A camada DirectSound, e a `dsound.dll` no Windows |
| `NUE_WITH_LEGACY_WIN32` | As camadas do subconjunto de Win32 e de DirectInput |
| `NUE_WITH_LEGACY_X360` | O recompilador de Xbox 360 e a unidade XMA |

O AAR de Android e seu app de exemplo são compilados com Gradle a partir de [`android/`](../PLATFORM_ANDROID.md). O framework de iOS é compilado com
Xcode a partir de [`ios/`](../PLATFORM_IOS.md).

<a name="faq"></a>

## Perguntas frequentes

### O que é recompilação estática?

A recompilação estática traduz antecipadamente o código de máquina original de um jogo (PowerPC, x86, MIPS, ARM) para código-fonte em C ou C++. Esse
código-fonte é compilado como qualquer outro programa para o dispositivo de destino. A lógica do jogo continua sendo a que seus desenvolvedores lançaram, e só
muda o processador em que ela roda.

### O NUE Engine é um emulador?

Não. Um emulador recria um console em software e executa o código original dentro dele. O NUE é vinculado a um jogo que já
foi recompilado, então o que você inicia é o próprio jogo.

| | Emulador | Jogo recompilado sobre o NUE |
|---|---|---|
| O código do jogo | Traduzido enquanto o jogo roda | Traduzido uma única vez, antecipadamente, e compilado para o dispositivo |
| O que você inicia | O emulador, que carrega o jogo | O jogo, um programa nativo |
| O console | Seu hardware é modelado em software | Suas APIs são respondidas por código nativo |
| Geração de código em tempo de execução | Geralmente um JIT | Nenhuma, por isso serve em sistemas que proíbem JIT, como o iOS |

### Quais consoles o NUE Engine tem como alvo?

Jogos de Windows (Direct3D 9, Win32, DirectSound, DirectInput), Xbox, Xbox 360, Xbox One, PlayStation 1 a 4, PSP, Nintendo 64,
GameCube, Wii, Wii U, Switch, a família Game Boy, Nintendo DS e 3DS, Sega Saturn e Dreamcast. Cada um é uma camada legacy sobre o
mesmo runtime.

### Em quais dispositivos roda um jogo sobre o NUE?

Windows, Linux, SteamOS no Steam Deck, Android, iOS e macOS, em processadores x86-64 e arm64.

### Qual é a diferença entre o NUE e um recompilador como o XenonRecomp ou o N64Recomp?

Um recompilador traduz o código do jogo. O NUE é aquilo sobre o qual o código traduzido roda: os serviços de gráficos, áudio, entrada, armazenamento e
sistema que o jogo espera do seu console. O NUE também traz seu próprio recompilador de Xbox 360, que parte do ReXenon, um fork do
XenonRecomp.

### Qual é a diferença entre o NUE e o Wine, o Proton ou o DXVK?

Eles respondem a chamadas do Windows para um programa Windows sem modificações, que ainda precisa de um processador que rode seu código original. O NUE é
vinculado a código recompilado, então o resultado é um programa nativo para o dispositivo, incluindo celulares e processadores ARM. Assim como o DXVK, a
camada Direct3D 9 do NUE também pode ser colocada ao lado de um jogo de Windows como `d3d9.dll`.

### Posso usar o NUE em um jogo novo ou em uma ferramenta?

Sim. A API nativa em C, com seu wrapper em C++, dá a um programa os serviços de janela, entrada, áudio, armazenamento, gráficos e energia diretamente.
Um programa nativo não vincula nenhum código legacy.

### O NUE Engine inclui jogos, firmware ou código de SDK?

Não. O NUE não contém dados de jogos, firmware de console nem código retirado de um SDK de console. Um projeto de recompilação fornece seus próprios
arquivos de jogo.

### O NUE Engine é open source?

Sim. O NUE Engine é publicado sob a GNU Affero General Public License, versão 3 (AGPL-3.0). Um estúdio que lança um jogo de código fechado sobre o NUE adota, em vez dela, a licença comercial. As duas estão descritas em [LICENSING.md](../../LICENSING.md).

### Onde posso ver o que roda hoje?

[docs/STATUS.md](../STATUS.md) lista cada módulo, camada e plataforma com o que está testado.

<a name="documentation"></a>

## Documentação

Comece por aqui:

- [Arquitetura](../ARCHITECTURE.md)
- [API nativa](../API.md) e [mudanças na API](../API_CHANGES.md)
- [As duas ABIs](../ABI.md)
- [Roadmap](../ROADMAP.md)
- [Status](../STATUS.md)

Módulos:

- [Gráficos](../GFX.md), [o bgfx próprio do NUE](../NUE_BGFX.md) e [a junção com o Direct3D 9](../GFX_D3D9_SEAM.md)
- [Upscaling](../UPSCALING.md)
- [Áudio](../AUDIO.md)
- [Texturas](../TEXTURE.md)
- [Formatos de assets](../ASSET_FORMATS.md) e [o formato `.nuepack`](../NUEPACK.md)

Camadas legacy:

- [Como escrever uma camada legacy](../LEGACY_LAYERS.md)
- [Engenharia reversa com o NUE](../REVERSE_ENGINEERING.md)
- [Memória do guest](../GUEST_MEMORY.md)
- [Direct3D 9](../../src/legacy/d3d9/docs/D3D9_BGFX.md)
- [DirectSound](../LEGACY_DSOUND.md)
- [Win32 e DirectInput](../LEGACY_WIN32.md)
- [Xbox 360](../LEGACY_X360.md)

Plataformas:

- [Windows](../PLATFORM_WINDOWS.md), [Linux e SteamOS](../PLATFORM_LINUX.md), [Android](../PLATFORM_ANDROID.md) e [iOS](../PLATFORM_IOS.md)
- [Como portar uma plataforma](../PORTING.md)

Trabalhando no NUE:

- [Como contribuir](../../CONTRIBUTING.md)
- [Como trabalhar no repositório](../AGENT_GUIDE.md)

## Construído sobre

- **Plataforma e gráficos:** [SDL3](https://github.com/libsdl-org/SDL), [bgfx](https://github.com/bkaradzic/bgfx) e SPIRV-Cross.
- **Texturas:** [astc-encoder](https://github.com/ARM-software/astc-encoder), [etcpak](https://github.com/wolfpld/etcpak),
  [bcdec](https://github.com/iOrange/bcdec) e [stb_image](https://github.com/nothings/stb).
- **Áudio:** [Opus](https://github.com/xiph/opus), [dr_flac](https://github.com/mackron/dr_libs), [stb_vorbis](https://github.com/nothings/stb),
  [minimp3](https://github.com/lieff/minimp3), [libebur128](https://github.com/jiixyj/libebur128) e [libmysofa](https://github.com/hoene/libmysofa), entre outros.
- **Xbox 360:** o recompilador parte do [ReXenon](https://github.com/zer0ducksgiven/ReXenon), um fork do
  [XenonRecomp](https://github.com/hedge-dev/XenonRecomp).

Versões, licenças e o restante do código de terceiros estão listados por módulo: [gráficos](../THIRD_PARTY_GFX.md),
[upscaling](../../src/upscale/THIRD_PARTY_NOTICES.md), [áudio](../THIRD_PARTY_AUDIO.md), [texturas](../THIRD_PARTY_TEXTURE.md),
[assets](../THIRD_PARTY_ASSETS.md), [DirectSound](../THIRD_PARTY_DSOUND.md), [Win32](../THIRD_PARTY_WIN32.md) e
[Xbox 360](../THIRD_PARTY_X360.md).

## Licença

O NUE Engine é open source sob a [GNU Affero General Public License, versão 3](../../LICENSE). Há uma licença comercial para jogos e produtos que não são publicados sob a AGPL. O [LICENSING.md](../../LICENSING.md) diz qual delas se aplica a você.

O código de outros projetos mantém a sua própria licença.
