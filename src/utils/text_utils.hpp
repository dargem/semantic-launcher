#pragma once

#include <QString>
#include <string>
#include <string_view>

namespace text_utils
{
// Unicode-aware lowercase of a UTF-8 string, for case-insensitive matching
inline std::string to_lower(std::string_view text)
{ return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size())).toLower().toStdString(); }
} // namespace text_utils
