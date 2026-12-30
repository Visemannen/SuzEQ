#pragma once

namespace SuzEQ
{
// Borrow the host's ordered SAT queue for the synchronous VST3 audio call.
// No copies, capacity limit, or additional parameter or gesture notifications.
struct SatQueue
{
    static constexpr unsigned id=1870805627u; // sat_pos, audit/parameters.tsv
    void* source=nullptr;
    int count=0;
    bool initial=false;
    bool (*read)(void*,int,int&,double&)=nullptr;

    template<class Queue>
    void bind(Queue* q,bool before) noexcept
    {
        source=q;
        count=q->getPointCount();
        initial=before;
        read=[](void* object,int index,int& at,double& value)
        {
            return static_cast<Queue*>(object)->getPoint(index,at,value)==0;
        };
    }

    // JUCE calls processBlock synchronously, including in an offline render.
    // A nested wrapper call must never see another instance's queue.
    static inline thread_local const SatQueue* active=nullptr;
    struct Scope
    {
        const SatQueue* previous=active;
        explicit Scope(const SatQueue& q) noexcept { active=q.source ? &q : nullptr; }
        ~Scope() { active=previous; }
    };
};

// One cursor per host block. Positions are always at host rate even when
// the EQ works at a higher rate or splits an oversized block internally.
class SatCursor
{
public:
    SatCursor(const SatQueue* q,bool finalPosition) noexcept
        :queue(q),pre(q?q->initial:finalPosition) {}

    template<class Process>
    void run(int samples,Process&& process) noexcept
    {
        const int end=offset+samples;
        int from=offset;
        while (queue && index<queue->count)
        {
            if (!pending)
            {
                double value=0;
                if (!queue->read(queue->source,index,at,value) || at<from
                    || !(value>=0 && value<=1)) { ++index; continue; }
                next=value>=.5;
                pending=true;
            }
            if (at>=end) break;
            pending=false;
            ++index;
            if (next==pre) continue;
            if (at>from) process(from-offset,at-from,pre);
            from=at;
            pre=next;
        }
        if (from<end) process(from-offset,end-from,pre);
        offset=end;
    }
private:
    const SatQueue* queue;
    bool pre, pending=false, next=false;
    int offset=0,index=0,at=0;
};
}
