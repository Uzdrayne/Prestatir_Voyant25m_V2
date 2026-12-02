#include "../../src/Game/SeriesEngine.h"
#include "../../src/Game/Disciplines.h"
#include "../../src/Sync/ClockSync.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

using prestatir::SeriesConfig;
using prestatir::SeriesEngine;
using prestatir::SeriesState;

static void phasesAndAbsoluteDeadlines() {
    SeriesEngine series;
    assert(series.configure({1000, 2000, 3000, 2}));
    assert(series.schedule(100, 200));
    assert(series.state() == SeriesState::Scheduled);
    series.update(200);
    assert(series.state() == SeriesState::Reloading && series.repetition() == 1);
    series.update(1200);
    assert(series.state() == SeriesState::Red && series.repetition() == 1);
    series.update(3207);
    assert(series.state() == SeriesState::Green && series.repetition() == 1);
    series.update(6200);
    assert(series.state() == SeriesState::Red && series.repetition() == 2);
    series.update(8200);
    assert(series.state() == SeriesState::Green && series.repetition() == 2);
    series.update(11200);
    assert(series.state() == SeriesState::Finished && series.repetition() == 2);
    series.update(12000);
    assert(series.state() == SeriesState::Finished);
}

static void skipAndStop() {
    SeriesEngine series;
    assert(series.configure({5000, 2000, 3000, 1}));
    assert(series.schedule(100, 100));
    assert(series.skipReload(1100));
    assert(series.state() == SeriesState::Red);
    series.update(3100);
    assert(series.state() == SeriesState::Green);
    assert(!series.skipReload(3100));
    assert(!series.reset());
    assert(series.stop());
    assert(series.state() == SeriesState::Finished);
    series.update(10000);
    assert(series.state() == SeriesState::Finished);
    assert(series.reset());
    assert(series.state() == SeriesState::Idle);
}

static void validationAndLateUpdate() {
    SeriesEngine series;
    assert(!series.configure({0, 0, 0, 1}));
    assert(!series.configure({0, 1, 1, 0}));
    assert(!series.configure({UINT32_MAX, 1, 1, 1}));
    assert(!series.schedule(100, 99));
    assert(series.configure({1000, 1000, 1000, 2}));
    assert(series.schedule(100, 100));
    assert(!series.configure({0, 1, 1, 1}));
    series.update(5100);
    assert(series.state() == SeriesState::Finished);
    assert(!series.stop());
    assert(!series.schedule(5100, 5100));
}

static void skipOnlyDuringReload() {
    SeriesEngine series;
    assert(series.configure({1000, 1000, 1000, 1}));
    assert(series.schedule(100, 200));
    assert(!series.skipReload(199));
    assert(series.state() == SeriesState::Scheduled);
    assert(!series.skipReload(1200));
    assert(series.state() == SeriesState::Red);
    series.update(2200);
    assert(series.state() == SeriesState::Green);
}

static void wraparoundAndZeroRed() {
    SeriesEngine series;
    assert(series.configure({100, 0, 200, 1}));
    const uint32_t start = UINT32_MAX - 50;
    assert(series.schedule(start - 100, start));
    series.update(start - 1);
    assert(series.state() == SeriesState::Scheduled);
    series.update(start);
    assert(series.state() == SeriesState::Reloading);
    series.update(start + 100);
    assert(series.state() == SeriesState::Green);
    series.update(start + 300);
    assert(series.state() == SeriesState::Finished);
}

static void sameScheduleWithDifferentClockOrigins() {
    SeriesEngine series[5];
    const uint32_t origins[] = {0, 123, 12345, 600000, UINT32_MAX - 100};
    for (size_t i = 0; i < 5; ++i) {
        assert(series[i].configure({1000, 7000, 3000, 5}));
        assert(series[i].schedule(origins[i], origins[i] + 200));
    }

    const uint32_t moments[] = {200, 1200, 8200, 11200, 21200, 51200};
    for (uint32_t moment : moments) {
        for (size_t i = 0; i < 5; ++i) {
            series[i].update(origins[i] + moment);
            assert(series[i].state() == series[0].state());
            assert(series[i].repetition() == series[0].repetition());
        }
    }
}

static void disciplineCanConfigureSeries() {
    const auto* duel = prestatir::presetDiscipline(4);
    assert(duel != nullptr);
    SeriesEngine series;
    assert(series.configure({7000, duel->redMs, duel->greenMs, duel->repetitions}));
    assert(series.schedule(0, 0));
    series.update(14000);
    assert(series.state() == SeriesState::Green);
    assert(series.repetition() == 1);
    assert(prestatir::presetDiscipline(prestatir::presetDisciplineCount) == nullptr);
}

static void clockMeasurements() {
    prestatir::ClockEstimate estimate{0, 0};
    assert(prestatir::estimateClock(1000, 1124, 1126, 1010, 20, estimate));
    assert(estimate.offsetMs == 120);
    assert(estimate.roundTripMs == 8);
    assert(prestatir::peerTime(2000, estimate.offsetMs) == 2120);

    assert(prestatir::estimateClock(1000, 904, 906, 1010, 20, estimate));
    assert(estimate.offsetMs == -100);
    assert(prestatir::peerTime(2000, estimate.offsetMs) == 1900);

    const uint32_t start = UINT32_MAX - 10;
    assert(prestatir::estimateClock(start, start + 34, start + 36,
                                    start + 10, 20, estimate));
    assert(estimate.offsetMs == 30 && estimate.roundTripMs == 8);
    assert(prestatir::peerTime(start, estimate.offsetMs) == start + 30);

    assert(prestatir::estimateClock(1000, 1000u + INT32_MAX + 3u,
                                    1000u + INT32_MAX + 5u, 1010, 20, estimate));
    assert(estimate.offsetMs == INT32_MAX - 1);

    assert(!prestatir::estimateClock(1000, 1124, 1127, 1002, 20, estimate));
    assert(!prestatir::estimateClock(1000, 1124, 1126, 1010, 7, estimate));
    assert(estimate.offsetMs == INT32_MAX - 1 && estimate.roundTripMs == 8);
}

int main() {
    phasesAndAbsoluteDeadlines();
    skipAndStop();
    validationAndLateUpdate();
    skipOnlyDuringReload();
    wraparoundAndZeroRed();
    sameScheduleWithDifferentClockOrigins();
    disciplineCanConfigureSeries();
    clockMeasurements();
    puts("Series engine tests passed");
    return 0;
}
