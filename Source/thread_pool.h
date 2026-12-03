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

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

// Runs the iterations of a loop on worker threads, the calling thread taking part. Loops run one at a time, started from one thread
// at a time. This is how the sample runs the CPU tasks of WaveWorks; an engine would use its own job system instead
class ThreadPool
{
public:
    // threadNum counts the calling thread, 0 uses all the hardware threads
    explicit ThreadPool(uint32_t threadNum = 0);
    ~ThreadPool();

    uint32_t GetThreadNum() const { return (uint32_t)m_Workers.size() + 1; }

    // Calls function(i) for every i in [0, num) and returns when all the calls have returned
    template<typename Function>
    void ParallelFor(uint32_t num, const Function& function)
    {
        Run(num, [](const void* context, uint32_t i) { (*(const Function*)context)(i); }, &function);
    }

private:
    typedef void (*Iteration)(const void* context, uint32_t i);

    struct Loop
    {
        Iteration iteration = nullptr;
        const void* context = nullptr;
        uint32_t num = 0;
        uint32_t number = 0;
    };

    void Run(uint32_t num, Iteration iteration, const void* context);
    void RunIterations(const Loop& loop);
    void WorkerLoop();

    std::vector<std::thread> m_Workers;
    std::mutex m_Mutex;
    std::condition_variable m_LoopStarted;
    std::condition_variable m_LoopDone;

    Loop m_Loop; // written under the mutex

    // The number of the current loop in the high 32 bits, so that a worker still busy with an earlier loop leaves the
    // iterations of this one alone, and the next iteration to run in the low 32 bits
    std::atomic<uint64_t> m_NextIteration{ 0 };
    std::atomic<uint32_t> m_CompletedNum{ 0 };
    bool m_Exit = false;
};
