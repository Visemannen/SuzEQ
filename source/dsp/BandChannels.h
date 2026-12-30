#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdint>

namespace SuzEQ
{
// Sound metadata, like the compatibility flags. No new host automation IDs.
struct BandChannels
{
    using Bits=std::uint64_t;
    static_assert(std::atomic<Bits>::is_always_lock_free);
    static constexpr int stereo=0, mid=1, side=2;
    static int get(Bits map,int i) noexcept {return int((map>>(2*i))&3);}
    static Bits set(Bits map,int i,int value) noexcept
    {
        return (map & ~(Bits(3)<<(2*i))) | (Bits(value)<<(2*i));
    }
    static bool valid(const juce::String& s) {return s.length()==24 && s.containsOnly("0MS");}
    static Bits read(const juce::ValueTree& tree)
    {
        const auto s=tree["bandChannels"].toString();
        Bits bits=0;
        if(valid(s)) for(int i=0;i<24;++i)
            bits=set(bits,i,s[i]=='M'?mid:s[i]=='S'?side:stereo);
        return bits;
    }
    static void write(juce::ValueTree& tree,Bits bits)
    {
        if(!bits) {tree.removeProperty("bandChannels",nullptr);return;}
        juce::String s;
        for(int i=0;i<24;++i) s+=juce::String::charToString("0MS"[get(bits,i)]);
        tree.setProperty("bandChannels",s,nullptr);
    }
    static const char* name(int lane) {return lane==mid?"Mid":lane==side?"Side":"Stereo";}
};
}
