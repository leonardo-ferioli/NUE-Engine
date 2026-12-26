// Mathematics: the host's. The last bit of a transcendental function may differ from the console's.
#include "crt/crt.hpp"

#include <cmath>
#include <iterator>

namespace nue::legacy::xone::crt {
namespace {
#define ONE(name) double name##_d(double x) { return std::name(x); } float name##_f(float x) { return std::name(x); }
ONE(sin) ONE(cos) ONE(tan) ONE(asin) ONE(acos) ONE(atan) ONE(sinh) ONE(cosh) ONE(tanh) ONE(exp) ONE(log) ONE(log10) ONE(sqrt) ONE(floor) ONE(ceil)
#undef ONE
#define TWO(name) double name##_d(double x, double y) { return std::name(x, y); } float name##_f(float x, float y) { return std::name(x, y); }
TWO(atan2) TWO(fmod) TWO(pow)
#undef TWO
double ldexp_(double x, int n) { return std::ldexp(x, n); }
double modf_(double x, double* whole) { return std::modf(x, whole); }
double frexp_(double x, int* n) { return std::frexp(x, n); }
int finite_(double x) { return std::isfinite(x); }
int finitef_(float x) { return std::isfinite(x); }
int isnan_(double x) { return std::isnan(x); }
int isnanf_(float x) { return std::isnan(x); }
int abs_(int x) { return x < 0 ? int(0u - unsigned(x)) : x; }
struct Ldiv { int32_t quotient, remainder; };
Ldiv ldiv_(int32_t a, int32_t b) { return {a / b, a % b}; }

#define PAIR(name) NUE_CRT_AS(#name, name##_d, Done, "the host's: the last bit may differ"), NUE_CRT_AS(#name "f", name##_f, Done, "the host's: the last bit may differ")
const Export kExports[] = {
    PAIR(sin), PAIR(cos), PAIR(tan), PAIR(asin), PAIR(acos), PAIR(atan), PAIR(sinh), PAIR(cosh), PAIR(tanh), PAIR(exp), PAIR(log), PAIR(log10), PAIR(atan2), PAIR(pow),
    NUE_CRT_AS("sqrt", sqrt_d, Done, ""), NUE_CRT_AS("sqrtf", sqrt_f, Done, ""), NUE_CRT_AS("fmod", fmod_d, Done, ""), NUE_CRT_AS("fmodf", fmod_f, Done, ""),
    NUE_CRT_AS("floor", floor_d, Done, ""), NUE_CRT_AS("floorf", floor_f, Done, ""), NUE_CRT_AS("ceil", ceil_d, Done, ""), NUE_CRT_AS("ceilf", ceil_f, Done, ""),
    NUE_CRT_AS("ldexp", ldexp_, Done, ""), NUE_CRT_AS("modf", modf_, Done, ""), NUE_CRT_AS("frexp", frexp_, Done, ""), NUE_CRT_AS("_finite", finite_, Done, ""), NUE_CRT_AS("_finitef", finitef_, Done, ""),
    NUE_CRT_AS("_isnan", isnan_, Done, ""), NUE_CRT_AS("_isnanf", isnanf_, Done, ""), NUE_CRT_AS("abs", abs_, Done, ""), NUE_CRT_AS("ldiv", ldiv_, Done, ""), NUE_CRT_AS("div", ldiv_, Done, ""),
};
}  // namespace
void add_math() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
