#pragma once
// Adapted from Airwindows BeziComp (MIT). Processing bodies are unchanged.
#include <cstdint>
#include "GainReduction.h"
#include <cmath>
#include <algorithm>
class BeziCompEngine {
public:
    BeziCompEngine() { reset(44100.); }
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
	enum {
		bez_AL,
		bez_BL,
		bez_CL,
		bez_InL,
		bez_UnInL,
		bez_SampL,
		bez_cycle,
		bez_total
	}; //the new undersampling. bez signifies the bezier curve reconstruction
	double bezComp[bez_total];
	
	double lastSampleL;
	double intermediateL[16];
	bool wasPosClipL;
	bool wasNegClipL;
	double lastSampleR;
	double intermediateR[16];
	bool wasPosClipR;
	bool wasNegClipR; //Stereo ClipOnly2

	uint32_t fpdL;
	uint32_t fpdR;

};
