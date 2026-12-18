#pragma once
// lexer.hpp — pembaca sumber C++ yang cukup cerdas untuk tcpp.
//
// Tugas utamanya BUKAN menjadi compiler, tetapi memisahkan:
//   · komentar   (agar kata seperti `new` di komentar tidak dituduh)
//   · string/char (agar "strcpy" di dalam teks tidak dituduh)
//   · identifier/keyword utuh (agar "newCount" != "new")
//   · keyword gabungan seperti `reinterpret_cast` (satu token utuh)
#include <cstddef>
#include <string>
#include <vector>

namespace tcpp {

enum class TokKind { Ident, Number, Punct, LineComment, BlockComment, Str, Chr };

struct Token {
    TokKind kind = TokKind::Punct;
    std::string text;      // Ident: nama utuh · Punct: 1-2 karakter · Str/Chr: isi mentah
    std::size_t line = 0;
    std::size_t col = 0;
};

std::vector<Token> lex(const std::string& src);

}  // namespace tcpp