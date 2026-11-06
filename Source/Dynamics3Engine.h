#pragma once
// Adapted from Airwindows Dynamics3 (MIT). Processing bodies are unchanged.
#include <cstdint>
#include "GainReduction.h"
#include <cmath>
#include <algorithm>
class Dynamics3Engine {
public:
    Dynamics3Engine() { reset(44100.); }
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
	enum {
		bez_A,
		bez_B,
		bez_C,
		bez_Ctrl,
		bez_cycle,
		bez_min,
		bez_comp,
		bez_total
	}; //the new undersampling. bez signifies the bezier curve reconstruction
	double bezComp[bez_total];
	//Dynamics3
	
	uint32_t fpdL;
	uint32_t fpdR;

};
