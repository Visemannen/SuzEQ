#pragma once

namespace SuzEQ
{
// Only synchronous callbacks from this editor's snapshot replacement.
// The controller must mirror new values without recording individual edits.
inline thread_local const void* snapshotRecall = nullptr;

// The VST3 wrapper knows the transport for this queue before processBlock,
// even on a parameter-only flush. The scope never crosses threads.
struct HostInput
{
    enum Kind { other, stopped, playback };
    static inline thread_local Kind current = other;
    Kind previous = current;
    explicit HostInput(bool playing, bool cursorRead=false) noexcept
    {
        current = playing || cursorRead ? playback : stopped;
    }
    ~HostInput() { current = previous; }
};
}
