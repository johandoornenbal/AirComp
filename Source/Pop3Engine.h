#pragma once
// Adapted from Airwindows Pop3 (MIT). Processing bodies are unchanged.
#include <cstdint>
#include "GainReduction.h"
#include <cmath>
#include <algorithm>
class Pop3Engine {
public:
    Pop3Engine() { reset(44100.); }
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
    float C=.5f;
    float D=.5f;
    float E=.5f;
    float F=.5f;
    float G=.5f;
    float H=.5f;
	double popCompL;
	double popCompR;
	double popGate;
	
	uint32_t fpdL;
	uint32_t fpdR;

};
