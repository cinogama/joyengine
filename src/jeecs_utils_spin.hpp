#pragma once

// ============================================================================
// jeecs_utils_spin.hpp —— 自旋锁
//
// jeecs::utils::spin_lock         互斥自旋锁，接口同 std::mutex
// jeecs::utils::shared_spin_lock  读写自旋锁，接口同 std::shared_mutex
//
// 两者分别满足 Lockable / SharedLockable 要求，可直接配合 std::lock_guard /
// std::scoped_lock / std::unique_lock / std::shared_lock 使用，用于替换
// 临界区极短、竞争轻微的 std::mutex / std::shared_mutex。
//
// 等待策略：
//   * 只读等待：等锁期间只做 relaxed 读观察锁状态，不反复抢写缓存行
//     （test-and-test-and-set）；
//   * 退避：先原地自旋，每次发一条 CPU 提示指令（x86 为 pause，ARM64 为
//     yield；没有对应指令的平台只空转）；原地自旋超过 SPIN_COUNT_BEFORE_YIELD
//     次仍未获得，则改为每次让出时间片，避免可用核心少于线程数时与持锁方
//     互相饿死。
//
// 限制：
//   * 不可重入，同一线程重复加锁会死锁；读写锁不支持由共享锁升级为独占锁；
//   * 不保证先来后到；
//   * 不提供限时加锁（try_lock_for / try_lock_shared_for）；
//   * 持锁期间不得阻塞（等待、IO 等），否则等待方退化为忙等。
// ============================================================================

#ifndef JE_IMPL
#   define JE_IMPL
#endif
#include "jeecs/prefix.hpp"

#if defined(_MSC_VER)
#   include <intrin.h>
#endif

namespace jeecs::utils
{
    namespace detail
    {
        // 自旋提示：只发一条 CPU 提示指令，不让出时间片（何时让出由 spin_until 决定）。
        // x86（含 32 位）为 pause，ARM64 为 yield；其余平台没有可移植的提示指令，为空操作。
        inline void spin_hint() noexcept
        {
#if defined(_MSC_VER)
#   if defined(_M_ARM64)
            __yield();
#   elif defined(_M_X64) || defined(_M_IX86)
            _mm_pause();
#   endif
#elif defined(__clang__) || defined(__GNUC__)
#   if defined(__aarch64__)
            __asm__ __volatile__("yield");
#   elif defined(__x86_64__) || defined(__i386__)
            __asm__ __volatile__("pause");
#   endif
#endif
        }

        // 原地自旋多少次之后才让出时间片
        inline constexpr unsigned int SPIN_COUNT_BEFORE_YIELD = 64;

        // 自旋等待直到谓词成立
        template <typename _Pred>
        inline void spin_until(_Pred&& _is_ready) noexcept
        {
            for (unsigned int spin = 0; !_is_ready(); ++spin)
            {
                if (spin < SPIN_COUNT_BEFORE_YIELD)
                    spin_hint();
                else
                    std::this_thread::yield();
            }
        }
    }

    // 互斥自旋锁：接口与 std::mutex 一致
    class spin_lock
    {
        std::atomic_flag m_flag;

    public:
        spin_lock() noexcept
            : m_flag()
        {
        }

        JECS_DISABLE_MOVE_AND_COPY(spin_lock);

        void lock() noexcept
        {
            // 抢锁失败后只读等待持有者释放，再重试
            while (m_flag.test_and_set(std::memory_order_acquire))
                detail::spin_until([&] { return !m_flag.test(std::memory_order_relaxed); });
        }

        bool try_lock() noexcept
        {
            return !m_flag.test_and_set(std::memory_order_acquire);
        }

        void unlock() noexcept
        {
            m_flag.clear(std::memory_order_release);
        }
    };

    // 读写自旋锁：接口与 std::shared_mutex 一致。
    // 用一个 32 位状态字记录锁状态：最高位是写位，其余位是读者计数。
    // 写者先占住写位、再等已在锁内的读者退出；写位一旦被占，新读者就进不来，
    // 所以持续到来的读者不会饿死写者。
    class shared_spin_lock
    {
        static constexpr uint32_t WRITER = 0x80000000;
        static constexpr uint32_t READER = 1;

        static_assert(std::atomic<uint32_t>::is_always_lock_free);

        std::atomic<uint32_t> m_state;

    public:
        shared_spin_lock() noexcept
            : m_state(0)
        {
        }

        JECS_DISABLE_MOVE_AND_COPY(shared_spin_lock);

        // 独占
        void lock() noexcept
        {
            // 占住写位；另一写者持有时等它释放
            while (m_state.fetch_or(WRITER, std::memory_order_acquire) & WRITER)
                detail::spin_until([&] { return (m_state.load(std::memory_order_relaxed) & WRITER) == 0; });
            // 等已在锁内的读者全部退出
            detail::spin_until([&] { return m_state.load(std::memory_order_acquire) == WRITER; });
        }
        bool try_lock() noexcept
        {
            uint32_t state = 0;
            return m_state.compare_exchange_strong(state, WRITER, std::memory_order_acquire);
        }
        void unlock() noexcept
        {
            // 独占期间状态恒为 WRITER
            m_state.store(0, std::memory_order_release);
        }

        // 共享
        void lock_shared() noexcept
        {
            detail::spin_until([&] { return try_lock_shared(); });
        }
        bool try_lock_shared() noexcept
        {
            uint32_t state = m_state.load(std::memory_order_relaxed);
            return !(state & WRITER)
                && m_state.compare_exchange_strong(state, state + READER, std::memory_order_acquire);
        }
        void unlock_shared() noexcept
        {
            m_state.fetch_sub(READER, std::memory_order_release);
        }
    };
}
