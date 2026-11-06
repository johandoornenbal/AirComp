#include <set>
#include <string>
#include <cmath>
#include <array>
#include <iostream>
#include <stdexcept>
#include "audioeffectx.h"
#define private public
#include "../third_party/airwindows/X2Buss/X2Buss.h"
#undef private
#include "../third_party/airwindows/X2Buss/X2Buss.cpp"
#include "../third_party/airwindows/X2Buss/X2BussProc.cpp"
#include "../Source/X2BussEngine.h"
void require(bool ok,const char* msg) { if(!ok) throw std::runtime_error(msg); }
template<class T> void scenario(double rate,int setting) {
    X2Buss original(nullptr); original.setSampleRate(rate);
    original.fpdL=0x12345678u; original.fpdR=0x87654321u;
    X2BussEngine engine; engine.reset(rate);
    for(int i=0;i<kNumParameters;++i) {
        const float v=setting==0?original.getParameter(i):setting==1?0.f:setting==2?1.f:static_cast<float>((i*3+setting)%11)*.1f;
        original.setParameter(i,v); engine.setParameter(i,v);
    }
    std::array<T,513> l{},r{},el{},er{};
    for(int block=0;block<40;++block) {
        const int count=std::array<int,6>{0,1,37,256,513,127}[static_cast<size_t>(block%6)];
        if(block==20) { original.setParameter(0,.63f); engine.setParameter(0,.63f); }
        for(int i=0;i<count;++i) {
            l[static_cast<size_t>(i)]=el[static_cast<size_t>(i)]=block<3?T{}:static_cast<T>(std::array<double,4>{.01,.15,.6,1.4}[static_cast<size_t>((block/4)%4)]*std::sin((block*513+i)*.07));
            r[static_cast<size_t>(i)]=er[static_cast<size_t>(i)]=block<3?T{}:static_cast<T>(std::array<double,4>{.007,.1,.4,1.0}[static_cast<size_t>((block/4)%4)]*std::cos((block*513+i)*.11));
        }
        T* a[]{l.data(),r.data()}; T* b[]{el.data(),er.data()};
        if constexpr(std::is_same_v<T,float>) { engine.processReplacing(a,a,count); original.processReplacing(b,b,count); }
        else { engine.processDoubleReplacing(a,a,count); original.processDoubleReplacing(b,b,count); }
        for(int c=0;c<2;++c) for(int i=0;i<count;++i) {
            if(!std::isfinite(a[c][i])) { std::cerr<<"rate="<<rate<<" setting="<<setting<<" block="<<block<<'\n'; }
            require(std::isfinite(a[c][i]),"Non-finite engine output");
            require(a[c][i]==b[c][i],"Adapted DSP differs from upstream");
        }
    }
}
int main() try {
    int cases=0;
    for(double rate:{44100.,48000.,96000.,192000.}) for(int setting=0;setting<12;++setting) {
        scenario<float>(rate,setting); scenario<double>(rate,setting); cases+=2;
    }
    X2BussEngine e; std::array<double,8> l{.25},r{.25}; double* p[]{l.data(),r.data()};
    e.reset(44100.);  e.processDoubleReplacing(p,p,8); const auto expected=l;
    e.reset(44100.);  l={.25}; r={.25}; e.processDoubleReplacing(p,p,8);
    require(l==expected,"Reset is not deterministic");
    for(double rate:{44100.,48000.,96000.,192000.}) {
        e.reset(rate);
        double zl[1]{},zr[1]{}; double* zeros[]{zl,zr};
        e.processDoubleReplacing(zeros,zeros,1); // Prime the original fader's startup ramp.
        l={.01}; r={.01}; e.processDoubleReplacing(p,p,8);
        const auto peak=std::max_element(l.begin(),l.end(),[](double a,double b) { return std::abs(a)<std::abs(b); });
        require(std::distance(l.begin(),peak)==1 && std::abs(*peak)>.001,"Original ClipOnly3 small-signal delay changed");
        // The upstream double path includes a Console transfer, so unity gain is not expected.
    }
    std::cout<<"X2Buss: "<<cases<<" exact upstream comparisons; variable blocks, silence, automation, extremes, reset passed\n";
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
