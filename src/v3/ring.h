#pragma once
#include <atomic>


template<typename T, int N>
class Ring
{
    public: 
        bool push(const T& x)
        {
            int t = m_tail.load(std::memory_order_relaxed); 
            int next = (t+1) % N;
            if (next == m_head.load(std::memory_order_acquire))
                return false;
            buff[t] = x;
            m_tail.store(next, std::memory_order_release);
            return true;
        }

        bool pop(T& out)
        {
            int h = m_head.load(std::memory_order_relaxed);
            if (h == m_tail.load(std::memory_order_acquire))
                return false;
            out = buff[h];
            m_head.store((h+1) % N, std::memory_order_release);
            return true;
        }

    private:
        alignas(64) std::atomic<int> m_head{0};
        alignas(64) std::atomic<int> m_tail{0};
        alignas(64) T buff[N];
};
