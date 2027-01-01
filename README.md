# renderer

Vulkan 1.1 で OBJ を描画します。通常表示はモデル空間の法線を色で示し、
WASD で回転、Q / E で拡大・縮小できます。
`--scene` を指定すると、固定刻みでシーンを再生しながら G-buffer を確認できます。

## ビルドと動作確認

CMake 3.25 以上、C++26 対応コンパイラ、GLFW、GLM、Vulkan SDK
（`glslc` と検証レイヤーを含む）が必要です。macOS では MoltenVK を使います。

リポジトリのルートから実行してください。以下は macOS と Homebrew LLVM の例です。

```sh
cmake -S . -B build/clang -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_COMPILER="$(brew --prefix llvm)/bin/clang++"
make test BUILD_DIR=build/clang
make run BUILD_DIR=build/clang
```

引数を省略すると `assets/model.obj` の立方体を表示します。
手元の OBJ を指定すると、モデルの中心を原点に移して表示サイズを揃えます。
法線がない頂点には、隣接する三角形の面積で重み付けした法線を生成します。

```sh
make run BUILD_DIR=build/clang MODEL=assets/stanford_bunny.obj
```

Stanford Bunny は同梱していません。`MODEL` にはローカルのファイルを指定してください。

## シーン再生と G-buffer

```sh
make run BUILD_DIR=build/clang SCENE=S1 VIEW=color MODEL=assets/stanford_bunny.obj
build/clang/app --scene S3 --view motion --start-frame 480 --frames 40
build/clang/app --scene S4 --no-board --seed 173 --frames 600
build/clang/app --scene S5 --light-frame 180 --cut-frame 420 --view validity
```

| シーン | 入力 |
|---|---|
| S0 | 床と静止した3つのモデル |
| S1 | 一様色の平面、固定模様の平面、陰影付きモデルを同時に描き、カメラを周回・横移動 |
| S2 | 画角を固定し、模様とモデルに向かって往復 |
| S3 | カメラを固定し、剛体の平行移動・回転・方向反転を順に再生 |
| S4 | 白い壁の前を赤い板が通過。`--no-board` で同じ壁だけを描画 |
| S5 | 照明を切り替え、続いてカメラをカット。既定は180、420フレーム目（0始まり） |

再生中は矢印キーでカメラを周回させ、Q / E で距離を変えられます。
同じ入力を再現する場合はキー操作をせず、同じ OBJ と画面寸法を使ってください。
次の数字キーで表示を切り替えます。起動時は `--view` で選べます。

| キー | `--view` | 表示内容 |
|---|---|---|
| 1 | `color` | 線形色を表示時に sRGB へ変換（既定） |
| 2 | `normal` | 物体ローカル法線の各成分を −1〜1 から 0〜1 へ変換 |
| 3 | `motion` | 現在から前回への変位。赤が右、緑が下に対応し、静止は灰色。各軸 ±16 画素で飽和 |
| 4 | `id` | 物体 ID ごとの色。未描画は黒 |
| 5 | `depth` | 線形距離を近いほど明るく表示 |
| 6 | `validity` | 前回位置が投影可能なら緑、前回の変換なしは黄、範囲外・背面は赤、未描画は黒 |

シミュレーションは送信に成功するたびに 1/60 秒ずつ進み、600 フレームで繰り返します。
`--start-frame` は 0〜599、`--seed` は符号なし32ビット整数（既定173）で、固定模様の位相に使います。
`--frames N` で送信回数を指定でき、省略時はウィンドウを閉じるまで続きます。
開始時、ループ先頭、カット、スワップチェーン再作成時には前回の変換を無効にします。
前回の遮蔽物の判定や油彩合成は後続段階の対象です。

## Vulkanの検証設定

`--mode quality|performance` を通常表示とシーン再生の両方で指定できます。省略時は
`quality` で、Debug／Releaseともに検証レイヤーとデバッグ出力を有効にします。
`performance` はインスタンス作成前に両方を無効にします。描画内容は共通で、
この段階ではGPU時間の集計は行いません。

```sh
make run BUILD_DIR=build/clang MODE=performance
build/clang/app --mode quality assets/model.obj 2>build/clang/validation.log
```

起動時にモード、検証設定、GPU、キューファミリー、Compute対応を標準エラーに出力します。
テスト手順と実機での確認結果は[通常表示の検証記録](docs/validation.md)と
[G-buffer の検証記録](docs/gbuffer-validation.md)にまとめています。

通常の `make test` ではウィンドウを開かない6件のテストを実行します。
Vulkan とウィンドウを使える環境では、次の設定で GPU 読み戻しと最終表示の2件も実行できます。

```sh
cmake -S . -B build/clang -DBUILD_TESTING=ON -DRENDERER_GPU_TESTS=ON
make test BUILD_DIR=build/clang
```

油彩化に向けた研究の問いと比較方法は[先行研究と検証範囲](docs/prior-art.md)を参照してください。
