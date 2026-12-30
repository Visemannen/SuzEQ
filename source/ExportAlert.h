#pragma once
#include <atomic>
#include <cstdint>

namespace SuzEQ
{
// One advisory per plug-in variant and wrapper. No track, audio, project data
// or Resume command crosses this boundary. Only post() runs on the audio thread.
class ExportAlert final
{
public:
    using Ticket=std::uint64_t;
    explicit ExportAlert(int wrapper);
    ~ExportAlert();
    ExportAlert(const ExportAlert&)=delete;
    ExportAlert& operator=(const ExportAlert&)=delete;

    void post() noexcept
    {
        const auto next=shared().fetch_add(step,std::memory_order_relaxed)+step;
        lastLocal.store(next>>32);
    }
    Ticket pending() const noexcept
    {
        const auto t=shared().load();
        const auto event=t>>32;
        return event==joined || event==std::uint32_t(t) ? 0 : t;
    }
    bool local(Ticket t) const noexcept { return t && (t>>32)==lastLocal.load(); }
    void dismiss(Ticket seen) noexcept
    {
        // High half counts stops. Low half acknowledges only the exact count shown.
        if (seen) shared().compare_exchange_strong(seen,(seen&0xffffffff00000000ULL)|(seen>>32));
    }
private:
    static constexpr Ticket step=Ticket(1)<<32;
    using Shared=std::atomic_ref<Ticket>;
    static_assert(Shared::is_always_lock_free && std::atomic<Ticket>::is_always_lock_free);
    Shared shared() const noexcept { return Shared(*word); }
    Ticket* word=nullptr;
#if defined(_WIN32)
    void* mapping=nullptr;
#endif
    Ticket joined=0;
    std::atomic<Ticket> lastLocal{};
};
}
