---
tags: [library, json, external]
aliases:
  - nlohmann
  - JSON
---
# nlohmann/json

← [[00_Index]] | 関連: [[GameSceneSerializer]] [[Particle]] [[演出モードとEditor]] [[Common構造体]]

C++ 用の JSON ライブラリ(GitHub: <https://github.com/nlohmann/json>)。リポジトリの `nlohmann` フォルダをプロジェクト直下へ**そのまま運んだ**もの。

## 置き場所
```
ShouWork/            ← プロジェクトルート(.slnx / .vcxproj と同じ階層)
└─ nlohmann/
   ├─ json.hpp                       (本体・約203KB)
   ├─ json_fwd.hpp
   ├─ adl_serializer.hpp
   ├─ byte_container_with_subtype.hpp
   ├─ ordered_map.hpp
   ├─ detail/
   └─ thirdparty/
```
- `json.hpp` が `detail/` などを読み込む**複数ファイル構成**なので、`json.hpp` 単体ではなく **フォルダごと**置く。
- `Common.h` が `#include "nlohmann/json.hpp"` と `using json = nlohmann::json;` を持つ。プロジェクトルートがインクルードパスに入っている前提。

## 使っている場所
| 場所 | 内容 |
|---|---|
| `Common.h` | `NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE` で `Vector2` / `Vector3` / `Vector4` / `Transform` を JSON と相互変換できるようにする |
| [[GameSceneSerializer]] | `Save` / `Load` が `save_data.json` を読み書き（[[GameScene]] の `SaveGameData` / `LoadGameData` から呼ばれる） |
| [[Particle]] | `LoadPresets` / `SavePresets` が `particle_presets.json` を読み書き(**マクロではなく手書きの変換関数** `PresetToJson` / `JsonToPreset`。`j.value("キー", 既定値)` で、キーが欠けても既定値を使う) |

## JSON ファイル(いずれも実行時のカレント=プロジェクトルート直下)
| ファイル | 内容 | 読み書きするもの |
|---|---|---|
| `save_data.json` | 宮殿・プレイヤーの Transform、平行光源、植物の成長設定、カメラ | [[GameSceneSerializer]](Ctrl+S / Ctrl+L、ImGuiボタン) |
| `particle_presets.json` | モード1〜5の演出プリセット(5エントリ) | [[Particle]](Editor、ホットリロード) |

`Vector4` などは `{"x":..,"y":..,"z":..,"w":..}` のオブジェクトとして保存される。

## 注意
> [!warning]
> - `<Windows.h>` の `min` / `max` マクロと衝突するため、`std::max` / `std::clamp` を使う `Particle.cpp` は先頭で `#define NOMINMAX` している。同じ問題が出る `.cpp` では同様に定義するか、プロジェクト設定の前処理定義に `NOMINMAX` を入れる
> - JSON が壊れていると `parse` が例外を投げる。`Particle::LoadPresets` は `catch (...)` して現在値を維持する。一方 `GameSceneSerializer::Load` には `try/catch` が無く、壊れた JSON を読むと例外が外へ出る
> - [[Particle]] は現在どのシーンからも使われていないため、`particle_presets.json` は読み書きされない
