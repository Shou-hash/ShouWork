#pragma once
#include <string>
#include <vector>

class Model;

// 自動で付けられた重みの混ざりを直す。
// 腕の毛束が脚の骨にも引っ張られて糸のように伸びる、といった見た目の崩れを読み込み時に取り除く
namespace SkinWeightCleaner {
	// groupA と groupB（関節名の先頭部分）の両方に引っ張られている部品を探し、
	// 付いている体の側の重みへ揃える。直した頂点の数を返す。
	// 頂点を GPU へ転送するコマンドが実行される前（読み込んだフレームの中）に呼ぶこと
	size_t Separate(Model& model, const std::vector<std::string>& groupA, const std::vector<std::string>& groupB);
}
