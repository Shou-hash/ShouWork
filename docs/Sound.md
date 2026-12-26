---
tags: [class, audio, xaudio2]
file: Engine/audio/Sound.h / Engine/audio/Sound.cpp
---

# Sound

← [[00_Index]] | 関連: [[Framework]] [[GameScene]] [[GameSceneEditorUI]] [[SceneManager]]

XAudio2で音声を再生するシングルトン。WAV は自前で解析し、それ以外の形式は Media Foundation で PCM にデコードする。

```mermaid
classDiagram
  class Sound {
    <<singleton>>
    +GetInstance()$
    +Initialize()
    +Finalize()
    +SoundLoad(filename) SoundData
    +SoundLoadWave(filename) SoundData
    +SoundUnload(SoundData*)
    +SoundPlayWave(SoundData)
    -xAudio2_ : ComPtr~IXAudio2~
    -masteringVoice_ : IXAudio2MasteringVoice*
    -voices_ : vector~IXAudio2SourceVoice*~
    -SoundLoadMF(filename) SoundData
  }
  class SoundData {
    wfex : WAVEFORMATEX
    pBuffer : vector~byte~
    bufferSize : unsigned int
  }
  class ChunkHeader { id[4]; size }
  class RiffHeader { chunk; type[4] }
  class FormatChunk { chunk; fmt }
  Sound +-- SoundData
  Sound +-- ChunkHeader
  Sound +-- RiffHeader
  Sound +-- FormatChunk
```

## Initialize(2回目以降は何もしない)
`xAudio2_` が作成済みなら即 return。XAudio2 → マスターボイス → `MFStartup` の順に初期化する。もともとは `GameScene` がシーンに入るたびに `Initialize()` を呼んでも作り直さないための仕組み。現在の呼び出し元は `Framework::Initialize` だけで、シーンは `SceneContext` の `ctx_.sound` から使う。

## 読み込み関数の使い分け
| 関数 | 対応形式 |
|---|---|
| `SoundLoad(filename)` | 拡張子（小文字化）が `.wav` なら `SoundLoadWave`、それ以外は `SoundLoadMF` へ振り分ける（現状未使用） |
| `SoundLoadWave(filename)` | WAV。[[GameScene]] が `Resources/fanfare.wav` に使用 |
| `SoundLoadMF(filename)` | Media Foundation の SourceReader で PCM にデコードし、全サンプルを連結（private） |

## WAV読み込み手順 (SoundLoadWave)
```mermaid
flowchart TD
  A["ファイルをbinaryで開く"] --> B["RiffHeader読込<br/>RIFF / WAVE 確認"]
  B --> C["チャンクを順に読む"]
  C -->|"id が fmt"| D["WAVEFORMATEXを読む"]
  C -->|"それ以外"| E["sizeぶんseekg(スキップ)"]
  E --> C
  D --> F["次に data チャンクを探す"]
  F --> G["data.size分vectorをresizeして読込"]
  G --> H["SoundDataを返す"]
```

## 再生 (SoundPlayWave)
再生が終わったボイス（`BuffersQueued == 0`）を `DestroyVoice` で破棄 → `CreateSourceVoice` → `XAUDIO2_BUFFER`(END_OF_STREAM) → `SubmitSourceBuffer` → `Start(0)` → `voices_` に登録。各 `hr` は `assert` で確認する。

## 終了 (Finalize)
`voices_` を全て破棄 → マスターボイスを破棄 → `xAudio2_.Reset()`。

> [!warning] 気づき
> - `Sound::Finalize()` を誰も呼んでいない（[[Framework]] の `Finalize` ではコメントのみ）
> - `MFStartup` に対応する `MFShutdown` がコード内に無い
> - **`SoundUnload` は再生中のボイスを止めない**。XAudio2 は `SoundData::pBuffer` を直接参照するため、`fanfare.wav` の再生中に [[GameScene]] を抜けると、解放済みメモリを読む恐れがある
> - チャンク探索(fmt / data)は、不正なファイルでファイル終端のチェックが弱い
> → [[気づき・改善候補]]