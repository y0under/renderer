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
