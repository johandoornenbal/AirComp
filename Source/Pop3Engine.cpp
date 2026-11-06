#include "Pop3Engine.h"
void Pop3Engine::reset(double sampleRate) {
    rate=sampleRate;
    // GR observer begin
    grMeter.beginBlock();
    // GR observer end
	A = 1.0;
	B = 0.5;
	C = 0.5;
	D = 0.5;
	E = 0.0;
	F = 0.5;
	G = 0.5;
	H = 0.5;

	popCompL = 1.0;
	popCompR = 1.0;
	popGate = 1.0;
	
	fpdL = 0x12345678u;
	fpdR = 0x87654321u;

}
void Pop3Engine::setParameter(int index,float value) {
    value=std::clamp(value,0.f,1.f);
    switch(index) {
        case 0: A=value; break;
        case 1: B=value; break;
        case 2: C=value; break;
        case 3: D=value; break;
        case 4: E=value; break;
        case 5: F=value; break;
        case 6: G=value; break;
        case 7: H=value; break;
        default: break;
    }
}
void Pop3Engine::processReplacing(float **inputs, float **outputs, int sampleFrames) 
{
	// GR observer begin
	grMeter.beginBlock();
	// GR observer end
    float* in1  =  inputs[0];
    float* in2  =  inputs[1];
    float* out1 = outputs[0];
    float* out2 = outputs[1];

	double overallscale = 1.0;
	overallscale /= 44100.0;
	overallscale *= getSampleRate();
	
	double compThresh = pow(A,4);
	double compRatio = 1.0-pow(1.0-B,2);
	double compAttack = 1.0/(((pow(C,3)*5000.0)+500.0)*overallscale);
	double compRelease = 1.0/(((pow(D,5)*50000.0)+500.0)*overallscale);
	
	double gateThresh = pow(E,4);
	double gateRatio = 1.0-pow(1.0-F,2);
	double gateSustain = M_PI_2 * pow(G+1.0,4.0);
	double gateRelease = 1.0/(((pow(H,5)*500000.0)+500.0)*overallscale);
	
    while (--sampleFrames >= 0)
    {
		double inputSampleL = *in1;
		double inputSampleR = *in2;
		if (fabs(inputSampleL)<1.18e-23) inputSampleL = fpdL * 1.18e-17;
		if (fabs(inputSampleR)<1.18e-23) inputSampleR = fpdR * 1.18e-17;
		
		if (fabs(inputSampleL) > compThresh) { //compression L
			popCompL -= (popCompL * compAttack);
			popCompL += ((compThresh / fabs(inputSampleL))*compAttack);
		} else popCompL = (popCompL*(1.0-compRelease))+compRelease;
		if (fabs(inputSampleR) > compThresh) { //compression R
			popCompR -= (popCompR * compAttack);
			popCompR += ((compThresh / fabs(inputSampleR))*compAttack);
		} else popCompR = (popCompR*(1.0-compRelease))+compRelease;
		if (popCompL > popCompR) popCompL -= (popCompL * compAttack);
		if (popCompR > popCompL) popCompR -= (popCompR * compAttack);
		if (fabs(inputSampleL) > gateThresh) popGate = gateSustain;
		else if (fabs(inputSampleR) > gateThresh) popGate = gateSustain;
		else popGate *= (1.0-gateRelease);
		if (popGate < 0.0) popGate = 0.0;
		popCompL = fmax(fmin(popCompL,1.0),0.0);
		popCompR = fmax(fmin(popCompR,1.0),0.0);
		// GR observer begin
		const double grGate=popGate<M_PI_2?((1.0-gateRatio)+(sin(popGate)*gateRatio)):1.;
		grMeter.observe(((1.0-compRatio)+(popCompL*compRatio))*grGate,((1.0-compRatio)+(popCompR*compRatio))*grGate);
		// GR observer end
		inputSampleL *= ((1.0-compRatio)+(popCompL*compRatio));
		inputSampleR *= ((1.0-compRatio)+(popCompR*compRatio));
		if (popGate < M_PI_2) {
			inputSampleL *= ((1.0-gateRatio)+(sin(popGate)*gateRatio));
			inputSampleR *= ((1.0-gateRatio)+(sin(popGate)*gateRatio));
		}
		
		//begin 32 bit stereo floating point dither
		int expon; frexpf((float)inputSampleL, &expon);
		fpdL ^= fpdL << 13; fpdL ^= fpdL >> 17; fpdL ^= fpdL << 5;
		inputSampleL += ((double(fpdL)-uint32_t(0x7fffffff)) * 5.5e-36l * pow(2,expon+62));
		frexpf((float)inputSampleR, &expon);
		fpdR ^= fpdR << 13; fpdR ^= fpdR >> 17; fpdR ^= fpdR << 5;
		inputSampleR += ((double(fpdR)-uint32_t(0x7fffffff)) * 5.5e-36l * pow(2,expon+62));
		//end 32 bit stereo floating point dither
		
		*out1 = inputSampleL;
		*out2 = inputSampleR;

		in1++;
		in2++;
		out1++;
		out2++;
    }
}

void Pop3Engine::processDoubleReplacing(double **inputs, double **outputs, int sampleFrames) 
{
	// GR observer begin
	grMeter.beginBlock();
	// GR observer end
    double* in1  =  inputs[0];
    double* in2  =  inputs[1];
    double* out1 = outputs[0];
    double* out2 = outputs[1];
	
	double overallscale = 1.0;
	overallscale /= 44100.0;
	overallscale *= getSampleRate();
	
	double compThresh = pow(A,4);
	double compRatio = 1.0-pow(1.0-B,2);
	double compAttack = 1.0/(((pow(C,3)*5000.0)+500.0)*overallscale);
	double compRelease = 1.0/(((pow(D,5)*50000.0)+500.0)*overallscale);
	
	double gateThresh = pow(E,4);
	double gateRatio = 1.0-pow(1.0-F,2);
	double gateSustain = M_PI_2 * pow(G+1.0,4.0);
	double gateRelease = 1.0/(((pow(H,5)*500000.0)+500.0)*overallscale);
	
    while (--sampleFrames >= 0)
    {
		double inputSampleL = *in1;
		double inputSampleR = *in2;
		if (fabs(inputSampleL)<1.18e-23) inputSampleL = fpdL * 1.18e-17;
		if (fabs(inputSampleR)<1.18e-23) inputSampleR = fpdR * 1.18e-17;
		
		if (fabs(inputSampleL) > compThresh) { //compression L
			popCompL -= (popCompL * compAttack);
			popCompL += ((compThresh / fabs(inputSampleL))*compAttack);
		} else popCompL = (popCompL*(1.0-compRelease))+compRelease;
		if (fabs(inputSampleR) > compThresh) { //compression R
			popCompR -= (popCompR * compAttack);
			popCompR += ((compThresh / fabs(inputSampleR))*compAttack);
		} else popCompR = (popCompR*(1.0-compRelease))+compRelease;
		if (popCompL > popCompR) popCompL -= (popCompL * compAttack);
		if (popCompR > popCompL) popCompR -= (popCompR * compAttack);
		if (fabs(inputSampleL) > gateThresh) popGate = gateSustain;
		else if (fabs(inputSampleR) > gateThresh) popGate = gateSustain;
		else popGate *= (1.0-gateRelease);
		if (popGate < 0.0) popGate = 0.0;
		popCompL = fmax(fmin(popCompL,1.0),0.0);
		popCompR = fmax(fmin(popCompR,1.0),0.0);
		// GR observer begin
		const double grGate=popGate<M_PI_2?((1.0-gateRatio)+(sin(popGate)*gateRatio)):1.;
		grMeter.observe(((1.0-compRatio)+(popCompL*compRatio))*grGate,((1.0-compRatio)+(popCompR*compRatio))*grGate);
		// GR observer end
		inputSampleL *= ((1.0-compRatio)+(popCompL*compRatio));
		inputSampleR *= ((1.0-compRatio)+(popCompR*compRatio));
		if (popGate < M_PI_2) {
			inputSampleL *= ((1.0-gateRatio)+(sin(popGate)*gateRatio));
			inputSampleR *= ((1.0-gateRatio)+(sin(popGate)*gateRatio));
		}
		
		//begin 64 bit stereo floating point dither
		//int expon; frexp((double)inputSampleL, &expon);
		fpdL ^= fpdL << 13; fpdL ^= fpdL >> 17; fpdL ^= fpdL << 5;
		//inputSampleL += ((double(fpdL)-uint32_t(0x7fffffff)) * 1.1e-44l * pow(2,expon+62));
		//frexp((double)inputSampleR, &expon);
		fpdR ^= fpdR << 13; fpdR ^= fpdR >> 17; fpdR ^= fpdR << 5;
		//inputSampleR += ((double(fpdR)-uint32_t(0x7fffffff)) * 1.1e-44l * pow(2,expon+62));
		//end 64 bit stereo floating point dither
		
		*out1 = inputSampleL;
		*out2 = inputSampleR;

		in1++;
		in2++;
		out1++;
		out2++;
    }
}
