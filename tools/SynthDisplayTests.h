#pragma once
// This file is compiled only in the optional screenshot exporter. No desktop
// input is needed. Timers and attachments run against the actual processor.
namespace checks
{
using namespace juce;
struct Listener final : AudioProcessorListener
{
    int changes=0,starts=0,ends=0;
    void audioProcessorParameterChanged(AudioProcessor*,int,float) override {++changes;}
    void audioProcessorChanged(AudioProcessor*,const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin(AudioProcessor*,int) override {++starts;}
    void audioProcessorParameterChangeGestureEnd(AudioProcessor*,int) override {++ends;}
};
Component* find(Component& root,const String& id)
{
    if(root.getComponentID()==id)return &root;
    for(auto* child:root.getChildren())
        if(child->isVisible())
            if(auto* found=find(*child,id))return found;
    return nullptr;
}
bool drag(Component& graph,AudioProcessor& processor)
{
    Listener listener;
    processor.addListener(&listener);
    Point<float> start;
    auto event=[&](Point<float> pos,bool down=true)
    {
        return MouseEvent(Desktop::getInstance().getMainMouseSource(),pos,
            ModifierKeys(down?(int)ModifierKeys::leftButtonModifier:0),1,0,0,0,0,
            &graph,&graph,Time::getCurrentTime(),start,Time::getCurrentTime(),1,pos!=start);
    };
    const int step=8;
    for(int y=1;y<graph.getHeight() && !listener.changes;y+=step)
        for(int x=1;x<graph.getWidth() && !listener.changes;x+=step)
        {
            start={(float)x,(float)y};
            graph.mouseDown(event(start));
            const auto target=start+Point<float>(x<graph.getWidth()/2?27.f:-27.f,y<graph.getHeight()/2?21.f:-21.f);
            graph.mouseDrag(event(target));
            graph.mouseUp(event(target,false));
        }
    processor.removeListener(&listener);
    std::cout<<graph.getComponentID()<<" gestures="<<listener.starts<<" changes="<<listener.changes<<std::endl;
    return listener.changes>0 && listener.starts>0 && listener.starts==listener.ends;
}
bool exercise(AdvancedVSTiAudioProcessor& processor,AudioProcessorEditor& editor,const File& out)
{
    Component surface;
    surface.setBounds(-24000,-24000,editor.getWidth(),editor.getHeight());
    surface.setAlpha(0);
    surface.addToDesktop(ComponentPeer::windowIsTemporary | ComponentPeer::windowIgnoresMouseClicks
                         | ComponentPeer::windowIgnoresKeyPresses);
    surface.addAndMakeVisible(editor);
    surface.setVisible(true);
    AudioBuffer<float> buffer(2,512);
    int tick=0;
    const auto next=[&](int cycles)
    {
        for(int i=0;i<cycles;++i)
        {
            for(int b=0;b<4;++b)
            {
                MidiBuffer midi;
                if(b==0)
                {
                    midi.addEvent(MidiMessage::allNotesOff(1),0);
                    midi.addEvent(MidiMessage::noteOn(1,44+tick%20,.91f),20);
                    ++tick;
                }
                buffer.clear();
                processor.processBlock(buffer,midi);
            }
            Thread::sleep(46);
            Timer::callPendingTimersSynchronously();
        }
    };
    const bool virus=processor.apvts.getParameter("VXF1")!=nullptr;
    for(const auto* page:{"Effects","Vocal","Envelopes"})
    {
        if(String(page)=="Vocal" && !virus)continue;
        if(!choosePage(editor,page))return false;
        auto* graph=find(editor,String(page)=="Vocal"?"mutagen.vocal":
            String(page)=="Effects"?"mutagen.fx":"mutagen.envelope.AMP");
        if(!graph || !graph->isShowing())return false;
        const auto first=graph->createComponentSnapshot(graph->getLocalBounds());
        next(4);
        const auto second=graph->createComponentSnapshot(graph->getLocalBounds());
        int changed=0;
        for(int y=0;y<first.getHeight();++y)
            for(int x=0;x<first.getWidth();++x)
                changed+=first.getPixelAt(x,y)!=second.getPixelAt(x,y);
        std::cout<<page<<" animated pixels="<<changed<<std::endl;
        if(changed<12 || !writePng(editor.createComponentSnapshot(editor.getLocalBounds()),
                out.getChildFile(String(page)+".png")) || !drag(*graph,processor)) return false;
        if(String(page)=="Envelopes")
        {
            auto* filter=find(editor,"mutagen.envelope.FILT");
            if(!filter || !drag(*filter,processor))return false;
        }
        if(virus && String(page)=="Effects")
        {
            if (!choosePage(*graph,"FX"))return false;
            next(3);
            if (!writePng(editor.createComponentSnapshot(editor.getLocalBounds()),out.getChildFile("Insert.png"))
                || !drag(*graph,processor))return false;
        }
    }
    return true;
}
} // namespace checks
