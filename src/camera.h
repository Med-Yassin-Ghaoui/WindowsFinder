#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <span>
#include <memory>
#include <stop_token>
#include <sstream>
#include <string>
#include <vector>

namespace camera {
using Bytes = std::vector<unsigned char>;
using Clock = std::chrono::steady_clock;
inline double ms(Clock::time_point start) {
    return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
}
inline bool validRange(int64_t offset, uint64_t length, uint64_t fileSize) {
    return offset > 0 && length >= 64 && length <= 32*1024*1024 &&
           length <= fileSize && uint64_t(offset) <= fileSize-length;
}
struct Size {
    unsigned w{}, h{};
    uint64_t area() const { return uint64_t(w)*h; }
    bool allowed() const { return w && h && w<=16384 && h<=16384 && area()<=32'000'000; }
};
inline int orientation(int exif, int flip, Size jpeg) {
    if (exif >= 1 && exif <= 8) return exif;
    // Avoid rotating an already upright portrait preview a second time.
    if (jpeg.h > jpeg.w && (flip & 4)) return 1;
    constexpr int fromFlip[]{1,2,4,3,5,8,6,7};
    return flip>=0 && flip<=7 ? fromFlip[flip] : 1;
}
struct Frame {
    Size size;
    Bytes pixels; // premultiplied BGRA, upright
    int exif{};
    std::string color;
};
struct Source {
    Bytes jpeg;
    int flip,color;
};
struct Result {
    std::shared_ptr<Source> source;
    Frame frame;
    std::string log, error;
    uint64_t fileSize{};
};
Size header(std::span<const unsigned char> jpeg);
Frame still(std::span<unsigned char> data,const std::wstring& extension,const std::wstring& profile);
Frame decode(std::span<unsigned char> jpeg, int flip, int colorSpace,
             const std::wstring& displayProfile);
Result load(const std::filesystem::path& path, const std::wstring& displayProfile = {},
            std::stop_token stop = {}, size_t cacheBudget = SIZE_MAX);
}
