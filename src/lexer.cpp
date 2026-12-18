// lexer.cpp — implementasi pembaca sumber.
#include "tcpp/lexer.hpp"

#include <cctype>
#include <string>
#include <vector>

namespace tcpp {
namespace {

bool is_ident_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool is_ident_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

// keyword berawalan "_cast" yang harus jadi satu token utuh.
const char* kCastHeads[] = {"reinterpret", "dynamic", "static", "const"};

}  // namespace

std::vector<Token> lex(const std::string& src) {
    std::vector<Token> out;
    const std::size_t n = src.size();
    std::size_t i = 0;
    std::size_t line = 1, col = 1;

    auto adv = [&](std::size_t steps) {
        while (steps-- > 0 && i < n) {
            if (src[i] == '\n') { ++line; col = 1; } else { ++col; }
            ++i;
        }
    };

    while (i < n) {
        const char c = src[i];
        const std::size_t start_line = line, start_col = col;

        // spasi
        if (std::isspace(static_cast<unsigned char>(c))) { adv(1); continue; }

        // komentar baris //
        if (c == '/' && i + 1 < n && src[i + 1] == '/') {
            std::string text;
            while (i < n && src[i] != '\n') { text += src[i]; adv(1); }
            out.push_back({TokKind::LineComment, text, start_line, start_col});
            continue;
        }

        // komentar blok /* ... */
        if (c == '/' && i + 1 < n && src[i + 1] == '*') {
            std::string text;
            text += src[i]; adv(1);
            text += src[i]; adv(1);
            while (i < n) {
                if (src[i] == '*' && i + 1 < n && src[i + 1] == '/') {
                    text += src[i]; adv(1);
                    text += src[i]; adv(1);
                    break;
                }
                text += src[i]; adv(1);
            }
            out.push_back({TokKind::BlockComment, text, start_line, start_col});
            continue;
        }

        // identifier / keyword, termasuk deteksi raw string R"..." dan *_cast
        if (is_ident_start(c)) {
            std::string word;
            while (i < n && is_ident_char(src[i])) { word += src[i]; adv(1); }

            const bool raw_prefix = (word == "R" || word == "LR" || word == "uR" ||
                                     word == "UR" || word == "u8R");
            if (raw_prefix && i < n && src[i] == '"') {
                std::string text = word;
                text += src[i]; adv(1);
                std::string delim;
                while (i < n && src[i] != '(' && src[i] != '"') {
                    delim += src[i];
                    text += src[i];
                    adv(1);
                }
                if (i < n && src[i] == '(') {
                    text += src[i]; adv(1);
                    const std::string closer = ")" + delim + "\"";
                    while (i < n) {
                        if (src.compare(i, closer.size(), closer) == 0) {
                            for (std::size_t k = 0; k < closer.size(); ++k) { text += src[i]; adv(1); }
                            break;
                        }
                        text += src[i]; adv(1);
                    }
                }
                out.push_back({TokKind::Str, text, start_line, start_col});
                continue;
            }

            for (const char* head : kCastHeads) {
                const std::string h(head);
                if (word == h && src.compare(i, 5, "_cast") == 0) {
                    word += "_cast";
                    adv(5);
                    break;
                }
            }
            out.push_back({TokKind::Ident, word, start_line, start_col});
            continue;
        }

        // string biasa
        if (c == '"') {
            std::string text;
            text += src[i]; adv(1);
            while (i < n) {
                if (src[i] == '\\' && i + 1 < n) {
                    text += src[i]; adv(1);
                    text += src[i]; adv(1);
                    continue;
                }
                if (src[i] == '"') { text += src[i]; adv(1); break; }
                if (src[i] == '\n') break;  // string tak ditutup: berhenti di akhir baris
                text += src[i]; adv(1);
            }
            out.push_back({TokKind::Str, text, start_line, start_col});
            continue;
        }

        // char literal
        if (c == '\'') {
            std::string text;
            text += src[i]; adv(1);
            while (i < n) {
                if (src[i] == '\\' && i + 1 < n) {
                    text += src[i]; adv(1);
                    text += src[i]; adv(1);
                    continue;
                }
                if (src[i] == '\'') { text += src[i]; adv(1); break; }
                if (src[i] == '\n') break;
                text += src[i]; adv(1);
            }
            out.push_back({TokKind::Chr, text, start_line, start_col});
            continue;
        }

        // angka
        if (std::isdigit(static_cast<unsigned char>(c)) ||
            (c == '.' && i + 1 < n && std::isdigit(static_cast<unsigned char>(src[i + 1])))) {
            std::string text;
            while (i < n && (std::isalnum(static_cast<unsigned char>(src[i])) ||
                             src[i] == '.' || src[i] == '_')) {
                text += src[i];
                adv(1);
            }
            if (i < n && (src[i] == '+' || src[i] == '-') && !text.empty() &&
                (text.back() == 'e' || text.back() == 'E' ||
                 text.back() == 'p' || text.back() == 'P')) {
                text += src[i]; adv(1);
                while (i < n && std::isalnum(static_cast<unsigned char>(src[i]))) {
                    text += src[i];
                    adv(1);
                }
            }
            out.push_back({TokKind::Number, text, start_line, start_col});
            continue;
        }

        // punctuasi: gabung "::" (dan "->") agar mudah dikenali
        if ((c == ':' && i + 1 < n && src[i + 1] == ':') ||
            (c == '-' && i + 1 < n && src[i + 1] == '>')) {
            std::string text;
            text += src[i]; adv(1);
            text += src[i]; adv(1);
            out.push_back({TokKind::Punct, text, start_line, start_col});
            continue;
        }

        std::string text(1, c);
        adv(1);
        out.push_back({TokKind::Punct, text, start_line, start_col});
    }
    return out;
}

}  // namespace tcpp