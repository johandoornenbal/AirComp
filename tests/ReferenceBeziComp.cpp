#include <set>
#include <string>
#include <cmath>
#include <array>
#include <iostream>
#include <stdexcept>
#include "audioeffectx.h"
#define private public
#include "../third_party/airwindows/BeziComp/BeziComp.h"
#undef private
#include "../third_party/airwindows/BeziComp/BeziComp.cpp"
#include "../third_party/airwindows/BeziComp/BeziCompProc.cpp"
#include "../Source/BeziCompEngine.h"
void require(bool ok,const char* msg) { if(!ok) throw std::runtime_error(msg); }
template<class T> void scenario(double rate,int setting) {
    BeziComp original(nullptr); original.setSampleRate(rate);
    original.fpdL=0x12345678u; original.fpdR=0x87654321u;
    BeziCompEngine engine; engine.reset(rate);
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
    BeziCompEngine e; std::array<double,8> l{.25},r{.25}; double* p[]{l.data(),r.data()};
    e.reset(44100.); e.setParameter(0,0); e.processDoubleReplacing(p,p,8); const auto expected=l;
    e.reset(44100.); e.setParameter(0,0); l={.25}; r={.25}; e.processDoubleReplacing(p,p,8);
    require(l==expected,"Reset is not deterministic");
    for(double rate:{44100.,48000.,96000.,192000.}) {
        e.reset(rate); e.setParameter(0,0); l={.25}; r={.25}; e.processDoubleReplacing(p,p,8);
        require(std::abs(l[1]-.25)<1.e-12,"Original fixed latency changed");
        require(l[0]==0.,"ClipOnly2 delay changed");
    }
    std::cout<<"BeziComp: "<<cases<<" exact upstream comparisons; variable blocks, silence, automation, extremes, reset passed\n";
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
