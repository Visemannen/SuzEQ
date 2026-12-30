#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <memory>

namespace SuzEQ
{
// Single message-thread requester and one audio writer. Storage outlives the
// editor, including a block already in flight when the user closes the view.
class ChangeCapture
{
public:
    struct Take
    {
        Take(double hz, int delay, int factor, unsigned revision)
            : rate(hz), latency(delay), os(factor), epoch(revision),
              frames(int(std::lround(3 * hz))), audio(4,frames) { audio.clear(); }
        const double rate;
        const int latency, os;
        const unsigned epoch;
        const int frames;
        juce::AudioBuffer<float> audio; // input L/R, final output L/R
        int cursor = 0;
        bool interrupted = false;
        bool mono = false;
    };

    // UI only. Allocate and touch all pages here, never in the callback.
    bool start(double rate, int latency, int os)
    {
        if (state.load()!=idle || !(rate>=8000 && rate<=384000) || latency<0 || latency>1024)
            return false;
        take=std::make_unique<Take>(rate,latency,os,revision.load());
        state.store(armed);
        return true;
    }

    void cancel()
    {
        auto expected=state.load();
        while (expected!=aborting)
        {
            if (state.compare_exchange_strong(expected,expected==writing ? aborting : idle))
            {
                if (expected!=writing) take.reset();
                return;
            }
        }
    }

    std::unique_ptr<Take> collect()
    {
        if (state.load()!=ready) return {};
        state.store(idle);
        take->interrupted |= take->epoch!=revision.load();
        return std::move(take);
    }

    void invalidate() noexcept { ++revision; }
    bool requested() const noexcept { return state.load(std::memory_order_relaxed)==armed; }

    // Audio only. No retries. Cancellation during a write leaves reclamation
    // to the next UI operation or processor destruction.
    bool beginBlock(const juce::AudioBuffer<float>& input, bool offline, double sampleRate) noexcept
    {
        if (input.getNumChannels()==0 || input.getNumSamples()==0) return false;
        auto expected=armed;
        if (!state.compare_exchange_strong(expected,writing)) return false;
        take->interrupted=offline || take->epoch!=revision.load() || sampleRate!=take->rate;
        if (!take->cursor) take->mono=input.getNumChannels()==1;
        if (!take->interrupted) copy(input,0,0);
        return true;
    }

    void endBlock(const juce::AudioBuffer<float>& output, int factor, bool muted) noexcept
    {
        auto& t=*take;
        t.interrupted |= muted || factor!=t.os || t.epoch!=revision.load();
        if (!t.interrupted)
        {
            copy(output,2,t.latency);
            t.cursor+=std::min(output.getNumSamples(),t.frames+t.latency-t.cursor);
        }
        const bool finished=t.interrupted || t.cursor==t.frames+t.latency;
        auto expected=writing;
        if (!state.compare_exchange_strong(expected,finished ? ready : armed))
            state.store(idle);
    }

private:
    enum State { idle, armed, writing, aborting, ready };
    static_assert(std::atomic<State>::is_always_lock_free && std::atomic<unsigned>::is_always_lock_free);
    std::atomic<State> state {idle};
    std::atomic<unsigned> revision {0};
    std::unique_ptr<Take> take;

    void copy(const juce::AudioBuffer<float>& source,int channel,int delay) noexcept
    {
        auto& t=*take;
        const int src=std::max(0,delay-t.cursor), dst=std::max(0,t.cursor-delay);
        const int n=std::min(source.getNumSamples()-src,t.frames-dst);
        if (n<=0) return;
        for (int c=0;c<2;++c)
            std::memcpy(t.audio.getWritePointer(channel+c,dst),
                        source.getReadPointer(std::min(c,source.getNumChannels()-1),src),sizeof(float)*size_t(n));
    }
};
}
