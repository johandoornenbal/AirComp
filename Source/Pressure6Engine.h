#pragma once
// Adapted from Airwindows Pressure6 (MIT). Processing bodies are unchanged.
#include <cstdint>
#include "GainReduction.h"
#include <cmath>
#include <algorithm>
class Pressure6Engine {
public:
    Pressure6Engine() { reset(44100.); }
    void reset(double sampleRate);
    void setParameter(int index,float value);
    void processReplacing(float** inputs,float** outputs,int sampleFrames);
    void processDoubleReplacing(double** inputs,double** outputs,int sampleFrames);
    GainReductionReading gainReduction() const { return grMeter.reading(); }
    double getSampleRate() const { return rate; }
private:
    GainReductionTap grMeter;
    double rate=44100.;
    float A=.5f;
    float B=.5f;
	double muComp;
	double muSpd;

	uint32_t fpdL;
	uint32_t fpdR;

};
