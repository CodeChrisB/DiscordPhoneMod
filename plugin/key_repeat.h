// Key repeat for a polled keyboard: only the key pressed last repeats, first after DELAY, then every EVERY ms.
#pragma once
struct KeyRepeat {
    static constexpr unsigned long long DELAY = 400, EVERY = 100;
    int vk = 0; unsigned long long next = 0;
    void press(int k, unsigned long long now) { vk = k; next = now + DELAY; }
    void stop() { vk = 0; }
    bool due(bool held, unsigned long long now) {  // call every tick
        if (!held) vk = 0;
        if (!vk || now < next) return false;
        next += EVERY;
        if (next <= now) next = now + EVERY;  // after a hang: go on at the normal pace, no burst
        return true;
    }
};
