#pragma once
#include <array>
#include <atomic>

namespace fb {
// Hands complete versions of T from one writer thread to one reader thread.
// Neither side waits. The writer fills its own copy and exchanges it with a
// one-buffer mailbox; the reader swaps a fresh version in when it asks for it.
// ADR 032 describes the protocol, which the engine also uses for patterns.
template<class T>
class TripleBuffer {
public:
    void publish(const T& value) noexcept {
        data[writer] = value;
        const unsigned old = mailbox.exchange(writer | fresh, std::memory_order_acq_rel);
        writer = old & index;
    }
    void latch() noexcept {
        if ((mailbox.load(std::memory_order_acquire) & fresh) == 0) return;
        reader = mailbox.exchange(reader, std::memory_order_acq_rel) & index;
    }
    const T& read() const noexcept { return data[reader]; }
private:
    static constexpr unsigned index = 3, fresh = 4;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::array<T, 3> data{};
    std::atomic<unsigned> mailbox{2};
    unsigned reader = 0, writer = 1;
};
}
