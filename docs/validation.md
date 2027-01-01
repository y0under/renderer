# 第1段階の検証記録（G0）

## V01　ビルドと既存テスト

2027年1月1日、`develop` の `60df3d9` から開始した。開始時点のOBJ表示、単一描画パス、深度画像の共有、2フレーム分の同期資源は設計時の調査と一致した。

| 項目 | 確認した環境 |
|---|---|
| OS・GPU | macOS 27.2（26B123、arm64）、Apple M3 Pro |
| ツールチェーン | CMake 4.5.1、Homebrew Clang 23.1.6、`-std=c++26`、glslc（shaderc v2023.8） |
| 依存パッケージ | GLFW 3.5.1、GLM 1.0.3 |
| Vulkan | SDK 1.3.275.0、ローダーとKhronos validation layer 1.3.275、MoltenVK 1.2.7。デバイスのAPIは1.2.275、アプリの要求は1.1 |

リポジトリのルートで以下を実行した。ビルド構成ごとに出力先を分ける。

```sh
sw_vers
vulkaninfo --summary
for config in Debug Release
do
  cmake -S . -B "build/g0/$config" -DCMAKE_BUILD_TYPE="$config" \
    -DCMAKE_CXX_COMPILER="$(brew --prefix llvm)/bin/clang++" -DBUILD_TESTING=ON
  make test BUILD_DIR="build/g0/$config"
done
```

両構成でアプリとシェーダーをビルドし、既存の `camera_projection` と `obj_normals` がともに合格した。`src/gfx/Depth.cc`、`Mesh.cc`、`Pipeline.cc` の未使用関数を削除し、再度両構成で確認した。

この端末の `LIBRARY_PATH` には存在しないSDLの検索先があり、初回リンク時に警告が出た。再確認時は `env -u LIBRARY_PATH make test BUILD_DIR="build/g0/$config"` でそのプロセスだけ設定を外した。Windows、Linux、他のGPUは未確認。

## V02　起動モードとキュー

`src/Options.h` と `src/main.cc` で起動引数を読み、`Context::init` の前に検証設定を決める。`src/gfx/Context.cc` は設定とメッセージの重大度も出力する。`makefile` からは `MODE` と `MODEL` を指定できる。`CMakeLists.txt` に登録した `tests/OptionsTest.cc` で既定値、両モード、モデルの指定、誤入力を検査した。

以下は手動で同じ設定を確認する手順。ウィンドウを閉じるまで標準エラーを記録する。

```sh
VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT \
  build/g0/Debug/app 2>build/g0/quality.log
build/g0/Release/app --mode performance assets/stanford_bunny.obj 2>build/g0/performance.log
```

実機では自動終了用の一時テストドライバで各11回表示し、次のログを確認した。どちらもGLFW 3.5.1、Apple M3 Pro、GraphicsとPresentはファミリー0、Compute対応。初期ウィンドウは1280×720、実際の描画範囲は2560×1440だった。

| 構成・入力 | アプリのVulkan設定 | 観測 |
|---|---|---|
| Debug、既定の立方体 | `validation=on, debug_utils=on` | 同期検証の有効化をログで確認。警告・エラーとも0件 |
| Release、performance、Bunny | `validation=off, debug_utils=off` | 検証コールバックの出力なし |

設定表示はアプリが要求するレイヤーと作成したメッセンジャーを示す。外部からレイヤーを追加する環境変数やツールの設定は、性能測定前に別途確認する。

## V03　再作成と資源の寿命

`src/gfx/Renderer.h`・`.cc` の `draw_frame` は次の3通りを返す。フレームスロットを進めるのは送信成功時だけとする。

| 戻り値 | 送信 | 次の描画までの処理 |
|---|---|---|
| `presented` | 済 | 続けて描画する |
| `recreate_before_submit` | なし | 取得時のOUT_OF_DATE。フェンスをリセットせず、再作成を待つ |
| `recreate_after_submit` | 済 | 表示時のOUT_OF_DATEまたは取得・表示時のSUBOPTIMAL。再作成を待つ |

`src/main.cc` のイベントループは最小化中や画素数ゼロの間、終了要求を確認しながらイベントを待つ。再作成が必要なら描画できる状態に戻った時点で `Renderer::recreate_swapchain_dependent` を呼ぶ。GPUの完了を待ってからフレームバッファを解放し、スワップチェーン、深度、フレームバッファの順に更新する。`src/gfx/Swapchain.h`・`.cc` ではイベント待ちと二重のデバイス待ちを省いた。

### 手動確認

V02と同じ同期検証を有効にして起動し、ウィンドウを640×480、960×540へ変更する。最小化後に復元して再描画を確認し、閉じる。再起動して最小化中の終了も試す。ログでは `Swapchain recreation requested` の送信前後と、再作成後の `extent`、`VULKAN [error]` の有無を確認する。

### 実機での観測

自動操作にはビルドディレクトリの一時ドライバを使った。GLFWのリサイズ・最小化・復元を呼び出し、待機中に自動復元するためイベント待ちにタイムアウトを付けた。以下の3実行で同期検証を含むVulkanの警告・エラーは0件。すべて正常終了した。

| 実行 | 観測 |
|---|---|
| Debug・立方体 | 5回目の取得でOUT_OF_DATEを注入し、8回目の実際の表示成功後にも同じ戻り値を注入。送信前・送信後の順に判別し、再作成後も描画できた。寸法ゼロを模擬した5回の間は表示回数12、最小化通知から復元までは31で変わらず、終了時45回 |
| Release・Bunny・quality | 実際のリサイズでSUBOPTIMALを観測。描画範囲は2560×1440 → 1280×960 → 1920×1080。最小化通知から復元まで表示回数36のまま、終了時50回 |
| Debug・最小化中の終了 | 最小化通知後、復元せずに終了フラグを設定。再描画せずにデバイスとインスタンスを破棄できた |

OUT_OF_DATEの注入は制御経路の試験で、ドライバー側の障害を再現したものではない。別実行で終了時にMoltenVKがGPUメモリ残量25 MBを情報レベルで報告した。`VK_LAYER_LUNARG_api_dump` の記録では `vkAllocateMemory` 11件と `vkFreeMemory` 11件のハンドルが全件一致した。スワップチェーン7組とフレームバッファ21個の作成・破棄数も一致した。情報ログのメモリの内訳は未特定。

## V04　OBJ、回転・拡縮、法線色と遮蔽

`assets/model.obj` の全6面で頂点の並びが内向きだった。背面カリングによって、外側から立方体の内面が見えていた。位置・UV・法線の組を保って各面の順序を反転した。`CMakeLists.txt` に登録した `tests/CubeTest.cc` は三角形12枚の外積が原点から外向きで、各頂点の法線と一致することを検査する。`cube_winding` は修正前に失敗し、修正後に合格した。

### 目視確認の手順

```sh
build/g0/Debug/app assets/model.obj
build/g0/Release/app assets/stanford_bunny.obj
```

初期視点で立方体の上が緑、正面が青、右が赤になる。AとWで回転し、Eで縮小、Qで再拡大する。色はモデル空間の法線に従って面とともに動く。Bunnyでは耳と胴の重なり、輪郭、滑らかな法線色を確認する。

### GPU画像とCPU参照の照合

手元のBunnyはMeshLabで書き出した `bun_zipper.obj`（位置35,947、三角形69,451、法線なし）。ファイルのSHA-256は `1eb35d1e21ce99e5ce911353b6be278990713448dd9e8f5c9387f9de39b32205`。入手元と配布条件は未確認で、リポジトリには含めない。

一時ドライバで時刻を1回の表示につき0.05秒進め、AとWを同時に10回、Eを7回、Qを7回入力した。`VK_LAYER_LUNARG_screenshot` で初期・回転後・縮小後・再拡大後の4枚ずつを2560×1440で取得した。撮影用レイヤーを環境変数で追加したため、その旨のローダー警告が各実行で2件出た。検証エラーは0件。

別途CPUでOBJを投影し、投影範囲の左上から縦横17画素おきに画素中心を調べた。前向きの面のうち最も近い三角形を選び、画面上の重心座標の最小成分が0.05未満の点を除いた。透視補正したモデル空間の法線からシェーダーと同じ絶対値を求め、sRGBに変換して8ビットRGBを比較した。

| モデル | 4枚の合計標本数 | RGB各成分の最大絶対差 |
|---|---:|---:|
| 立方体（Debug） | 7,290 | 0 |
| Bunny（Release） | 2,421 | 1 |

Bunnyで前向きの面が複数重なる214点は、すべて最前面の予測色が最も近かった。遮蔽は最終色で確認した。深度画像の直接読み戻しは行っていない。
