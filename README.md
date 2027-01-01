# renderer

Vulkan 1.1 で OBJ を描画し、モデル空間の法線を色で表示します。
WASD で回転、Q / E で拡大・縮小できます。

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

## Vulkanの検証設定

`app [--mode quality|performance] [--] [model.obj]` で起動します。省略時は
`quality` で、Debug／Releaseともに検証レイヤーとデバッグ出力を有効にします。
`performance` はインスタンス作成前に両方を無効にします。描画内容は共通で、
この段階ではGPU時間の集計は行いません。

```sh
make run BUILD_DIR=build/clang MODE=performance
build/clang/app --mode quality assets/model.obj 2>build/clang/validation.log
```

起動時にモード、検証設定、GPU、キューファミリー、Compute対応を標準エラーに出力します。
テスト手順と実機での確認結果は[検証記録](docs/validation.md)にまとめています。

油彩化に向けた研究の問いと比較方法は[先行研究と検証範囲](docs/prior-art.md)を参照してください。
