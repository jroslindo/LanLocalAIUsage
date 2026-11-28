#include <cmath>
#include <optional>

std::optional<double> modulo(double dividend, double divisor) {
    if (divisor == 0.0) {
        return std::nullopt;
    }
    return std::fmod(dividend, divisor);
}
