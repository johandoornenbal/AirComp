#include <JuceHeader.h>
#include "Dynamics3Engine.h"
#include "Pressure6Engine.h"
#include "BeziCompEngine.h"
#include "StoneFireCompEngine.h"
#include "Pop3Engine.h"
#include "X2BussEngine.h"
#include "Dynamics2Engine.h"
#include "ADClip9Engine.h"
#include "ClipWaveform.h"

#include <atomic>
#include "CompControls.h"

#include "GainReductionMeter.h"
#include "MeterBallistics.h"
#include "GainLinkAttachment.h"
#include "CompLevelMatch.h"

class CompProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    CompProcessor() : AudioProcessor(BusesProperties()
        .withInput("Input",juce::AudioChannelSet::stereo(),true)
        .withOutput("Output",juce::AudioChannelSet::stereo(),true)),
        state(*this,nullptr,"AirCompState",layout()) {
        for(int model=0;model<controls::modelCount;++model)
            for(int i=0;i<controls::count(model);++i) values[static_cast<size_t>(model)][static_cast<size_t>(i)]=state.getRawParameterValue(controls::id(model,i));
        modelValue=state.getRawParameterValue("model");
        clipEnabled=state.getRawParameterValue("clipEnabled");
        clipBoost=state.getRawParameterValue("clipBoost");
        clipNoise=state.getRawParameterValue("clipNoise");
        clipCeiling=state.getRawParameterValue("clipCeiling");
        clipMatch=state.getRawParameterValue("clipMatch");
        clipMode=state.getRawParameterValue("clipMode");
        defaults=state.copyState();
        for(int model=0;model<controls::modelCount;++model) {
            matchEnabled[static_cast<size_t>(model)]=state.getRawParameterValue(controls::matchId(model));
            original[static_cast<size_t>(model)]=state.getRawParameterValue(controls::originalId(model));
            inputTrim[static_cast<size_t>(model)]=state.getRawParameterValue(controls::inputId(model));
            outputTrim[static_cast<size_t>(model)]=state.getRawParameterValue(controls::outputId(model));
        }
        startTimerHz(10);
    }
    ~CompProcessor() override { stopTimer(); }
    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        juce::AudioProcessorValueTreeState::ParameterLayout p;
        // Append future complete model banks without changing these IDs or indices.
        auto addBank=[&p](int model) {
            for(int i=0;i<controls::count(model);++i) {
                auto attributes=juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction([model,i](float v,int) { return controls::display(model,i,v); })
                    .withValueFromStringFunction([model,i](const juce::String& text) { return static_cast<float>(controls::parse(model,i,text)); });
                p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{controls::id(model,i),1},
                    controls::modelName(model)+" "+controls::name(model,i),juce::NormalisableRange<float>(0,1),controls::defaultValue(model,i),attributes));
            }
        };
        auto addLink=[&p](int model) {
            p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{controls::linkId(model),1},controls::modelName(model)+" Link Input / Output",false));
        };
        auto addComparison=[&p](int model) {
            p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{controls::matchId(model),1},controls::modelName(model)+" Level Match",true));
            p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{controls::originalId(model),1},controls::modelName(model)+" Original A/B",false));
        };
        auto addTrims=[&p](int model) {
            for(bool input:{true,false}) {
                auto attributes=juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v,int) { return juce::String(v,1)+" dB"; })
                    .withValueFromStringFunction([](const juce::String& text) { return text.getFloatValue(); });
                p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{input?controls::inputId(model):controls::outputId(model),1},
                    controls::modelName(model)+(input?" Input trim":" Output trim"),juce::NormalisableRange<float>(-24,24),0,attributes));
            }
        };
        p.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"model",1},"Compressor model",controls::choices(),0));
        for(int model=0;model<controls::modelCount;++model) { addBank(model); addLink(model); addComparison(model); addTrims(model); }
        p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"clipEnabled",1},"ADClip9 Enable",false));
        auto addClipControl=[&](const char* id,const char* name,float max,float initial,const char* suffix) {
            auto attributes=juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction([suffix](float value,int) { return juce::String(value,1)+suffix; })
                .withValueFromStringFunction([](const juce::String& value) { return value.getFloatValue(); });
            p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id,1},name,
                juce::NormalisableRange<float>(0,max),initial,attributes));
        };
        addClipControl("clipBoost","ADClip9 Boost",18,0," dB");
        addClipControl("clipNoise","ADClip9 Noise",100,70," %");
        addClipControl("clipCeiling","ADClip9 Ceiling",100,75," %");
        addClipControl("clipMatch","ADClip9 Match",18,0," dB");
        p.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"clipMode",1},"ADClip9 Mode",
            juce::StringArray{"Boosted Output","Level-Matched Output","Difference Only"},0));
        return p;
    }
    int selectedModel() const { return juce::jlimit(0,controls::modelCount-1,juce::roundToInt(modelValue->load())); }
    void prepareToPlay(double rate,int maximumBlockSize) override {
        sampleRate=rate; engine.reset(rate); engine1.reset(rate); engine2.reset(rate);
        engine3.reset(rate); engine4.reset(rate); engine5.reset(rate); engine6.reset(rate);
        dryFloat.setSize(2,juce::jmax(maximumBlockSize,65536));
        dryDouble.setSize(2,juce::jmax(maximumBlockSize,65536));
        dryHistory={};
        clipper.reset(rate); clipWaveform.reset(rate); clipInput={};
        clipActive=clipEnabled->load()>.5f;
        activeModel=selectedModel(); syncLatency(); reductions[0]=0; reductions[1]=0; latestReductions[0]=0; latestReductions[1]=0;
        meterTimeoutSeconds.store(juce::jmax(.15,2.0*maximumBlockSize/rate),std::memory_order_relaxed);
        meterSequence.fetch_add(1,std::memory_order_release);
        inputSmooth.reset(rate,.02); outputSmooth.reset(rate,.02);
        inputSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(static_cast<double>(inputTrim[static_cast<size_t>(activeModel)]->load())));
        outputSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(static_cast<double>(outputTrim[static_cast<size_t>(activeModel)]->load())));
        loudness.prepare(rate); learning=false; progress=0; command=0;
        gainSmooth.reset(rate,.02); blendSmooth.reset(rate,.005);
        gainSmooth.setCurrentAndTargetValue(targetGain(activeModel));
        blendSmooth.setCurrentAndTargetValue(original[static_cast<size_t>(activeModel)]->load()>.5f?0.:1.);
    }
    template<class Engine,class T> void render(Engine& e,juce::AudioBuffer<T>& b,int model) {
        for(int i=0;i<controls::count(model);++i) e.setParameter(i,values[static_cast<size_t>(model)][static_cast<size_t>(i)]->load());
        // Keep native host-block boundaries intact, including X2Buss fader smoothing.
        // Storage is prepared ahead of time. A host block exceeding the prepared
        // capacity grows the buffer once rather than truncating or altering the DSP.
        auto& dry=[&]() -> juce::AudioBuffer<T>& {
            if constexpr(std::is_same_v<T,float>) return dryFloat;
            else return dryDouble;
        }();
        const int count=b.getNumSamples();
        if(count==0) {
            // Native block setup still matters on empty callbacks (X2Buss fader state).
            T* data[]{b.getWritePointer(0),b.getWritePointer(1)};
            if constexpr (std::is_same_v<T,float>) e.processReplacing(data,data,0);
            else e.processDoubleReplacing(data,data,0);
            return;
        }
        dry.makeCopyOf(b,true);
        auto* left=b.getWritePointer(0); auto* right=b.getWritePointer(1);
        const auto* dryL=dry.getReadPointer(0); const auto* dryR=dry.getReadPointer(1);
        inputSmooth.setTargetValue(juce::Decibels::decibelsToGain(static_cast<double>(inputTrim[static_cast<size_t>(model)]->load())));
        outputSmooth.setTargetValue(juce::Decibels::decibelsToGain(static_cast<double>(outputTrim[static_cast<size_t>(model)]->load())));
        for(int i=0;i<count;++i) {
            const auto gain=inputSmooth.getNextValue();
            if(gain<1. || gain>1.) { left[i]=static_cast<T>(left[i]*gain); right[i]=static_cast<T>(right[i]*gain); }
        }
        if(clipActive) renderClip(left,right,count);
        T* data[]{left,right};
        if constexpr (std::is_same_v<T,float>) e.processReplacing(data,data,count);
        else e.processDoubleReplacing(data,data,count);
        publishReduction(e.gainReduction());
        gainSmooth.setTargetValue(targetGain(model));
        blendSmooth.setTargetValue(original[static_cast<size_t>(model)]->load()>.5f?0.:1.);
        const auto delay=getLatencySamples();
        for(int i=0;i<count;++i) {
            const auto outputGain=outputSmooth.getNextValue();
            if(outputGain<1. || outputGain>1.) { left[i]=static_cast<T>(left[i]*outputGain); right[i]=static_cast<T>(right[i]*outputGain); }
            if(loudness.learning()) {
                loudness.sample(dryL[i],dryR[i],left[i],right[i]);
                if(loudness.complete()) { finishLearn(); gainSmooth.setTargetValue(targetGain(model)); }
            }
            const auto aligned=alignedDry(dryL[i],dryR[i],delay);
            const auto gain=gainSmooth.getNextValue(),blend=blendSmooth.getNextValue();
            if(blend<=0) { left[i]=static_cast<T>(aligned[0]); right[i]=static_cast<T>(aligned[1]); }
            else if(blend>=1) {
                if(gain<1 || gain>1) { left[i]=static_cast<T>(left[i]*gain); right[i]=static_cast<T>(right[i]*gain); }
            } else {
                left[i]=static_cast<T>(aligned[0]*(1-blend)+left[i]*gain*blend);
                right[i]=static_cast<T>(aligned[1]*(1-blend)+right[i]*gain*blend);
            }
        }
        progress=loudness.seconds();
    }
    void releaseResources() override { reductions[0]=0; reductions[1]=0; latestReductions[0]=0; latestReductions[1]=0; meterSequence.fetch_add(1,std::memory_order_release); }
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        return b.getMainInputChannelSet()==juce::AudioChannelSet::stereo()
            && b.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();
    }
    template<class T> void process(juce::AudioBuffer<T>& b) {
        juce::ScopedNoDenormals guard;
        if(b.getNumChannels()<2) { b.clear(); return; }
        const int model=selectedModel();
        syncModel(model);
        syncClip();
        handleCommand(model);
        if(comparisonChanged.exchange(false)) {
            // Apply the trims and matching gain with the recalled EQ settings.
            const auto bank=static_cast<size_t>(model);
            inputSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(static_cast<double>(inputTrim[bank]->load())));
            outputSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(static_cast<double>(outputTrim[bank]->load())));
            gainSmooth.setCurrentAndTargetValue(targetGain(model));
            blendSmooth.setCurrentAndTargetValue(original[bank]->load()>.5f?0.:1.);
        }
        switch(model) {
            case 0: render(engine,b,model); break;
            case 1: render(engine1,b,model); break;
            case 2: render(engine2,b,model); break;
            case 3: render(engine3,b,model); break;
            case 4: render(engine4,b,model); break;
            case 5: render(engine5,b,model); break;
            case 6: render(engine6,b,model); break;

            default: break;
        }
    }
    void publishReduction(const GainReductionReading& reading) {
        if(meterExpansion.exchange(reading.expansion)!=reading.expansion) { reductions[0]=0; reductions[1]=0; latestReductions[0]=0; latestReductions[1]=0; }
        for(int c=0;c<2;++c) {
            const auto db=GainReductionTap::decibels(reading.gain[static_cast<size_t>(c)],reading.expansion);
            latestReductions[c]=db;
            auto old=reductions[c].load(std::memory_order_relaxed);
            while(old<db && !reductions[c].compare_exchange_weak(old,db,std::memory_order_relaxed)) {}
        }
        meterSequence.fetch_add(1,std::memory_order_release);
    }
    void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer&) override { process(b); }
    void processBlock(juce::AudioBuffer<double>& b,juce::MidiBuffer&) override { process(b); }
    template<class T> void bypass(juce::AudioBuffer<T>& b) {
        const auto model=selectedModel();
        syncModel(model);
        syncClip();
        handleCommand(model);
        if(b.getNumChannels()>=2 && b.getNumSamples()>0) {
            // Host bypass must retain the same fixed latency as the active engine.
            const auto delay=getLatencySamples();
            for(int i=0;i<b.getNumSamples();++i) {
                const auto dry=alignedDry(b.getSample(0,i),b.getSample(1,i),delay);
                b.setSample(0,i,static_cast<T>(dry[0])); b.setSample(1,i,static_cast<T>(dry[1]));
            }
            reductions[0]=0; reductions[1]=0; latestReductions[0]=0; latestReductions[1]=0; meterExpansion=false; meterSequence.fetch_add(1,std::memory_order_release);
        }
    }
    void processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer&) override { bypass(b); }
    void processBlockBypassed(juce::AudioBuffer<double>& b,juce::MidiBuffer&) override { bypass(b); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    const juce::String getName() const override { return "AirComp Studio"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int,const juce::String&) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void saveComparison(int slot) {
        {
            const juce::ScopedLock lock(getCallbackLock());
            comparisons[static_cast<size_t>(slot)]=captureSound();
            savedComparisons.fetch_or(1u << slot);
            lastComparison=slot;
        }
        markComparisonChanged();
    }
    void recallComparison(int slot) {
        {
            // JUCE's VST3 wrapper uses this lock around processBlock.
            const juce::ScopedLock lock(getCallbackLock());
            const auto& saved=comparisons[static_cast<size_t>(slot)];
            if(!saved.isValid()) return;
            restoreSound(saved.createCopy());
            comparisonChanged=true;
            lastComparison=slot;
        }
        markComparisonChanged();
    }
    bool hasComparison(int slot) const { return (savedComparisons.load() & (1u << slot)) != 0; }
    int selectedComparison() const { return lastComparison.load(); }
    bool isBlind() const { return blind.load(); }
    void startBlind() {
        if(!hasComparison(0) || !hasComparison(1)) return;
        blindFirstSlot=random.nextInt(2);
        blind=true;
        selectBlind(0);
    }
    void selectBlind(int choice) {
        if(isBlind()) recallComparison(blindFirstSlot ^ choice);
    }
    int selectedBlindChoice() const { return selectedComparison() ^ blindFirstSlot; }
    void revealComparison() { blind=false; }

    void getStateInformation(juce::MemoryBlock& dst) override {
        juce::ValueTree saved;
        {
            const juce::ScopedLock lock(getCallbackLock());
            saved=captureSound();
            saved.setProperty("uiSize",uiSize.load(),nullptr);
            saved.setProperty("lastComparison",lastComparison.load(),nullptr);
            for(size_t i=0;i<comparisons.size();++i) {
                if(!comparisons[i].isValid()) continue;
                juce::ValueTree slot(slotTypes[i]);
                slot.appendChild(comparisons[i].createCopy(),nullptr);
                saved.appendChild(slot,nullptr);
            }
        }
        if(auto xml=saved.createXml()) copyXmlToBinary(*xml,dst);
    }
    void setStateInformation(const void* data,int size) override {
        if(auto xml=getXmlFromBinary(data,size); xml && xml->hasTagName(state.state.getType())) {
            auto restored=juce::ValueTree::fromXml(*xml);
            const juce::ScopedLock lock(getCallbackLock());
            for(size_t i=0;i<comparisons.size();++i) {
                const auto slot=restored.getChildWithName(slotTypes[i]);
                comparisons[i]=slot.getChildWithName(defaults.getType());
                if(slot.isValid()) restored.removeChild(slot,nullptr);
            }
            savedComparisons=(comparisons[0].isValid()?1u:0u) | (comparisons[1].isValid()?2u:0u);
            const auto selected=static_cast<int>(restored.getProperty("lastComparison",-1));
            lastComparison=selected>=0 && selected<2 && hasComparison(selected)?selected:-1;
            blind=false; comparisonChanged=false;
            uiSize=juce::jlimit(1,3,static_cast<int>(restored.getProperty("uiSize",2)));
            restored.removeProperty("uiSize",nullptr);
            restored.removeProperty("lastComparison",nullptr);
            restoreSound(restored);
        }
    }
    double targetGain(int model) const {
        const auto index=static_cast<size_t>(model);
        return matches[index].learned.load() && matchEnabled[index]->load()>.5f
            ? std::pow(10.,static_cast<double>(matches[index].db.load())/20.) : 1.;
    }
    void requestLearn() {
        const auto model=selectedModel();
        command=model*8+(learning.load() && learningModel.load()==model?2:1);
    }
    void resetMatch() {
        {
            const juce::ScopedLock lock(getCallbackLock());
            const auto model=selectedModel();
            matches[static_cast<size_t>(model)].clear();
            learning=false; progress=0; learnResult=0; command=model*8+3;
        }
        matchRevision.fetch_add(1);
    }
    std::array<CompMatchState,controls::modelCount> matches;
    std::atomic<bool> learning{false};
    std::atomic<int> learningModel{0},learnResult{0};
    std::atomic<float> progress{0};
    std::atomic<int> command{0};
    std::atomic<uint32_t> matchRevision{0};
    std::atomic<int> uiSize{2};
    juce::AudioProcessorValueTreeState state;
    std::atomic<float> reductions[2]{},latestReductions[2]{};
    std::atomic<bool> meterExpansion{false};
    std::atomic<uint32_t> meterSequence{0};
    std::atomic<double> meterTimeoutSeconds{.15};
    ClipWaveform clipWaveform;
private:
    juce::ValueTree captureSound() {
        auto saved=state.copyState();
        for(int model=0;model<controls::modelCount;++model) {
            const auto prefix=controls::prefix(model);
            const auto& match=matches[static_cast<size_t>(model)];
            saved.setProperty(prefix+"matchDb",match.db.load(),nullptr);
            saved.setProperty(prefix+"hasMatch",match.learned.load(),nullptr);
            saved.setProperty(prefix+"inputLufs",match.inputLufs.load(),nullptr);
            saved.setProperty(prefix+"outputLufs",match.outputLufs.load(),nullptr);
        }
        return saved;
    }
    void restoreSound(juce::ValueTree restored) {
        // Supply defaults for missing parameters when reading older states.
        // Keep existing session values intact.
        for(const auto& child:defaults) {
            const auto id=child.getProperty("id");
            if(!restored.getChildWithProperty("id",id).isValid()) restored.addChild(child.createCopy(),-1,nullptr);
        }
        for(int model=0;model<controls::modelCount;++model) {
            const auto prefix=controls::prefix(model);
            auto& match=matches[static_cast<size_t>(model)];
            const auto db=static_cast<float>(restored.getProperty(prefix+"matchDb",0.f));
            match.db=std::isfinite(db)?juce::jlimit(-24.f,24.f,db):0.f;
            match.learned=std::isfinite(db)&&static_cast<bool>(restored.getProperty(prefix+"hasMatch",false));
            const auto in=static_cast<float>(restored.getProperty(prefix+"inputLufs",0.f));
            const auto out=static_cast<float>(restored.getProperty(prefix+"outputLufs",0.f));
            match.inputLufs=std::isfinite(in)?in:0.f; match.outputLufs=std::isfinite(out)?out:0.f;
        }
        command=4; learning=false; progress=0; learnResult=0;
        state.replaceState(restored);
    }
    void markComparisonChanged() {
        updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
    }

    static constexpr const char* slotTypes[]{"ComparisonA","ComparisonB"};
    std::array<juce::ValueTree,2> comparisons;
    std::atomic<unsigned> savedComparisons{0};
    std::atomic<int> lastComparison{-1};
    std::atomic<bool> blind{false},comparisonChanged{false};
    juce::Random random;
    int blindFirstSlot=0;

    void syncModel(int model) {
        if(model!=activeModel) {
            loudness.cancel(); learning=false; progress=0; learnResult=0;
            reductions[0]=0; reductions[1]=0; latestReductions[0]=0; latestReductions[1]=0; meterExpansion=false;
            // Reset only the entering engine, on the audio thread, without allocation.
            switch(model) {
                case 0: engine.reset(sampleRate); break;
                case 1: engine1.reset(sampleRate); break;
                case 2: engine2.reset(sampleRate); break;
                case 3: engine3.reset(sampleRate); break;
                case 4: engine4.reset(sampleRate); break;
                case 5: engine5.reset(sampleRate); break;
                case 6: engine6.reset(sampleRate); break;

                default: break;
            }
            activeModel=model;
        }
    }
    void syncLatency() {
        const auto delay=controls::latency(activeModel)+(clipActive?ADClip9Engine::latency:0);
        if(getLatencySamples()!=delay) setLatencySamples(delay);
    }
    void syncClip() {
        const bool enabled=clipEnabled->load()>.5f;
        if(enabled!=clipActive) {
            clipActive=enabled;
            clipper.reset(sampleRate);
            clipWaveform.reset(sampleRate);
            clipInput={};
        }
        syncLatency();
    }
    template<class T> void renderClip(T* left,T* right,int count) {
        const float boost=clipBoost->load()/18.f;
        const float match=clipMatch->load()/18.f;
        const auto mode=static_cast<ADClip9Engine::Mode>(juce::roundToInt(clipMode->load()));
        clipper.setControls(boost,clipNoise->load()/100.f,clipCeiling->load()/100.f,match,mode);
        auto processChunk=[&](T* l,T* r,int n) {
            T* data[]{l,r};
            if constexpr(std::is_same_v<T,float>) clipper.processReplacing(data,data,n);
            else clipper.processDoubleReplacing(data,data,n);
        };
        if(!clipWaveform.observing.load(std::memory_order_relaxed)) {
            processChunk(left,right,count);
            return;
        }
        const bool matched=mode==ADClip9Engine::Mode::matched;
        const bool difference=mode==ADClip9Engine::Mode::difference;
        const auto gain=std::pow(10.,(matched?match:boost)*18./20.);
        std::array<T,256> beforeL,beforeR;
        for(int offset=0;offset<count;) {
            const auto n=std::min(count-offset,static_cast<int>(beforeL.size()));
            std::copy_n(left+offset,n,beforeL.begin());
            std::copy_n(right+offset,n,beforeR.begin());
            processChunk(left+offset,right+offset,n);
            for(int i=0;i<n;++i) {
                // Undo the selected monitoring transform for the scope only.
                const auto wetL=left[offset+i]*(matched || difference?gain:1.)+(difference?clipInput[0]:0.);
                const auto wetR=right[offset+i]*(matched || difference?gain:1.)+(difference?clipInput[1]:0.);
                clipWaveform.add(clipInput[0],clipInput[1],wetL,wetR);
                clipInput={beforeL[static_cast<size_t>(i)]*gain,beforeR[static_cast<size_t>(i)]*gain};
            }
            offset+=n;
        }
    }
    void finishLearn() {
        const auto result=loudness.finish();
        if(result==LoudnessMatch::Result::success || result==LoudnessMatch::Result::limited) {
            auto& match=matches[static_cast<size_t>(learningModel.load())];
            match.db=static_cast<float>(loudness.trimDb);
            match.inputLufs=static_cast<float>(loudness.inputLufs); match.outputLufs=static_cast<float>(loudness.outputLufs);
            match.learned=true; matchRevision.fetch_add(1);
        }
        learnResult=static_cast<int>(result); learning=false;
    }
    void handleCommand(int model) {
        const auto request=command.exchange(0);
        if(request==4) { loudness.cancel(); learning=false; return; }
        if(request==0) return;
        const auto requestedModel=request/8,action=request%8;
        if(action==3) {
            matches[static_cast<size_t>(requestedModel)].clear();
            if(learningModel.load()==requestedModel) { loudness.cancel(); learning=false; progress=0; learnResult=0; }
        } else if(requestedModel==model) {
            if(action==1) { loudness.start(); learningModel=requestedModel; learning=true; progress=0; learnResult=0; }
            if(action==2 && learning.load() && learningModel.load()==requestedModel) finishLearn();
        }
    }
    void timerCallback() override {
        const auto revision=matchRevision.load();
        if(revision!=notifiedRevision) {
            notifiedRevision=revision;
            updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
        }
    }
    LoudnessMatch loudness;
    juce::SmoothedValue<double> inputSmooth{1.},outputSmooth{1.};
    std::array<std::atomic<float>*,controls::modelCount> inputTrim{},outputTrim{};
    juce::SmoothedValue<double> gainSmooth{1.},blendSmooth{1.};
    std::array<std::atomic<float>*,controls::modelCount> matchEnabled{},original{};
    uint32_t notifiedRevision=0;
    ADClip9Engine clipper;
    std::atomic<float> *clipEnabled=nullptr,*clipBoost=nullptr,*clipNoise=nullptr,*clipCeiling=nullptr;
    std::atomic<float> *clipMatch=nullptr,*clipMode=nullptr;
    std::array<double,2> clipInput{};
    bool clipActive=false;
    Dynamics3Engine engine;
    Pressure6Engine engine1;
    BeziCompEngine engine2;
    StoneFireCompEngine engine3;
    Pop3Engine engine4;
    X2BussEngine engine5;
    Dynamics2Engine engine6;
    juce::AudioBuffer<float> dryFloat;
    juce::AudioBuffer<double> dryDouble;
    // [0] is the previous input sample; [1] is two samples back.
    std::array<std::array<double,2>,2> dryHistory{};
    std::array<double,2> alignedDry(double left,double right,int delay) {
        const std::array<double,2> current{left,right};
        const auto result=delay>0?dryHistory[static_cast<size_t>(delay-1)]:current;
        dryHistory[1]=dryHistory[0]; dryHistory[0]=current;
        return result;
    }
    std::array<std::array<std::atomic<float>*,controls::maxParameters>,controls::modelCount> values{};
    std::atomic<float>* modelValue=nullptr;
    juce::ValueTree defaults;
    double sampleRate=44100;
    int activeModel=0;
};

namespace style {
const juce::Colour cream{0xfff4eddb}, ink{0xff252b29}, gold{0xffd7ac61}, muted{0xff858b80};
class Look final : public juce::LookAndFeel_V4 {
public:
    Look() {
        setColour(juce::Slider::textBoxTextColourId, cream);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::TextEditor::highlightColourId, gold.withAlpha(.4f));
    }
    void drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float start,float end,juce::Slider&) override {
        auto r=juce::Rectangle<float>(static_cast<float>(x),static_cast<float>(y),static_cast<float>(w),static_cast<float>(h)).reduced(16);
        auto radius=juce::jmin(r.getWidth(),r.getHeight())*.5f;
        auto cx=r.getCentreX(), cy=r.getCentreY();
        juce::Path track, active;
        track.addCentredArc(cx,cy,radius,radius,0,start,end,true);
        active.addCentredArc(cx,cy,radius,radius,0,start,start+pos*(end-start),true);
        g.setColour(cream.withAlpha(.12f)); g.strokePath(track,juce::PathStrokeType(3));
        g.setColour(gold); g.strokePath(active,juce::PathStrokeType(3));
        auto dial=juce::Rectangle<float>(radius*1.58f,radius*1.58f).withCentre({cx,cy});
        g.setColour(juce::Colours::black.withAlpha(.3f)); g.fillEllipse(dial.translated(0,5));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff535a52),cx,cy-radius,ink,cx,cy+radius,false));
        g.fillEllipse(dial); g.setColour(cream.withAlpha(.15f)); g.drawEllipse(dial,1);
        const auto angle=start+pos*(end-start);
        g.setColour(gold);
        g.drawLine(cx+std::sin(angle)*radius*.48f,cy-std::cos(angle)*radius*.48f,
                   cx+std::sin(angle)*radius*.68f,cy-std::cos(angle)*radius*.68f,3);
    }
};
}

#include "ClipperPanel.h"

class CompPanel final : public juce::Component, private juce::Timer {
public:
    static constexpr int height=1002;
    explicit CompPanel(CompProcessor& p) : processor(p), clipPanel(p.state,p.clipWaveform) {
        addAndMakeVisible(clipPanel);
        setLookAndFeel(&look);
        for(size_t i=0;i<knobs.size();++i) {
            auto& slider=knobs[i]; addAndMakeVisible(slider);
            slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setRotaryParameters(juce::MathConstants<float>::pi*1.25f,juce::MathConstants<float>::pi*2.75f,true);
            slider.setTextBoxStyle(juce::Slider::TextBoxBelow,false,115,23);
        }
        for(auto* slider:{&inputSlider,&outputSlider}) {
            addAndMakeVisible(*slider); slider->setSliderStyle(juce::Slider::LinearHorizontal);
            slider->setTextBoxStyle(juce::Slider::TextBoxRight,false,75,24);
            slider->setColour(juce::Slider::trackColourId,style::gold);
            slider->setColour(juce::Slider::thumbColourId,style::gold);
            slider->setDoubleClickReturnValue(true,0.);
            slider->textFromValueFunction=[](double v) { return juce::String(v,1)+" dB"; };
            slider->valueFromTextFunction=[](const juce::String& text) { return text.getDoubleValue(); };
        }
        inputSlider.setName("Input trim"); outputSlider.setName("Output trim");
        inputSlider.setTooltip("Wrapper input trim before the compressor, -24 to +24 dB. Double-click for unity.");
        outputSlider.setTooltip("Wrapper output trim after the compressor, before LUFS matching. Double-click for unity.");
        linkToggle.setButtonText("Link Input / Output");
        linkToggle.setName("Link Input / Output");
        linkToggle.setTooltip("Move Output by the opposite gain change when editing Input. Output edits set a new reference. Compensation stops at the output range limits.");
        linkToggle.setColour(juce::ToggleButton::textColourId,style::cream);
        linkToggle.setColour(juce::ToggleButton::tickColourId,style::gold);
        linkToggle.setColour(juce::ToggleButton::tickDisabledColourId,style::cream.withAlpha(.55f));
        addAndMakeVisible(linkToggle);
        for(auto* button:{&learnButton,&resetMatchButton,&enableMatchButton,&originalButton}) {
            addAndMakeVisible(*button);
            button->setColour(juce::TextButton::buttonColourId,style::ink.brighter(.15f));
            button->setColour(juce::TextButton::textColourOffId,style::cream);
        }
        learnButton.setComponentID("learnMatch"); resetMatchButton.setComponentID("resetMatch");
        enableMatchButton.setComponentID("matchEnabled"); originalButton.setComponentID("abOriginal");
        learnButton.onClick=[this] { processor.requestLearn(); refreshMatch(); };
        resetMatchButton.onClick=[this] { processor.resetMatch(); refreshMatch(); };
        enableMatchButton.setClickingTogglesState(true); originalButton.setClickingTogglesState(true);
        learnButton.setTooltip("Learn a fixed LUFS level match for the selected model from up to 15 seconds of audible audio. Finish after at least 3 seconds.");
        resetMatchButton.setTooltip("Clear only this model's learned adjustment. Compressor controls, trims, linking and A/B remain as set.");
        enableMatchButton.setTooltip("Enable or disable this model's saved level match.");
        originalButton.setTooltip("Compare original input with the processed path, using a short crossfade. Original is aligned to the original one-sample output delay in BeziComp and X2Buss.");
        addAndMakeVisible(matchReadout); addAndMakeVisible(matchStatus);
        matchReadout.setComponentID("matchReadout"); matchStatus.setComponentID("matchStatus");
        matchReadout.setColour(juce::Label::textColourId,style::gold);
        matchReadout.setFont(juce::FontOptions(13.f)); matchReadout.setJustificationType(juce::Justification::right);
        matchStatus.setColour(juce::Label::textColourId,style::cream.withAlpha(.7f));
        matchStatus.setFont(juce::FontOptions(11.f));
        selector.setName("Compressor model");
        selector.setTooltip("Choose an original Airwindows compressor algorithm. Each model retains its own controls and loudness match.");
        selector.addItemList(controls::choices(),1);
        selector.setColour(juce::ComboBox::backgroundColourId,style::ink);
        selector.setColour(juce::ComboBox::textColourId,style::gold);
        selector.setColour(juce::ComboBox::outlineColourId,style::gold.withAlpha(.4f));
        addAndMakeVisible(selector);
        selectorAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.state,"model",selector);
        selector.onChange=[this] { if(selector.getSelectedId()>0) bindModel(selector.getSelectedId()-1); };
        bindModel(processor.selectedModel());
        reset.setComponentID("resetParameters");
        reset.setButtonText("RESET TO DEFAULT"); reset.setTooltip("Reset only the selected model to its plugin defaults.");
        reset.onClick=[this] {
            const auto model=processor.selectedModel();
            for(int i=0;i<controls::count(model);++i) {
                auto* parameter=processor.state.getParameter(controls::id(model,i));
                parameter->beginChangeGesture(); parameter->setValueNotifyingHost(parameter->getDefaultValue()); parameter->endChangeGesture();
            }
            for(const auto& id:{controls::inputId(model),controls::outputId(model)}) {
                auto* parameter=processor.state.getParameter(id);
                parameter->beginChangeGesture(); parameter->setValueNotifyingHost(parameter->getDefaultValue()); parameter->endChangeGesture();
            }
        };
        addAndMakeVisible(reset);
        reset.setColour(juce::TextButton::buttonColourId,style::ink);
        reset.setColour(juce::TextButton::textColourOffId,style::gold);
        addAndMakeVisible(leftMeter); addAndMakeVisible(rightMeter);
        leftMeter.setComponentID("gainReductionLeft"); rightMeter.setComponentID("gainReductionRight");
        leftMeter.setChannelName(processor.selectedModel()==3?"FIRE (MAX L/R)":"LEFT");
        rightMeter.setChannelName(processor.selectedModel()==3?"STONE (MAX L/R)":"RIGHT");
        lastMeterSequence=processor.meterSequence.load(std::memory_order_acquire);
        for(int c=0;c<2;++c) {
            processor.reductions[c].exchange(0,std::memory_order_relaxed);
            targets[static_cast<size_t>(c)]=processor.latestReductions[c].load(std::memory_order_relaxed);
            ballistics[static_cast<size_t>(c)].reset(targets[static_cast<size_t>(c)]);
        }
        leftMeter.setReductionDb(ballistics[0].getReductionDb()); rightMeter.setReductionDb(ballistics[1].getReductionDb());
        const bool expansion=processor.selectedModel()==0 && processor.state.getRawParameterValue(controls::id(0,3))->load()<=.499999f;
        leftMeter.setExpansion(expansion); rightMeter.setExpansion(expansion);
        lastMeterTime=juce::Time::getMillisecondCounterHiRes();
        addAndMakeVisible(sizeChoice);
        sizeChoice.setComponentID("uiSize"); sizeChoice.setName("Interface size");
        sizeChoice.setTooltip("Interface size: Small 75%, Medium 100%, or Large 125%.");
        sizeChoice.addItem("Small (75%)",1);
        sizeChoice.addItem("Medium (100%)",2);
        sizeChoice.addItem("Large (125%)",3);
        sizeChoice.setColour(juce::ComboBox::backgroundColourId,style::ink);
        sizeChoice.setColour(juce::ComboBox::textColourId,style::gold);
        sizeChoice.setColour(juce::ComboBox::outlineColourId,style::gold.withAlpha(.4f));
        sizeChoice.setSelectedId(processor.uiSize.load(),juce::dontSendNotification);
        sizeChoice.onChange=[this] {
            processor.uiSize=sizeChoice.getSelectedId();
            processor.updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
            if(sizeChanged) sizeChanged();
        };
        for(auto* button : {&slotA,&slotB,&saveA,&saveB,&blindCompare,&blindOne,&blindTwo,&reveal}) {
            addChildComponent(*button);
            button->setColour(juce::TextButton::buttonColourId,style::ink.brighter(.15f));
            button->setColour(juce::TextButton::buttonOnColourId,style::gold.darker(.15f));
            button->setColour(juce::TextButton::textColourOffId,style::cream);
            button->setColour(juce::TextButton::textColourOnId,style::ink);
        }
        slotA.setComponentID("recallA"); slotB.setComponentID("recallB");
        saveA.setComponentID("saveA"); saveB.setComponentID("saveB");
        blindCompare.setComponentID("blindCompare"); blindOne.setComponentID("blindOne"); blindTwo.setComponentID("blindTwo"); reveal.setComponentID("reveal");
        slotA.setTooltip("Recall saved settings and LUFS compensation from slot A.");
        slotB.setTooltip("Recall saved settings and LUFS compensation from slot B.");
        saveA.setTooltip("Save the current settings and learned LUFS compensation to slot A.");
        saveB.setTooltip("Save the current settings and learned LUFS compensation to slot B.");
        blindCompare.setTooltip("Save both slots first. Then listen with the settings and meters hidden.");
        const auto save=[this](int slot) { processor.saveComparison(slot); refreshComparison(); };
        const auto recall=[this](int slot) { processor.recallComparison(slot); bindModel(processor.selectedModel()); refreshComparison(); refreshMatch(); };
        saveA.onClick=[save] { save(0); }; saveB.onClick=[save] { save(1); };
        slotA.onClick=[recall] { recall(0); }; slotB.onClick=[recall] { recall(1); };
        blindCompare.onClick=[this] { processor.startBlind(); refreshComparison(); };
        blindOne.onClick=[this] { processor.selectBlind(0); refreshComparison(); };
        blindTwo.onClick=[this] { processor.selectBlind(1); refreshComparison(); };
        reveal.onClick=[this] { processor.revealComparison(); bindModel(processor.selectedModel()); refreshComparison(); refreshMatch(); };
        refreshComparison();
        setSize(980,height); startTimerHz(60);
    }
    ~CompPanel() override { stopTimer(); setLookAndFeel(nullptr); }
    std::function<void()> sizeChanged;
    void resized() override {
        clipPanel.setBounds(16,800,948,162);
        sizeChoice.setBounds(750,10,180,26);
        const auto columns=controls::columns(shownModel);
        const int spacing=columns==5?180:190,width=columns==5?164:174;
        const auto start=(980-(columns-1)*spacing-width)/2;
        const int rows=controls::twoRows(shownModel)?2:1;
        for(int row=0;row<rows;++row) for(int j=0;j<columns;++j)
            knobs[static_cast<size_t>(controls::gridIndex(shownModel,row,j))].setBounds(start+j*spacing,row==0?383:560,width,row==0?150:140);
        inputSlider.setBounds(110,327,270,26); outputSlider.setBounds(665,327,267,26);
        leftMeter.setBounds(48,139,365,182);
        rightMeter.setBounds(567,139,365,182);
        linkToggle.setBounds(400,327,180,26);
        selector.setBounds(540,42,180,30);
        reset.setBounds(750,42,180,30);
        slotA.setBounds(540,78,36,23); saveA.setBounds(581,78,58,23);
        slotB.setBounds(649,78,36,23); saveB.setBounds(690,78,58,23);
        blindCompare.setBounds(770,78,160,23);
        blindOne.setBounds(339,height/2-19,82,38); blindTwo.setBounds(433,height/2-19,82,38);
        reveal.setBounds(527,height/2-19,114,38);
        learnButton.setBounds(48,729,140,28); resetMatchButton.setBounds(200,729,110,28);
        enableMatchButton.setBounds(322,729,110,28); originalButton.setBounds(444,729,140,28);
        matchReadout.setBounds(602,729,330,28); matchStatus.setBounds(48,764,884,20);
    }
    void paint(juce::Graphics& g) override {
        using namespace style;
        if(blindVisible) { g.fillAll(ink); return; }
        g.fillAll(cream);
        g.setColour(ink); g.setFont(juce::FontOptions(11.f));
        g.drawText("YODO AUDIO    /    AIRWINDOWS DSP",32,17,650,20,juce::Justification::left);
        g.setFont(juce::FontOptions(40.f)); g.drawText("AirComp",30,40,240,55,juce::Justification::left);
        g.setFont(juce::FontOptions(13.f)); g.drawText("S T U D I O   /   C O M P",248,61,300,20,juce::Justification::left);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff343d36),0,108,juce::Colour(0xff1b2420),0,790,false));
        g.fillRoundedRectangle(16,108,948,680,16);
        g.setColour(gold.withAlpha(.2f)); g.drawRoundedRectangle({17.f,109.f,946.f,678.f},15,1);
        for(float x:{30.f,950.f}) for(float y:{122.f,774.f}) {
            g.setColour(juce::Colour(0xff111a15)); g.fillEllipse(x-4,y-4,8,8);
            g.setColour(juce::Colour(0xff646c5b)); g.drawLine(x-2,y+1,x+2,y-1,1);
        }
        g.setColour(juce::Colour(0xff101713)); g.fillRoundedRectangle(426,139,128,182,10);
        g.setColour(gold); g.setFont(juce::FontOptions(13.f));
        g.drawText(controls::modelName(shownModel),426,158,128,22,juce::Justification::centred);
        g.setFont(juce::FontOptions(36.f));
        g.drawText("COMP",426,193,128,54,juce::Justification::centred);
        g.setColour(muted); g.setFont(juce::FontOptions(10.f));
        g.drawText("STEREO",426,256,128,18,juce::Justification::centred);
        g.drawText((shownModel==0 && leftMeter.isExpansion())?"EXPANSION":"ENVELOPE GR",426,275,128,18,juce::Justification::centred);
        g.setColour(gold); g.setFont(juce::FontOptions(10.f));
        g.drawText("INPUT",48,327,62,26,juce::Justification::left);
        g.drawText("OUTPUT",600,327,65,26,juce::Justification::left);
        g.setColour(cream.withAlpha(.12f)); g.drawHorizontalLine(362,48,932);
        g.drawHorizontalLine(713,48,932);
        const auto columns=controls::columns(shownModel);
        const int spacing=columns==5?180:190,width=columns==5?164:174;
        const auto start=(980-(columns-1)*spacing-width)/2;
        g.setColour(gold); g.setFont(juce::FontOptions(11.f));
        const int rows=controls::twoRows(shownModel)?2:1;
        for(int row=0;row<rows;++row) for(int j=0;j<columns;++j)
            g.drawText(juce::String(controls::name(shownModel,controls::gridIndex(shownModel,row,j))).toUpperCase(),start+j*spacing,row==0?367:544,width,22,juce::Justification::centred);
        if(shownModel==0) {
            g.setColour(cream.withAlpha(.75f)); g.setFont(juce::FontOptions(10.f));
            g.drawText("LEFT: 100% EXPANSION",start+3*spacing,529,width,12,juce::Justification::centred);
            g.drawText("RIGHT: 100% COMPRESSION",start+3*spacing,542,width,12,juce::Justification::centred);
        }
        if(rows==2) { g.setColour(cream.withAlpha(.12f)); g.drawHorizontalLine(542,118,862); }
        else {
            g.setColour(cream.withAlpha(.1f)); g.drawHorizontalLine(555,138,842);
            g.setColour(gold); g.setFont(juce::FontOptions(16.f));
            g.drawText(controls::description(shownModel),100,580,780,28,juce::Justification::centred);
            g.setColour(cream.withAlpha(.65f)); g.setFont(juce::FontOptions(13.f));
            g.drawText("Original Airwindows dynamics. Independent studio interface.",100,615,780,24,juce::Justification::centred);
            g.drawText(controls::defaultsText(shownModel),100,647,780,24,juce::Justification::centred);
        }
        g.setColour(ink.withAlpha(.65f)); g.setFont(juce::FontOptions(11.f));
        g.drawText(controls::modelName(shownModel)+" by Airwindows  /  Independent studio edition",32,970,710,24,juce::Justification::left);
        g.drawText("STEREO  /  FLOAT / DOUBLE",700,970,248,24,juce::Justification::right);
    }
private:
    void updateModelVisibility() {
        linkToggle.setVisible(!blindVisible);
        for(size_t i=0;i<knobs.size();++i)
            knobs[i].setVisible(!blindVisible && i<static_cast<size_t>(controls::count(shownModel)));
    }

    void refreshComparison() {
        const auto isBlind=processor.isBlind();
        if(!visibilityReady || isBlind!=blindVisible) {
            blindVisible=isBlind;
            visibilityReady=true;
            tooltip.hideTip();
            for(auto* child:getChildren()) child->setVisible(isBlind==(child==&blindOne || child==&blindTwo || child==&reveal));
            updateModelVisibility();
            repaint();
        }
        if(isBlind) {
            const auto choice=processor.selectedBlindChoice();
            blindOne.setToggleState(choice==0,juce::dontSendNotification);
            blindTwo.setToggleState(choice==1,juce::dontSendNotification);
        }
        slotA.setEnabled(processor.hasComparison(0));
        slotB.setEnabled(processor.hasComparison(1));
        blindCompare.setEnabled(processor.hasComparison(0) && processor.hasComparison(1));
        slotA.setToggleState(processor.selectedComparison()==0,juce::dontSendNotification);
        slotB.setToggleState(processor.selectedComparison()==1,juce::dontSendNotification);
    }

    void bindModel(int model) {
        if(model==shownModel) return;
        gainLinkAttachment.reset();
        enableMatchAttachment.reset(); originalAttachment.reset();
        for(auto& attachment:attachments) attachment.reset();
        if(shownModel>=0) {
            processor.reductions[0].exchange(0); processor.reductions[1].exchange(0);
            lastMeterSequence=processor.meterSequence.load(std::memory_order_acquire);
        }
        shownModel=model;
        updateModelVisibility();
        leftMeter.setChannelName(model==3?"FIRE (MAX L/R)":"LEFT");
        rightMeter.setChannelName(model==3?"STONE (MAX L/R)":"RIGHT");
        targets.fill(0); for(auto& meter:ballistics) meter.reset();
        leftMeter.setReductionDb(0); rightMeter.setReductionDb(0);
        for(int i=0;i<controls::maxParameters;++i) {
            auto& slider=knobs[static_cast<size_t>(i)];
            if(i>=controls::count(model)) continue;
            slider.setName(controls::name(model,i));
            slider.setTooltip(juce::String(controls::tip(model,i))+" Double-click to reset.");
            attachments[static_cast<size_t>(i)]=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,controls::id(model,i),slider);
            slider.textFromValueFunction=[model,i](double v) { return controls::display(model,i,v); };
            slider.valueFromTextFunction=[model,i](const juce::String& text) { return controls::parse(model,i,text); };
            slider.setDoubleClickReturnValue(true,controls::defaultValue(model,i)); slider.updateText();
        }
        gainLinkAttachment=std::make_unique<GainLinkAttachment>(
            *processor.state.getParameter(controls::inputId(model)),
            *processor.state.getParameter(controls::outputId(model)),
            *processor.state.getParameter(controls::linkId(model)),inputSlider,outputSlider,linkToggle);
        enableMatchAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,controls::matchId(model),enableMatchButton);
        originalAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,controls::originalId(model),originalButton);
        refreshMatch(); resized(); repaint();
    }
    void refreshMatch() {
        const auto& match=processor.matches[static_cast<size_t>(shownModel)];
        const bool learned=match.learned.load();
        const bool active=processor.learning.load() && processor.learningModel.load()==shownModel;
        const float db=match.db.load();
        const auto trim=(db>=0?juce::String("+"):juce::String{})+juce::String(db,1)+" dB";
        matchReadout.setText(learned?"Match "+trim:"Match -- dB",juce::dontSendNotification);
        learnButton.setButtonText(active?"Finish Learning":"Learn Match");
        enableMatchButton.setButtonText(enableMatchButton.getToggleState()?"Match ON":"Match OFF");
        originalButton.setButtonText(originalButton.getToggleState()?"Listen: Original":"Listen: Processed");
        juce::String text;
        if(active) text=controls::modelName(shownModel)+" learning: "+juce::String(processor.progress.load(),1)+" / 15 s of audio";
        else if(processor.learnResult.load()==static_cast<int>(LoudnessMatch::Result::tooShort)) text="Not enough audio. Play at least 3 seconds and retry.";
        else if(processor.learnResult.load()==static_cast<int>(LoudnessMatch::Result::noOutput)) text="No measurable processed output. Check settings and retry.";
        else if(learned) {
            text="Input "+juce::String(match.inputLufs.load(),1)+" / Processed "+juce::String(match.outputLufs.load(),1)+" LUFS";
            if(std::abs(match.inputLufs.load()-match.outputLufs.load()-db)>.1f) text+=" | Gain capped at 24 dB";
            if(originalButton.getToggleState()) text+=" | Listening to original";
            else if(!enableMatchButton.getToggleState()) text+=" | Compensation disabled";
            else text+=" | Fixed gain applied";
        } else text="Play a representative section, then Learn Match for "+controls::modelName(shownModel)+".";
        matchStatus.setText(text,juce::dontSendNotification);
    }
    void timerCallback() override {
        if(sizeChoice.getSelectedId()!=processor.uiSize.load()) {
            sizeChoice.setSelectedId(processor.uiSize.load(),juce::dontSendNotification);
            if(sizeChanged) sizeChanged();
        }
        bindModel(processor.selectedModel());
        refreshComparison();
        const auto now=juce::Time::getMillisecondCounterHiRes();
        const auto elapsed=(now-lastMeterTime)*.001;
        lastMeterTime=now;
        clipPanel.update(elapsed);
        if(blindVisible) return;
        refreshMatch();
        const bool expansion=shownModel==0 && processor.state.getRawParameterValue(controls::id(0,3))->load()<=.499999f;
        if(leftMeter.isExpansion()!=expansion) {
            if(processor.meterExpansion.load()!=expansion) { processor.reductions[0].exchange(0); processor.reductions[1].exchange(0); }
            targets.fill(0); for(auto& meter:ballistics) meter.reset();
            leftMeter.setReductionDb(0); rightMeter.setReductionDb(0);
        }
        leftMeter.setExpansion(expansion); rightMeter.setExpansion(expansion);
        const auto sequence=processor.meterSequence.load(std::memory_order_acquire);
        if(sequence!=lastMeterSequence) {
            lastMeterSequence=sequence; idleSeconds=0;
            for(int c=0;c<2;++c) targets[static_cast<size_t>(c)]=processor.reductions[c].exchange(0,std::memory_order_relaxed);
        } else {
            idleSeconds+=elapsed;
            if(idleSeconds>processor.meterTimeoutSeconds.load(std::memory_order_relaxed)) targets.fill(0);
        }
        for(size_t c=0;c<2;++c) ballistics[c].advance(targets[c],elapsed);
        leftMeter.setReductionDb(ballistics[0].getReductionDb()); rightMeter.setReductionDb(ballistics[1].getReductionDb());
        repaint(48,139,884,183);
    }
    GainReductionMeter leftMeter{"LEFT"},rightMeter{"RIGHT"};
    CompProcessor& processor;
    style::Look look;
    ClipperPanel clipPanel;
    std::array<juce::Slider,controls::maxParameters> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>,controls::maxParameters> attachments;
    juce::Slider inputSlider,outputSlider;
    juce::ToggleButton linkToggle;
    std::unique_ptr<GainLinkAttachment> gainLinkAttachment;
    juce::ComboBox selector,sizeChoice;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> selectorAttachment;
    int shownModel=-1;
    juce::TextButton reset;
    juce::TextButton learnButton{"Learn Match"},resetMatchButton{"Reset Match"},enableMatchButton{"Match ON"},originalButton{"Listen: Processed"};
    juce::TextButton slotA{"A"},slotB{"B"},saveA{"Save A"},saveB{"Save B"};
    juce::TextButton blindCompare{"Blind Compare"},blindOne{"1"},blindTwo{"2"},reveal{"Reveal"};
    bool visibilityReady=false,blindVisible=false;
    juce::Label matchReadout,matchStatus;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableMatchAttachment,originalAttachment;
    juce::TooltipWindow tooltip{this,600};
    std::array<MeterBallistics,2> ballistics;
    std::array<float,2> targets{};
    uint32_t lastMeterSequence=0;
    double lastMeterTime=0,idleSeconds=0;
};
// Keep logical layout and hit testing together; host/HiDPI scaling remains independent.
class CompEditor final : public juce::AudioProcessorEditor {
public:
    explicit CompEditor(CompProcessor& p) : AudioProcessorEditor(p), processor(p), panel(p) {
        addAndMakeVisible(panel);
        setResizable(false,false);
        panel.sizeChanged=[this] { applySize(); };
        applySize();
    }
private:
    void applySize() {
        const float scale=processor.uiSize.load()==1?.75f:processor.uiSize.load()==3?1.25f:1.f;
        panel.setTransform(juce::AffineTransform::scale(scale));
        panel.setBounds(0,0,980,CompPanel::height);
        setSize(juce::roundToInt(980*scale),juce::roundToInt(CompPanel::height*scale));
    }
    CompProcessor& processor;
    CompPanel panel;
};
juce::AudioProcessorEditor* CompProcessor::createEditor() { return new CompEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompProcessor; }
