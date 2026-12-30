#pragma once
#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint>
#include "ExportAlert.h"

namespace SuzEQ
{
// Per processor, never a project parameter. The audio thread owns all counters.
// The editor can request a fade only for the exact ready interval it observed.
class OutputProtection
{
public:
    using Word = std::uint32_t;
    static_assert(std::atomic<Word>::is_always_lock_free);
    static constexpr float stopLevel = 15.8489319f; // +24 dBFS sample peak
    enum class Phase : Word { active, high, waiting, checking, ready, armed, fading };
    struct Status
    {
        Word token;
        Phase phase() const noexcept { return Phase(token & 7u); }
        bool numerical() const noexcept { return (token & 8u) != 0; }
        bool offline() const noexcept { return (token & 16u) != 0; }
        bool muted() const noexcept { return phase()!=Phase::active && phase()!=Phase::fading; }
        Word event() const noexcept { return token >> 16; }
    };
    Status status() const noexcept { return {published.load()}; }
    void attach(ExportAlert& alert) noexcept { exportAlert=&alert; }
    Word warnings() const noexcept { return warningCount.load(std::memory_order_relaxed); }
    bool hasNotice(Status seen) const noexcept { return dismissed.load()!=seen.event(); }
    void dismiss(Status seen) noexcept
    {
        if (seen.phase()==Phase::active) dismissed.store(seen.event());
    }
    void requestResume(Status seen) noexcept
    {
        if (seen.phase()==Phase::ready) request.store(seen.token);
    }

    void prepare(double rate) noexcept
    {
        reported=false;
        proofLength = std::max(1, int(rate*.25 + .5));
        signalLength = std::max(1, int(rate*.001 + .5));
        gapLimit = std::max(1, int(rate + .5));
        fadeLength = std::max(2, int(rate*.05 + .5));
        if (phase!=Phase::active) restartCheck(Phase::waiting);
        request.store(0);
        publish();
    }

    // firstFault is a host-rate sample offset, or count if the DSP stayed valid.
    void process(float* left, float* right, int count, int firstFault, bool offline) noexcept
    {
        if (!offline || phase==Phase::active) reported=false;
        const auto token = request.exchange(0);
        bool resume = token!=0 && token==published.load() && phase==Phase::ready;
        bool warn = false;
        // Only a fully active guard with no upstream fault can skip groups
        // already proven finite and <= 0 dBFS on both channels.
        const int checked = phase==Phase::active && firstFault>=count
                          ? normalPrefix(left,right,count) : 0;
        for (int i=checked;i<count;++i)
        {
            // Integer inspection also works under /fp:fast. Do not recalculate
            // or write either channel on the normal, finite signal path.
            const auto peak = std::max(magnitude(left[i]), right ? magnitude(right[i]) : 0u);
            const bool invalid = i>=firstFault || peak>=0x7f800000u;
            if (invalid || peak>magnitude(stopLevel))
            {
                if (phase==Phase::active || phase==Phase::fading)
                {
                    // Keep an unacknowledged export warning across another trip.
                    if (dismissed.load()==(event&0xffffu)) duringExport=false;
                    ++event;
                    numerical=false;
                }
                numerical |= invalid;
                restartCheck(Phase::high);
                resume = false;
            }
            if (phase==Phase::active)
            {
                warn |= peak>magnitude(1.f);
                continue;
            }

            duringExport |= offline;
            if (offline && !reported && exportAlert)
            {
                exportAlert->post();
                reported=true;
            }
            if (invalid || peak>magnitude(1.f))
            {
                restartCheck(Phase::high);
                resume = false;
            }
            else if (phase!=Phase::fading)
            {
                // Allow gaps between drum hits. A lone click followed by
                // silence is not enough evidence to offer a restart.
                const bool present = peak>magnitude(.0001f);
                if (present)
                {
                    quiet=0;
                    if (signal<signalLength) ++signal;
                }
                else if (quiet<gapLimit) ++quiet;
                if (quiet>=gapLimit || (!present && proof==0))
                    restartCheck(Phase::waiting);
                else
                {
                    if (proof<proofLength) ++proof;
                    if (phase!=Phase::armed)
                        phase = proof==proofLength && signal==signalLength ? Phase::ready : Phase::checking;
                    if (resume && phase==Phase::ready) phase=Phase::armed;
                    // Do not spend the fade during a quiet gap after Resume.
                    if (phase==Phase::armed && present)
                    {
                        phase=Phase::fading;
                        fade=0;
                    }
                }
                resume=false;
            }

            if (phase==Phase::fading)
            {
                const float t=float(fade)/float(fadeLength-1);
                const float weight=t*t*(3.f-2.f*t);
                left[i]*=weight;
                if (right) right[i]*=weight;
                if (++fade==fadeLength) phase=Phase::active;
            }
            else
            {
                left[i]=0.f;
                if (right) right[i]=0.f;
            }
        }
        if (warn) warningCount.fetch_add(1,std::memory_order_relaxed);
        publish();
    }

private:
    static int normalPrefix(const float*,const float*,int) noexcept;
    static Word magnitude(float x) noexcept { return std::bit_cast<Word>(x)&0x7fffffffu; }
    void restartCheck(Phase next) noexcept
    {
        if (phase==Phase::ready || phase==Phase::armed) ++interval;
        phase=next;
        proof=quiet=signal=0;
    }
    void publish() noexcept
    {
        const Word value=(event<<16) | ((interval&2047u)<<5) | (duringExport?16u:0u)
                         | (numerical?8u:0u) | Word(phase);
        published.store(value,std::memory_order_release);
    }

    std::atomic<Word> published{}, request{}, warningCount{}, dismissed{};
    Phase phase=Phase::active;
    Word event=0, interval=0;
    bool numerical=false, duringExport=false;
    ExportAlert* exportAlert=nullptr;
    bool reported=false;
    int proof=0, quiet=0, fade=0, proofLength=1, fadeLength=2;
    int signal=0, signalLength=1, gapLimit=1;
};
}
