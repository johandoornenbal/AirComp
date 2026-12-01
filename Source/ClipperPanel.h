#pragma once

class ClipperPanel final : public juce::Component {
public:
    ClipperPanel(juce::AudioProcessorValueTreeState& state,ClipWaveform& source)
        : feed(source), enabled(state,"clipEnabled",toggle), modeValue(*state.getRawParameterValue("clipMode")) {
        addAndMakeVisible(toggle);
        toggle.setTooltip("Enable Airwindows ADClip9 after input trim and before the compressor.");
        addAndMakeVisible(mode);
        mode.setName("ADClip9 Mode");
        mode.setColour(juce::ComboBox::backgroundColourId,style::ink);
        mode.setColour(juce::ComboBox::textColourId,style::gold);
        mode.setTooltip("Boosted Output keeps the Boost gain. Level-Matched Output drives with Match and takes that gain back out. Difference Only auditions the clipping residue using Boost.");
        auto* modeParameter=static_cast<juce::AudioParameterChoice*>(state.getParameter("clipMode"));
        mode.addItemList(modeParameter->choices,1);
        modeAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state,"clipMode",mode);
        const char* ids[]{"clipBoost","clipMatch","clipNoise","clipCeiling"};
        const char* hints[]{"Gain applied before clipping in Boosted Output and Difference Only modes (0 to 18 dB).",
                            "Drive in Level-Matched Output mode. ADClip9 applies this gain before clipping and removes the same gain after clipping.",
                            "Amount of Airwindows ADClip9's native clipping noise treatment.",
                            "Native ADClip9 ceiling. Lower values make clipping start sooner."};
        for(size_t i=0;i<knobs.size();++i) {
            auto& knob=knobs[i];
            addAndMakeVisible(knob);
            knob.setName(labels[i]);
            knob.setTooltip(hints[i]);
            knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            knob.setTextBoxStyle(juce::Slider::TextBoxBelow,false,64,20);
            knob.setDoubleClickReturnValue(true,state.getParameter(ids[i])->convertFrom0to1(state.getParameter(ids[i])->getDefaultValue()));
            attachments[i]=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state,ids[i],knob);
        }
        update(0);
        feed.observing.store(true,std::memory_order_relaxed);
    }
    ~ClipperPanel() override { feed.observing.store(false,std::memory_order_relaxed); }

    void update(double elapsed) {
        const auto selected=static_cast<ADClip9Engine::Mode>(juce::roundToInt(modeValue.load()));
        const bool matched=selected==ADClip9Engine::Mode::matched;
        knobs[0].setEnabled(!matched);
        knobs[1].setEnabled(matched);
        const bool active=toggle.getToggleState();
        const bool hadData=feed.drain([&](ClipWaveform::Column column) {
            if(active) {
                history[next]=column;
                next=(next+1)%history.size();
            }
        });
        if(hadData && active) idle=0;
        else idle+=elapsed;
        if(active!=wasActive || (idle>.4 && haveSignal)) {
            if(!active || !hadData) { history={}; haveSignal=false; }
            wasActive=active;
            repaint();
        }
        if(hadData && active) { haveSignal=true; repaint(); }
    }

    void resized() override {
        toggle.setBounds(181,14,100,26);
        mode.setBounds(741,13,183,25);
        for(size_t i=0;i<knobs.size();++i)
            knobs[i].setBounds(15+static_cast<int>(i)*71,64,66,86);
    }

    void paint(juce::Graphics& g) override {
        using namespace style;
        const juce::Colour teal{0xff7ac9b6}, removed{0xffec916b};
        g.setColour(ink); g.fillRoundedRectangle(getLocalBounds().toFloat(),16.f);
        g.setColour(cream); g.setFont(juce::FontOptions(20.f));
        g.drawText("ADClip9",24,13,135,28,juce::Justification::left);
        g.setColour(gold); g.setFont(juce::FontOptions(11.f));
        for(size_t i=0;i<knobs.size();++i)
            g.drawText(labels[i],15+static_cast<int>(i)*71,49,66,20,juce::Justification::centred);

        auto graph=juce::Rectangle<float>{308.f,44.f,616.f,104.f};
        g.setColour(juce::Colour{0xff101713}); g.fillRoundedRectangle(graph,6.f);
        graph=graph.reduced(8.f,5.f);
        g.setColour(cream.withAlpha(.12f));
        for(int i=0;i<=6;++i) {
            const auto x=graph.getX()+graph.getWidth()*static_cast<float>(i)/6.f;
            g.drawVerticalLine(juce::roundToInt(x),graph.getY(),graph.getBottom());
        }
        g.drawHorizontalLine(juce::roundToInt(graph.getCentreY()),graph.getX(),graph.getRight());
        auto key=[&](int x,int width,juce::Colour colour,const char* label) {
            g.setColour(colour); g.fillRoundedRectangle(static_cast<float>(x),24.f,13.f,3.f,1.f);
            g.drawText(label,x+20,15,width,21,juce::Justification::left);
        };
        key(308,98,cream.withAlpha(.68f),"Driven input");
        key(431,100,teal,"Clipped signal");
        key(561,140,removed,"Removed (difference)");
        g.setColour(gold);
        g.drawText("PRE-COMPRESSION",24,35,135,15,juce::Justification::left);
        if(!wasActive || !haveSignal) {
            g.setColour(cream.withAlpha(.55f));
            g.drawText(wasActive?"Waiting for audio":"Clipper bypassed",graph,juce::Justification::centred);
            return;
        }
        float scale=1.f;
        for(const auto& column:history)
            scale=std::max({scale,-column.driven.low,column.driven.high,-column.output.low,column.output.high,
                            -column.removed.low,column.removed.high});
        const float yScale=graph.getHeight()*.49f/scale;
        const auto dx=graph.getWidth()/static_cast<float>(history.size());
        for(size_t i=0;i<history.size();++i) {
            const auto& column=history[(next+i)%history.size()];
            const auto x=graph.getX()+dx*static_cast<float>(i);
            auto draw=[&](ClipWaveform::Range range,juce::Colour colour,float thickness) {
                g.setColour(colour);
                g.drawLine(x,graph.getCentreY()-range.high*yScale,x,graph.getCentreY()-range.low*yScale+.85f,thickness);
            };
            draw(column.driven,cream.withAlpha(.43f),dx);
            draw(column.output,teal.withAlpha(.8f),dx*.74f);
            draw(column.removed,removed,dx*.65f);
        }
    }

private:
    ClipWaveform& feed;
    juce::ToggleButton toggle{"Enable"};
    juce::AudioProcessorValueTreeState::ButtonAttachment enabled;
    const std::atomic<float>& modeValue;
    juce::ComboBox mode;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment;
    std::array<juce::Slider,4> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>,4> attachments;
    const std::array<const char*,4> labels{"BOOST","MATCH","NOISE","CEILING"};
    std::array<ClipWaveform::Column,384> history{};
    size_t next=0;
    double idle=0;
    bool wasActive=false,haveSignal=false;
};
