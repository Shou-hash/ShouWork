---
tags: [class, audio, xaudio2]
file: Sound.h / Sound.cpp
---

# Sound

← [[00_Index]] | 関連: [[GameScene]] [[SceneManager]]

XAudio2でWAVを再生するシングルトン。

```mermaid
classDiagram
  class Sound {
    <<singleton>>
    +GetInstance()$
    +Initialize()
    +Finalize()
    +SoundLoadWave(filename) SoundData
    +SoundUnload(SoundData*)
    +SoundPlayWave(SoundData)
    -xAudio2_ : ComPtr~IXAudio2~
    -masteringVoice_ : IXAudio2MasteringVoice*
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
`xAudio2_` が作成済みなら即 return。`GameScene` はシーンに入るたびに作り直されて `Initialize()` を呼ぶため、XAudio2とマスターボイスを作り直さないようにした。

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
`CreateSourceVoice` → `XAUDIO2_BUFFER`(END_OF_STREAM) → `SubmitSourceBuffer` → `Start(0)`。

> [!warning] 気づき
> - 再生のたびに SourceVoice を新規作成し **DestroyVoice していない**(ボタン連打でリーク)
> - `SubmitSourceBuffer`/`Start` の `hr` を未チェック
> - `Sound::Finalize()` を誰も呼んでいない(`GameScene::Finalize` は `SoundUnload` だけ)
> - チャンク探索(fmt / data)は、不正なファイルでファイル終端のチェックが弱い
> → [[気づき・改善候補]]
