#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Read-only gain-reduction display. It never feeds back into audio processing.
class GainReductionMeter final : public juce::Component {
public:
    explicit GainReductionMeter(juce::String channelName) : channel(std::move(channelName)) {
        setTitle("Gain reduction " + channel);
        setDescription("Native dynamics gain reduction in dB; excludes makeup gain, clipping, trims and LUFS compensation");
        setAccessible(true);
    }
    void setChannelName(juce::String name) { channel=std::move(name); setTitle("Gain reduction "+channel); repaint(); }
    void setExpansion(bool value) { expansion=value; setTitle((expansion?"Expansion ":"Gain reduction ")+channel); repaint(); }
    bool isExpansion() const { return expansion; }
    void setReductionDb(float value) { db=std::isfinite(value)?juce::jlimit(0.f,60.f,value):0.f; repaint(); }
    float getReductionDb() const { return db; }
    void paint(juce::Graphics& g) override {
        auto bounds=getLocalBounds().toFloat();
        g.setColour(juce::Colours::black.withAlpha(.4f));
        g.fillRoundedRectangle(bounds.reduced(1).translated(0,3),12);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff777d70),0,0,juce::Colour(0xff151b18),0,bounds.getHeight(),false));
        g.fillRoundedRectangle(bounds,12);
        auto face=bounds.reduced(7);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xfffff4cf),face.getCentreX(),face.getCentreY(),juce::Colour(0xffcfbb8b),face.getRight(),face.getBottom(),true));
        g.fillRoundedRectangle(face,7);
        juce::Graphics::ScopedSaveState clip(g); g.reduceClipRegion(face.toNearestInt());
        const float cx=bounds.getCentreX(),cy=bounds.getHeight()-25.f;
        const float radius=juce::jmin(bounds.getWidth()*.385f,bounds.getHeight()*.65f);
        auto angleFor=[](float value) { return juce::jmap(juce::jlimit(0.f,30.f,value),0.f,30.f,.98f,-.98f); };
        auto point=[cx,cy](float angle,float distance) { return juce::Point<float>{cx+std::sin(angle)*distance,cy-std::cos(angle)*distance}; };
        juce::Path arc; arc.addCentredArc(cx,cy,radius,radius,0,angleFor(30),angleFor(0),true);
        g.setColour(juce::Colour(0xff5a5141)); g.strokePath(arc,juce::PathStrokeType(1));
        for(int value=0;value<=30;value+=3) {
            const bool major=value%6==0 || value==3;
            const auto angle=angleFor(static_cast<float>(value));
            const auto a=point(angle,radius),b=point(angle,radius+(major?10.f:5.f));
            g.setColour(value>=24?juce::Colour(0xffa44f3e):juce::Colour(0xff514a3d));
            g.drawLine({a,b},major?1.3f:.7f);
            if(major) {
                const auto centre=point(angle,radius+22);
                g.setFont(juce::FontOptions(11.f));
                g.drawText(juce::String(value),juce::Rectangle<float>(28,16).withCentre(centre),juce::Justification::centred);
            }
        }
        g.setColour(juce::Colour(0xff706249)); g.setFont(juce::FontOptions(10.f));
        g.drawText(expansion?"EXPANSION / dB":"GAIN REDUCTION / dB",0,static_cast<int>(cy-46),getWidth(),16,juce::Justification::centred);
        g.setFont(juce::FontOptions(12.f).withStyle("Bold"));
        g.drawText(channel,0,static_cast<int>(cy-27),getWidth(),16,juce::Justification::centred);
        const auto tip=point(angleFor(db),radius+7);
        g.setColour(juce::Colours::black.withAlpha(.16f)); g.drawLine(cx+2,cy+2,tip.x+2,tip.y+2,3);
        g.setColour(juce::Colour(0xffad4234)); g.drawLine(cx,cy,tip.x,tip.y,2);
        g.setColour(juce::Colour(0xff484639)); g.fillEllipse(cx-6,cy-6,12,12);
        g.setColour(juce::Colour(0xffb6aa88)); g.fillEllipse(cx-2,cy-2,4,4);
        g.setColour(juce::Colour(0xff675941)); g.setFont(juce::FontOptions(10.f));
        g.drawText((db>=60?juce::String(">=60"):juce::String(db,1))+(expansion?" dB EXP":" dB GR"),getWidth()-118,getHeight()-28,101,15,juce::Justification::right);
        juce::Path reflection; reflection.addTriangle(face.getX(),face.getY(),face.getRight(),face.getY(),face.getX(),face.getY()+face.getHeight()*.42f);
        g.setColour(juce::Colours::white.withAlpha(.14f)); g.fillPath(reflection);
    }
private:
    juce::String channel;
    float db=0;
    bool expansion=false;
};
