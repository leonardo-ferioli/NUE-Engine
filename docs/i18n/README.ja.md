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
  <a href="#upscaling-and-frame-generation">アップスケーリング</a> &middot;
  <a href="#how-is-a-console-layer-written">レイヤー</a> &middot;
  <a href="#build">ビルド</a> &middot;
  <a href="#faq">FAQ</a> &middot;
  <a href="#documentation">ドキュメント</a>
</p>

<p align="center">
  <img alt="Windows、Linux、Steam Deck、Android、iOS、macOS で動作" src="../../assets/i18n/ja/badge-runs-on.svg" height="28">
  <img alt="C API と C++ ラッパー" src="../../assets/i18n/ja/badge-api.svg" height="28">
  <img alt="SDL3 と bgfx の上に構築" src="../../assets/i18n/ja/badge-base.svg" height="28">
  <img alt="ライセンス：AGPL-3.0 または商用" src="../../assets/i18n/ja/badge-licence.svg" height="28">
</p>

<p align="center">
  <img alt="あらゆるゲーム機から、あらゆるデバイスへ：Xbox、PlayStation、任天堂、セガ、Windows のゲームが NUE Engine を通り、Windows、Linux、Steam Deck、Android、iOS、macOS でネイティブに動く" src="../../assets/i18n/ja/hero.svg" width="860">
</p>

<a name="what-is-nue-engine"></a>

## NUE Engine とは？

**NUE Engine は、静的リコンパイルされたゲームが動くランタイムです。**

静的リコンパイルは、ゲーム機用ゲームの機械語を、どのデバイス向けにもビルドできるソースコードに変えます。
そのとき取り残されるのが、マシンそのもの、つまりシステム、グラフィックス、サウンド、コントローラー、メモリです。NUE は、そのマシンを一度だけ書いたものです。

リコンパイルされたゲームは NUE にリンクし、ネイティブプログラムになります。
間にエミュレーターは入らず、実機も必要ありません。

<p align="center">
  <img alt="ゲーム機のゲームからネイティブゲームへ：静的リコンパイラがゲームの機械語を C または C++ に変換し、それを NUE とリンクする" src="../../assets/i18n/ja/pipeline.svg" width="860">
</p>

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
  <img alt="レガシーレイヤーはゲームの元のゲーム機によって変わり、ネイティブ ABI とプラットフォームレイヤーは同じまま" src="../../assets/i18n/ja/legacy-layers.svg" width="860">
</p>

レイヤーが何でできているかは、[レガシーレイヤーの書き方](../LEGACY_LAYERS.md)にあります。作業の順序は[ロードマップ](../ROADMAP.md)にあります。

<a name="every-device-out"></a>

## あらゆるデバイスへ

ゲームのコードはデバイス向けにコンパイルされ、NUE はそこで、そのシステムが実際に提供するものを使ってコードを受け止めます。対象は、x86-64 と arm64 上の Windows、Linux、Steam Deck の SteamOS、Android、iOS、macOS です。
スマートフォンでは熱管理とフレームペーシングのサービスを、Steam Deck では gamescope と GameMode を、PC ではその PC 自身のオーディオスタックとディスプレイスタックを使います。
ゲームから見える API は、どこでも 1 つです。

<p align="center">
  <img alt="NUE が Windows、Linux と SteamOS、Android、iOS、macOS で使うネイティブサービス" src="../../assets/i18n/ja/native-systems.svg" width="860">
</p>

<a name="what-does-nue-give-a-game"></a>

## NUE はゲームに何を提供しますか？

ゲーム機とは、プロセッサ、グラフィックスチップ、サウンドチップ、コントローラー、そしてシステムです。リコンパイルされたゲームは、今もそのすべてを必要とします。NUE は、デバイス自身のものをその場所に据えます。

<p align="center">
  <img alt="NUE Engine のスタック：リコンパイルされたゲームの下に、ゲーム機ごとのレガシーレイヤー、ネイティブ ABI、プラットフォームレイヤーが並ぶ" src="../../assets/i18n/ja/runtime-stack.svg" width="860">
</p>

| ゲーム機にあったもの | NUE がゲームに与えるもの |
|---|---|
| **プロセッサ。** PowerPC、x86、MIPS、ARM、SuperH、ゲームボーイの 8 ビットチップ。 | デバイス向けにリコンパイルされたコードと、それが期待するメモリ。32 ビット、ビッグエンディアン、ゲーム機固有のメモリマップ。 |
| **グラフィックスチップ。** Windows とすべての Xbox の Direct3D。PlayStation の GPU、GS、RSX、GE、GNM。任天堂の RDP、GX、GX2、NVN と携帯機のチップ。セガの VDP と PowerVR。 | Vulkan、Direct3D 12、Direct3D 11、Metal、OpenGL ES 上の単一のレンダラー。ゲームの描画コールとシェーダーは変換され、テクスチャはデバイスの GPU 向けにトランスコードされます。 |
| **サウンドチップ。** DirectSound と XAudio、XMA、PlayStation の SPU、ゲームキューブと Wii の DSP、ゲームボーイのチャンネル、SCSP と AICA。 | 3D サウンド、HRTF、リバーブを備えた単一のミキサーと、ゲームが採用した各フォーマットのデコーダー。XMA、WMA、PlayStation・ゲームキューブ・Xbox・EA の ADPCM、Vorbis、Opus、FLAC、MP3。 |
| **コントローラー。** | あらゆるゲームパッド、キーボード、マウス、タッチスクリーン。手にしているパッドに合ったボタングリフ付き。 |
| **システム。** カーネル、ディスク、メモリーカード。 | ファイル、セーブデータ、スレッド、クロック、電源、ライフサイクル。どのデバイスでも同じ。 |
| **固定の画面。** | 任意の解像度とリフレッシュレート。FSR 1、FSR 2、FidelityFX CAS、NVIDIA Image Scaling、Snapdragon GSR、Arm ASR でアップスケール。 |

新しいゲームやツールは、C++ ラッパー付きの安定した C API を通じて、同じランタイムを直接利用します。NUE にはツール（`nue_pack`、`nue_texconv`、`nue_audio`、`nue_x360_recomp`、`nue_replay`）が付属し、プロジェクトが `find_package(nue)` で見つけられる SDK としてインストールされます。

1 つの呼び出しは、次のように NUE の中を通ります。

<p align="center">
  <img alt="Direct3D 9 の呼び出しが、リコンパイルされたゲームからレガシー ABI、ネイティブ ABI、プラットフォームレイヤーを通って GPU に届くまで" src="../../assets/i18n/ja/flow.svg" width="860">
</p>

<a name="upscaling-and-frame-generation"></a>

## アップスケーリングとフレーム生成

NUE 上のゲームは、ある解像度で描画し、別の解像度で表示します。アップスケーラーが画面を埋め、フレーム生成が 2 つのフレームの間の時間を埋めます。どちらも 1 つの API と、ゲームのメニューにある 1 つのスイッチの裏にあります。NUE はデバイスに何が動くかを問い合わせ、最も強力なものを選びます。

<p align="center">
  <img alt="1 つのアップスケーリング／フレーム生成 API の先に、AMD FSR、NVIDIA DLSS と RTX Remix、Intel XeSS、Qualcomm Snapdragon GSR、Arm ASR、Apple MetalFX が並ぶ" src="../../assets/i18n/ja/upscaling.svg" width="860">
</p>

| 提供元 | アップスケーリング | フレーム生成とその先 |
|---|---|---|
| NUE | バイリニア、バイキュービック、Lanczos | |
| AMD | FidelityFX CAS、FSR 1、FSR 2、FSR 3、FSR 3.1、FSR 4、FSR Redstone | FSR Frame Generation、FSR Ray Regeneration、FSR Radiance Caching、Anti-Lag 2 |
| NVIDIA | NVIDIA Image Scaling、DLSS 1、DLSS 2、DLAA、DLSS 4、DLSS 4.5 | DLSS 3 Frame Generation、DLSS 3.5 Ray Reconstruction、DLSS 4 Multi Frame Generation、DLSS 4.5 Dynamic Multi Frame Generation、DLSS 5、Reflex 2、RTX Remix |
| Intel | XeSS 1、XeSS 2、XeSS 3 | XeSS Frame Generation、XeSS 3 Multi-Frame Generation、Xe Low Latency |
| Qualcomm | Snapdragon GSR 1、Snapdragon GSR 2、Adreno Neural Fusion | |
| Arm | Accuracy Super Resolution | |
| Apple | MetalFX スペーシャル、テンポラル | MetalFX フレーム補間 |

すべてが同じ品質モードを使います。アンチエイリアス付きのネイティブ解像度から出力の 3 分の 1 まで、そして 2x、3x、4x のフレーム生成です。ゲームがベンダーの SDK と直接やり取りすることはありません。フレームを NUE に渡し、深度とモーションがあればそれも渡します。

**RTX Remix。** Remix は、クラシックゲームを Direct3D 9 の描画コールからパストレーシングで作り直します。NUE の Direct3D 9 レイヤーは、Remix が必要とするものをそのまま持っています。ゲームのすべての描画、テクスチャ、ライト、カメラです。これにより、リコンパイルされた Direct3D 9 ゲームは Remix の対象になります。

詳細は[アップスケーリング](../UPSCALING.md)にあります。

<a name="how-is-a-console-layer-written"></a>

## ゲーム機のレイヤーはどのように書かれますか？

レイヤーは、自分を呼び出すゲームについて知っている範囲でしか忠実になれません。
NUE は、それを素早く突き止めるループを中心に作られています。ゲームが行う呼び出しを記録し、バージョン付きのトレースに保存し、ゲームを起動せずに再生し、結果を元のプラットフォームと比較します。
差分は、ループの先頭に戻ります。

<p align="center">
  <img alt="リバースエンジニアリングのループ：記録、トレース、再生、比較。差分は先頭に戻る" src="../../assets/i18n/ja/reverse-engineering.svg" width="860">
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

### NUE Engine はオープンソースですか？

はい。NUE Engine は GNU Affero General Public License バージョン 3（AGPL-3.0）で公開されています。NUE 上でクローズドソースのゲームを出荷するスタジオは、代わりに商用ライセンスを利用します。どちらも [LICENSING.md](../../LICENSING.md) に記載されています。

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

## ライセンス

NUE Engine は [GNU Affero General Public License バージョン 3](../../LICENSE) のもとで公開されているオープンソースソフトウェアです。AGPL で公開しないゲームや製品には、商用ライセンスがあります。どちらが当てはまるかは [LICENSING.md](../../LICENSING.md) にあります。

他のプロジェクトのコードは、それぞれのライセンスのままです。
