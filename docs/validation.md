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
