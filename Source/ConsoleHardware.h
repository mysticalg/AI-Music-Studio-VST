#pragma once
#include <BinaryData.h>
#include "StudioIcons.h"

// The hardware artwork is shared by controls within a module. Only access this
// cache on the UI thread. No image decoding happens during plug-in preparation.
namespace mutagenConsole
{
using namespace juce;
struct Hardware
{
    Image dial,button,plate,cap,sideways;
    void prepare()
    {
        if (dial.isValid()) return;
        auto atlas = ImageFileFormat::loadFrom(BinaryData::Hardware_png, BinaryData::Hardware_pngSize);
        dial = atlas.getClippedImage({57,63,505,550}).rescaled(160,174,Graphics::highResamplingQuality);
        button = atlas.getClippedImage({625,201,597,253}).rescaled(240,102,Graphics::highResamplingQuality);
        plate = atlas.getClippedImage({636,652,574,552}).rescaled(300,290,Graphics::highResamplingQuality);
        cap = atlas.getClippedImage({80,794,454,327}).rescaled(104,75,Graphics::highResamplingQuality);
        // Software-backed resources must not hold a Direct2D context across VST module unload.
        const SoftwareImageType cpu;
        dial=cpu.convert(dial);
        button=cpu.convert(button);
        plate=cpu.convert(plate);
        cap=cpu.convert(cap);
        sideways = Image(Image::ARGB,75,104,true,cpu);
        Graphics rotate(sideways);
        rotate.drawImageTransformed(cap,AffineTransform::rotation(MathConstants<float>::halfPi).translated(75.f,0.f));
    }
};
inline SharedResourcePointer<Hardware> assets()
{
    SharedResourcePointer<Hardware> atlas;
    atlas->prepare();
    return atlas;
}

// Preserve corner radii, bevels and screw heads even on very wide controls.
inline void frame(Graphics& g, Rectangle<int> b, const Image& image, int src, int pad)
{
    if (b.isEmpty() || !g.clipRegionIntersects(b)) return;
    pad = jmin(pad, b.getWidth()/2, b.getHeight()/2);
    int x[] = {b.getX(),b.getX()+pad,b.getRight()-pad,b.getRight()};
    int y[] = {b.getY(),b.getY()+pad,b.getBottom()-pad,b.getBottom()};
    int u[] = {0,src,image.getWidth()-src,image.getWidth()};
    int v[] = {0,src,image.getHeight()-src,image.getHeight()};
    for(int j=0;j<3;++j)
        for(int i=0;i<3;++i)
            if (x[i+1]>x[i] && y[j+1]>y[j])
                g.drawImage(image,x[i],y[j],x[i+1]-x[i],y[j+1]-y[j],u[i],v[j],u[i+1]-u[i],v[j+1]-v[j]);
}

inline void panel(Graphics& g, Rectangle<int> b, float opacity=.65f)
{
    Graphics::ScopedSaveState saved(g);
    g.setOpacity(opacity);
    frame(g,b,assets()->plate,34,16);
}

inline void press(Graphics& g, Rectangle<int> b, Colour tint, bool active, bool hot, bool pressed)
{
    if (b.isEmpty()) return;
    Graphics::ScopedSaveState saved(g);
    g.setColour(Colours::black.withAlpha(.65f));
    g.fillRoundedRectangle(b.toFloat().reduced(.5f),5.f);
    if (pressed) b.removeFromTop(2);
    g.setOpacity(1.f);
    frame(g,b,assets()->button,22, jlimit(4,11,b.getHeight()/4));
    auto face=b.reduced(2).toFloat();
    if (active || hot || pressed)
    {
        g.setColour(tint.withAlpha(pressed?.50f:active?.32f:.12f));
        g.fillRoundedRectangle(face,4.f);
        g.setColour(tint.withAlpha(active?.95f:.70f));
        g.drawRoundedRectangle(face,4.f,1.2f);
    }
}

inline void knob(Graphics& g, float cx, float cy, float r, float angle, Colour mark)
{
    Graphics::ScopedSaveState saved(g);
    g.setColour(Colours::black.withAlpha(.65f));
    g.fillEllipse(cx-r-1,cy-r+1,2*r+2,2*r+3);
    g.setOpacity(1.f);
    g.drawImage(assets()->dial, {cx-r,cy-r,2*r,2.17f*r}, RectanglePlacement::stretchToFit);
    const float dx=std::sin(angle)*r,dy=-std::cos(angle)*r;
    const float width=jlimit(1.6f,3.f,r*.095f);
    Line<float> indicator(cx+dx*.32f,cy+dy*.32f-.035f*r,cx+dx*.83f,cy+dy*.83f-.035f*r);
    g.setColour(Colours::black.withAlpha(.87f)); g.drawLine(indicator,width+1.7f);
    g.setColour(mark);g.drawLine(indicator,width);
}

struct Feel : LookAndFeel_V4
{
    using LookAndFeel_V4::LookAndFeel_V4;
    // Release all bitmaps with the last editor, before the hosting DLL is unloaded.
    SharedResourcePointer<Hardware> artwork;
    void drawButtonText(Graphics& g,TextButton& b,bool over,bool down) override
    {
        if (!mutagenIcons::buttonText(g,b,getTextButtonFont(b,b.getHeight()),down))
            LookAndFeel_V4::drawButtonText(g,b,over,down);
    }
    void drawButtonBackground(Graphics& g, Button& b, const Colour& base, bool hover,bool down) override
    {
        const bool state = b.getToggleState();
        auto tint = base.getSaturation() > .29f ? base.brighter(.18f) : Colour(0xff71dccf);
        press(g,b.getLocalBounds(),tint,state || base.getSaturation()>.52f,hover,down);
    }

    void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float pos,float start,float end,Slider& s) override
    {
        const float r = jmin(w,h)*.45f;
        if(r<4) return;
        const float cx=x+w*.5f,cy=y+h*.48f,angle=start+(end-start)*pos;
        Path range; range.addCentredArc(cx,cy,r,r,0.f,start,end,true);
        g.setColour(Colour(0xff11161a));g.strokePath(range,PathStrokeType(3.f));
        Path value; value.addCentredArc(cx,cy,r,r,0.f,s.getMinimum()<0 ? (start+end)*.5f : start,angle,true);
        g.setColour(s.findColour(Slider::rotarySliderFillColourId));g.strokePath(value,PathStrokeType(2.1f));
        knob(g,cx,cy,r-2,angle,Colours::white);
    }

    void drawLinearSlider(Graphics& g,int x,int y,int w,int h,float pos,float minimum,float maximum,
                          Slider::SliderStyle style,Slider& s) override
    {
        if (style!=Slider::LinearVertical && style!=Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider(g,x,y,w,h,pos,minimum,maximum,style,s);
            return;
        }
        Graphics::ScopedSaveState saved(g);
        const bool vertical=s.isVertical();
        const float cx=x+w*.5f,cy=y+h*.5f;
        const auto track=vertical ? Rectangle<float>(cx-2.5f,(float)y,5.f,(float)h)
                                  : Rectangle<float>((float)x,cy-2.f,(float)w,4.f);
        g.setColour(Colour(0xff525860));g.fillRoundedRectangle(track.expanded(1.f),3);
        g.setColour(Colour(0xff090b0e));g.fillRoundedRectangle(track,2);
        if (vertical && w>=24 && h>64)
        {
            for (int i=0;i<=24;++i)
            {
                const float offset = (float)y+i*h/24.f;
                g.setColour(Colour(i%4==0 ? 0xffa5b0b4 : 0xff676e79));
                const float d=i%4==0 ? 12.f:9.f;
                g.drawLine(cx-d,offset,cx-5,offset);
                g.drawLine(cx+5,offset,cx+d,offset);
            }
        }
        auto filled=track.reduced(1);
        if(vertical) filled.setTop(pos); else filled.setRight(pos);
        g.setColour(s.findColour(Slider::trackColourId)); g.fillRoundedRectangle(filled,1);
        const float across = vertical ? jlimit(12.f,34.f,w*.86f) : jlimit(10.f,22.f,h*1.f);
        const auto dest = vertical ? Rectangle<float>(across,across*.72f).withCentre({cx,pos})
                                   : Rectangle<float>(across*.72f,across).withCentre({pos,cy});
        g.setOpacity(s.isEnabled()?1.f:.4f);
        g.drawImage(vertical ? assets()->cap : assets()->sideways,dest,RectanglePlacement::stretchToFit);
    }
};
}
