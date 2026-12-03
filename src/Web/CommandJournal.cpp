#include "CommandJournal.h"

#include <string.h>

namespace prestatir {
namespace {
bool sameConfig(const SeriesConfig& left, const SeriesConfig& right) {
    return left.reloadMs == right.reloadMs && left.redMs == right.redMs
        && left.greenMs == right.greenMs && left.repetitions == right.repetitions;
}
}

int CommandJournal::open(const char* client, uint32_t lastSequence, uint32_t nowMs) {
    int slot = -1;
    uint32_t oldestAge = 0;
    for (size_t i = 0; i < capacity; ++i) {
        auto& receipt = receipts_[i];
        if (receipt.used && strcmp(receipt.client, client) == 0) {
            receipt.connected = true;
            receipt.touchedMs = nowMs;
            return static_cast<int>(i);
        }
        if (!receipt.used) {
            slot = static_cast<int>(i);
            oldestAge = UINT32_MAX;
        } else if (!receipt.connected && receipt.phase != WebPhase::Accepted
            && nowMs - receipt.touchedMs >= oldestAge) {
            slot = static_cast<int>(i);
            oldestAge = nowMs - receipt.touchedMs;
        }
    }
    if (slot < 0) {
        return -1;
    }
    auto& receipt = receipts_[slot];
    receipt = WebReceipt{};
    memcpy(receipt.client, client, sizeof(receipt.client));
    receipt.used = true;
    receipt.connected = true;
    receipt.sequence = lastSequence; // A forgotten pending request must never become a new command.
    receipt.touchedMs = nowMs;
    return slot;
}

Admission CommandJournal::submit(size_t slot, uint32_t sequence, Action action, const MacAddress& target,
                                 const SeriesConfig& seriesConfig, uint32_t requestId,
                                 bool busy, bool radioReady, uint32_t nowMs) {
    auto& receipt = receipts_[slot];
    receipt.touchedMs = nowMs;
    if (sequence == receipt.sequence && receipt.phase != WebPhase::Barrier) {
        return receipt.action == action && receipt.target == target
            && sameConfig(receipt.seriesConfig, seriesConfig) ? Admission::Replay : Admission::Conflict;
    }
    if (sequence == 0 || sequence <= receipt.sequence) {
        return Admission::Stale;
    }
    if (receipt.phase == WebPhase::Accepted) {
        return Admission::InFlight;
    }
    receipt.sequence = sequence;
    receipt.action = action;
    receipt.target = target;
    receipt.seriesConfig = seriesConfig;
    receipt.requestId = requestId;
    receipt.operation = GroupOperation{};
    receipt.error = !radioReady ? WebError::Unavailable : busy ? WebError::Busy : WebError::None;
    receipt.phase = receipt.error == WebError::None ? WebPhase::Accepted : WebPhase::Rejected;
    if (receipt.error != WebError::None) receipt.requestId = 0;
    return Admission::New;
}

const WebReceipt* CommandJournal::complete(const GroupOperation& operation) {
    if (operation.running) {
        return nullptr;
    }
    for (auto& receipt : receipts_) {
        if (receipt.phase == WebPhase::Accepted && receipt.requestId == operation.requestId) {
            receipt.phase = WebPhase::Completed;
            receipt.operation = operation;
            return &receipt;
        }
    }
    return nullptr;
}

const WebReceipt* CommandJournal::lookup(size_t slot, uint32_t sequence) const {
    const auto& receipt = receipts_[slot];
    return receipt.phase != WebPhase::Barrier && receipt.sequence == sequence ? &receipt : nullptr;
}

FrameResult TextFrame::append(uint32_t frameNumber, uint32_t index, uint32_t frameLength,
                              bool final, const uint8_t* data, size_t length) {
    if (frameNumber == 0 && index == 0) {
        if (active_) {
            return FrameResult::Invalid;
        }
        size_ = 0;
        frame_ = 0;
        index_ = 0;
        active_ = true;
    }
    if (active_ && frameNumber == frame_ && index == 0 && index_ == 0) {
        if (frameLength > maxBytes - size_) return FrameResult::TooLarge;
        frameLength_ = frameLength;
        final_ = final;
    }
    if (!active_ || frameNumber != frame_ || index != index_ || frameLength != frameLength_ || final != final_
        || index > frameLength
        || length > frameLength - index || (length == 0 && frameLength != 0)) {
        return FrameResult::Invalid;
    }
    if (length > maxBytes - size_) {
        return FrameResult::TooLarge;
    }
    memcpy(data_ + size_, data, length);
    size_ += length;
    index_ += static_cast<uint32_t>(length);
    if (index_ != frameLength) {
        return FrameResult::More;
    }
    if (!final) {
        ++frame_;
        index_ = 0;
        return FrameResult::More;
    }
    data_[size_] = '\0';
    active_ = false;
    return FrameResult::Complete;
}

} // namespace prestatir
