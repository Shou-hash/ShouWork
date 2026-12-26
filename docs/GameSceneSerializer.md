---
tags: [class, scene, json, save]
file: GameSceneSerializer.h / GameSceneSerializer.cpp
---

# GameSceneSerializer

← [[00_Index]] | 関連: [[GameScene]] [[PalaceStage]] [[SceneLighting]] [[GameCameraController]] [[nlohmann_json]]

`save_data.json` の読み書きだけを担う静的シリアライザクラス（アプリ層）。

## インターフェース
- `GameSceneSerializer::Save(filePath, palace, player, lighting, camera)`
- `GameSceneSerializer::Load(filePath, palace, player, lighting, camera)`

## 保存・復元される JSON キー一覧
| キー | 型 | 対象クラス |
|---|---|---|
| `palaceTransform` | `Transform` | [[PalaceStage]] |
| `playerTransform` | `Transform` | [[Player]] |
| `uiLightDirection` | `float[3]` | [[SceneLighting]] |
| `lightColor` | `Vector4` | [[SceneLighting]] |
| `lightIntensity` | `float` | [[SceneLighting]] |
| `foliageDuration` | `float` | [[PalaceStage]] ([[FoliageGrowController]]) |
| `foliageWaveSpread` | `float` | [[PalaceStage]] ([[FoliageGrowController]]) |
| `cameraTranslate` | `Vector3` | [[GameCameraController]] (`Camera`) |
| `cameraRotate` | `Vector3` | [[GameCameraController]] (`Camera`) |
| `cameraFarClip` | `float` | [[GameCameraController]]（両カメラ同期） |
| `debugCamMoveSpeed` | `float` | [[GameCameraController]] (`DebugCamera`) |

> [!warning] 注意点
> `Load` 内の `file >> j;` は例外捕捉（`try/catch`）が無いため、JSON 破損時に例外送出される。また、`ExtraModelManager`・`PointLight`・`SpotLight`・`PostProcessManager` の設定は保存対象外。植物の `progress`、カメラモード、`DebugCamera` の位置・回転も保存されない。