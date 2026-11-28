#include <cmath>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

std::optional<double> divide(double numerator, double denominator);
std::optional<double> modulo(double dividend, double divisor);

double parse_number(const std::string& text) {
    std::size_t consumed = 0;
    const double value = std::stod(text, &consumed);
    if (consumed != text.size() || !std::isfinite(value)) {
        throw std::invalid_argument("expected a finite number");
    }
    return value;
}

int main(int argc, char* argv[]) {
    if (argc != 4 || std::string_view(argv[2]).size() != 1) {
        std::cerr << "Usage: calculator NUMBER (+, -, *, /, %) NUMBER\n";
        return 2;
    }

    double lhs;
    double rhs;
    try {
        lhs = parse_number(argv[1]);
        rhs = parse_number(argv[3]);
    } catch (const std::logic_error&) {
        std::cerr << "Both operands must be finite numbers.\n";
        return 2;
    }

    std::optional<double> result;
    switch (argv[2][0]) {
        case '+':
            result = lhs + rhs;
            break;
        case '-':
            result = lhs - rhs;
            break;
        case '*':
            result = lhs * rhs;
            break;
        case '/':
            result = divide(lhs, rhs);
            break;
        case '%':
            result = modulo(lhs, rhs);
            break;
        default:
            std::cerr << "Unknown operator. Use +, -, *, /, or %.\n";
            return 2;
    }

    if (!result) {
        std::cerr << "Division or remainder by zero.\n";
        return 1;
    }
    std::cout << *result << '\n';
}
