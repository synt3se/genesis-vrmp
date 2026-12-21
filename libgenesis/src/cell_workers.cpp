#include "genesis/cell_workers.hpp"

#include <algorithm>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

namespace genesis {
namespace {

// Одна группа для всех карт и фрагментов. Если её уже занял другой запрос,
// текущий поток выполняет свою работу сам без создания новых потоков.
class CellWorkers {
public:
    CellWorkers() {
        const auto count = std::min(4u, std::thread::hardware_concurrency());
        for (unsigned part = 1; part < count; ++part) {
            try {
                threads_.emplace_back([this, part](std::stop_token stop) { worker(stop, part); });
            } catch (const std::system_error&) {
                break; // Используем только те потоки, которые удалось запустить.
            }
        }
    }

    void run(std::size_t count, const std::function<void(std::size_t, std::size_t)>& process) {
        std::unique_lock lock(mutex_);
        if (threads_.empty() || process_) {
            lock.unlock();
            process(0, count);
            return;
        }
        const auto parts = threads_.size() + 1;
        const auto boundary = [&](std::size_t i) {
            return (count / parts) * i + std::min(count % parts, i);
        };
        std::exception_ptr failure;
        process_ = [&](std::size_t part) {
            try {
                process(boundary(part), boundary(part + 1));
            } catch (...) {
                std::lock_guard guard(mutex_);
                if (!failure) { failure = std::current_exception(); }
            }
        };
        pending_ = threads_.size();
        ++batch_;
        lock.unlock();
        ready_.notify_all();
        process_(0);
        lock.lock();
        done_.wait(lock, [&] { return pending_ == 0; });
        process_ = {};
        if (failure) { std::rethrow_exception(failure); }
    }

private:
    void worker(std::stop_token stop, unsigned part) {
        std::size_t last = 0;
        std::unique_lock lock(mutex_);
        while (ready_.wait(lock, stop, [&] { return last != batch_; })) {
            last = batch_;
            lock.unlock();
            process_(part);
            lock.lock();
            if (--pending_ == 0) { done_.notify_one(); }
        }
    }

    std::mutex mutex_;
    std::condition_variable_any ready_;
    std::condition_variable done_;
    std::function<void(std::size_t)> process_;
    std::size_t batch_ = 0;
    std::size_t pending_ = 0;
    std::vector<std::jthread> threads_; // Завершаются до уничтожения условий и мьютекса.
};

} // namespace

void forCellRanges(std::size_t count, const std::function<void(std::size_t, std::size_t)>& process) {
    if (count == 0) { return; }
    if (count < 1024) {
        process(0, count);
        return;
    }
    static CellWorkers shared;
    shared.run(count, process);
}

} // namespace genesis
