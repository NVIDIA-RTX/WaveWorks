/*
Copyright (c) 2026, NVIDIA CORPORATION. All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the "Software"),
to deal in the Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, sublicense,
and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
DEALINGS IN THE SOFTWARE.
*/

#include "thread_pool.h"

#include <algorithm>

ThreadPool::ThreadPool(uint32_t threadNum)
{
    if (threadNum == 0)
        threadNum = std::max(1u, std::thread::hardware_concurrency());

    for (uint32_t i = 1; i < threadNum; i++)
        m_Workers.emplace_back(&ThreadPool::WorkerLoop, this);
}

ThreadPool::~ThreadPool()
{
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Exit = true;
    }
    m_LoopStarted.notify_all();

    for (std::thread& worker : m_Workers)
        worker.join();
}

void ThreadPool::Run(uint32_t num, Iteration iteration, const void* context)
{
    if (num == 0)
        return;

    Loop loop;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Loop.iteration = iteration;
        m_Loop.context = context;
        m_Loop.num = num;
        m_Loop.number++;
        loop = m_Loop;

        m_CompletedNum.store(0, std::memory_order_relaxed);
        m_NextIteration.store(uint64_t(loop.number) << 32, std::memory_order_release);
    }
    m_LoopStarted.notify_all();

    RunIterations(loop);

    std::unique_lock<std::mutex> lock(m_Mutex);
    m_LoopDone.wait(lock, [&] { return m_CompletedNum.load(std::memory_order_acquire) == num; });
}

void ThreadPool::RunIterations(const Loop& loop)
{
    uint64_t next = m_NextIteration.load(std::memory_order_acquire);
    for (;;)
    {
        // The loop is over, or another one started
        const uint32_t i = uint32_t(next);
        if (uint32_t(next >> 32) != loop.number || i >= loop.num)
            return;

        if (!m_NextIteration.compare_exchange_weak(next, next + 1, std::memory_order_acq_rel))
            continue;

        loop.iteration(loop.context, i);

        if (m_CompletedNum.fetch_add(1, std::memory_order_acq_rel) + 1 == loop.num)
        {
            // Under the mutex, so that the notification can't come between the check and the wait in Run
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_LoopDone.notify_one();
        }

        next = m_NextIteration.load(std::memory_order_acquire);
    }
}

void ThreadPool::WorkerLoop()
{
    uint32_t lastLoopNumber = 0;
    for (;;)
    {
        Loop loop;
        {
            std::unique_lock<std::mutex> lock(m_Mutex);
            m_LoopStarted.wait(lock, [&] { return m_Exit || m_Loop.number != lastLoopNumber; });
            if (m_Exit)
                return;
            loop = m_Loop;
        }

        lastLoopNumber = loop.number;
        RunIterations(loop);
    }
}
