#ifndef CLONE3D_CPP_SEMAPHORE_H
#define CLONE3D_CPP_SEMAPHORE_H

#include <mutex>
#include <condition_variable>

namespace c3d
{
class semaphore {
public:
    explicit semaphore(int n = 0) : count(n) {}

    void release(int n = 1) {
        std::lock_guard<std::mutex> lk(m);
        count += n;
        cv.notify_all();
    }

    void acquire() {
        std::unique_lock<std::mutex> lk(m);
        cv.wait(lk, [&]{ return count > 0; });
        --count;
    }

private:
    std::mutex m;
    std::condition_variable cv;
    int count = 0;
};
};

#endif //CLONE3D_CPP_SEMAPHORE_H