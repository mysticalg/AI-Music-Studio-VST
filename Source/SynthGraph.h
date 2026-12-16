#pragma once

// Included in the editor's anonymous namespace. Only the visible page drains
// the processor's stereo feed. All transforms and display work stay in the UI.
struct SynthGraph final : Component, SettableTooltipClient
{
    using Param=RangedAudioParameter;
    using Area=Rectangle<float>;
    using PointF=Point<float>;
    struct Handle
    {
        Param* x; Param* y; Param* wheel;
        String label;
        PointF point;
        Area area;
        bool logarithmic;
    };
    Processor& processor;
    Colour accent;
    bool vocal,advanced,eq=false;
    TextButton tone{"EQ"},effects{"FX"};
    Array<Handle> handles;
    Handle drag {};
    bool dragging=false;
    PointF origin;
    int hover=-1;
    static constexpr int block=2048;
    using Spectrum=std::array<float,block/2+1>;
    dsp::FFT fft{11};
    dsp::WindowingFunction<float> window{block,dsp::WindowingFunction<float>::hann,true};
    std::array<std::array<float,2>,block> samples {};
    std::array<float,block*2> bins {};
    Spectrum energy{},db{};
    int writeAt=0;
    float rate=44100.f;
    std::array<float,2> peaks {};

    SynthGraph (Processor& p,Colour col,bool isVocal)
        : processor(p),accent(col),vocal(isVocal),advanced(p.apvts.getParameter("MIDEQFREQ")!=nullptr)
    {
        setName(vocal?"Formant spectrum":"Synth effects display");
        setComponentID(vocal?"mutagen.vocal":"mutagen.fx");
        setTooltip("Drag a dot to edit. Hold Shift for fine changes. Scroll to adjust the third control and double-click to reset.");
        db.fill(-96.f);
        if(advanced && !vocal)
        {
            addAndMakeVisible(tone);
            addAndMakeVisible(effects);
            effects.onClick=[this] {select(false);};
            tone.onClick=[this] {select(true);};
            select(true);
        }
    }
    ~SynthGraph() override {finish();}
    void select(bool tonal)
    {
        finish();
        eq=tonal;
        effects.setToggleState(!eq,dontSendNotification);
        tone.setToggleState(eq,dontSendNotification);
        hover=-1;
        repaint();
    }
    void resized() override
    {
        const int half=(getHeight()-8)/2;
        effects.setBounds(0,2,43,half);
        tone.setBounds(0,half+6,43,half);
    }
    Param* find(const String& id) const {return processor.apvts.getParameter(id);}
    void refresh()
    {
        auto& feed=processor.editorFeed;
        const int n=feed.fifo.getNumReady();
        rate=(float)jmax(1000,feed.rate.load(std::memory_order_relaxed));
        for(auto& peak:peaks)peak*=.68f;
        if(n>0)
        {
            {
                const auto data=feed.fifo.read(n);
                data.forEach([&](int i) {
                    auto frame=feed.data[(size_t)i];
                    samples[(size_t)writeAt]=frame;
                    for(int k=0;k<2;++k)
                        peaks[(size_t)k]=jmax(peaks[(size_t)k],std::abs(frame[(size_t)k]));
                    writeAt=(writeAt+1)&(block-1);
                });
            }
            energy.fill(0);
            for(size_t c=0;c<2;++c)
            {
                for(int i=0;i<block;++i)
                    bins[(size_t)i]=samples[(size_t)((writeAt+i)&(block-1))][c];
                std::fill(bins.begin()+block,bins.end(),0.f);
                window.multiplyWithWindowingTable(bins.data(),block);
                fft.performFrequencyOnlyForwardTransform(bins.data(),true);
                for(size_t i=0;i<energy.size();++i)energy[i]+=bins[i]*bins[i];
            }
            for(size_t i=0;i<db.size();++i)
                db[i]=jmax(db[i]-1.65f,Decibels::gainToDecibels(std::sqrt(2.f*energy[i])/block,-96.f));
        }
        else
            for(auto& value:db)value=jmax(-96.f,value-3.7f);
        repaint();
    }
    static float actual(const Param* p)
    {
        return p?p->convertFrom0to1(p->getValue()):0.f;
    }
    float logPoint(float hz) const
    {
        const float lo=vocal?100.f:30.f, hi=vocal?8000.f:17000.f;
        return std::log(jlimit(lo,hi,hz)/lo)/std::log(hi/lo);
    }
    float logFrequency(float x) const {return vocal?100.f*std::pow(80.f,x):30.f*std::pow(17000.f/30.f,x);}
    void add(Area r,Param* x,Param* y,Param* z,String label,bool log=false)
    {
        if(!y)return;
        const float u=x?(log?logPoint(actual(x)):x->getValue()):.5f;
        handles.add(Handle{x,y,z,label,{r.getX()+u*r.getWidth(),r.getBottom()-y->getValue()*r.getHeight()},r,log});
    }
    void scope(Graphics& g,Area r)
    {
        Path line;
        const float step=1.f/jmax(1.f,r.getWidth());
        for(int i=0;i<=(int)r.getWidth();++i)
        {
            const float f=logFrequency(i*step)*block/rate;
            const auto k=jlimit(0,block/2-1,(int)f);
            const int end=jlimit(k,block/2,(int)(logFrequency((i+1)*step)*block/rate));
            auto value=jmap(jlimit(0.f,1.f,f-k),db[(size_t)k],db[(size_t)k+1]);
            for (int bin=k+1;bin<=end;++bin)value=jmax(value,db[(size_t)bin]);
            const auto point=PointF(r.getX()+i,r.getBottom()-r.getHeight()*jlimit(0.f,1.f,1.f+value/84.f));
            if(i==0)line.startNewSubPath(point);else line.lineTo(point);
        }
        g.setColour(Colour(0xff63e7cd));
        g.strokePath(line,PathStrokeType(1.25f));
        line.lineTo(r.getBottomRight());line.lineTo(r.getBottomLeft());line.closeSubPath();
        g.setGradientFill(ColourGradient(Colour(0x7163e7cd),0,r.getY(),Colour(0x0963e7cd),0,r.getBottom(),false));
        g.fillPath(line);
        for(float hz:{100.f,500.f,1000.f,2000.f,5000.f,10000.f})
        {
            if(vocal && hz>8000.f)continue;
            const auto x=r.getX()+logPoint(hz)*r.getWidth();
            g.setColour(edge.withAlpha(.76f));g.drawVerticalLine(roundToInt(x),r.getY(),r.getBottom());
            const String caption=hz<1000?String((int)hz):String((int)hz/1000)+"k";
            drawCaption(g,Rect(28,13).withCentre({roundToInt(x),roundToInt(r.getBottom())+8}),
                        caption,10.f,muted,Justification::centred);
        }
        if(vocal)
        {
            if(actual(find("VXMODE"))>.5f)
                for(int i=1;i<=4;++i)
                    add(r,find("VXF"+String(i)),find("VXG"+String(i)),find("VXQ"),"F"+String(i),true);
            else
                add(r,find("VXVOWEL"),find("VXMIX"),find("VXQ"),"V",false);
        }
        else
        {
            for(auto name:{"LOW","MID","HIGH"})
            {
                const auto id=String(name)+"EQ";
                add(r,find(id+"FREQ"),find(id+"GAIN"),find(id+"Q"),id.substring(0,1),true);
            }
        }
        if(!handles.isEmpty())
        {
            const float axis=vocal && handles.size()>1?1.f/3.f:.5f;
            g.setColour(accent.withAlpha(.4f));g.drawHorizontalLine(roundToInt(r.getY()+axis*r.getHeight()),r.getX(),r.getRight());
        }
    }
    void insert(Graphics& g,Area r,int i)
    {
        Param* h=nullptr;Param* v=nullptr;Param* wheel=nullptr;
        String label, hint;
        if(i==0)
        {
            h=find("FXINTENSITY");v=find("FXMIX");wheel=find("FXRATE");label="I";
            hint="Insert    Depth / mix";
        }
        else if(i==1)
        {
            h=find("DELAYTIME");v=find("DELAYFEEDBACK");wheel=find("DELAYSEND");label="D";
            hint="Delay    Time / feedback";
        }
        else
        {
            h=find("REVERBTIME");v=find("REVERBMIX");wheel=find("REVERBDAMP");label="R";
            hint=h?"Reverb    Time / mix":"Reverb    Mix";
        }
        drawCaption(g,r.removeFromTop(16).toNearestInt(),hint,12.f,ink,Justification::centred,true);
        r=r.reduced(13,10);
        if(!v)return;
        add(r,h,v,wheel,label);
        auto point=handles.getLast().point;
        g.setColour(edge);
        g.drawLine(r.getX(),r.getCentreY(),r.getRight(),r.getCentreY());
        g.drawLine(r.getCentreX(),r.getY(),r.getCentreX(),r.getBottom());
        const float signal=jlimit(0.f,1.f,1.f+Decibels::gainToDecibels(jmax(peaks[0],peaks[1]))/54.f);
        const auto tint=i==1?Colour(0xfff5b66f):Colour(0xff73dfd4);
        if(i==0)
        {
            for(int k=0;k<64;++k)
            {
                const float height=jlimit(0.f,1.f,1.f+db[(size_t)(1+k*k/6)]/84.f)*r.getHeight();
                g.setColour(tint.withAlpha(.4f));g.fillRect(r.getX()+k*r.getWidth()/64.f,r.getBottom()-height,r.getWidth()/82.f,height);
            }
        }
        else if(i==1)
        {
            const float interval=actual(h)*r.getWidth()/2.4f;
            for(int k=0;k<25 && k*interval<r.getWidth();++k)
            {
                const float amplitude=r.getHeight()*(.28f+.72f*signal)*std::pow(actual(v),(float)k);
                g.setColour(tint.withAlpha(.7f));
                g.fillRoundedRectangle(r.getX()+k*interval,r.getBottom()-amplitude,3.f,amplitude,1.5f);
            }
        }
        else
        {
            for(int k=6;k>=0;--k)
            {
                const float shift=.055f*k;
                Path tail;
                const auto base=r.getBottom()-r.getHeight()*shift;
                const auto length=h?actual(h):.6f;
                for(int j=0;j<75;++j)
                {
                    const auto u=j/74.f;
                    const auto y=base-.62f*r.getHeight()*(.44f+.56f*signal)*std::exp(-u*3.f/(length+.01f));
                    const auto x=r.getX()+r.getWidth()*(shift*.64f+u*.78f);
                    if(j==0)tail.startNewSubPath(x,y);else tail.lineTo(x,y);
                }
                g.setColour(tint.withAlpha(.85f-.10f*k));g.strokePath(tail,PathStrokeType(1.2f));
            }
        }
        g.setColour(accent.withAlpha(.48f));
        g.drawLine(point.x,r.getY(),point.x,r.getBottom());g.drawHorizontalLine(roundToInt(point.y),r.getX(),r.getRight());
    }
    void paint(Graphics& g) override
    {
        auto r=getLocalBounds();
        if(advanced && !vocal)r.removeFromLeft(52);
        sheet(g,r,dark,edge,4);
        handles.clearQuick();
        if(vocal||eq)
        {
            const bool manual=vocal && actual(find("VXMODE"))>.5f;
            const auto area=r.removeFromTop(16).reduced(12,0);
            const String hint=manual?"Drag F1-F4    Frequency / level     Wheel for focus":
                             vocal?"Drag V    Vowel / mix     Wheel for focus":"Drag L M H    Frequency / gain     Wheel for Q";
            drawCaption(g,area,hint,11.8f,ink,Justification::centredLeft,true);
            drawCaption(g,area,"OUTPUT   /   Hz",11.f,Colour(0xff76e3cb),Justification::centredRight,true);
            scope(g,r.toFloat().withTrimmedBottom(15).reduced(18,5));
        }
        else
        {
            const auto w=r.getWidth()/3;
            for(int i=0;i<3;++i)
            {
                if(i) {g.setColour(edge);g.drawVerticalLine(r.getX(),6.f,getHeight()-6.f);}
                insert(g,r.removeFromLeft(w).toFloat(),i);
            }
        }
        for(int i=0;i<handles.size();++i)
        {
            const auto& node=handles.getReference(i);
            auto circle=Rectangle<float>(17,17).withCentre(node.point);
            g.setColour(dark);g.fillEllipse(circle.expanded(1.8f));
            g.setColour((dragging && node.y==drag.y)||i==hover?ink:accent);
            g.fillEllipse(circle);
            drawCaption(g,circle.toNearestInt(),node.label,11.5f,dark,Justification::centred,true);
        }
    }
    int nearest(PointF p) const
    {
        int best=-1;
        float d=21;
        for(int i=0;i<handles.size();++i)
        {
            const float distance=p.getDistanceFrom(handles.getReference(i).point);
            if(distance<d) {best=i;d=distance;}
        }
        return best;
    }
    void finish()
    {
        if(!dragging)return;
        for(auto* p:{drag.x,drag.y})if(p)p->endChangeGesture();
        dragging=false;
    }
    void mouseMove(const MouseEvent& e) override
    {
        hover=nearest(e.position);
        setMouseCursor(hover>=0?MouseCursor::DraggingHandCursor:MouseCursor::NormalCursor);
        repaint();
    }
    void mouseExit(const MouseEvent&) override {hover=-1;repaint();}
    void mouseDown(const MouseEvent& e) override
    {
        finish();
        const int i=nearest(e.position);
        if(i<0)return;
        drag=handles.getReference(i);
        dragging=true;
        origin=drag.point;
        for(auto* param:{drag.x,drag.y})if(param)
        {
            param->beginChangeGesture();
            if(e.getNumberOfClicks()>1)param->setValueNotifyingHost(param->getDefaultValue());
        }
        if(e.getNumberOfClicks()>1)finish();
        repaint();
    }
    void mouseDrag(const MouseEvent& e) override
    {
        if(!dragging)return;
        const auto pt=origin+e.getOffsetFromDragStart().toFloat()*(e.mods.isShiftDown()?.12f:1.f);
        const auto u=jlimit(0.f,1.f,(pt.x-drag.area.getX())/drag.area.getWidth());
        const auto v=jlimit(0.f,1.f,(drag.area.getBottom()-pt.y)/drag.area.getHeight());
        if(drag.x)drag.x->setValueNotifyingHost(drag.logarithmic?drag.x->convertTo0to1(logFrequency(u)):u);
        drag.y->setValueNotifyingHost(v);
        repaint();
    }
    void mouseUp(const MouseEvent&) override {finish();repaint();}
    void mouseWheelMove(const MouseEvent& e,const MouseWheelDetails& wheel) override
    {
        const int i=nearest(e.position);
        if(i<0)return;
        auto* p=handles.getReference(i).wheel;
        if(!p)return;
        p->beginChangeGesture();
        p->setValueNotifyingHost(jlimit(0.f,1.f,p->getValue()+wheel.deltaY*(e.mods.isShiftDown()?.04f:.25f)));
        p->endChangeGesture();
        repaint();
    }
};
