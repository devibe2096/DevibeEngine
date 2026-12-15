#pragma once
// Small helpers for UTF-8 text (the game text is Japanese: one letter is several bytes).

#include <string>
#include <string_view>

namespace devibe::companion {

std::u32string toCodepoints(std::string_view utf8);
std::string toUtf8(std::u32string_view codepoints);
std::string trim(std::string_view s);
// Replaces every `from` in `s` by `to`.
std::string replaceAll(std::string s, std::string_view from, std::string_view to);
// The first `count` letters of `s`.
std::string leftLetters(std::string_view s, std::size_t count);
std::size_t letterCount(std::string_view s);

}  // namespace devibe::companion
