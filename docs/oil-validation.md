# 第3段階の検証記録（O01〜O07）

2027年1月2日、`develop` の `01cb09d` から開始した。
第2段階で実装した2スロットの G-buffer、送信成功時に更新する行列、S0〜S5、表示1〜6を使用した。
機材は[第2段階](gbuffer-validation.md)と同じ Apple M3 Pro、MoltenVK 1.2.7、Vulkan SDK 1.3.275.0、
Homebrew Clang 23.1.6。アプリは Vulkan 1.1 を要求する。Bunny は[第1段階](validation.md)のローカル OBJ と SHA-256 が一致した。

## 実装と入力

| ID | 主な変更先 | 処理 |
|---|---|---|
| O01 | `src/gfx/{ComputePass,DescriptorSets,Pipeline,Image}.*`、`CMakeLists.txt` | 画像入力・ストレージ出力・UBO を組み合わせる。8×8単位で実行し、画像外のスレッドは書き込まない |
| O02 | `src/gfx/{Pipeline,Renderer,OilPass}.*`、`shaders/{copy.comp,display.frag}` | 色出力・早期と後期の深度テストから Compute と表示へ依存を設定。各 Compute 出力を次の読み取りに公開 |
| O03 | `shaders/{gradient,tensor}.comp` | 線形 RGB の輝度に Sobel を適用。中心と異なる ID からの差分は0。勾配の二次積を5×5の二項重みで同じ ID の範囲内で平滑化 |
| O04 | `shaders/{attributes.comp,oil.glsl}`、`src/gfx/OilSettings.h` | 輪郭の接線を二倍角で表し、対数筆幅と信頼度を保存。低勾配と等方的な領域は材質の固定軸を使用 |
| O05 | `shaders/{noise,height,compose}.comp`、`src/scene/Sequence.cc` | N0、筆に沿った高さ、擬似法線、拡散と光沢を計算。履歴を読まずに現在の線形色から B0 を合成 |
| O06 | `src/gfx/{Timestamps.h,RunRecorder.*,Renderer.*}` | スロットごとのタイムスタンプ、CPU 経過時間、添付画像と中間画像のメモリを記録 |
| O07 | `src/gfx/{Readback,FrameExport}.*`、`src/Options.h`、`src/main.cc`、`makefile` | 画素数と筆幅などを逐次集計。指定フレームの画像と行列を同じ送信番号で保存 |

エネルギー閾値は 1e−6、異方性の大きさの閾値と信頼度の分母に加える値は各 1e−7 とした。
いずれかが閾値以下なら信頼度は0で、既定の軸は水平。1080pでの基準幅は3画素、下限1、上限8、
信頼度による増加係数は0.5。長さは幅の4倍とした。これらは初期設定で、最適値の探索はしていない。

N0 は画素中心と深度を逆 MVP で物体空間に戻し、固定 seed と ID を使って3D格子の値を補間する。
密度は64セルを基準とし、OBJ は表示サイズ補正、平面は横幅に応じて物体ごとに倍率を保存する。
高さは長軸13点、横断3点の対称な重みを使う。画面外や別 ID の点は除外し、残った重みで割る。
高さの差分から擬似法線を作り、画面上の光で陰影を付ける。S5 で切り替えるのはシーンの光だけである。

## ビルドと自動試験

```sh
for cfg in Debug Release
do
  dir="build/oil/verify/$cfg"
  cmake -S . -B "$dir" -DCMAKE_BUILD_TYPE="$cfg" -DBUILD_TESTING=ON \
    -DRENDERER_GPU_TESTS=ON -DCMAKE_CXX_COMPILER="$(brew --prefix llvm)/bin/clang++"
  cmake --build "$dir" --parallel 8
  ctest --test-dir "$dir" --output-on-failure
  for shader in "$dir"/shaders/compiled/*.spv
  do
    spirv-val --target-env vulkan1.1 "$shader"
  done
done
```

実装コミット `48d9cb9` の新規ビルドで Debug／Release 各13件と、各18本の SPIR-V 検証が成功した。
GPU テスト無効の既定ビルドは `make test` で7件成功した。

- `tests/GBufferTest.cc` の `oil_attributes` で、チェッカーの縦境界では軸の二倍角の x が −0.99 未満、横境界では +0.99 超となった。一様な2物体の異なる色が接する箇所でもテンソルと信頼度は0。固定軸、解像度換算、有限性、背景色の保持を確認した。
- 同じ面を右へ8画素動かした際、物体上の同じ点で N0 の差は 0.002 未満。seed の変更でノイズが変わり、前回行列の有無で B0 は変わらなかった。
- `tests/TimestampsTest.cc` で未対応、片方だけ未取得、同一ティック、複数周の可能性、8ビットと64ビットの折り返しを確認した。
- `tests/RecordingTest.py` で326×182の画像を2回保存した。クリップ境界を通過した場合と先頭から開始した場合で、フレーム1の12配列が一致した。CSV の有効画素数、方向未定義率、性能実行での撮影省略も確認した。

## 保存データの対応

```sh
app=build/oil/verify/Release/app
model=assets/stanford_bunny.obj
VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT \
  "$app" --method B0 --scene S1 --resolution 640x360 --frames 602 \
  --capture 75 --output build/oil/quality-example "$model"
"$app" --method B0 --scene S1 --mode performance --resolution 1280x720 \
  --output build/oil/performance-example "$model"
```

`submission` は0始まりの送信通番、`frame` は開始番号を加算して600で折り返した番号。
`run_id` と `submission` で CSV と `captures/<submission>-f<frame>/state.json` を照合する。
同じ番号を次の周回で撮影したときも別フォルダに残る。行列は列優先で保存した。
`manifest.json` の `brush_1080` は基準幅・下限・上限・増加係数、`thresholds_aspect` はエネルギー閾値・
異方性閾値・分母の補正値・縦横比。`light_relief` は画面光の xyz と凹凸係数、
`shading` は環境・拡散・光沢の係数と指数である。

| NumPy 配列 | データの意味 |
|---|---|
| `input`、`b0` | 入力と合成後の線形 RGBA。表示用の sRGB 変換前 |
| `normal`、`motion`、`id`、`depth` | 物体法線と前回投影フラグ、前回への UV 変位、物体 ID、Vulkan 深度。D16 の場合は整数を65535で割る |
| `gradient`、`tensor` | 勾配 x・y と輝度、平滑化した xx・xy・yy |
| `attributes` | 二倍角 x・y、自然対数の筆幅、信頼度 |
| `noise`、`height` | 単一解像度の格子ノイズ、方向に沿って平滑化した高さ |
| `lighting` | 擬似法線 x・y、係数込みの拡散項・光沢項。法線 z は正の平方根で復元 |

配列は左上原点で高さ、幅、成分の順。スカラーでは成分軸を省く。
保存した値から筆幅と方向未定義率を確認できる。

```python
from pathlib import Path
import numpy as np

p = Path("build/oil/quality-example/captures/75-f75")
ids = np.load(p / "id.npy")
a = np.load(p / "attributes.npy").astype(np.float32)
for oid in (1, 2, 3):
    pixels = a[ids == oid]
    if len(pixels):
        print(oid, np.mean(pixels[:, 3] == 0), np.exp(pixels[:, 2]).mean())
```

品質実行は毎フレーム ID、属性、入力、B0 の4枚を読み、完了したスロットごとに集計して解放する。
指定フレームだけ残り8枚も転送する。転送後は読み取りレイアウトに戻す。
`frames.csv` の `mean_abs_rgb_change` は入力と B0 の線形 RGB の平均絶対差。
この値には時間方向の誤差は含まれない。対象画素数が0の行では比率と平均を空欄にする。

## 実機での観測

- 640×360 の S1 を602回送信し、計測9,030行、領域別集計2,408行を確認した。全フレームで ID 1〜3 の標本があり、床の ID 4 は独立に記録した。ループ前後のフレーム0と1で各領域の集計値が一致した。
- 2560×1440 の S1 で開始番号を73と74に変えた。フレーム75の12配列は異なるスロット間で完全一致した。NumPy から再計算した方向未定義率と CSV の差は 1e−7 未満、平均筆幅の差は 1e−5 画素未満。保存した拡散・光沢から再合成した RGB と B0 の最大絶対差は 0.000964 未満だった。
- 一様面の平均筆幅は720pで2.997画素、1080pで4.499画素。設定から求めた3画素、4.5画素に対する差は0.003画素未満。
- 通常の立方体表示、G-buffer、S0〜S5 の B0 を確認した。S4 で壁と板が別 ID になり、板なしの対応列には壁だけが残った。S5 のカット時に前回投影フラグと動きは0になった。
- 一時ドライバで取得と表示の `OUT_OF_DATE`、寸法ゼロ、最小化・復元と最小化中の終了を試した。取得試行45回、送信44回、計測660行、領域別集計176行。フレーム14と25で保存した全配列の解像度が、それぞれ1280×960、1920×1080の計測行と一致した。

S1 のフレーム75、2560×1440での内訳を示す。方向の判定に使う近傍は画素単位なので、解像度を変えると比率も変わる。

| 領域 | ID | 画素数 | 方向未定義率 | 平均筆幅（画素） |
|---|---:|---:|---:|---:|
| 一様面 | 1 | 310,914 | 1.000000 | 5.99554 |
| 固定模様 | 2 | 461,463 | 0.598592 | 5.19883 |
| 陰影付きモデル | 3 | 284,832 | 0.059186 | 4.30716 |

## 計測の読み方と制約

フレームスロットのフェンスを待ち、64ビットのクエリ結果と利用可能性を回収してから同じ範囲をリセットする。
GPU 全体、油彩全体、各パスを独立に囲む。画像転送は全体の終了タイムスタンプより後に置く。
CPU 側はフェンス待ち、取得、記録、表示呼び出し、取得から表示呼び出しの終了までを区別した。
GPU 時間を取得できなければ `gpu_ms` は空欄、`available=0` で、`reason` に未対応、未完了、折り返しの曖昧さ、分解能未満のいずれかを記録する。

実機は `timestampValidBits=64`、`timestampPeriod=1 ns`。Release の S1、1280×720、性能モードを600回送信し、
全9,000行を確認した。冒頭60フレームを除く540件で、GPU 全体のタイムスタンプ差の中央値は5.852 ms、
油彩全体は4.792 ms。個別区間は勾配に4.601 ms、高さに0.007 msと大きな偏りがあった。
[Vulkan のタイムスタンプ仕様](https://docs.vulkan.org/spec/latest/chapters/queries.html)では指定したステージより後での記録も許容される。
この機材で個々のシェーダーへの時間配分の精度は未確認。1回の動作確認であり、ボトルネック特定や方式間の性能比較には別途検証が必要になる。

カラー系には RGBA16F、ノイズと高さには R32F を使用した。ストレージ書き込みの RGBA16F を一時ドライバで候補から外し、
RGBA32F 版のシェーダーと保存ファイルの型、有限性も確認した。
`memory.csv` は G-buffer 5枚と油彩用7枚の2スロット分で、実割当合計は720pで147,456,000バイト、1080pで331,776,000バイト。
スワップチェーン、メッシュ、UBO、読み戻しバッファ、ドライバー内部のメモリはこの合計に含めていない。

同期検証で対象パスにエラーは出なかった。終了時に MoltenVK のメモリ残量の情報ログがあり、内訳は未特定。
640×360 の撮影を含む6フレームで API ダンプを照合し、デバイスメモリ39件、画像24件、パイプライン8件、クエリプール1件を含む16種類の作成・破棄ハンドルが一致した。
撮影と API ダンプの追加レイヤーを示すローダー警告は通常の検証ログと分けた。
他の OS、GPU、タイムスタンプ非対応機での動作は未確認。前回画像の可視性判定と時間方向の混合は第4段階で扱う。
