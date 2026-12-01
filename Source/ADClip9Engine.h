#pragma once
#include <cstdint>

class ADClip9Engine {
public:
    static constexpr int latency = 1;
    void reset(double sampleRate) { *this = ADClip9Engine{}; rate = sampleRate; }
    enum class Mode { boosted, matched, difference };
    void setControls(float boost, float noise, float ceiling, float match = 0, Mode mode = Mode::boosted) {
        A = boost; B = match; C = noise; D = ceiling;
        E = static_cast<float>(mode) * .5f;
    }
    void processReplacing(float** inputs, float** outputs, int sampleFrames);
    void processDoubleReplacing(double** inputs, double** outputs, int sampleFrames);

private:
    double getSampleRate() const { return rate; }
    double rate = 44100.;
    float A = 0, B = 0, C = .7f, D = .75f, E = 0;
    double lastSampleL{}, lastDryL{}, intermediateL[18]{}, slewL[34]{};
    bool wasPosClipL{}, wasNegClipL{};
    double lastSampleR{}, lastDryR{}, intermediateR[18]{}, slewR[34]{};
    bool wasPosClipR{}, wasNegClipR{};
    uint32_t fpdL = 0x12345678u, fpdR = 0x87654321u;
};
