#pragma once
#include <cstdint>
namespace nue::legacy::xone::kernel {
class ThreadClock {                                         // processor time of a thread, read from any other
public:
    ~ThreadClock();
    void start();                                           // on the thread
    void stop();                                            // on the thread, at its end
    int64_t ns() const;
private:
    int64_t read() const;
    void* handle_ = nullptr;                                // Windows: a handle; elsewhere the clock's number + 1
    int64_t start_ = 0, total_ = 0;
};
}  // namespace nue::legacy::xone::kernel
