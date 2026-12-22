// Reads the controller and sends its buttons as keys to the game window in front, on a thread of
// its own (a slow frame of the app never delays or sticks a button). Keys only ever go out while
// that very window is the foreground window; they are let go as soon as it is not.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../app/PadFeed.hpp"

namespace pv::platform {

struct FeedPlan {
    void* window = nullptr;         // the focused game's window; null: no game gets the controller now
    uint64_t game = 0;              // its handheld
    app::feed::Keys keys;
    app::Bindings bindings;
    std::vector<int> xinput;        // the XInput controllers read, any of them
    uint32_t generic = 0;           // what the generic ones hold (app::feed::buttons), read by the app
};

class PadFeeder {
public:
    PadFeeder();
    ~PadFeeder(); // every key is let go
    void set(const FeedPlan& plan);
    bool sent(int vk) const;        // this key is down by the controller, or was a moment ago
    uint32_t keys_sent() const;     // presses so far
    // Checks only: XInput controller 1 holds these buttons (xi:: codes) besides its own.
    static void test_hold(const std::vector<int>& codes);
    static std::vector<int> test_held();

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace pv::platform
