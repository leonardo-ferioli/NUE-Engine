<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../assets/nue-logo-dark.png">
    <img alt="Logotipo de NUE Engine" src="../../assets/nue-logo-light.png" width="420">
  </picture>
</p>

<h1 align="center">NUE Engine</h1>

<h3 align="center">Todo juego se está convirtiendo en software nativo.<br>NUE es el runtime que hay debajo.</h3>

<p align="center">
  Código de cualquier consola, que se ejecuta de forma nativa en Windows, Linux, Steam Deck, Android, iOS y macOS.
</p>

<p align="center">
  <a href="../../README.md">English</a> &middot;
  <b>Español</b> &middot;
  <a href="README.pt-BR.md">Português</a> &middot;
  <a href="README.zh.md">简体中文</a> &middot;
  <a href="README.ja.md">日本語</a>
</p>

<p align="center">
  <a href="#what-is-nue-engine">Qué es</a> &middot;
  <a href="#any-console-in">Consolas</a> &middot;
  <a href="#every-device-out">Dispositivos</a> &middot;
  <a href="#what-does-nue-give-a-game">El runtime</a> &middot;
  <a href="#how-is-a-console-layer-written">Capas</a> &middot;
  <a href="#build">Compilación</a> &middot;
  <a href="#faq">Preguntas frecuentes</a> &middot;
  <a href="#documentation">Documentación</a>
</p>

<p align="center">
  <img alt="Funciona en Windows, Linux, Steam Deck, Android, iOS y macOS" src="https://img.shields.io/badge/runs%20on-Windows%20%7C%20Linux%20%7C%20Steam%20Deck%20%7C%20Android%20%7C%20iOS%20%7C%20macOS-555?style=flat-square">
  <img alt="API en C con un wrapper de C++" src="https://img.shields.io/badge/API-C%20%2B%20C%2B%2B%20wrapper-555?style=flat-square">
  <img alt="Construido sobre SDL3 y bgfx" src="https://img.shields.io/badge/base-SDL3%20%2B%20bgfx-555?style=flat-square">
</p>

<p align="center">
  <img alt="Entra cualquier consola, sale en todos los dispositivos: los juegos de Xbox, PlayStation, Nintendo, Sega y Windows pasan por NUE Engine y se ejecutan de forma nativa en Windows, Linux, Steam Deck, Android, iOS y macOS" src="../../assets/hero.svg" width="860">
</p>

<a name="what-is-nue-engine"></a>

## ¿Qué es NUE Engine?

**NUE Engine es el runtime sobre el que se ejecutan los juegos recompilados estáticamente.**

La recompilación estática convierte el código máquina de un juego de consola en código fuente que se compila para cualquier dispositivo. Lo que deja atrás
es la máquina misma: su sistema, sus gráficos, su sonido, sus controles y su memoria. NUE es esa máquina, escrita una sola vez.

Un juego recompilado se enlaza con NUE y se convierte en un programa nativo. No hay ningún emulador de por medio y el hardware original no hace
falta.

```
 console game  ->  static recompiler  ->  the game's code as C or C++  ->  linked against NUE  ->  native game
```

<a name="any-console-in"></a>

## Entra cualquier consola

NUE está construido para todas las máquinas para las que se escribieron juegos. Cada una recibe una sola capa legacy que responde a las llamadas que hacen sus juegos:
su API gráfica, su hardware de audio, su sistema y su mapa de memoria. Todo lo que hay bajo esa capa es compartido, así que una consola nueva cuesta
una capa.

| Fabricante | Máquinas |
|---|---|
| Microsoft | Windows (Direct3D 9, Win32, DirectSound, DirectInput), Xbox, Xbox 360, Xbox One |
| Sony | PlayStation, PlayStation 2, PlayStation 3, PlayStation 4, PSP |
| Nintendo | Nintendo 64, GameCube, Wii, Wii U, Switch, Game Boy, Game Boy Color, Game Boy Advance, Nintendo DS, Nintendo 3DS |
| Sega | Saturn, Dreamcast |

<p align="center">
  <img alt="La capa legacy cambia según la consola de la que viene el juego, mientras que la ABI nativa y las capas de plataforma se mantienen iguales" src="../../assets/legacy-layers.svg" width="860">
</p>

De qué se compone una capa está en [Escribir una capa legacy](../LEGACY_LAYERS.md). El orden del trabajo está en la [hoja de ruta](../ROADMAP.md).

<a name="every-device-out"></a>

## Sale en todos los dispositivos

El código del juego se compila para el dispositivo, y NUE lo espera ahí con lo que ese sistema ofrece de verdad: Windows, Linux, SteamOS en
la Steam Deck, Android, iOS y macOS, en x86-64 y arm64. Un teléfono recibe sus servicios térmicos y de cadencia de fotogramas, una Steam Deck recibe
gamescope y GameMode, una PC recibe su propia pila de audio y de pantalla. El juego ve una sola API en todas partes.

<p align="center">
  <img alt="Servicios nativos que NUE usa en Windows, Linux y SteamOS, Android, iOS y macOS" src="../../assets/platforms.svg" width="860">
</p>

<a name="what-does-nue-give-a-game"></a>

## ¿Qué le da NUE a un juego?

<p align="center">
  <img alt="La pila de NUE Engine: el juego recompilado sobre la ABI legacy, la ABI nativa y las capas de plataforma" src="../../assets/stack.svg" width="860">
</p>

| Parte | Qué hace |
|---|---|
| Gráficos | El bgfx propio de NUE renderiza a través de Vulkan, Direct3D 11, Direct3D 12, Metal y OpenGL ES, con renderizado al estilo de Direct3D 11 sobre Vulkan para títulos de consola. |
| Direct3D 9 | Una capa de traducción completa con un traductor de shaders (shader model 1 a 3 hacia SPIR-V, HLSL, MSL y GLSL). También se compila como un `d3d9.dll` de reemplazo directo. |
| Reescalado | Una sola API para FSR 1, FSR 2, FidelityFX CAS, NVIDIA Image Scaling, Snapdragon GSR 1 y 2 y Arm ASR. El juego dibuja en pequeño y el reescalador llena la pantalla. |
| Audio | Dispositivos, flujos y un mezclador con sonido 3D, HRTF, reverberación con preajustes EAX y EFX, sonoridad y dinámica. |
| Formatos de audio de juegos | Decodificadores para lo que los juegos traían: XMA de Xbox 360, WMA, ADPCM de PlayStation, GameCube, Xbox y EA, Ogg Vorbis, Opus, FLAC, MP3 y WAV. |
| API de Windows | DirectSound (también como `dsound.dll` de reemplazo directo), DirectInput 8 y el subconjunto de Win32 que llama un juego. |
| Xbox 360 | Un recompilador estático de PowerPC a C++ y el hardware de audio XMA de la consola. |
| Memoria del invitado | El espacio de direcciones que el juego espera, de 32 bits o big-endian, dentro de un anfitrión de 64 bits. |
| Entrada | Teclado, mouse, pantalla táctil, sensores y gamepads, con los glifos de botones correctos para el control que tienes en las manos. |
| Almacenamiento | Un sistema de archivos virtual con rutas que no distinguen mayúsculas de minúsculas, montajes, lecturas asíncronas, paquetes e importación de datos de juego. |
| Texturas | BC/DXT, ETC, ASTC y PVRTC. NUE comprueba qué muestrea la GPU, transcodifica el resto y guarda el resultado en caché. |
| Energía y ciclo de vida | Modo de juego, estado térmico y de batería, pausa, reanudación y poca memoria como eventos, iguales en todos los sistemas. |
| Dos puertas de entrada | Las capas legacy para código recompilado, y una API nativa estable en C con un wrapper de C++ para juegos y herramientas nuevos. |
| Herramientas y SDK | `nue_pack`, `nue_texconv`, `nue_audio`, `nue_x360_recomp` y `nue_replay`, y un SDK que un juego encuentra con `find_package(nue)`. |

Así lo atraviesa una llamada:

<p align="center">
  <img alt="Una llamada de Direct3D 9 que viaja desde el juego recompilado, a través de la ABI legacy, la ABI nativa y la capa de plataforma, hasta la GPU" src="../../assets/flow.svg" width="860">
</p>

<a name="how-is-a-console-layer-written"></a>

## ¿Cómo se escribe la capa de una consola?

Una capa solo es tan fiel como lo que sabe de los juegos que la llaman. NUE está construido alrededor de un ciclo que lo averigua rápido:
grabar las llamadas que hace un juego, guardarlas en una traza versionada, reproducirlas sin ningún juego en ejecución y comparar el resultado con la
plataforma original. Una diferencia vuelve al inicio del ciclo.

<p align="center">
  <img alt="El ciclo de ingeniería inversa: grabar, trazar, reproducir, comparar, y una diferencia vuelve al inicio" src="../../assets/reverse-engineering.svg" width="860">
</p>

Las herramientas y el flujo de trabajo están en [Ingeniería inversa con NUE](../REVERSE_ENGINEERING.md).

<a name="build"></a>

## Compilación

```
git clone https://github.com/leonardo-ferioli/NUE-Engine.git
cd NUE-Engine
git submodule update --init --depth 1 third_party/SDL
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --preset windows-x64
```

Presets: `windows-x64`, `windows-x86`, `linux-x64`, `android-arm64`, `ios-arm64` y `host-debug`. Los presets que terminan en `-gfx`
(`windows-x64-gfx`, `android-arm64-gfx`, `ios-arm64-gfx`) añaden los gráficos:

```
git submodule update --init --depth 1 third_party/nue_bgfx
cmake --preset windows-x64-gfx
cmake --build --preset windows-x64-gfx
```

| Opción | Qué añade |
|---|---|
| `NUE_WITH_GFX` | El módulo de gráficos y los reescaladores |
| `NUE_WITH_LEGACY_D3D9` | La capa de Direct3D 9, y `d3d9.dll` en Windows |
| `NUE_WITH_LEGACY_DSOUND` | La capa de DirectSound, y `dsound.dll` en Windows |
| `NUE_WITH_LEGACY_WIN32` | Las capas del subconjunto de Win32 y de DirectInput |
| `NUE_WITH_LEGACY_X360` | El recompilador de Xbox 360 y la unidad XMA |

El AAR de Android y su aplicación de ejemplo se compilan con Gradle desde [`android/`](../PLATFORM_ANDROID.md). El framework de iOS se compila con
Xcode desde [`ios/`](../PLATFORM_IOS.md).

<a name="faq"></a>

## Preguntas frecuentes

### ¿Qué es la recompilación estática?

La recompilación estática traduce de antemano el código máquina original de un juego (PowerPC, x86, MIPS, ARM) a código fuente en C o C++. Ese
código fuente se compila como cualquier otro programa para el dispositivo de destino. La lógica del juego sigue siendo la que publicaron sus desarrolladores, y solo
cambia el procesador en el que se ejecuta.

### ¿NUE Engine es un emulador?

No. Un emulador recrea una consola en software y ejecuta el código original dentro de ella. NUE se enlaza en un juego que ya está
recompilado, así que lo que inicias es el propio juego.

| | Emulador | Juego recompilado sobre NUE |
|---|---|---|
| El código del juego | Se traduce mientras el juego se ejecuta | Se traduce una sola vez, de antemano, y se compila para el dispositivo |
| Lo que inicias | El emulador, que carga el juego | El juego, un programa nativo |
| La consola | Su hardware se modela en software | Sus API las responde código nativo |
| Generación de código en tiempo de ejecución | Normalmente un JIT | Ninguna, así que encaja en sistemas que lo prohíben, como iOS |

### ¿A qué consolas apunta NUE Engine?

Juegos de Windows (Direct3D 9, Win32, DirectSound, DirectInput), Xbox, Xbox 360, Xbox One, PlayStation 1 a 4, PSP, Nintendo 64,
GameCube, Wii, Wii U, Switch, la familia Game Boy, Nintendo DS y 3DS, Sega Saturn y Dreamcast. Cada una es una capa legacy sobre el
mismo runtime.

### ¿En qué dispositivos se ejecuta un juego sobre NUE?

Windows, Linux, SteamOS en la Steam Deck, Android, iOS y macOS, en procesadores x86-64 y arm64.

### ¿En qué se diferencia NUE de un recompilador como XenonRecomp o N64Recomp?

Un recompilador traduce el código del juego. NUE es aquello sobre lo que se ejecuta el código traducido: los servicios de gráficos, audio, entrada,
almacenamiento y sistema que el juego espera de su consola. NUE también incluye su propio recompilador de Xbox 360, que parte de ReXenon, un fork de
XenonRecomp.

### ¿En qué se diferencia NUE de Wine, Proton o DXVK?

Esos responden a las llamadas a Windows de un programa de Windows sin modificar, que sigue necesitando un procesador que ejecute su código original. NUE se
enlaza en código recompilado, así que el resultado es un programa nativo para el dispositivo, teléfonos y procesadores ARM incluidos. Al igual que DXVK, la
capa de Direct3D 9 de NUE también se puede colocar junto a un juego de Windows como `d3d9.dll`.

### ¿Puedo usar NUE para un juego nuevo o una herramienta?

Sí. La API nativa en C, con su wrapper de C++, le da a un programa los servicios de ventana, entrada, audio, almacenamiento, gráficos y energía directamente.
Un programa nativo no enlaza código legacy.

### ¿NUE Engine incluye juegos, firmware o código de SDK?

No. NUE no contiene datos de juegos, ni firmware de consolas, ni código tomado del SDK de una consola. Un proyecto de recompilación aporta sus propios
archivos de juego.

### ¿Dónde puedo ver qué funciona hoy?

[docs/STATUS.md](../STATUS.md) enumera cada módulo, capa y plataforma con lo que está probado.

<a name="documentation"></a>

## Documentación

Empieza aquí:

- [Arquitectura](../ARCHITECTURE.md)
- [API nativa](../API.md) y [cambios de la API](../API_CHANGES.md)
- [Las dos ABI](../ABI.md)
- [Hoja de ruta](../ROADMAP.md)
- [Estado](../STATUS.md)

Módulos:

- [Gráficos](../GFX.md), [el bgfx propio de NUE](../NUE_BGFX.md) y [la unión con Direct3D 9](../GFX_D3D9_SEAM.md)
- [Reescalado](../UPSCALING.md)
- [Audio](../AUDIO.md)
- [Texturas](../TEXTURE.md)
- [Formatos de recursos](../ASSET_FORMATS.md) y [el formato `.nuepack`](../NUEPACK.md)

Capas legacy:

- [Escribir una capa legacy](../LEGACY_LAYERS.md)
- [Ingeniería inversa con NUE](../REVERSE_ENGINEERING.md)
- [Memoria del invitado](../GUEST_MEMORY.md)
- [Direct3D 9](../../src/legacy/d3d9/docs/D3D9_BGFX.md)
- [DirectSound](../LEGACY_DSOUND.md)
- [Win32 y DirectInput](../LEGACY_WIN32.md)
- [Xbox 360](../LEGACY_X360.md)

Plataformas:

- [Windows](../PLATFORM_WINDOWS.md), [Linux y SteamOS](../PLATFORM_LINUX.md), [Android](../PLATFORM_ANDROID.md) y [iOS](../PLATFORM_IOS.md)
- [Portar una plataforma](../PORTING.md)

Trabajar en NUE:

- [Contribuir](../../CONTRIBUTING.md)
- [Trabajar en el repositorio](../AGENT_GUIDE.md)

## Construido sobre

- **Plataforma y gráficos:** [SDL3](https://github.com/libsdl-org/SDL), [bgfx](https://github.com/bkaradzic/bgfx) y SPIRV-Cross.
- **Texturas:** [astc-encoder](https://github.com/ARM-software/astc-encoder), [etcpak](https://github.com/wolfpld/etcpak),
  [bcdec](https://github.com/iOrange/bcdec) y [stb_image](https://github.com/nothings/stb).
- **Audio:** [Opus](https://github.com/xiph/opus), [dr_flac](https://github.com/mackron/dr_libs), [stb_vorbis](https://github.com/nothings/stb),
  [minimp3](https://github.com/lieff/minimp3), [libebur128](https://github.com/jiixyj/libebur128) y [libmysofa](https://github.com/hoene/libmysofa), entre otros.
- **Xbox 360:** el recompilador parte de [ReXenon](https://github.com/zer0ducksgiven/ReXenon), un fork de
  [XenonRecomp](https://github.com/hedge-dev/XenonRecomp).

Las versiones, las licencias y el resto del código de terceros se enumeran por módulo: [gráficos](../THIRD_PARTY_GFX.md),
[reescalado](../../src/upscale/THIRD_PARTY_NOTICES.md), [audio](../THIRD_PARTY_AUDIO.md), [texturas](../THIRD_PARTY_TEXTURE.md),
[recursos](../THIRD_PARTY_ASSETS.md), [DirectSound](../THIRD_PARTY_DSOUND.md), [Win32](../THIRD_PARTY_WIN32.md) y
[Xbox 360](../THIRD_PARTY_X360.md).
