#include "ADClip9Engine.h"
#include <cmath>

using VstInt32 = int;
using std::fabs;
using std::floor;
using std::pow;
using std::sin;
using std::sqrt;

// Compile the upstream processing source verbatim against the standalone state.
#define __ADClip9_H
#define ADClip9 ADClip9Engine
#include "../third_party/airwindows/ADClip9/ADClip9Proc.cpp"
#undef ADClip9
#undef __ADClip9_H
