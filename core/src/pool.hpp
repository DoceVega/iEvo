// Minimal parallel-for. Work items are independent, so results do not depend on thread count.
#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace ievo {

class Pool {
public:
    explicit Pool(int threads) {
        for (int i = 1; i < threads; i++) workers_.emplace_back([this] { loop(); });
    }
    ~Pool() {
        { std::lock_guard<std::mutex> l(m_); stop_ = true; }
        start_.notify_all();
        for (auto& t : workers_) t.join();
    }
    void run(int count, const std::function<void(int)>& fn) {
        if (workers_.empty()) {
            for (int i = 0; i < count; i++) fn(i);
            return;
        }
        {
            std::lock_guard<std::mutex> l(m_);
            fn_ = &fn;
            count_ = count;
            next_ = 0;
            busy_ = (int)workers_.size();
            epoch_++;
        }
        start_.notify_all();
        work();
        std::unique_lock<std::mutex> l(m_);
        done_.wait(l, [this] { return busy_ == 0; });
    }

private:
    void work() {
        for (int i = next_++; i < count_; i = next_++) (*fn_)(i);
    }
    void loop() {
        uint64_t seen = 0;
        for (;;) {
            {
                std::unique_lock<std::mutex> l(m_);
                start_.wait(l, [&] { return stop_ || epoch_ != seen; });
                if (stop_) return;
                seen = epoch_;
            }
            work();
            std::lock_guard<std::mutex> l(m_);
            if (--busy_ == 0) done_.notify_one();
        }
    }
    std::vector<std::thread> workers_;
    std::mutex m_;
    std::condition_variable start_, done_;
    const std::function<void(int)>* fn_ = nullptr;
    std::atomic<int> next_{0};
    int count_ = 0, busy_ = 0;
    uint64_t epoch_ = 0;
    bool stop_ = false;
};

}  // namespace ievo
