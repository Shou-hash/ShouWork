---
tags: [class, engine, time]
file: Engine/Base/Time.h / Engine/Base/Time.cpp
---

# Time

← [[00_Index]] | 関連: [[Framework]] [[フレームループ]] [[初期化フロー]] [[Particle]]

フレーム間の経過時間（デルタタイム）・`timeScale`・ポーズ・累積時間・移動平均 FPS を管理するオール static クラス。計測には `std::chrono::steady_clock` を使用する。

## 公開 API
| 関数 | 内容 |
|---|---|
| `Initialize()` | `lastTime_` を現在時刻で初期化し、全内部値を既定値へリセット |
| `Update()` | 実経過時間を計測・クランプし、`fps_` / `deltaTime_` / `totalTime_` を更新（未初期化時は初回呼び出しで自己初期化） |
| `GetDeltaTime()` | `timeScale_` 反映済みデルタタイム（ポーズ時は `0.0f`） |
| `GetUnscaledDeltaTime()` | `timeScale_` やポーズを無視した実経過時間（UI・カメラ等向け） |
| `GetTotalTime()` | `deltaTime_` の累積時間（ポーズ中は増えない） |
| `GetFPS()` | 指数移動平均で平滑化した FPS |
| `SetTimeScale(scale)` / `GetTimeScale()` | 時間倍率を設定・取得（`std::clamp(scale, 0.0f, 10.0f)`） |
| `SetPaused(paused)` / `IsPaused()` | ポーズ状態の切替・取得 |

## 内部メンバーと初期値
| メンバー | 型 | 初期値 / `Initialize()` 時 |
|---|---|---|
| `lastTime_` | `std::chrono::steady_clock::time_point` | `{}` / `now()` |
| `initialized_` | `bool` | `false` / `true` |
| `unscaledDeltaTime_` | `float` | `1.0f / 60.0f` |
| `deltaTime_` | `float` | `1.0f / 60.0f` |
| `totalTime_` | `float` | `0.0f` |
| `timeScale_` | `float` | `1.0f` |
| `isPaused_` | `bool` | `false` |
| `fps_` | `float` | `60.0f` |

## `Update()` の計算式
1. 未初期化（`!initialized_`）なら `lastTime_ = now`、`initialized_ = true`、`unscaledDeltaTime_ = 1.0f / 60.0f`。
2. 初期化済みなら `raw = duration<float>(now - lastTime_).count()` を計算し、`lastTime_ = now` に更新。
3. スパイク防止クランプ: `unscaledDeltaTime_ = std::clamp(raw, 0.0001f, 0.1f)`（ウィンドウドラッグ時等の大きな飛びを抑制）。
4. 移動平均 FPS: `instantFps = 1.0f / unscaledDeltaTime_`、`fps_ = fps_ * 0.9f + instantFps * 0.1f`。
5. `deltaTime_ = isPaused_ ? 0.0f : (unscaledDeltaTime_ * timeScale_)`、`totalTime_ += deltaTime_`。

## 注意点
> [!note]
> - `unscaledDeltaTime_` の下限が `0.0001f` のため、`instantFps` の上限は `10000.0f` に抑えられる。
> - `Time::Initialize()` を呼び忘れても、`Update()` の初回実行で自己初期化される。
> - `Time.cpp` は `<Windows.h>` を include しないため `NOMINMAX` 定義なしでも `std::clamp` が競合しない。
> - `totalTime_` は `float` で累積するため、長時間の連続稼働では下位桁の精度が徐々に低下する。