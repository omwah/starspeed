#include "core/work_pool.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>
#ifdef __linux__
#include <sched.h>
#endif

namespace starspeed::core {

namespace {

std::atomic<int> asked_threads{0};

/// The threads the process may run at once (at least 1).
int machine_threads() {
#ifdef __linux__
    // (A process may be held to some of the machine's processors.)
    cpu_set_t set;
    if (sched_getaffinity(0, sizeof set, &set) == 0)
        return std::max(1, CPU_COUNT(&set));
#endif
    return static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
}

/// One call of `share_work`. All but `work` and `count` are under the pool's lock.
struct job {
    const std::function<void(int)>* work = nullptr;
    int count = 0;
    int next = 0;     ///< the first item no thread has taken
    int helpers = 0;  ///< the pool's threads working at it now
    int most = 0;     ///< the most of them that may
    std::exception_ptr failed;
    std::condition_variable left; ///< told when a helper is done with it
};

class pool {
public:
    ~pool() {
        {
            const std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        wake_.notify_all();
        for (auto& t : threads_)
            t.join();
    }

    void run(int count, int threads, const std::function<void(int)>& work) {
        job j;
        j.work = &work;
        j.count = count;
        j.most = std::min(count, threads) - 1;
        std::unique_lock lock(mutex_);
        while (static_cast<int>(threads_.size()) < threads - 1) {
            try {
                threads_.emplace_back([this] { serve(); });
            } catch (const std::system_error&) {
                break; // (No more threads to be had: those there are do it all.)
            }
        }
        jobs_.push_back(&j);
        for (int n = 0; n < j.most; ++n)
            wake_.notify_one();
        take_items(j, lock);
        std::erase(jobs_, &j);
        j.left.wait(lock, [&] { return j.helpers == 0; });
        lock.unlock();
        if (j.failed)
            std::rethrow_exception(j.failed);
    }

private:
    /// Does items of `j` until none is left to take; `lock` is held on entry and on return.
    void take_items(job& j, std::unique_lock<std::mutex>& lock) {
        while (j.next < j.count) {
            const int item = j.next++;
            lock.unlock();
            std::exception_ptr failed;
            try {
                (*j.work)(item);
            } catch (...) {
                failed = std::current_exception();
            }
            lock.lock();
            if (failed && !j.failed)
                j.failed = failed;
        }
    }

    /// The newest job with an item to take and room for another thread (the newest first, so that
    /// work shared out from within an item, which that item waits for, is done first).
    job* wanting() const {
        for (auto it = jobs_.rbegin(); it != jobs_.rend(); ++it)
            if ((*it)->next < (*it)->count && (*it)->helpers < (*it)->most)
                return *it;
        return nullptr;
    }

    void serve() {
        std::unique_lock lock(mutex_);
        for (;;) {
            job* j = nullptr;
            wake_.wait(lock, [&] { return stopping_ || (j = wanting()) != nullptr; });
            if (stopping_)
                return;
            ++j->helpers;
            take_items(*j, lock);
            if (--j->helpers == 0)
                j->left.notify_one(); // (under the lock: the job is gone once its caller has it)
        }
    }

    std::mutex mutex_;
    std::condition_variable wake_;
    std::vector<job*> jobs_;
    std::vector<std::thread> threads_;
    bool stopping_ = false;
};

pool& the_pool() {
    static pool p;
    return p;
}

} // namespace

int work_threads() {
    if (const int asked = asked_threads.load(std::memory_order_relaxed); asked > 0)
        return asked;
    static const int machine = machine_threads();
    return machine;
}

void set_work_threads(int threads) {
    asked_threads.store(std::max(0, threads), std::memory_order_relaxed);
}

void share_work(int count, const std::function<void(int)>& work) {
    const int threads = work_threads();
    if (count <= 1 || threads <= 1) {
        for (int i = 0; i < count; ++i)
            work(i);
        return;
    }
    the_pool().run(count, threads, work);
}

} // namespace starspeed::core
