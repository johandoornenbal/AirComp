#include <set>
#include <string>
#include <cmath>
#include <array>
#include <iostream>
#include <stdexcept>
#include "audioeffectx.h"
#define private public
#include "../third_party/airwindows/ADClip9/ADClip9.h"
#undef private
#include "../third_party/airwindows/ADClip9/ADClip9.cpp"
#include "../third_party/airwindows/ADClip9/ADClip9Proc.cpp"
#include "../Source/ADClip9Engine.h"
void require(bool ok,const char* msg) { if(!ok) throw std::runtime_error(msg); }
template<class T> void scenario(double rate,int setting,ADClip9Engine::Mode mode) {
    ADClip9 original(nullptr); original.setSampleRate(rate);
    original.fpdL=0x12345678u; original.fpdR=0x87654321u;
    original.lastDryL=original.lastDryR=0.;
    ADClip9Engine engine; engine.reset(rate);
    std::array<float,kNumParameters> settings{};
    for(int i=0;i<kNumParameters;++i) {
        const float v=setting==0?original.getParameter(i):setting==1?0.f:setting==2?1.f:static_cast<float>((i*3+setting)%11)*.1f;
        settings[static_cast<size_t>(i)]=i==4?static_cast<float>(mode)*.5f:v;
        original.setParameter(i,settings[static_cast<size_t>(i)]);
    }
    engine.setControls(settings[0],settings[2],settings[3],settings[1],mode);
    std::array<T,513> l{},r{},el{},er{};
    for(int block=0;block<40;++block) {
        const int count=std::array<int,6>{0,1,37,256,513,127}[static_cast<size_t>(block%6)];
        if(block==20) { original.setParameter(0,.63f); engine.setControls(.63f,settings[2],settings[3],settings[1],mode); }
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
    for(double rate:{44100.,48000.,96000.,192000.}) for(int setting=0;setting<12;++setting) for(int mode=0;mode<3;++mode) {
        scenario<float>(rate,setting,static_cast<ADClip9Engine::Mode>(mode));
        scenario<double>(rate,setting,static_cast<ADClip9Engine::Mode>(mode));
        cases+=2;
    }
    ADClip9Engine e; std::array<double,8> l{.25},r{.25}; double* p[]{l.data(),r.data()};
    e.reset(44100.);  e.processDoubleReplacing(p,p,8); const auto expected=l;
    e.reset(44100.);  l={.25}; r={.25}; e.processDoubleReplacing(p,p,8);
    require(l==expected,"Reset is not deterministic");
    for(double rate:{44100.,48000.,96000.,192000.}) {
        e.reset(rate);  l={.25}; r={.25}; e.processDoubleReplacing(p,p,8);
        require(l[0]==0. && std::abs(l[ADClip9Engine::latency]-.25)<1.e-12,"Original fixed latency changed");

    }
    std::cout<<"ADClip9: "<<cases<<" exact upstream comparisons; variable blocks, silence, automation, extremes, reset passed\n";
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
