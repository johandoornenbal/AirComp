#pragma once
#include <algorithm>
#include <array>
#include <cmath>

struct GainReductionReading {
    std::array<double,2> gain{1.,1.};
    bool expansion=false;
};
// Audio-thread-only observer. It never writes to native DSP state or samples.
// Gains are attenuation coefficients, before makeup, clipping and native wet/dry mix.
class GainReductionTap {
public:
    void beginBlock() { value={}; }
    void setExpansion() { value.expansion=true; }
    void observe(double first,double second) {
        value.gain[0]=value.expansion?std::max(value.gain[0],safe(first)):std::min(value.gain[0],safe(first));
        value.gain[1]=value.expansion?std::max(value.gain[1],safe(second)):std::min(value.gain[1],safe(second));
    }
    GainReductionReading reading() const { return value; }
    static float decibels(double gain,bool expansion=false) {
        const auto g=expansion?std::clamp(safe(gain),1.,1000.):std::clamp(safe(gain),.001,1.);
        return static_cast<float>((expansion?20.:-20.)*std::log10(g));
    }
private:
    static double safe(double gain) { return std::isfinite(gain)?std::clamp(gain,0.,1.e6):1.; }
    GainReductionReading value;
};
