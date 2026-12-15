#pragma once
// Stroke geometry is expressed in a 16-unit square, scaled by JUCE at display DPI.
namespace mutagenIcons
{
using namespace juce;
enum class Symbol { none, play, stop, record, loop, metro, keys, faders, fit, restore, sliders,
                    transport, note, wave, filter, envelope, motion, layers, grid, arp, fx, power, random };
inline Symbol forCaption(const String& s)
{
    if (s=="Play") return Symbol::play;
    if (s=="Stop") return Symbol::stop;
    if (s=="Rec") return Symbol::record;
    if (s=="Loop") return Symbol::loop;
    if (s=="Metro") return Symbol::metro;
    if (s=="MIDI In" || s=="Instrument" || s=="Open instrument") return Symbol::keys;
    if (s=="Details") return Symbol::sliders;
    if (s=="Compose") return Symbol::note;
    if (s.startsWith("Transport")) return Symbol::transport;
    if (s.startsWith("Mixer")) return Symbol::faders;
    if (s.startsWith("Fit Song")) return Symbol::fit;
    if (s.startsWith("Restore")) return Symbol::restore;
    if (s=="Generate Audio" || s=="Oscillators") return Symbol::wave;
    if (s=="Effects") return Symbol::fx;
    if (s=="Envelopes") return Symbol::envelope;
    if (s=="Motion" || s=="LFOs") return Symbol::motion;
    if (s=="Voices") return Symbol::layers;
    if (s=="Filters") return Symbol::filter;
    if (s=="Matrix") return Symbol::grid;
    if (s=="Arpeggiator") return Symbol::arp;
    if (s=="Random") return Symbol::random;
    return Symbol::none;
}
inline void draw(Graphics& g,Symbol shape,Rectangle<float> area,Colour colour)
{
    if (shape==Symbol::none || area.isEmpty()) return;
    Graphics::ScopedSaveState state(g);
    auto scale=jmin(area.getWidth(),area.getHeight())/16.f;
    g.addTransform(AffineTransform::scale(scale).translated(area.getCentreX()-scale*8,area.getCentreY()-scale*8));
    g.setColour(colour);
    auto line=[&](float a,float b,float c,float d){g.drawLine(a,b,c,d,1.6f);};
    auto box=[&](float a,float b,float w,float h){g.fillRoundedRectangle(a,b,w,h,.65f);};
    Path p;
    auto path=[&]{g.strokePath(p,PathStrokeType(1.6f,PathStrokeType::curved,PathStrokeType::rounded));};
    switch(shape)
    {
        case Symbol::play: p.addTriangle(3,1.2f,14,8,3,14.8f);g.fillPath(p);break;
        case Symbol::record: g.fillEllipse(2.f,2.f,12.f,12.f);break;
        case Symbol::stop: box(2,2,12,12);break;
        case Symbol::keys:
            g.drawRoundedRectangle(.8f,2.5f,14.4f,11,1.5f,1.45f);
            for(float x:{4.5f,8.f,11.5f}){box(x-1,3,2,6);g.drawLine(x,9,x,13,1.f);}break;
        case Symbol::faders:
        case Symbol::sliders:
            if(shape==Symbol::sliders)g.addTransform(AffineTransform::rotation(MathConstants<float>::halfPi,8,8));
            for(int i=0;i<3;++i){float x=3.f+i*5.f;line(x,1,x,15);box(x-2,1.f+(i*7)%10,4,4);}break;
        case Symbol::transport: box(1,3,2,10);p.addTriangle(5,3,12,8,5,13);g.fillPath(p);box(13,3,2,10);break;
        case Symbol::loop:
            p.startNewSubPath(2,7);p.quadraticTo(2,4,5,4);p.lineTo(13,4);p.lineTo(10.5f,1.6f);
            p.startNewSubPath(14,9);p.quadraticTo(14,12,11,12);p.lineTo(3,12);p.lineTo(5.5f,14.4f);path();break;
        case Symbol::metro:
            p.startNewSubPath(6,2);p.lineTo(9,2);p.lineTo(12,14);p.lineTo(2,14);p.closeSubPath();path();
            line(7,12,14,3);box(10,5,4,2.5f);break;
        case Symbol::note:
            g.fillEllipse(1.f,10.f,6.f,5.f);g.fillEllipse(9.f,8.f,6.f,5.f);
            line(6,12,6,4);line(14,10,14,2);line(5.2f,4,14.8f,2);break;
        case Symbol::fit:
            for(float x:{2.f,14.f})for(float y:{2.f,14.f}){line(x,y,x+(x<8?4:-4),y);line(x,y,x,y+(y<8?4:-4));}break;
        case Symbol::restore:
            g.drawRoundedRectangle(1.5f,5.f,10,9.5f,1,1.5f);
            p.startNewSubPath(5,2);p.lineTo(14,2);p.lineTo(14,11);path();break;
        case Symbol::wave:
            for (int i=0;i<5;++i){const float h=std::array<float,5>{3,6,4,7,2}[(size_t)i];box(1+i*3.f,8-h,1.7f,h*2);}break;
        case Symbol::filter:
            p.startNewSubPath(1,4);p.lineTo(6,4);p.lineTo(8,2);p.lineTo(14,14);path();break;
        case Symbol::envelope:
            p.startNewSubPath(1,14);p.lineTo(4,2);p.lineTo(7,7);p.lineTo(11,7);p.lineTo(15,14);path();break;
        case Symbol::motion:
            p.startNewSubPath(1,8);p.cubicTo(3,-7,6,3,8,8);p.cubicTo(10,14,13,21,15,8);path();break;
        case Symbol::layers:
            for(float y:{5.f,9.f,13.f}){line(1,y-2,8,y+1);line(8,y+1,15,y-2);}line(1,3,8,.5f);line(8,.5f,15,3);break;
        case Symbol::grid:
            for(int i=0;i<9;++i)box(1.f+5*(i%3),1.f+5*(i/3),3.5f,3.5f);break;
        case Symbol::arp: for(int i=0;i<4;++i)box(i*4.f,12.f-i*3.f,3.5f,2.7f);break;
        case Symbol::fx:
            for(int i=0;i<3;++i){const float x=3.f+i*5;line(x,2+i*2.f,x,14-i*2.f);}break;
        case Symbol::power:
            p.addCentredArc(8,8.5f,6,6,0,.7f,5.58f,true);path();line(8,.5f,8,8.5f);break;
        case Symbol::random:
            g.drawRoundedRectangle(1.5f,1.5f,13,13,3,1.6f);
            for (float x:{5.f,11.f})for(float y:{5.f,11.f})g.fillEllipse(x-1,y-1,2.f,2.f);
            g.fillEllipse(7.f,7.f,2.f,2.f);break;
        default:break;
    }
}
inline bool buttonText(Graphics& g, TextButton& b, const Font& font, bool down)
{
    const auto str=b.getButtonText();
    const auto icon=forCaption(str);
    if(icon==Symbol::none || b.getWidth()<42) return false;
    const bool enabled=b.isEnabled();
    auto colour=b.findColour(b.getToggleState()?TextButton::textColourOnId:TextButton::textColourOffId).withMultipliedAlpha(enabled?1.f:.48f);
    auto accent=colour;
    if (enabled && !b.getToggleState())
    {
        if (icon==Symbol::play) accent=Colour(0xff7ee9b2);
        if (icon==Symbol::record || icon==Symbol::stop) accent=Colour(0xffff817a);
        if (icon==Symbol::keys || icon==Symbol::faders) accent=Colour(0xff95d9ee);
    }
    const int side=jlimit(10,15,b.getHeight()-11);
    const int gap=b.getWidth()<56 ? 2:5;
    auto bounds=b.getLocalBounds().reduced(3,0).translated(0,down?1:0);
    const int ideal=roundToInt(GlyphArrangement::getStringWidth(font,str))+side+gap+1;
    if (ideal > bounds.getWidth()*1.23f) return false;
    bounds=bounds.withSizeKeepingCentre(jmin(ideal,bounds.getWidth()),bounds.getHeight());
    draw(g,icon,bounds.removeFromLeft(side).toFloat(),accent);
    bounds.removeFromLeft(gap);
    g.setColour(colour);g.setFont(font);g.drawFittedText(str,bounds,Justification::centred,1,.78f);
    return true;
}
}
