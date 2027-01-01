# renderer

Vulkan 1.1 で OBJ を描画します。通常表示はモデル空間の法線を色で示し、
WASD で回転、Q / E で拡大・縮小できます。
`--scene` でシーンを固定刻み再生し、`--method B0` で現在フレームの色から油彩を合成します。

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
`--start-frame` は 0〜599、`--seed` は符号なし32ビット整数（既定173）で、固定模様の位相と油彩のノイズに使います。
`--frames N` で送信回数を指定できます。対話表示では省略するとウィンドウを閉じるまで続きます。
開始時、ループ先頭、カット、スワップチェーン再作成時には前回の変換を無効にします。
`--resolution 1280x720` で描画先の画素数を固定できます。省略時はウィンドウのリサイズと高DPI表示に追従します。

## 油彩表示 B0

```sh
make run BUILD_DIR=build/clang SCENE=S1 METHOD=B0 MODEL=assets/stanford_bunny.obj
build/clang/app --scene S0 --method B0 --brush-width 4 --relief 3 --gloss 0.2
build/clang/app --scene S2 --view height --resolution 1920x1080
```

B0 は時間方向の履歴を使わず、現在の色から筆の軸と幅を決め、物体に固定したノイズで絵具の凹凸を作ります。
通常表示と G-buffer 表示には Compute を使いません。B0 と `--view copy` には Graphics と Compute に対応した同一キューが必要です。

対話表示で `--method B0` を指定すると、**1 で入力、7 で油彩**を切り替えられます。
2〜6 も引き続き使えます。以下の `--view` を指定した場合も B0 が有効になります。

| キー | `--view` | 表示内容 |
|---|---|---|
| 7 | `oil` | 油彩の完成色（B0 の既定） |
| 8 | `axis` | 筆の二倍角の2成分と信頼度を RGB に割り当て |
| 9 | `width` | 筆幅。明るいほど太い |
| 0 | `confidence` | 方向の信頼度。黒は0 |
| G / T | `gradient` / `tensor` | 輝度勾配の絶対値 / 平滑化した構造テンソル |
| N / H | `noise` / `height` | 物体座標の3Dノイズ / 筆の軸に沿って平滑化した高さ |
| P | `paint-normal` | 絵具の高さから作った擬似法線 |
| D / S | `diffuse` / `specular` | 絵具の拡散項 / 光沢項 |

`--brush-width` は1080pでの基準幅（1〜8、既定3）、`--relief` は凹凸の強さ（0〜32、既定4）、
`--gloss` は光沢の係数（0〜1、既定0.24）です。`--paint-angle` は画面右向きを0度、下向きを90度として
絵具を照らす光の方位を指定します。S5 の照明切替はシーンの光にだけ作用します。
診断用の `--view copy` は線形入力を Compute でコピーして表示します。B0 と併用できません。

## 記録と計測

```sh
build/clang/app --scene S1 --method B0 --resolution 1280x720 --frames 120 \
  --capture 0,60,75 --output build/runs/quality-01 assets/stanford_bunny.obj

cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER="$(brew --prefix llvm)/bin/clang++"
cmake --build build/release --parallel
build/release/app --scene S1 --method B0 --mode performance --resolution 1280x720 \
  --output build/runs/performance-01 assets/stanford_bunny.obj
```

B0 の `--output` には実行ごとに新しいディレクトリか空のディレクトリを指定します。
記録中は手動カメラとキーによる表示切替を止め、既定で600フレームを送信します。
`--capture` はクリップ内のフレーム番号（0〜599）をカンマ区切りで指定します。
例えば `--start-frame 73 --frames 5 --capture 75` は3回目の送信を `captures/2-f75/` に保存します。

- `manifest.json` に実行設定、`timings.csv` にGPUとCPUの時間、`memory.csv` に画像ごとの割当量を記録します。
- `quality` では毎フレーム、物体ごとの画素数、方向未定義率、平均筆幅、入力からの平均絶対色差を `frames.csv` に出力します。
- 指定したフレームでは `state.json` と12枚の NumPy 配列を保存します。入力と油彩は `input.npy` と `b0.npy` です。どちらも表示変換前の線形色です。1280×720 の標準書式で1回の保存に約70 MiBを使います。
- `performance` の記録は油彩完成色を表示し、検証レイヤー、読み戻し、画像保存を無効にします。`--capture` との併用はできません。

## Vulkanの検証設定

`--mode quality|performance` を通常表示とシーン再生の両方で指定できます。省略時は
`quality` で、Debug／Releaseともに検証レイヤーとデバッグ出力を有効にします。
`performance` はインスタンス作成前に両方を無効にします。

```sh
make run BUILD_DIR=build/clang MODE=performance
build/clang/app --mode quality assets/model.obj 2>build/clang/validation.log
```

起動時にモード、検証設定、GPU、キューファミリー、Compute対応を標準エラーに出力します。
テスト手順と実機での確認結果は[通常表示](docs/validation.md)、[G-buffer](docs/gbuffer-validation.md)、
[油彩 B0 と計測](docs/oil-validation.md)にまとめています。

通常の `make test` ではウィンドウを開かない7件のテストを実行します。
Vulkan とウィンドウを使える環境では、次の設定で GPU テストも実行できます。
Python 3 がある場合は標準ライブラリを使った記録の再現性テストが加わり、計13件になります。

```sh
cmake -S . -B build/clang -DBUILD_TESTING=ON -DRENDERER_GPU_TESTS=ON
make test BUILD_DIR=build/clang
```

油彩化に向けた研究の問いと比較方法は[先行研究と検証範囲](docs/prior-art.md)を参照してください。
