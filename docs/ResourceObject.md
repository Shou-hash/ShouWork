---

tags: [class, template, com]

file: ResourceObject.h

---

# ResourceObject\<T\>

  

← [[00_Index]]

  

COMオブジェクト(`ID3D12Resource*` など)の生ポインタを包む**自作スマートポインタ**。`.cpp` は空(`#include`のみ)。

  

| 項目 | 挙動 |

|---|---|

| コンストラクタ `T*` | **AddRefしない**(所有権を受け取る) |

| デストラクタ | `Release()` |

| コピー | 禁止 (`= delete`) |

| ムーブ | 可。元は `nullptr` に |

| `Get()` | 生ポインタ |

| `GetAddressOf()` | **既存を Release して nullptr にしてから** `T**` を返す |

| `operator->` / `operator bool` | あり |

  

> [!note] 現状

> `main.cpp` / `GameScene` では **使われていない**(`ComPtr` と生ポインタを使用)。`ComPtr::GetAddressOf()` と違い、呼ぶと既存を解放する点に注意。