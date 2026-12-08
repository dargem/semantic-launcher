#include "src/calculator/calculator.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <utility>

namespace
{
using UnaryFunction = double (*)(double);

struct Function
{
    std::string_view m_name;
    UnaryFunction m_apply;
};

// Lambdas rather than &std::sqrt etc.: taking the address of a standard library function isn't allowed
const std::array<Function, 16> FUNCTIONS = {{
    {"sqrt", [](double x) { return std::sqrt(x); }},
    {"cbrt", [](double x) { return std::cbrt(x); }},
    {"abs", [](double x) { return std::abs(x); }},
    {"exp", [](double x) { return std::exp(x); }},
    {"ln", [](double x) { return std::log(x); }},
    {"log", [](double x) { return std::log10(x); }},
    {"log2", [](double x) { return std::log2(x); }},
    {"sin", [](double x) { return std::sin(x); }},
    {"cos", [](double x) { return std::cos(x); }},
    {"tan", [](double x) { return std::tan(x); }},
    {"asin", [](double x) { return std::asin(x); }},
    {"acos", [](double x) { return std::acos(x); }},
    {"atan", [](double x) { return std::atan(x); }},
    {"floor", [](double x) { return std::floor(x); }},
    {"ceil", [](double x) { return std::ceil(x); }},
    {"round", [](double x) { return std::round(x); }},
}};

const std::array<std::pair<std::string_view, double>, 3> CONSTANTS = {{
    {"pi", std::numbers::pi},
    {"tau", 2 * std::numbers::pi},
    {"e", std::numbers::e},
}};

bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
char to_lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// Recursive descent, loosest binding first:
//   expr    = term (('+' | '-') term)*
//   term    = unary (('*' | '/' | '%') unary)*
//   unary   = ('+' | '-') unary | power          so -2^2 is -(2^2)
//   power   = postfix (('^' | '**') unary)?      right associative: 2^3^2 is 2^(3^2)
//   postfix = primary '!'*
//   primary = number | '(' expr ')' | constant | function '(' expr ')'
// Errors (a syntax error, or a function given a value outside its domain) come out as NaN, which spreads to the
// result and is rejected at the end.
class Parser
{
public:
    explicit Parser(std::string_view text) : m_text(text) {}

    std::optional<double> parse()
    {
        const double value = expr();
        skip_spaces();
        if (m_failed || m_pos != m_text.size() || !std::isfinite(value)) { return std::nullopt; }
        return value;
    }

    // Whether the expression did arithmetic, rather than just being a number or constant
    bool did_arithmetic() const { return m_operations > 0; }

private:
    std::string_view m_text;
    size_t m_pos{0};
    bool m_failed{false};
    int m_operations{0};

    double fail()
    {
        m_failed = true;
        return std::nan("");
    }

    void skip_spaces()
    {
        while (m_pos < m_text.size() && (m_text[m_pos] == ' ' || m_text[m_pos] == '\t')) { ++m_pos; }
    }

    char peek()
    {
        skip_spaces();
        return m_pos < m_text.size() ? m_text[m_pos] : '\0';
    }

    bool accept(std::string_view token)
    {
        skip_spaces();
        if (!m_text.substr(m_pos).starts_with(token)) { return false; }
        m_pos += token.size();
        return true;
    }

    double expr()
    {
        double value = term();
        while (!m_failed)
        {
            if (accept("+")) { value += term(); }
            else if (accept("-")) { value -= term(); }
            else
            {
                break;
            }
            ++m_operations;
        }
        return value;
    }

    double term()
    {
        double value = unary();
        while (!m_failed)
        {
            // "**" is power, handled further down
            if (peek() == '*' && !m_text.substr(m_pos).starts_with("**"))
            {
                ++m_pos;
                value *= unary();
            }
            else if (accept("/")) { value /= unary(); }
            else if (accept("%")) { value = std::fmod(value, unary()); }
            else
            {
                break;
            }
            ++m_operations;
        }
        return value;
    }

    double unary()
    {
        if (accept("-")) { return -unary(); }
        if (accept("+")) { return unary(); }
        return power();
    }

    double power()
    {
        const double base = postfix();
        if (!m_failed && (accept("^") || accept("**")))
        {
            ++m_operations;
            return std::pow(base, unary());
        }
        return base;
    }

    double postfix()
    {
        double value = primary();
        while (!m_failed && accept("!"))
        {
            ++m_operations;
            // Whole numbers only; 170! is the largest that fits in a double
            if (value < 0 || value > 170 || value != std::floor(value)) { return fail(); }
            value = std::tgamma(value + 1);
        }
        return value;
    }

    double primary()
    {
        const char c = peek();
        if (c == '(')
        {
            ++m_pos;
            const double value = expr();
            return accept(")") ? value : fail();
        }
        if (is_digit(c) || c == '.') { return number(); }
        if (is_letter(c)) { return name(); }
        return fail();
    }

    double number()
    {
        const char* begin = m_text.data() + m_pos;
        const char* end = m_text.data() + m_text.size();
        double value = 0.0;

        if (end - begin > 2 && begin[0] == '0' && (begin[1] == 'x' || begin[1] == 'X'))
        {
            unsigned long long hex = 0;
            const auto [ptr, ec] = std::from_chars(begin + 2, end, hex, 16);
            if (ec != std::errc{} || ptr == begin + 2) { return fail(); }
            m_pos = static_cast<size_t>(ptr - m_text.data());
            return static_cast<double>(hex);
        }

        // Also reads an exponent ("1.5e3"); "2e" stops before the 'e', which then fails as an unexpected name
        const auto [ptr, ec] = std::from_chars(begin, end, value);
        if (ec != std::errc{}) { return fail(); }
        m_pos = static_cast<size_t>(ptr - m_text.data());
        // A name straight after a number ("2pi", "3x") isn't supported
        if (m_pos < m_text.size() && is_letter(m_text[m_pos])) { return fail(); }
        return value;
    }

    double name()
    {
        std::string word;
        while (m_pos < m_text.size() && (is_letter(m_text[m_pos]) || is_digit(m_text[m_pos])))
        {
            word += to_lower(m_text[m_pos++]);
        }

        if (const auto* fn = std::ranges::find(FUNCTIONS, word, &Function::m_name); fn != FUNCTIONS.end())
        {
            if (!accept("(")) { return fail(); }
            const double argument = expr();
            if (!accept(")")) { return fail(); }
            ++m_operations;
            return fn->m_apply(argument);
        }
        if (const auto* constant = std::ranges::find(CONSTANTS, word, &std::pair<std::string_view, double>::first);
            constant != CONSTANTS.end())
        {
            return constant->second;
        }
        return fail();
    }
};
} // namespace

namespace calculator
{
std::optional<double> evaluate(std::string_view expression) { return Parser(expression).parse(); }

std::optional<std::string> calculate(std::string_view query)
{
    const bool forced = query.starts_with('=');
    if (forced) { query.remove_prefix(1); }
    Parser parser(query);
    const auto value = parser.parse();
    if (!value || (!forced && !parser.did_arithmetic())) { return std::nullopt; }
    return format(*value);
}

std::string format(double value)
{
    if (value == 0.0) { value = 0.0; } // No "-0"
    std::array<char, 32> buffer{};
    const int length = std::snprintf(buffer.data(), buffer.size(), "%.15g", value);
    return std::string(buffer.data(), static_cast<size_t>(std::max(length, 0)));
}
} // namespace calculator
