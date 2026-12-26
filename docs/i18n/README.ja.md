<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../assets/nue-logo-dark.png">
    <img alt="NUE Engine のロゴ" src="../../assets/nue-logo-light.png" width="420">
  </picture>
</p>

<h1 align="center">NUE Engine</h1>

<h3 align="center">すべてのゲームが、ネイティブソフトウェアになっていく。<br>NUE は、その下で動くランタイム。</h3>

<p align="center">
  あらゆるゲーム機のコードを、Windows、Linux、Steam Deck、Android、iOS、macOS でネイティブ実行。
</p>

<p align="center">
  <a href="../../README.md">English</a> &middot;
  <a href="README.es.md">Español</a> &middot;
  <a href="README.pt-BR.md">Português</a> &middot;
  <a href="README.zh.md">简体中文</a> &middot;
  <b>日本語</b>
</p>

<p align="center">
  <a href="#what-is-nue-engine">NUE とは</a> &middot;
  <a href="#any-console-in">ゲーム機</a> &middot;
  <a href="#every-device-out">デバイス</a> &middot;
  <a href="#what-does-nue-give-a-game">ランタイム</a> &middot;
  <a href="#how-is-a-console-layer-written">レイヤー</a> &middot;
  <a href="#build">ビルド</a> &middot;
  <a href="#faq">FAQ</a> &middot;
  <a href="#documentation">ドキュメント</a>
</p>

<p align="center">
  <img alt="Windows、Linux、Steam Deck、Android、iOS、macOS で動作" src="https://img.shields.io/badge/runs%20on-Windows%20%7C%20Linux%20%7C%20Steam%20Deck%20%7C%20Android%20%7C%20iOS%20%7C%20macOS-555?style=flat-square">
  <img alt="C API と C++ ラッパー" src="https://img.shields.io/badge/API-C%20%2B%20C%2B%2B%20wrapper-555?style=flat-square">
  <img alt="SDL3 と bgfx の上に構築" src="https://img.shields.io/badge/base-SDL3%20%2B%20bgfx-555?style=flat-square">
</p>

<p align="center">
  <img alt="あらゆるゲーム機から、あらゆるデバイスへ：Xbox、PlayStation、任天堂、セガ、Windows のゲームが NUE Engine を通り、Windows、Linux、Steam Deck、Android、iOS、macOS でネイティブに動く" src="../../assets/hero.svg" width="860">
</p>

<a name="what-is-nue-engine"></a>

## NUE Engine とは？

**NUE Engine は、静的リコンパイルされたゲームが動くランタイムです。**

静的リコンパイルは、ゲーム機用ゲームの機械語を、どのデバイス向けにもビルドできるソースコードに変えます。
そのとき取り残されるのが、マシンそのもの、つまりシステム、グラフィックス、サウンド、コントローラー、メモリです。NUE は、そのマシンを一度だけ書いたものです。

リコンパイルされたゲームは NUE にリンクし、ネイティブプログラムになります。
間にエミュレーターは入らず、実機も必要ありません。

```
 console game  ->  static recompiler  ->  the game's code as C or C++  ->  linked against NUE  ->  native game
```

<a name="any-console-in"></a>

## あらゆるゲーム機から

NUE は、ゲームが書かれてきたすべてのマシンのために作られています。
マシンごとにレガシーレイヤーが 1 つあり、そのゲームが行う呼び出し、つまりグラフィックス API、オーディオハードウェア、システム、メモリマップに応えます。
そのレイヤーより下はすべて共有されるため、新しいゲーム機のコストはレイヤー 1 つです。

| メーカー | マシン |
|---|---|
| マイクロソフト | Windows（Direct3D 9、Win32、DirectSound、DirectInput）、Xbox、Xbox 360、Xbox One |
| ソニー | PlayStation、PlayStation 2、PlayStation 3、PlayStation 4、PSP |
| 任天堂 | NINTENDO64、ゲームキューブ、Wii、Wii U、Switch、ゲームボーイ、ゲームボーイカラー、ゲームボーイアドバンス、ニンテンドーDS、ニンテンドー3DS |
| セガ | セガサターン、ドリームキャスト |

<p align="center">
  <img alt="レガシーレイヤーはゲームの元のゲーム機によって変わり、ネイティブ ABI とプラットフォームレイヤーは同じまま" src="../../assets/legacy-layers.svg" width="860">
</p>

レイヤーが何でできているかは、[レガシーレイヤーの書き方](../LEGACY_LAYERS.md)にあります。作業の順序は[ロードマップ](../ROADMAP.md)にあります。

<a name="every-device-out"></a>

## あらゆるデバイスへ

ゲームのコードはデバイス向けにコンパイルされ、NUE はそこで、そのシステムが実際に提供するものを使ってコードを受け止めます。対象は、x86-64 と arm64 上の Windows、Linux、Steam Deck の SteamOS、Android、iOS、macOS です。
スマートフォンでは熱管理とフレームペーシングのサービスを、Steam Deck では gamescope と GameMode を、PC ではその PC 自身のオーディオスタックとディスプレイスタックを使います。
ゲームから見える API は、どこでも 1 つです。

<p align="center">
  <img alt="NUE が Windows、Linux と SteamOS、Android、iOS、macOS で使うネイティブサービス" src="../../assets/platforms.svg" width="860">
</p>

<a name="what-does-nue-give-a-game"></a>

## NUE はゲームに何を提供しますか？

<p align="center">
  <img alt="NUE Engine のスタック：リコンパイルされたゲームが、レガシー ABI、ネイティブ ABI、プラットフォームレイヤーの上に載る" src="../../assets/stack.svg" width="860">
</p>

| 構成要素 | 役割 |
|---|---|
| グラフィックス | NUE 独自の bgfx が Vulkan、Direct3D 11、Direct3D 12、Metal、OpenGL ES で描画。ゲーム機タイトル向けには Vulkan 上で Direct3D 11 スタイルのレンダリング。 |
| Direct3D 9 | シェーダートランスレーター（シェーダーモデル 1〜3 を SPIR-V、HLSL、MSL、GLSL へ）を備えた完全な変換レイヤー。ドロップインの `d3d9.dll` としてもビルド可能。 |
| アップスケーリング | FSR 1、FSR 2、FidelityFX CAS、NVIDIA Image Scaling、Snapdragon GSR 1 / 2、Arm ASR を 1 つの API で提供。ゲームは小さく描画、アップスケーラーが画面全体に拡大。 |
| オーディオ | デバイス、ストリーム、および 3D サウンド、HRTF、EAX / EFX プリセット付きリバーブ、ラウドネス、ダイナミクスを備えたミキサー。 |
| ゲームオーディオ形式 | ゲームが実際に使ってきた形式のデコーダー：Xbox 360 の XMA、WMA、PlayStation / ゲームキューブ / Xbox / EA の各 ADPCM、Ogg Vorbis、Opus、FLAC、MP3、WAV。 |
| Windows API | DirectSound（ドロップインの `dsound.dll` としても利用可能）、DirectInput 8、ゲームが呼び出す Win32 のサブセット。 |
| Xbox 360 | PowerPC から C++ への静的リコンパイラーと、本体の XMA オーディオハードウェア。 |
| ゲストメモリ | ゲームが想定する 32 ビットやビッグエンディアンのアドレス空間を、64 ビットホストの内側に提供。 |
| 入力 | キーボード、マウス、タッチ、センサー、ゲームパッド。ボタングリフは手元のパッドに合ったもの。 |
| ストレージ | 大文字小文字を区別しないパス、マウント、非同期読み込み、パック、ゲームデータのインポートを備えた仮想ファイルシステム。 |
| テクスチャ | BC/DXT、ETC、ASTC、PVRTC。GPU がサンプリングできる形式を NUE が確認し、それ以外はトランスコードして結果をキャッシュ。 |
| 電源とライフサイクル | ゲームモード、熱状態とバッテリー状態、一時停止、再開、メモリ不足を、どのシステムでも同じイベントとして提供。 |
| 2 つの入口 | リコンパイルされたコードにはレガシーレイヤー、新しいゲームやツールには C++ ラッパー付きの安定したネイティブ C API。 |
| ツールと SDK | `nue_pack`、`nue_texconv`、`nue_audio`、`nue_x360_recomp`、`nue_replay`、およびゲームが `find_package(nue)` で見つけられる SDK。 |

1 つの呼び出しは、次のように NUE の中を通ります。

<p align="center">
  <img alt="Direct3D 9 の呼び出しが、リコンパイルされたゲームからレガシー ABI、ネイティブ ABI、プラットフォームレイヤーを通って GPU に届くまで" src="../../assets/flow.svg" width="860">
</p>

<a name="how-is-a-console-layer-written"></a>

## ゲーム機のレイヤーはどのように書かれますか？

レイヤーは、自分を呼び出すゲームについて知っている範囲でしか忠実になれません。
NUE は、それを素早く突き止めるループを中心に作られています。ゲームが行う呼び出しを記録し、バージョン付きのトレースに保存し、ゲームを起動せずに再生し、結果を元のプラットフォームと比較します。
差分は、ループの先頭に戻ります。

<p align="center">
  <img alt="リバースエンジニアリングのループ：記録、トレース、再生、比較。差分は先頭に戻る" src="../../assets/reverse-engineering.svg" width="860">
</p>

ツールとワークフローは [NUE によるリバースエンジニアリング](../REVERSE_ENGINEERING.md)にあります。

<a name="build"></a>

## ビルド

```
git clone https://github.com/leonardo-ferioli/NUE-Engine.git
cd NUE-Engine
git submodule update --init --depth 1 third_party/SDL
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --preset windows-x64
```

プリセット：`windows-x64`、`windows-x86`、`linux-x64`、`android-arm64`、`ios-arm64`、`host-debug`。
`-gfx` で終わるプリセット（`windows-x64-gfx`、`android-arm64-gfx`、`ios-arm64-gfx`）はグラフィックスを追加します。

```
git submodule update --init --depth 1 third_party/nue_bgfx
cmake --preset windows-x64-gfx
cmake --build --preset windows-x64-gfx
```

| オプション | 追加されるもの |
|---|---|
| `NUE_WITH_GFX` | グラフィックスモジュールとアップスケーラー |
| `NUE_WITH_LEGACY_D3D9` | Direct3D 9 レイヤー、Windows では `d3d9.dll` も |
| `NUE_WITH_LEGACY_DSOUND` | DirectSound レイヤー、Windows では `dsound.dll` も |
| `NUE_WITH_LEGACY_WIN32` | Win32 サブセットと DirectInput のレイヤー |
| `NUE_WITH_LEGACY_X360` | Xbox 360 リコンパイラーと XMA ユニット |

Android の AAR とそのサンプルアプリは、[`android/`](../PLATFORM_ANDROID.md) から Gradle でビルドします。
iOS のフレームワークは、[`ios/`](../PLATFORM_IOS.md) から Xcode でビルドします。

<a name="faq"></a>

## FAQ

### 静的リコンパイルとは？

静的リコンパイルは、ゲームの元の機械語（PowerPC、x86、MIPS、ARM）を、事前に C または C++ のソースへ変換します。
そのソースは、ほかのプログラムと同じように対象デバイス向けにコンパイルされます。
ゲームのロジックは開発者が出荷したときのままで、変わるのはそれを動かすプロセッサーだけです。

### NUE Engine はエミュレーターですか？

いいえ。エミュレーターはゲーム機をソフトウェアで再現し、その中で元のコードを実行します。
NUE はすでにリコンパイルされたゲームにリンクされるため、起動するのはゲームそのものです。

| | エミュレーター | NUE 上のリコンパイル済みゲーム |
|---|---|---|
| ゲームのコード | ゲームの実行中に変換 | 事前に一度だけ変換し、デバイス向けにコンパイル |
| 起動するもの | ゲームを読み込むエミュレーター | ネイティブプログラムであるゲーム |
| ゲーム機 | ハードウェアをソフトウェアでモデル化 | API にネイティブコードが応答 |
| 実行時のコード生成 | 通常は JIT | なし。そのため iOS のように JIT を禁じるシステムにも適合 |

### NUE Engine はどのゲーム機を対象にしていますか？

Windows ゲーム（Direct3D 9、Win32、DirectSound、DirectInput）、Xbox、Xbox 360、Xbox One、PlayStation 1〜4、PSP、NINTENDO64、
ゲームキューブ、Wii、Wii U、Switch、ゲームボーイシリーズ、ニンテンドーDS、ニンテンドー3DS、セガサターン、ドリームキャストです。
それぞれが、同じランタイム上の 1 つのレガシーレイヤーです。

### NUE 上のゲームはどのデバイスで動きますか？

Windows、Linux、Steam Deck の SteamOS、Android、iOS、macOS で、x86-64 と arm64 のプロセッサー上で動きます。

### NUE は XenonRecomp や N64Recomp のようなリコンパイラーと何が違いますか？

リコンパイラーはゲームのコードを変換します。
NUE は、変換されたコードが動く場所、つまりゲームがゲーム機に期待するグラフィックス、オーディオ、入力、ストレージ、システムサービスです。
NUE は独自の Xbox 360 リコンパイラーも備えており、これは XenonRecomp のフォークである ReXenon を出発点としています。

### NUE は Wine、Proton、DXVK と何が違いますか？

それらは、手を加えていない Windows プログラムのために Windows の呼び出しに応えるもので、そのプログラムの元のコードを実行できるプロセッサーが依然として必要です。
NUE はリコンパイルされたコードにリンクされるため、結果は、スマートフォンや ARM プロセッサーも含め、そのデバイス向けのネイティブプログラムになります。
DXVK と同様に、NUE の Direct3D 9 レイヤーは `d3d9.dll` として Windows ゲームの隣に置くこともできます。

### NUE を新しいゲームやツールに使えますか？

はい。ネイティブ C API とその C++ ラッパーは、ウィンドウ、入力、オーディオ、ストレージ、グラフィックス、電源のサービスをプログラムに直接提供します。
ネイティブプログラムは、レガシーコードを一切リンクしません。

### NUE Engine にゲーム、ファームウェア、SDK のコードは含まれていますか？

いいえ。NUE には、ゲームデータも、ゲーム機のファームウェアも、ゲーム機の SDK から取られたコードも含まれていません。
ゲームファイルは、リコンパイルプロジェクトが自分で用意します。

### 現在何が動くかは、どこで確認できますか？

[docs/STATUS.md](../STATUS.md) が、すべてのモジュール、レイヤー、プラットフォームを、テスト済みの内容とともに一覧にしています。

<a name="documentation"></a>

## ドキュメント

まずはここから：

- [アーキテクチャ](../ARCHITECTURE.md)
- [ネイティブ API](../API.md) と [API の変更点](../API_CHANGES.md)
- [2 つの ABI](../ABI.md)
- [ロードマップ](../ROADMAP.md)
- [ステータス](../STATUS.md)

モジュール：

- [グラフィックス](../GFX.md)、[NUE 独自の bgfx](../NUE_BGFX.md)、[Direct3D 9 との接合部](../GFX_D3D9_SEAM.md)
- [アップスケーリング](../UPSCALING.md)
- [オーディオ](../AUDIO.md)
- [テクスチャ](../TEXTURE.md)
- [アセット形式](../ASSET_FORMATS.md)と [`.nuepack` 形式](../NUEPACK.md)

レガシーレイヤー：

- [レガシーレイヤーの書き方](../LEGACY_LAYERS.md)
- [NUE によるリバースエンジニアリング](../REVERSE_ENGINEERING.md)
- [ゲストメモリ](../GUEST_MEMORY.md)
- [Direct3D 9](../../src/legacy/d3d9/docs/D3D9_BGFX.md)
- [DirectSound](../LEGACY_DSOUND.md)
- [Win32 と DirectInput](../LEGACY_WIN32.md)
- [Xbox 360](../LEGACY_X360.md)

プラットフォーム：

- [Windows](../PLATFORM_WINDOWS.md)、[Linux と SteamOS](../PLATFORM_LINUX.md)、[Android](../PLATFORM_ANDROID.md)、[iOS](../PLATFORM_IOS.md)
- [プラットフォームの移植](../PORTING.md)

NUE の開発：

- [コントリビューション](../../CONTRIBUTING.md)
- [リポジトリでの作業](../AGENT_GUIDE.md)

## 基盤となるソフトウェア

- **プラットフォームとグラフィックス：** [SDL3](https://github.com/libsdl-org/SDL)、[bgfx](https://github.com/bkaradzic/bgfx)、SPIRV-Cross。
- **テクスチャ：** [astc-encoder](https://github.com/ARM-software/astc-encoder)、[etcpak](https://github.com/wolfpld/etcpak)、
  [bcdec](https://github.com/iOrange/bcdec)、[stb_image](https://github.com/nothings/stb)。
- **オーディオ：** [Opus](https://github.com/xiph/opus)、[dr_flac](https://github.com/mackron/dr_libs)、[stb_vorbis](https://github.com/nothings/stb)、
  [minimp3](https://github.com/lieff/minimp3)、[libebur128](https://github.com/jiixyj/libebur128)、[libmysofa](https://github.com/hoene/libmysofa) など。
- **Xbox 360：** リコンパイラーは、[XenonRecomp](https://github.com/hedge-dev/XenonRecomp) のフォークである
  [ReXenon](https://github.com/zer0ducksgiven/ReXenon) を出発点としています。

バージョン、ライセンス、そのほかのサードパーティコードは、モジュールごとに一覧にしています：[グラフィックス](../THIRD_PARTY_GFX.md)、
[アップスケーリング](../../src/upscale/THIRD_PARTY_NOTICES.md)、[オーディオ](../THIRD_PARTY_AUDIO.md)、[テクスチャ](../THIRD_PARTY_TEXTURE.md)、
[アセット](../THIRD_PARTY_ASSETS.md)、[DirectSound](../THIRD_PARTY_DSOUND.md)、[Win32](../THIRD_PARTY_WIN32.md)、
[Xbox 360](../THIRD_PARTY_X360.md)。
