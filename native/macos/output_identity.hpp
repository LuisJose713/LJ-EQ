#pragma once
#include <cstdint>
#include <cmath>
#include <string>
namespace ljeq::macos {
// A numeric HAL object ID may be reused after unplugging a device.
// Treat incomplete snapshots as incompatible; never reuse a stale route.
struct OutputIdentity {
    std::uint32_t id=0,stream=0;
    double rate=0;
    std::string uid;
    bool alive=false,format_ok=false,planar=false;
    bool valid() const noexcept {
        return id&&stream&&alive&&format_ok&&!uid.empty()&&std::isfinite(rate)
            &&rate>=44100&&rate<=192000&&std::floor(rate)==rate;
    }
    bool matches(const OutputIdentity& other) const noexcept {
        return valid()&&other.valid()&&id==other.id&&stream==other.stream&&rate==other.rate&&uid==other.uid&&planar==other.planar;
    }
};
}
