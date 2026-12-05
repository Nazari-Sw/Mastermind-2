#pragma once
#include <cmath>
#include <array>
#include <complex>

namespace mm
{
constexpr double kPi = 3.14159265358979323846;

struct BiquadCoeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static BiquadCoeffs identity() { return {}; }

    // Diseños RBJ (Audio EQ Cookbook)
    static BiquadCoeffs peak (double sr, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * clampF (f, sr) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        const double a0 = 1.0 + al / A;
        return norm (1.0 + al * A, -2.0 * c, 1.0 - al * A, a0, -2.0 * c, 1.0 - al / A);
    }
    static BiquadCoeffs lowShelf (double sr, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * clampF (f, sr) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        const double sa = 2.0 * std::sqrt (A) * al;
        return norm (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
                     (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    static BiquadCoeffs highShelf (double sr, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * clampF (f, sr) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        const double sa = 2.0 * std::sqrt (A) * al;
        return norm (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                     (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
    static BiquadCoeffs highPass (double sr, double f, double q)
    {
        const double w = 2.0 * kPi * clampF (f, sr) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return norm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }

    // Respuesta en magnitud (lineal) a la frecuencia f
    double magnitude (double f, double sr) const
    {
        const std::complex<double> z = std::polar (1.0, -2.0 * kPi * f / sr);
        const auto num = b0 + b1 * z + b2 * z * z;
        const auto den = 1.0 + a1 * z + a2 * z * z;
        return std::abs (num / den);
    }

private:
    static double clampF (double f, double sr) { return std::fmin (std::fmax (f, 5.0), sr * 0.49); }
    static BiquadCoeffs norm (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        BiquadCoeffs c;
        c.b0 = b0 / a0; c.b1 = b1 / a0; c.b2 = b2 / a0; c.a1 = a1 / a0; c.a2 = a2 / a0;
        return c;
    }
};

// Biquad en forma directa transpuesta II, doble precisión
struct Biquad
{
    BiquadCoeffs c;
    double z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }
    inline double process (double x)
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g, float floorDb = -120.0f) { return g > 0.0f ? std::fmax (20.0f * std::log10 (g), floorDb) : floorDb; }
} // namespace mm
