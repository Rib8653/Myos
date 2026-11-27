/* RibOS 1.0 - the little bit of floating point maths the apps need. */
#include "kernel.h"

double k_fabs(double x) { return x < 0 ? -x : x; }

#if defined(ARCH_X86)
double k_sqrt(double x) { double r; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }
double k_sin(double x)  { double r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
double k_cos(double x)  { double r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
#else
double k_sqrt(double x)
{
    double r;
    __asm__("fsqrt %d0, %d1" : "=w"(r) : "w"(x));
    return r;
}

/* sine by range reduction to [-pi/2, pi/2] and a Taylor polynomial */
double k_sin(double x)
{
    const double two_pi = 2 * K_PI;
    long k = (long)(x / two_pi);
    x -= k * two_pi;
    if (x > K_PI) x -= two_pi;
    if (x < -K_PI) x += two_pi;
    if (x > K_PI / 2) x = K_PI - x;
    if (x < -K_PI / 2) x = -K_PI - x;
    double x2 = x * x, term = x, sum = x;
    for (int i = 1; i <= 9; i++) {
        term *= -x2 / ((2 * i) * (2 * i + 1));
        sum += term;
    }
    return sum;
}

double k_cos(double x) { return k_sin(x + K_PI / 2); }
#endif
