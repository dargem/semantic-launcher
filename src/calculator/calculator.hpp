#pragma once

#include <optional>
#include <string>
#include <string_view>

// Arithmetic for the calculator result shown above app results.
//
// Supports + - * / % (remainder), ^ or ** (power, right associative), postfix ! (factorial), parentheses,
// decimal, scientific (1.5e3) and hex (0xff) numbers, the constants pi, tau and e, and the functions sqrt, cbrt,
// abs, exp, ln, log (base 10), log2, sin, cos, tan, asin, acos, atan (radians), floor, ceil and round.
// Names are case-insensitive.
namespace calculator
{
// The value of expression, or nothing if it doesn't parse or the result isn't a finite number
std::optional<double> evaluate(std::string_view expression);

// The formatted result if query looks like a calculation: it starts with '=', or it does some arithmetic (an
// operator, function or factorial). A lone number ("2048") or name ("e", "pi") is left to the app search.
std::optional<std::string> calculate(std::string_view query);

// Up to 15 significant digits, so 0.1 + 0.2 shows as 0.3
std::string format(double value);
} // namespace calculator
