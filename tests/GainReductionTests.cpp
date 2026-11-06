#include "Dynamics3Engine.h"
#include "Pressure6Engine.h"
#include "BeziCompEngine.h"
#include "StoneFireCompEngine.h"
#include "Pop3Engine.h"
#include "X2BussEngine.h"
#include "Dynamics2Engine.h"
#include "MeterBallistics.h"
#include <iostream>
#include <stdexcept>
#include <vector>
void check(bool ok,const char* text) { if(!ok) throw std::runtime_error(text); }
template<class Engine> GainReductionReading signal(Engine& e,int frames=48000,double level=.8) {
    std::vector<double> l(256),r(256); GainReductionReading result;
    for(int base=0;base<frames;base+=256) {
        const auto n=std::min(256,frames-base);
        for(int i=0;i<n;++i) { l[static_cast<size_t>(i)]=level*std::sin((base+i)*.13); r[static_cast<size_t>(i)]=level*.6*std::sin((base+i)*.21); }
        double* data[]{l.data(),r.data()}; e.processDoubleReplacing(data,data,n);
        result=e.gainReduction();
        for(double gain:result.gain) check(std::isfinite(gain) && gain>=0 && (result.expansion || gain<=1),"GR coefficient outside bounds");
    }
    return result;
}
void reduced(const GainReductionReading& r) { check(!r.expansion && (r.gain[0]<.95 || r.gain[1]<.95),"Active native compressor did not report reduction"); }
void unity(const GainReductionReading& r) { check(!r.expansion && std::abs(r.gain[0]-1)<1.e-12 && std::abs(r.gain[1]-1)<1.e-12,"Non-compressor gain appeared as GR"); }
int main() try {
    GainReductionTap tap; tap.beginBlock(); tap.observe(.5,.25);
    auto r=tap.reading(); check(std::abs(GainReductionTap::decibels(r.gain[0])-6.0206)<.001,"2:1 gain calibration wrong");
    check(std::abs(GainReductionTap::decibels(r.gain[1])-12.0412)<.001,"4:1 gain calibration wrong");
    tap.observe(.9,.8); check(tap.reading().gain==r.gain,"Block peak reduction was lost");
    tap.beginBlock(); unity(tap.reading());
    tap.setExpansion(); tap.observe(2,4);
    check(tap.reading().expansion && std::abs(GainReductionTap::decibels(tap.reading().gain[0],true)-6.0206)<.001,"Expansion calibration wrong");
    tap.observe(1.5,2); check(tap.reading().gain[1]==4,"Expansion peak lost");
    tap.beginBlock(); unity(tap.reading());
    check(GainReductionTap::decibels(0)==60,"GR mute limit wrong");
    MeterBallistics meter; check(meter.getReductionDb()==0,"Meter does not rest at zero");
    check(meter.advance(12,1./60)>0 && meter.getReductionDb()<12,"Display attack wrong");
    for(int i=0;i<120;++i) meter.advance(12,1./60);
    check(std::abs(meter.getReductionDb()-12)<.01,"Display calibration wrong");
    for(int i=0;i<240;++i) meter.advance(0,1./60);
    check(meter.getReductionDb()==0,"Stopped meter failed to return to zero");
    MeterBallistics a,b;
    for(int i=0;i<60;++i) a.advance(6,1./60);
    for(int i=0;i<20;++i) { b.advance(6,.01); b.advance(6,.04); }
    check(std::abs(a.getReductionDb()-b.getReductionDb())<.001,"Display depends on timer jitter");
    for(double rate:{44100.,48000.,96000.,192000.}) {
        const auto frames=static_cast<int>(rate);
        Dynamics3Engine d; d.reset(rate); unity(signal(d,2048,.2));
        d.setParameter(0,.1f); d.setParameter(1,0); d.setParameter(2,0); reduced(signal(d,frames));
        d.setParameter(3,0); const auto expanded=signal(d,512);
        check(expanded.expansion && expanded.gain[0]>1.,"Dynamics3 inverse did not expose expansion");
        check(GainReductionTap::decibels(expanded.gain[0],true)>0,"Expansion dB polarity wrong");
        Pressure6Engine p; p.reset(rate); unity(signal(p,2048,.2)); p.setParameter(0,1); reduced(signal(p,frames,.2));
        BeziCompEngine z; z.reset(rate); z.setParameter(0,0); unity(signal(z,1024,2)); // clipping is not GR
        z.setParameter(0,.8f); z.setParameter(1,.75f); reduced(signal(z,frames));
        StoneFireCompEngine s; s.reset(rate); s.setParameter(3,1); s.setParameter(7,1); unity(signal(s,4096,.1)); // band levels excluded
        s.setParameter(0,.1f); s.setParameter(4,.1f); reduced(signal(s,frames));
        s.setParameter(9,0); unity(signal(s,4096)); // actual native ratio bypass
        Pop3Engine pop; pop.reset(rate); unity(signal(pop,2048,.2)); pop.setParameter(0,.2f); reduced(signal(pop,frames));
        pop.reset(rate); pop.setParameter(4,1); pop.setParameter(6,0); pop.setParameter(7,0); reduced(signal(pop,frames,.001)); // gate attenuation
        X2BussEngine x; x.reset(rate); x.setParameter(9,1); unity(signal(x,4096,.8)); // fader/Console/clip excluded
        x.setParameter(8,.1f); reduced(signal(x,frames));
        Dynamics2Engine d2; d2.reset(rate); unity(signal(d2,2048,.2)); d2.setParameter(0,.1f); reduced(signal(d2,frames));
        d2.reset(rate); d2.setParameter(1,1); d2.setParameter(2,0); d2.setParameter(3,.9f); reduced(signal(d2,4096,.001)); // native gate
    }
    std::cout<<"Native GR taps: seven engines, calibration, bypass, ratio, gate, makeup/fader/clipping exclusion and display ballistics passed\n";
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
