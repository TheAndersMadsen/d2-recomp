#ifndef D2R_PORTABILITY_MATH_H
#define D2R_PORTABILITY_MATH_H
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
double sqrt(double);
float sqrtf(float);
double floor(double);
double ceil(double);
double trunc(double);
double round(double);
double nearbyint(double);
double fabs(double);
float fabsf(float);
double ldexp(double, int);
double copysign(double, double);
double fmod(double, double);
#endif
