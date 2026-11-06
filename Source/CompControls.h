#pragma once
#include <array>
namespace controls {
constexpr int modelCount=7;
constexpr int maxParameters=10;
constexpr std::array<const char*,modelCount> models{"Dynamics3","Pressure6","BeziComp","StoneFireComp","Pop3","X2Buss","Dynamics2"};
inline juce::String modelName(int model) { return models[static_cast<size_t>(model)]; }
inline int count(int model) { constexpr std::array<int,modelCount> counts{4,2,3,10,8,10,4}; return counts[static_cast<size_t>(model)]; }
inline juce::String prefix(int model) { constexpr std::array<const char*,modelCount> prefixes{"dyn3_","pressure6_","bezi_","stonefire_","pop3_","x2buss_","dyn2_"}; return prefixes[static_cast<size_t>(model)]; }
inline juce::String id(int model,int index) { return prefix(model)+juce::String(index); }
inline juce::String matchId(int model) { return prefix(model)+"matchEnabled"; }
inline juce::String originalId(int model) { return prefix(model)+"original"; }
inline juce::String inputId(int model) { return prefix(model)+"inputTrim"; }
inline juce::String outputId(int model) { return prefix(model)+"outputTrim"; }
inline juce::String linkId(int model) { return prefix(model)+"linkIO"; }
inline float defaultValue(int model,int index) {
    constexpr std::array<std::array<float,maxParameters>,modelCount> values{{{1.f,.382f,.618f,.5f},{0.f,1.f,0.f,0.f},{.5f,.5f,.5f,0.f},{1.f,.5f,.5f,.5f,1.f,.5f,.5f,.5f,.5f,1.f},{1.f,.5f,.5f,.5f,0.f,.5f,.5f,.5f},{.5f,.5f,.5f,.5f,.5f,.5f,.5f,.5f,1.f,.5f},{1.f,.5f,.5f,0.f}}};
    return values[static_cast<size_t>(model)][static_cast<size_t>(index)];
}
inline bool twoRows(int model) { return count(model)>4; }
inline int columns(int model) { return twoRows(model)?count(model)/2:count(model); }
inline int gridIndex(int model,int row,int column) {
    if(model==3) { constexpr int order[2][5]{{0,1,2,3,8},{4,5,6,7,9}}; return order[row][column]; }
    if(model==5) { constexpr int order[2][5]{{3,2,1,0,8},{7,6,5,4,9}}; return order[row][column]; }
    return row*columns(model)+column;
}
inline int latency(int model) { return model==2 || model==5?1:0; }
inline juce::StringArray choices() { juce::StringArray result; for(auto* name:models) result.add(name); return result; }
inline const char* name(int model,int index) {
    constexpr std::array<std::array<const char*,maxParameters>,modelCount> names{{
        {"Threshold","Attack","Release","Inv/Wet"},{"Compression","Ratio","",""},{"Compression","Speed","Dry/Wet",""},
        {"Fire threshold","Fire attack","Fire release","Fire level","Stone threshold","Stone attack","Stone release","Stone level","Range","Ratio"},
        {"Comp threshold","Comp ratio","Comp attack","Comp release","Gate threshold","Gate ratio","Gate sustain","Gate release"},
        {"High","High mid","Low mid","Bass","High frequency","High mid frequency","Low mid frequency","Bass frequency","Threshold","Fader"},
        {"Threshold","Attack","Release","Gate"}}};
    return names[static_cast<size_t>(model)][static_cast<size_t>(index)];
}
inline const char* description(int model) {
    constexpr std::array<const char*,modelCount> text{"DYNAMICS3  /  BEZIER DYNAMICS","PRESSURE6  /  ORIGINAL PRESSURE COMPRESSION","BEZICOMP  /  BEZIER COMPRESSION + CLIPONLY2",
        "STONEFIRECOMP  /  FIRE + STONE DYNAMICS", "POP3  /  COMPRESSION + GATE", "X2BUSS  /  EQ + DYNAMICS + CLIPONLY3", "DYNAMICS2  /  BEZIER DYNAMICS + GATE"};
    return text[static_cast<size_t>(model)];
}
inline const char* defaultsText(int model) {
    constexpr std::array<const char*,modelCount> text{
        "Defaults: Threshold 100%  /  Attack 38.2%  /  Release 61.8%  /  Inv/Wet 0% (dry)",
        "Defaults: Compression 0%  /  Ratio 100%",
        "Defaults: Compression 50%  /  Speed 50%  /  Dry/Wet 50%",
        "Defaults: Fire/Stone thresholds 100%  /  Ratio 100%  /  Other controls 50%",
        "Defaults: Comp threshold 100%  /  Gate threshold 0%  /  Other controls 50%",
        "Defaults: Threshold 100%  /  EQ, frequency and fader controls 50%",
        "Defaults: Threshold 100%  /  Attack 50%  /  Release 50%  /  Gate 0%"};
    return text[static_cast<size_t>(model)];
}
inline juce::String tip(int model,int index) {
    if(model==0) {
        constexpr std::array<const char*,4> tips{
            "Original normalized threshold. The 100% default activates the algorithm's native compression bypass.",
            "Original attack mapping; default 38.2%. Normalized control, not milliseconds.",
            "Original release mapping; default 61.8%. Normalized control, not milliseconds.",
            "Bipolar blend: -100% full expansion (left), 0% dry (12 o’clock, default), +100% full compression (right). The native threshold bypass still applies."};
        return tips[static_cast<size_t>(index)];
    }
    if(model==1) return index==0?"Original Pressure6 compression control. Default 0%. The original nonlinear output blend is retained.":
        "Original Pressure6 ratio control. Default 100%. Normalized blend/ratio mapping, not a conventional numerical ratio.";
    if(model>=3) {
        auto text="Original Airwindows "+juce::String(name(model,index))+" control. Default "+juce::String(defaultValue(model,index)*100.f,1)+"%.";
        if(model==5 && index>=4 && index<=7) text+=" Interacting crossover control, shown as a normalized percentage rather than Hz.";
        else text+=" Uses the original normalized mapping.";
        return text;
    }
    constexpr std::array<const char*,3> tips{
        "Original compression and makeup mapping. Default 50%.","Original compressor speed mapping. Default 50%; not milliseconds.",
        "Original dry/wet blend before the original ClipOnly2 stage. Default 50%. Use Original A/B to hear untouched input."};
    return tips[static_cast<size_t>(index)];
}
inline juce::String display(int model,int index,double v) {
    if(model==0 && index==3) {
        const auto amount=v*200.-100.;
        return (amount>0.?juce::String("+"):juce::String())+juce::String(amount,1)+" %";
    }
    return juce::String(v*100.,1)+" %";
}
inline double parse(int model,int index,const juce::String& text) {
    if(model==0 && index==3) return juce::jlimit(0.,1.,(text.getDoubleValue()+100.)/200.);
    return juce::jlimit(0.,1.,text.getDoubleValue()/100.);
}
}
