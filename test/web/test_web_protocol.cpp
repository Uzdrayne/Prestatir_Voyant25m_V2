#include "../../src/Voyant/VoyantRequest.h"
#include "../../src/Voyant/VoyantController.h"
#include <WebSocket/Journal.h>
#include <WebSocket/TextFrame.h>
#include <Web/GroupActions.h>

#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace prestatir;
using namespace prestatir::network;

using CommandJournal = Journal<VoyantRequest, VoyantOperation>;

VoyantRequest command(Action action, MacAddress target, SeriesConfig config) {
    VoyantRequest value;
    value.action = action;
    value.target = target;
    value.seriesConfig = config;
    return value;
}

void testJournalRecoveryAndDeduplication() {
    CommandJournal journal;
    const int slot = journal.open("0000000000000001", 0, 100);
    assert(slot >= 0);
    const MacAddress target{1, 2, 3, 4, 5, 6};
    const SeriesConfig emptyConfig{0, 0, 0, 0};
    assert(journal.submit(slot, 1, command(Action::Identify, target, emptyConfig), 10, false, true, 101) == Admission::New);
    assert(journal.receipt(slot).phase == WebPhase::Accepted);
    assert(journal.submit(slot, 1, command(Action::Identify, target, emptyConfig), 11, true, true, 102) == Admission::Replay);
    assert(journal.submit(slot, 1, command(Action::Pair, target, emptyConfig), 11, true, true, 102) == Admission::Conflict);
    assert(journal.submit(slot, 2, command(Action::Pair, target, emptyConfig), 11, true, true, 102) == Admission::InFlight);
    journal.disconnect(slot);
    assert(journal.open("0000000000000001", 1, 200) == slot);
    assert(journal.lookup(slot, 1)->requestId == 10);
    VoyantOperation operation;
    operation.requestId = 10;
    operation.action = Action::Identify;
    assert(!journal.complete(11, operation));
    assert(journal.complete(operation.requestId, operation));
    assert(journal.lookup(slot, 1)->phase == WebPhase::Completed);
    assert(journal.submit(slot, 1, command(Action::Identify, target, emptyConfig), 11, false, true, 201) == Admission::Replay);
    assert(journal.submit(slot, 2, command(Action::Pair, target, emptyConfig), 11, false, true, 202) == Admission::New);
    assert(journal.submit(slot, 1, command(Action::Identify, target, emptyConfig), 12, true, true, 203) == Admission::Stale);
}

void testRejectedCommandsCannotBecomeAcceptedOnRetry() {
    CommandJournal journal;
    const int slot = journal.open("0000000000000001", 0, 100);
    const SeriesConfig emptyConfig{0, 0, 0, 0};
    assert(journal.submit(slot, 1, command(Action::Create, {}, emptyConfig), 10, true, true, 101) == Admission::New);
    assert(journal.receipt(slot).phase == WebPhase::Rejected && journal.receipt(slot).requestId == 0);
    assert(journal.submit(slot, 1, command(Action::Create, {}, emptyConfig), 10, false, true, 102) == Admission::Replay);
    assert(journal.receipt(slot).error == WebError::Busy);
    assert(journal.submit(slot, 2, command(Action::Create, {}, emptyConfig), 10, false, false, 103) == Admission::New);
    assert(journal.receipt(slot).error == WebError::Unavailable);
}

void testSeriesConfigIsPartOfCommandIdentity() {
    CommandJournal journal;
    const int slot = journal.open("0000000000000001", 0, 100);
    const SeriesConfig config{60000, 7000, 10000, 1};
    assert(journal.submit(slot, 1, command(Action::SeriesPrepare, {}, config), 10, false, true, 101)
        == Admission::New);
    assert(journal.submit(slot, 1, command(Action::SeriesPrepare, {}, config), 11, true, true, 102)
        == Admission::Replay);
    assert(journal.submit(slot, 1, command(Action::SeriesPrepare, {},
                          {60000, 7000, 10000, 2}), 11, true, true, 103)
        == Admission::Conflict);
}

void testBoundedJournalAndForgottenPendingBarrier() {
    CommandJournal journal;
    const int first = journal.open("0000000000000001", 5, 100);
    assert(!journal.lookup(first, 5));
    const SeriesConfig emptyConfig{0, 0, 0, 0};
    assert(journal.submit(first, 5, command(Action::Create, {}, emptyConfig), 10, false, true, 101) == Admission::Stale);
    assert(journal.submit(first, 6, command(Action::Create, {}, emptyConfig), 10, false, true, 102) == Admission::New);
    journal.disconnect(first);
    for (size_t i = 1; i < CommandJournal::capacity; ++i) {
        char token[17];
        snprintf(token, sizeof(token), "%016u", static_cast<unsigned>(i + 1));
        assert(journal.open(token, 0, 200 + static_cast<uint32_t>(i)) >= 0);
    }
    assert(journal.open("0000000000000099", 0, 300) == -1); // Pending receipts cannot be evicted.
    VoyantOperation operation;
    operation.requestId = 10;
    assert(journal.complete(operation.requestId, operation));
    assert(journal.open("0000000000000099", 0, 301) == first);
    journal.disconnect(first);
    const int revived = journal.open("0000000000000001", 6, 302);
    assert(revived >= 0 && !journal.lookup(revived, 6));
    assert(journal.submit(revived, 6, command(Action::Create, {}, emptyConfig), 11, false, true, 303) == Admission::Stale);
}

void testFramesAreReassembledAndBounded() {
    TextFrame frame;
    const uint8_t first[] = {'{', '"', 'v', '"'};
    const uint8_t second[] = {':', '1', '}'};
    assert(frame.append(0, 0, 7, true, first, sizeof(first)) == FrameResult::More);
    assert(frame.append(0, 4, 7, true, second, sizeof(second)) == FrameResult::Complete);
    assert(frame.size() == 7 && strcmp(frame.data(), "{\"v\":1}") == 0);
    assert(frame.append(0, 0, 4, false, first, sizeof(first)) == FrameResult::More);
    assert(frame.append(1, 0, 3, true, second, sizeof(second)) == FrameResult::Complete);
    assert(strcmp(frame.data(), "{\"v\":1}") == 0);
    TextFrame broken;
    assert(broken.append(0, 0, 7, true, first, sizeof(first)) == FrameResult::More);
    assert(broken.append(0, 5, 7, true, second, sizeof(second)) == FrameResult::Invalid);
    TextFrame inconsistent;
    assert(inconsistent.append(0, 0, 7, true, first, sizeof(first)) == FrameResult::More);
    assert(inconsistent.append(0, 4, 8, true, second, sizeof(second)) == FrameResult::Invalid);
    TextFrame large;
    uint8_t bytes[TextFrame::maxBytes]{};
    assert(large.append(0, 0, sizeof(bytes), false, bytes, sizeof(bytes)) == FrameResult::More);
    assert(large.append(1, 0, 3, true, second, sizeof(second)) == FrameResult::TooLarge);
}

static void testGroupActions() {
    JsonDocument doc;
    VoyantRequest request;
    const auto read = [&] { return GroupActions<Action>::read(doc, request.action, request.target); };
    doc["action"] = "create";
    assert(read() == GroupActionMatch::Accepted && request.action == Action::Create);
    doc["action"] = "pair";
    assert(read() == GroupActionMatch::Invalid);
    doc["mac"] = "02:00:00:00:00:XY";
    assert(read() == GroupActionMatch::Invalid);
    doc["mac"] = "02:00:00:00:00:03";
    assert(read() == GroupActionMatch::Accepted && request.action == Action::Pair);
    doc["action"] = "unpair";
    assert(read() == GroupActionMatch::Accepted && request.action == Action::Unpair);
    doc["action"] = "identify";
    assert(read() == GroupActionMatch::Product);
    assert(!deserializeJson(doc, R"({"action":"create\u0000extra"})"));
    assert(read() == GroupActionMatch::Invalid);
}

int main() {
    testGroupActions();
    testJournalRecoveryAndDeduplication();
    testRejectedCommandsCannotBecomeAcceptedOnRetry();
    testSeriesConfigIsPartOfCommandIdentity();
    testBoundedJournalAndForgottenPendingBarrier();
    testFramesAreReassembledAndBounded();
    puts("WebSocket protocol tests passed");
}
