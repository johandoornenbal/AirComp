#pragma once
// Adapted from Airwindows StoneFireComp (MIT). Processing bodies are unchanged.
#include <cstdint>
#include "GainReduction.h"
#include <cmath>
#include <algorithm>
class StoneFireCompEngine {
public:
    StoneFireCompEngine() { reset(44100.); }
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
    float I=.5f;
    float J=.5f;
	enum {
		prevSampL1, prevSlewL1, accSlewL1,
		prevSampL2, prevSlewL2, accSlewL2,
		prevSampL3, prevSlewL3, accSlewL3,
		kalGainL, kalOutL,
		prevSampR1, prevSlewR1, accSlewR1,
		prevSampR2, prevSlewR2, accSlewR2,
		prevSampR3, prevSlewR3, accSlewR3,
		kalGainR, kalOutR,
		kal_total
	};
	double kal[kal_total];
	double fireCompL;
	double fireCompR;
	double stoneCompL;
	double stoneCompR;
	
	uint32_t fpdL;
	uint32_t fpdR;

};
