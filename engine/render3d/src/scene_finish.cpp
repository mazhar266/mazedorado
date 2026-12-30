// The colours of the finished picture: numbers of the Environment as the shader needs them.
#include <algorithm>
#include <array>
#include <cmath>

#include "maze/render3d/components.hpp"
#include "scene_finish.hpp"

namespace maze::scene {
namespace {

using Row = std::array<double, 3>;
using Matrix = std::array<Row, 3>;

Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix m{};
    for (std::size_t i = 0; i < 3; ++i)
        for (std::size_t j = 0; j < 3; ++j)
            m[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
    return m;
}
Row operator*(const Matrix& a, const Row& v) {
    Row r{};
    for (std::size_t i = 0; i < 3; ++i)
        r[i] = a[i][0] * v[0] + a[i][1] * v[1] + a[i][2] * v[2];
    return r;
}
Matrix inverted(const Matrix& m) {
    const auto minor = [&](std::size_t i, std::size_t j) {
        const std::size_t a = (i + 1) % 3, b = (i + 2) % 3, c = (j + 1) % 3, d = (j + 2) % 3;
        return m[a][c] * m[b][d] - m[a][d] * m[b][c];
    };
    const double det = m[0][0] * minor(0, 0) + m[0][1] * minor(0, 1) + m[0][2] * minor(0, 2);
    Matrix result{};
    for (std::size_t i = 0; i < 3; ++i)
        for (std::size_t j = 0; j < 3; ++j)
            result[j][i] = minor(i, j) / det;
    return result;
}

// Linear sRGB to CIE XYZ, and XYZ to the cones of the eye (CAT02): there, light of another colour is a factor.
constexpr Matrix kToXyz{{{0.4124564, 0.3575761, 0.1804375}, {0.2126729, 0.7151522, 0.0721750},
                         {0.0193339, 0.1191920, 0.9503041}}};
constexpr Matrix kToCones{{{0.7328, 0.4296, -0.1624}, {-0.7036, 1.6975, 0.0061}, {0.0030, 0.0136, 0.9834}}};

Row light(double x, double y) { return {x / y, 1.0, (1.0 - x - y) / y}; }
// Daylight has these colours (CIE): bluer with a small x, redder with a large one.
double daylight_y(double x) { return -3.0 * x * x + 2.870 * x - 0.275; }

}  // namespace

FinishConstants finish_of(const Environment& e) {
    FinishConstants f;
    f.lift = e.lift;
    f.contrast = e.contrast;
    const auto inverse_of = [](float v) { return 1.0f / std::max(v, 0.01f); };
    f.gamma = {inverse_of(e.gamma.x), inverse_of(e.gamma.y), inverse_of(e.gamma.z)};
    f.saturation = e.saturation;
    f.gain = e.gain;
    f.vignette = e.vignette;
    f.grain = e.grain;
    f.automatic_exposure = 0;
    f.white[0] = {1, 0, 0, 0};
    f.white[1] = {0, 1, 0, 0};
    f.white[2] = {0, 0, 1, 0};
    if (e.temperature != 0.0f || e.tint != 0.0f) {
        constexpr double kWhite = 0.31271;
        const Row usual = kToCones * light(kWhite, daylight_y(kWhite));
        const double x = kWhite + e.temperature * 0.05;
        const Row wanted = kToCones * light(x, daylight_y(x) - e.tint * 0.03);
        Matrix scale{};
        for (std::size_t i = 0; i < 3; ++i)
            scale[i][i] = wanted[i] / usual[i];
        const Matrix m = inverted(kToXyz) * inverted(kToCones) * scale * kToCones * kToXyz;
        for (std::size_t i = 0; i < 3; ++i)
            f.white[i] = {static_cast<float>(m[i][0]), static_cast<float>(m[i][1]), static_cast<float>(m[i][2]), 0};
    }
    const Vec3 none{}, one{1, 1, 1};
    const bool changed = e.temperature != 0.0f || e.tint != 0.0f || e.contrast != 1.0f || e.saturation != 1.0f ||
                         !(e.lift == none) || !(e.gamma == one) || !(e.gain == one) || e.vignette > 0.0f ||
                         e.grain > 0.0f;
    f.active = changed ? 1 : 0;
    return f;
}

}  // namespace maze::scene
