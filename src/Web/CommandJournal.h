#pragma once

#include "../Group/GroupController.h"

namespace prestatir {

enum class WebPhase : uint8_t { Barrier, Accepted, Completed, Rejected };
enum class WebError : uint8_t { None, Busy, Unavailable };
enum class Admission : uint8_t { New, Replay, Stale, Conflict, InFlight };

struct WebReceipt {
    char client[17]{};
    uint32_t sequence = 0;
    uint32_t requestId = 0;
    uint32_t touchedMs = 0;
    Action action = Action::Create;
    MacAddress target;
    SeriesConfig seriesConfig{0, 0, 0, 0};
    WebPhase phase = WebPhase::Barrier;
    WebError error = WebError::None;
    GroupOperation operation;
    bool used = false;
    bool connected = false;
};

class CommandJournal {
public:
    static constexpr size_t capacity = 8;

    int open(const char* client, uint32_t lastSequence, uint32_t nowMs);
    void disconnect(size_t slot) { receipts_[slot].connected = false; }
    Admission submit(size_t slot, uint32_t sequence, Action action, const MacAddress& target,
                     const SeriesConfig& seriesConfig, uint32_t requestId, bool busy,
                     bool radioReady, uint32_t nowMs);
    const WebReceipt* complete(const GroupOperation& operation);
    const WebReceipt* lookup(size_t slot, uint32_t sequence) const;
    const WebReceipt& receipt(size_t slot) const { return receipts_[slot]; }

private:
    WebReceipt receipts_[capacity]{};
};

enum class FrameResult : uint8_t { More, Complete, Invalid, TooLarge };

class TextFrame {
public:
    static constexpr size_t maxBytes = 384;
    FrameResult append(uint32_t frameNumber, uint32_t index, uint32_t frameLength,
                       bool final, const uint8_t* data, size_t length);
    const char* data() const { return data_; }
    size_t size() const { return size_; }

private:
    char data_[maxBytes + 1]{};
    size_t size_ = 0;
    uint32_t frame_ = 0;
    uint32_t index_ = 0;
    uint32_t frameLength_ = 0;
    bool final_ = false;
    bool active_ = false;
};

} // namespace prestatir
