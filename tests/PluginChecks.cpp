#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/CompControls.h"
#include "../Source/Dynamics3Engine.h"
#include "../Source/Pressure6Engine.h"
#include "../Source/BeziCompEngine.h"
#include "../Source/StoneFireCompEngine.h"
#include "../Source/Pop3Engine.h"
#include "../Source/X2BussEngine.h"
#include "../Source/Dynamics2Engine.h"
#include "../Source/ADClip9Engine.h"

#include "../Source/GainReductionMeter.h"
#include "../Source/MeterBallistics.h"
#include <iostream>
#include <stdexcept>
void require(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
juce::RangedAudioParameter& parameter(juce::AudioProcessor& p,const juce::String& id) {
    for(auto* v:p.getParameters()) if(auto* r=dynamic_cast<juce::RangedAudioParameter*>(v);r && r->paramID==id) return *r;
    throw std::runtime_error("Missing parameter "+id.toStdString());
}
void select(juce::AudioProcessor& p,int model) { parameter(p,"model").setValueNotifyingHost(parameter(p,"model").convertTo0to1(static_cast<float>(model))); }
template<class Engine,class T> void compare(juce::AudioProcessor& p,int model,double rate) {
    select(p,model);
    p.setProcessingPrecision(std::is_same_v<T,float>?juce::AudioProcessor::singlePrecision:juce::AudioProcessor::doublePrecision);
    p.setRateAndBufferSizeDetails(rate,513); p.prepareToPlay(rate,513);
    Engine reference; reference.reset(rate);
    for(int i=0;i<controls::count(model);++i) {
        const auto value=static_cast<float>((i*3+4)%11)*.1f;
        parameter(p,controls::id(model,i)).setValueNotifyingHost(value); reference.setParameter(i,value);
    }
    juce::MidiBuffer midi;
    for(int block=0;block<20;++block) {
        const auto n=std::array<int,5>{0,1,37,257,513}[static_cast<size_t>(block%5)];
        juce::AudioBuffer<T> b(2,n),expected(2,n);
        for(int c=0;c<2;++c) for(int i=0;i<n;++i) {
            const auto value=static_cast<T>(.3*std::sin((block*513+i)*.05*(c+1)));
            b.setSample(c,i,value); expected.setSample(c,i,value);
        }
        if(model==5 && block==10) { parameter(p,controls::id(model,9)).setValueNotifyingHost(.73f); reference.setParameter(9,.73f); }
        p.processBlock(b,midi);
        T* ptr[]{expected.getWritePointer(0),expected.getWritePointer(1)};
        if constexpr(std::is_same_v<T,float>) reference.processReplacing(ptr,ptr,n);
        else reference.processDoubleReplacing(ptr,ptr,n);
        for(int c=0;c<2;++c) for(int i=0;i<n;++i)
            require(std::isfinite(b.getSample(c,i)) && b.getSample(c,i)==expected.getSample(c,i),"Wrapper altered engine output at unity trims");
    }
    require(p.getLatencySamples()==controls::latency(model),"Wrong host latency"); p.releaseResources();
}
struct HostObserver:juce::AudioProcessorParameter::Listener {
    int values=0,begins=0,ends=0;
    void parameterValueChanged(int,float) override { ++values; }
    void parameterGestureChanged(int,bool start) override { start?++begins:++ends; }
};
struct UI {
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    explicit UI(juce::AudioProcessor& p):editor(p.createEditor()) {}
    juce::Component& panel() { return *editor->getChildComponent(0); }
    juce::Component& component(const char* id) {
        for(auto* c:panel().getChildren()) if(c->getComponentID()==id) return *c;
        throw std::runtime_error("Missing UI component");
    }
    juce::Slider& slider(const juce::String& name) {
        for(auto* c:panel().getChildren()) if(auto* v=dynamic_cast<juce::Slider*>(c);v && v->getName()==name) return *v;
        throw std::runtime_error("Missing slider "+name.toStdString());
    }
    juce::ComboBox& selector() {
        for(auto* c:panel().getChildren()) if(auto* v=dynamic_cast<juce::ComboBox*>(c);v && v->getName()=="Compressor model") return *v;
        throw std::runtime_error("Missing selector");
    }
    juce::ToggleButton& link() {
        for(auto* c:panel().getChildren()) if(auto* v=dynamic_cast<juce::ToggleButton*>(c)) return *v;
        throw std::runtime_error("Missing link");
    }
    void selectModel(int model) { selector().setSelectedId(model+1,juce::sendNotificationSync); }
    void preview(int model,int size) {
        juce::Image image(juce::Image::ARGB,editor->getWidth(),editor->getHeight(),true);
        juce::Graphics g(image); editor->paintEntireComponent(g,true);
        auto name="ui-"+controls::modelName(model)+"-"+juce::String(size)+".png";
        auto out=juce::File::getCurrentWorkingDirectory().getChildFile(name).createOutputStream();
        require(out!=nullptr,"Cannot create preview"); out->setPosition(0); out->truncate();
        require(juce::PNGImageFormat().writeImageToStream(image,*out),"Preview rendering failed");
    }
};
bool close(double a,double b) { return std::abs(a-b)<1.e-5; }
void trimChecks() {
    std::unique_ptr<juce::AudioProcessor> p(createPluginFilter()); UI ui(*p);
    for(int model=0;model<controls::modelCount;++model) {
        ui.selectModel(model);
        auto& input=ui.slider("Input trim"); auto& output=ui.slider("Output trim");
        require(close(input.getValue(),0) && close(output.getValue(),0) && !ui.link().getToggleState(),"Trim/link defaults wrong");
        ui.link().setToggleState(true,juce::sendNotificationSync);
        HostObserver a,b;
        auto& in=parameter(*p,controls::inputId(model)); auto& out=parameter(*p,controls::outputId(model));
        in.addListener(&a); out.addListener(&b);
        input.setValue(6,juce::sendNotificationSync);
        in.removeListener(&a); out.removeListener(&b);
        require(close(output.getValue(),-6),"Link failed to compensate in dB");
        require(a.values && b.values && a.begins==1 && a.ends==1 && b.begins==1 && b.ends==1,"Host gestures unbalanced");
        output.setValue(22,juce::sendNotificationSync);
        input.setValue(-10,juce::sendNotificationSync); require(close(output.getValue(),24),"Link failed to clamp");
        input.setValue(6,juce::sendNotificationSync); require(close(output.getValue(),22),"Clamping lost reference");
        in.setValueNotifyingHost(in.convertTo0to1(3));
        require(close(output.getValue(),22),"Automation caused extra compensation");
        input.setValue(input.getValueFromText("5 dB"),juce::sendNotificationSync);
        require(close(output.getValue(),20),"Typed trim after automation used stale reference");
        ui.link().setToggleState(false,juce::sendNotificationSync);
        input.setValue(0,juce::sendNotificationSync); output.setValue(0,juce::sendNotificationSync);
        // A known output trim must be applied exactly once after the original compressor.
        out.setValueNotifyingHost(out.convertTo0to1(-6));
        p->setProcessingPrecision(juce::AudioProcessor::doublePrecision); p->prepareToPlay(48000,256);
        Dynamics3Engine dynamics; Pressure6Engine pressure; BeziCompEngine bezi;
        StoneFireCompEngine stone; Pop3Engine pop; X2BussEngine x2; Dynamics2Engine dyn2;
        stone.reset(48000); pop.reset(48000); x2.reset(48000); dyn2.reset(48000);
        dynamics.reset(48000); pressure.reset(48000); bezi.reset(48000);
        juce::AudioBuffer<double> audio(2,256),expected(2,256); juce::MidiBuffer midi;
        for(int i=0;i<256;++i) for(int c=0;c<2;++c) audio.setSample(c,i,.1*std::sin(i*.05*(c+1)));
        expected.makeCopyOf(audio); double* ptr[]{expected.getWritePointer(0),expected.getWritePointer(1)};
        switch(model) {
            case 0: dynamics.processDoubleReplacing(ptr,ptr,256); break;
            case 1: pressure.processDoubleReplacing(ptr,ptr,256); break;
            case 2: bezi.processDoubleReplacing(ptr,ptr,256); break;
            case 3: stone.processDoubleReplacing(ptr,ptr,256); break;
            case 4: pop.processDoubleReplacing(ptr,ptr,256); break;
            case 5: x2.processDoubleReplacing(ptr,ptr,256); break;
            case 6: dyn2.processDoubleReplacing(ptr,ptr,256); break;

            default: break;
        }
        p->processBlock(audio,midi);
        for(int c=0;c<2;++c) for(int i=0;i<256;++i) require(std::abs(audio.getSample(c,i)-expected.getSample(c,i)*std::pow(10.,-6./20.))<1.e-12,"Output trim applied incorrectly");
        p->releaseResources(); out.setValueNotifyingHost(out.getDefaultValue());
    }
}
template<class T> void bypassChecks(juce::AudioProcessor& p,int model,double rate) {
    select(p,model); p.prepareToPlay(rate,37);
    std::array<std::array<T,2>,2> history{};
    juce::AudioBuffer<T> b(2,37); juce::MidiBuffer midi;
    for(int block=0;block<4;++block) {
        const auto frames=block%3==0?1:block%3==1?2:37; b.setSize(2,frames);
        for(int c=0;c<2;++c) for(int i=0;i<frames;++i) b.setSample(c,i,static_cast<T>((block*37+i+1)*.001*(c+1)));
        juce::AudioBuffer<T> dry; dry.makeCopyOf(b); p.processBlockBypassed(b,midi);
        const auto delay=controls::latency(model);
        for(int i=0;i<frames;++i) {
            for(int c=0;c<2;++c) require(b.getSample(c,i)==(delay?history[static_cast<size_t>(delay-1)][static_cast<size_t>(c)]:dry.getSample(c,i)),"Host bypass latency is wrong");
            history[1]=history[0]; history[0]={dry.getSample(0,i),dry.getSample(1,i)};
        }
    }
    p.releaseResources();
}
void meterChecks() {
    MeterBallistics meter;
    require(meter.getReductionDb()==0,"GR meter must rest at zero");
    meter.advance(12,1./60); require(meter.getReductionDb()>0 && meter.getReductionDb()<12,"GR meter attack wrong");
    for(int i=0;i<120;++i) meter.advance(12,1./60);
    require(std::abs(meter.getReductionDb()-12)<.01,"GR display calibration wrong");
    for(int i=0;i<240;++i) meter.advance(0,1./60);
    require(meter.getReductionDb()==0,"Stopped GR meter failed to return to zero");
}
void meterBridgeChecks() {
    auto run=[](float outputTrim,bool original) {
        std::unique_ptr<juce::AudioProcessor> p(createPluginFilter()); select(*p,2);
        parameter(*p,controls::id(2,0)).setValueNotifyingHost(.8f);
        parameter(*p,controls::id(2,1)).setValueNotifyingHost(.75f);
        auto& out=parameter(*p,controls::outputId(2)); out.setValueNotifyingHost(out.convertTo0to1(outputTrim));
        parameter(*p,controls::originalId(2)).setValueNotifyingHost(original?1.f:0.f);
        p->setProcessingPrecision(juce::AudioProcessor::doublePrecision); p->prepareToPlay(48000,256);
        juce::AudioBuffer<double> b(2,256); juce::MidiBuffer midi;
        for(int block=0;block<120;++block) {
            for(int c=0;c<2;++c) for(int i=0;i<256;++i) b.setSample(c,i,.8*std::sin((block*256+i)*.13));
            p->processBlock(b,midi);
        }
        UI ui(*p);
        auto& left=dynamic_cast<GainReductionMeter&>(ui.component("gainReductionLeft"));
        auto& right=dynamic_cast<GainReductionMeter&>(ui.component("gainReductionRight"));
        require(!left.isExpansion() && left.getReductionDb()>1,"Native GR did not reach editor");
        require(close(left.getReductionDb(),right.getReductionDb()),"Linked BeziComp detector should show equal GR");
        return left.getReductionDb();
    };
    for(bool expansion:{false,true}) {
        std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());
        parameter(*p,controls::id(0,0)).setValueNotifyingHost(expansion?.6f:.1f);
        parameter(*p,controls::id(0,3)).setValueNotifyingHost(expansion?0.f:1.f);
        p->setProcessingPrecision(juce::AudioProcessor::doublePrecision); p->prepareToPlay(48000,256);
        juce::AudioBuffer<double> b(2,256); juce::MidiBuffer midi;
        for(int block=0;block<120;++block) {
            for(int c=0;c<2;++c) for(int i=0;i<256;++i) b.setSample(c,i,.8*std::sin((block*256+i)*.13));
            p->processBlock(b,midi);
        }
        UI ui(*p); auto& meter=dynamic_cast<GainReductionMeter&>(ui.component("gainReductionLeft"));
        require(meter.isExpansion()==expansion && meter.getReductionDb()>1,"Dynamics3 did not switch compression/expansion metering");
        if(expansion) {
            juce::Image image(juce::Image::ARGB,ui.editor->getWidth(),ui.editor->getHeight(),true);
            juce::Graphics g(image); ui.editor->paintEntireComponent(g,true);
            auto out=juce::File::getCurrentWorkingDirectory().getChildFile("ui-Dynamics3-expansion.png").createOutputStream();
            require(out!=nullptr,"Cannot write expansion preview"); out->setPosition(0); out->truncate();
            require(juce::PNGImageFormat().writeImageToStream(image,*out),"Expansion preview failed");
        }
    }
    const auto plain=run(0,false);
    require(close(plain,run(12,false)),"Output trim changed compression GR");
    require(close(plain,run(-12,true)),"Original A/B or output trim changed native GR");
}
template<class T> void clipRouting(double rate,ADClip9Engine::Mode mode) {
    std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());
    require(parameter(*p,"clipEnabled").getValue()<.5f,"ADClip9 must default off");
    select(*p,2);
    parameter(*p,"clipEnabled").setValueNotifyingHost(1.f);
    parameter(*p,"clipBoost").setValueNotifyingHost(.5f);
    parameter(*p,"clipMatch").setValueNotifyingHost(.75f);
    parameter(*p,"clipMode").setValueNotifyingHost(static_cast<float>(mode)*.5f);
    parameter(*p,"clipCeiling").setValueNotifyingHost(.6f);
    parameter(*p,"clipNoise").setValueNotifyingHost(.4f);
    p->setProcessingPrecision(std::is_same_v<T,float>?juce::AudioProcessor::singlePrecision:juce::AudioProcessor::doublePrecision);
    p->prepareToPlay(rate,513);
    require(p->getLatencySamples()==2,"Clipper and compressor latency must add");

    ADClip9Engine clip;
    clip.reset(rate);
    clip.setControls(.5f,.4f,.6f,.75f,mode);
    BeziCompEngine compressor;
    compressor.reset(rate);
    for(int i=0;i<controls::count(2);++i) compressor.setParameter(i,controls::defaultValue(2,i));
    juce::MidiBuffer midi;
    for(int block=0;block<5;++block) {
        juce::AudioBuffer<T> b(2,513),expected(2,513);
        for(int ch=0;ch<2;++ch) for(int i=0;i<513;++i)
            b.setSample(ch,i,static_cast<T>(.82*std::sin((block*513+i)*.013*(ch+1))));
        expected.makeCopyOf(b);
        p->processBlock(b,midi);
        T* samples[]{expected.getWritePointer(0),expected.getWritePointer(1)};
        if constexpr(std::is_same_v<T,float>) {
            clip.processReplacing(samples,samples,513);
            compressor.processReplacing(samples,samples,513);
        } else {
            clip.processDoubleReplacing(samples,samples,513);
            compressor.processDoubleReplacing(samples,samples,513);
        }
        for(int ch=0;ch<2;++ch) for(int i=0;i<513;++i)
            require(b.getSample(ch,i)==expected.getSample(ch,i),"Clipper must run before the compressor");
    }
    juce::AudioBuffer<T> bypassed(2,16);
    bypassed.clear();
    bypassed.setSample(0,4,T(.25));
    p->processBlockBypassed(bypassed,midi);
    require(bypassed.getSample(0,4)==T(0) && bypassed.getSample(0,6)==T(.25),"Host bypass must align both stages");
    parameter(*p,"clipEnabled").setValueNotifyingHost(0.f);
    p->processBlock(bypassed,midi);
    require(p->getLatencySamples()==1,"Disabling ADClip9 must remove its latency");
}

void clipPreview() {
    std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());
    UI ui(*p);
    parameter(*p,"clipEnabled").setValueNotifyingHost(1.f);
    parameter(*p,"clipMatch").setValueNotifyingHost(1.f/3);
    parameter(*p,"clipMode").setValueNotifyingHost(.5f);
    p->prepareToPlay(48000.,512);
    juce::MidiBuffer midi;
    for(int block=0;block<30;++block) {
        juce::AudioBuffer<float> b(2,512);
        for(int i=0;i<512;++i) {
            const double t=static_cast<double>(block*512+i)/48000.;
            const auto envelope=.08+.64*std::pow(.5+.5*std::cos(2*juce::MathConstants<double>::pi*(9*t-.18)),4);
            const auto sample=static_cast<float>(envelope*(.8*std::sin(345*t)+.2*std::sin(709*t)));
            b.setSample(0,i,sample); b.setSample(1,i,.91f*sample);
        }
        p->processBlock(b,midi);
    }
    juce::Thread::sleep(24);
    juce::Timer::callPendingTimersSynchronously();
    juce::Image image(juce::Image::ARGB,ui.editor->getWidth(),ui.editor->getHeight(),true);
    juce::Graphics g(image);
    ui.editor->paintEntireComponent(g,true);
    auto out=juce::File::getCurrentWorkingDirectory().getChildFile("aircomp-adclip9-preview.png").createOutputStream();
    require(out!=nullptr,"Cannot write ADClip9 preview");
    out->setPosition(0); out->truncate();
    require(juce::PNGImageFormat().writeImageToStream(image,*out),"ADClip9 preview failed");
    juce::MemoryBlock bytes;
    p->getStateInformation(bytes);
    std::unique_ptr<juce::AudioProcessor> recalled(createPluginFilter());
    recalled->setStateInformation(bytes.getData(),static_cast<int>(bytes.getSize()));
    require(parameter(*recalled,"clipEnabled").getValue()>.5f
        && close(parameter(*recalled,"clipMatch").getValue(),1.f/3)
        && close(parameter(*recalled,"clipMode").getValue(),.5f),"Session lost ADClip9 settings");
}

int main() try {
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());
    require(p->getName()=="AirComp Studio","Wrong plugin identity");
    require(parameter(*p,"model").getValue()==0,"Dynamics3 is not the default");
    require(p->getParameters().size()==83,"Unexpected parameter count");
    juce::StringArray ids; ids.add("model");
    for(int model=0;model<controls::modelCount;++model) {
        for(int i=0;i<controls::count(model);++i) {
            ids.add(controls::id(model,i));
            require(close(parameter(*p,controls::id(model,i)).getValue(),controls::defaultValue(model,i)),"Upstream parameter default changed");
        }
        ids.add(controls::linkId(model)); ids.add(controls::matchId(model)); ids.add(controls::originalId(model));
        ids.add(controls::inputId(model)); ids.add(controls::outputId(model));
    }
    for(int i=0;i<ids.size();++i) require(dynamic_cast<juce::RangedAudioParameter*>(p->getParameters()[i])->paramID==ids[i],"Stable parameter order changed");
    for(double rate:{44100.,48000.,96000.,192000.}) {
        for(int model=0;model<controls::modelCount;++model) { bypassChecks<float>(*p,model,rate); bypassChecks<double>(*p,model,rate); }
        compare<Dynamics3Engine,float>(*p,0,rate); compare<Dynamics3Engine,double>(*p,0,rate);
        compare<Pressure6Engine,float>(*p,1,rate); compare<Pressure6Engine,double>(*p,1,rate);
        compare<BeziCompEngine,float>(*p,2,rate); compare<BeziCompEngine,double>(*p,2,rate);
        compare<StoneFireCompEngine,float>(*p,3,rate); compare<StoneFireCompEngine,double>(*p,3,rate);
        compare<Pop3Engine,float>(*p,4,rate); compare<Pop3Engine,double>(*p,4,rate);
        compare<X2BussEngine,float>(*p,5,rate); compare<X2BussEngine,double>(*p,5,rate);
        compare<Dynamics2Engine,float>(*p,6,rate); compare<Dynamics2Engine,double>(*p,6,rate);

    }
    for(double rate:{44100.,48000.,96000.,192000.}) for(int mode=0;mode<3;++mode) {
        clipRouting<float>(rate,static_cast<ADClip9Engine::Mode>(mode));
        clipRouting<double>(rate,static_cast<ADClip9Engine::Mode>(mode));
    }
    clipPreview();
    meterChecks(); meterBridgeChecks(); trimChecks();
    UI ui(*p);
    for(int model:{0,1,2,3,4,5,6,0}) {
        ui.selectModel(model);
        require(close(parameter(*p,"model").convertFrom0to1(parameter(*p,"model").getValue()),model),"Selector not bound");
        int visible=0;
        for(auto* child:ui.panel().getChildren()) if(auto* slider=dynamic_cast<juce::Slider*>(child);slider && slider->isVisible()) ++visible;
        require(visible==controls::count(model)+2,"Wrong visible control bank");
        for(int i=0;i<controls::count(model);++i) {
            auto& slider=ui.slider(controls::name(model,i));
            slider.setValue(.31,juce::sendNotificationSync);
            require(close(parameter(*p,controls::id(model,i)).getValue(),.31),"Slider bound to wrong parameter bank");
            require(close(slider.getValueFromText("75 %"),model==0 && i==3?.875:.75),"Typed percentage mapping wrong");
            if(model==0 && i==3) {
                require(close(slider.getValueFromText("-100 %"),0) && close(slider.getValueFromText("0 %"),.5) && close(slider.getValueFromText("+100 %"),1),"Bipolar endpoints/centre wrong");
                require(slider.getTextFromValue(0)=="-100.0 %" && slider.getTextFromValue(.5)=="0.0 %" && slider.getTextFromValue(1)=="+100.0 %","Bipolar display wrong");
                require(close(parameter(*p,controls::id(model,i)).getValueForText("0 %"),.5),"Host bipolar mapping wrong");
            }
            require(slider.isDoubleClickReturnEnabled() && close(slider.getDoubleClickReturnValue(),controls::defaultValue(model,i)),"Double-click reset default wrong");
        }
        for(auto* child:ui.panel().getChildren()) if(child->isVisible()) require(ui.panel().getLocalBounds().contains(child->getBounds()),"Control outside editor");
        for(int i=0;i<controls::count(model);++i) ui.slider(controls::name(model,i)).setValue(controls::defaultValue(model,i),juce::sendNotificationSync);
        auto& sizes=dynamic_cast<juce::ComboBox&>(ui.component("uiSize"));
        for(int size:{1,2,3}) {
            sizes.setSelectedId(size,juce::sendNotificationSync);
            const auto scale=size==1?.75:size==3?1.25:1.;
            require(ui.editor->getWidth()==juce::roundToInt(980*scale) && ui.editor->getHeight()==juce::roundToInt(1002*scale),"Size selection failed");
            ui.preview(model,size);
        }
        for(int i=0;i<controls::count(model);++i) ui.slider(controls::name(model,i)).setValue(.31,juce::sendNotificationSync);
    }
    for(int model:{6,5,4,3,2,1,0}) {
        ui.selectModel(model); ui.slider("Input trim").setValue(4,juce::sendNotificationSync);
        dynamic_cast<juce::TextButton&>(ui.component("resetParameters")).onClick();
        for(int i=0;i<controls::count(model);++i) require(close(parameter(*p,controls::id(model,i)).getValue(),controls::defaultValue(model,i)),"Reset did not restore original defaults");
        auto& input=parameter(*p,controls::inputId(model));
        require(close(input.convertFrom0to1(input.getValue()),0),"Reset missed wrapper trim");
        if(model==2) require(close(parameter(*p,controls::id(1,0)).getValue(),.31),"Reset affected another model bank");
    }
    // Distinct values and link settings survive a complete session round trip.
    for(int model=0;model<controls::modelCount;++model) {
        ui.selectModel(model); ui.slider(controls::name(model,0)).setValue(.2+.1*model,juce::sendNotificationSync);
        ui.link().setToggleState(model%2==0,juce::sendNotificationSync);
    }
    juce::MemoryBlock bytes; p->getStateInformation(bytes);
    std::unique_ptr<juce::AudioProcessor> restored(createPluginFilter());
    restored->setStateInformation(bytes.getData(),static_cast<int>(bytes.getSize()));
    for(auto* raw:p->getParameters()) if(auto* v=dynamic_cast<juce::RangedAudioParameter*>(raw)) require(close(parameter(*restored,v->paramID).getValue(),v->getValue()),"Session lost parameter");
    UI recalled(*restored); require(recalled.editor->getWidth()==1225,"Session lost interface size");
    const char invalid[]{'b','a','d'}; restored->setStateInformation(invalid,3);
    require(close(parameter(*restored,"model").convertFrom0to1(parameter(*restored,"model").getValue()),6),"Malformed state changed selected model");
    std::cout<<"Dynamics3 default, original control defaults, exact float/double routing, latency, UI banks/sizes, trims/link gestures, meters, resets and recall passed\n";
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
