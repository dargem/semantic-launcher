#pragma once

#include <QString>
#include <string>
#include <string_view>

namespace text_utils
{
// Unicode-aware lowercase of a UTF-8 string, for case-insensitive matching
inline std::string to_lower(std::string_view text)
{ return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size())).toLower().toStdString(); }

// Length in bytes of text with leading and trailing ASCII whitespace ignored
inline size_t trimmed_length(std::string_view text)
{
    const size_t first = text.find_first_not_of(" \t\n\r");
    if (first == std::string_view::npos) return 0;
    return text.find_last_not_of(" \t\n\r") - first + 1;
}
} // namespace text_utils
