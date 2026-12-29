#pragma once

#include <string>

// Makes any text safe to put in a shell command, as one word.
inline std::string quote(const std::string& text) {
    std::string out = "'";
    for (const char c : text) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}
