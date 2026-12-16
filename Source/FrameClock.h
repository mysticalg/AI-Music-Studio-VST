#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <functional>
#include <optional>

namespace mutagen::ui
{
// Limit high-refresh displays without dividing 75 or 144 Hz down to an
// arbitrary lower rate. All timestamps are in milliseconds.
struct FramePacer
{
    static constexpr double period = 1000.0/60.;
    double next = 0, previous = -1000.;

    bool due(double now) noexcept
    {
        if (!std::isfinite(now)) return false;
        if (now < previous || now-previous > period*3.) next = now;
        if (now + 1.0 < next) return false;
        previous = now;
        // Carry fractional frame time across high-refresh displays.
        // Discard missed deadlines rather than trying to catch up.
        next = (now-next >= period ? now : next) + period;
        return true;
    }
};

// Message-thread presentation only. Audio threads never wait for a frame.
// Use JUCE's display callback when attached to a native peer. Some VST
// hosts, remote desktops and headless sessions have no usable vblank.
class FrameClock final : private juce::Timer
{
public:
    ~FrameClock() override { stop(); }
    void start(juce::Component& owner, std::function<void()> fn)
    {
        stop();
        draw=std::move(fn);
        pacer={};
        lastVblank=-1000.;
        fps=0.;
        startMs=juce::Time::getMillisecondCounterHiRes();
        count=0;
        attachment.emplace(&owner,[this](double seconds)
        {
            const auto now=juce::Time::getMillisecondCounterHiRes();
            if (now-lastVblank>100.) pacer={};
            lastVblank=now;
            if (getTimerInterval()!=64) startTimer(64);
            if (pacer.due(seconds*1000.)) present(now);
        });
        startTimer(16);
    }

    void stop()
    {
        stopTimer();
        attachment.reset();
        draw={};
    }
    bool running() const noexcept { return attachment.has_value(); }
    double framesPerSecond() const noexcept { return fps; }

private:
    void timerCallback() override
    {
        const auto now=juce::Time::getMillisecondCounterHiRes();
        if (now-lastVblank < 50.) return;
        if (getTimerInterval()!=16)
        {
            startTimer(16);
            pacer={};
        }
        if (pacer.due(now)) present(now);
    }

    void present(double now)
    {
        // A modal dialog can run a nested message loop. Do not enter a
        // second transport update while an earlier frame is in progress.
        if (*busy || !draw) return;
        ++count;
        if (now-startMs>=1000.)
        {
            fps=count*1000./(now-startMs);
            count=0;
            startMs=now;
        }
        // The callback can close the window that owns this clock.
        const auto alive=busy;
        const juce::ScopedValueSetter<bool> guard(*alive,true);
        auto fn=draw;
        fn();
    }

    std::function<void()> draw;
    FramePacer pacer;
    double lastVblank = -1000., startMs = 0., fps = 0.;
    int count = 0;
    const std::shared_ptr<bool> busy = std::make_shared<bool>(false);
    std::optional<juce::VBlankAttachment> attachment;
};
}
