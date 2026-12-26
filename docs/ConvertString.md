---
tags: [class, util]
file: Engine/base/ConvertString.h / Engine/base/ConvertString.cpp
---
# ConvertString

← [[00_Index]] | 関連: [[DirectXCommon関数群]] [[TextureManager]]

UTF-8 の `std::string` ⇔ `std::wstring` 変換(オーバーロード2つ)。

| シグネチャ | 内部 |
|---|---|
| `wstring ConvertString(const string&)` | `MultiByteToWideChar(CP_UTF8)` |
| `string ConvertString(const wstring&)` | `WideCharToMultiByte(CP_UTF8)` |

空文字・サイズ0なら空文字を返す。使用例: [[DirectXCommon関数群]] の `Log(ConvertString(std::format(L"...")))` や `LoadTexture`。

> [!note] 宣言が二重
> `ConvertString.h` と `DirectXCommon.h` の両方に同じプロトタイプがある(害は無いが整理候補)。