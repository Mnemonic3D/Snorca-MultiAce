#ifndef slic3r_SnorcaAsyncResult_hpp_
#define slic3r_SnorcaAsyncResult_hpp_

#include <atomic>
#include <exception>
#include <utility>

namespace Slic3r {

// Single producer and single consumer. The writer never waits for the reader.
// Only read the result after ready() returns true.
template <class T> class SnorcaAsyncResult {
public:
    template <class Fn> void run(Fn &&fn) noexcept
    {
        try { m_value = std::forward<Fn>(fn)(); }
        catch (...) { m_error = std::current_exception(); }
        m_ready.store(true, std::memory_order_release);
    }

    bool ready() const { return m_ready.load(std::memory_order_acquire); }

    T take()
    {
        if (m_error) std::rethrow_exception(m_error);
        return std::move(m_value);
    }

    std::atomic<bool> abandoned{false};

private:
    T m_value{};
    std::exception_ptr m_error;
    std::atomic<bool> m_ready{false};
};

} // namespace Slic3r
#endif
