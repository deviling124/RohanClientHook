#pragma once
#include "../../shared/BuffPauseProtocol.h"
#include <windows.h>

// The effect whose time the server has stopped. Written by the packet decoder, read by the effect timer.
namespace BuffPause {
// The client's 32-byte effect record: +0 skill, +3 when it began (timeGetTime), +0xC its whole time.
constexpr unsigned RecordStart = 3, RecordTime = 0x0C;

// Moves the start so that `left` remains at `now`; the client works out what it shows and when it ends from these two.
inline void Hold(unsigned char* record, std::uint32_t left, std::uint32_t now) {
    std::uint32_t whole = 0;
    std::memcpy(&whole, record + RecordTime, 4);
    const std::uint32_t start = now - (left < whole ? whole - left : 0);
    std::memcpy(record + RecordStart, &start, 4);
}

class Store {
public:
    void Apply(const BuffPauseWire::Message& message, unsigned long long now) {
        AcquireSRWLockExclusive(&lock);
        if (message.paused) {
            current = message;
            expires = now + BuffPauseWire::ExpiryMs;
        } else if (current.skill == message.skill) {
            current = {};
        }
        ReleaseSRWLockExclusive(&lock);
    }
    // The stopped effect, or skill 0 for none.
    BuffPauseWire::Message Current(unsigned long long now) {
        AcquireSRWLockShared(&lock);
        const auto out = current.paused && now < expires ? current : BuffPauseWire::Message{};
        ReleaseSRWLockShared(&lock);
        return out;
    }
private:
    BuffPauseWire::Message current;
    unsigned long long expires = 0;
    SRWLOCK lock = SRWLOCK_INIT;
};
inline Store Paused;
}
