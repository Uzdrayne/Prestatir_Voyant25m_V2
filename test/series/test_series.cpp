#include "../../src/Game/SeriesEngine.h"
#include "../../src/Game/Disciplines.h"
#include "../../src/Game/SeriesSession.h"
#include "../../src/Sync/ClockSync.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

using prestatir::SeriesConfig;
using prestatir::SeriesEngine;
using prestatir::SeriesSession;
using prestatir::SeriesSessionState;
using prestatir::SeriesState;

static void phasesAndAbsoluteDeadlines() {
    SeriesEngine series;
    assert(series.configure({1000, 2000, 3000, 2}));
    assert(series.schedule(100, 200));
    assert(series.state() == SeriesState::Scheduled);
    assert(series.remainingMs(100) == 100);
    assert(series.remainingMs(199) == 1);
    series.update(200);
    assert(series.state() == SeriesState::Reloading && series.repetition() == 1);
    assert(series.remainingMs(200) == 1000);
    series.update(1200);
    assert(series.state() == SeriesState::Red && series.repetition() == 1);
    assert(series.remainingMs(1200) == 2000);
    series.update(3207);
    assert(series.state() == SeriesState::Green && series.repetition() == 1);
    assert(series.remainingMs(3207) == 2993);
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
    assert(duel->id == prestatir::DisciplineId::Duel37);
    SeriesEngine series;
    assert(series.configure({7000, duel->redMs, duel->greenMs, duel->repetitions}));
    assert(series.schedule(0, 0));
    series.update(14000);
    assert(series.state() == SeriesState::Green);
    assert(series.repetition() == 1);
    assert(prestatir::presetDiscipline(prestatir::presetDisciplineCount) == nullptr);
    SeriesEngine defaultSeries;
    assert(defaultSeries.config().reloadMs == prestatir::defaultReloadMs);
    SeriesSession defaultSession;
    assert(defaultSession.engine().config().reloadMs == prestatir::defaultReloadMs);
    assert(prestatir::defaultReloadMs == 60000);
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

    prestatir::ClockSyncEstimator estimator;
    assert(estimator.addSample(1000, 1124, 1126, 1010));
    assert(estimator.addSample(2000, 2126, 2128, 2010));
    assert(estimator.addSample(3000, 3122, 3124, 3010));
    prestatir::ClockQuality quality{};
    assert(estimator.quality(4000, 5000, 20, 8, quality));
    assert(quality.offsetMs == 120 && quality.roundTripMs == 8);
    assert(quality.uncertaintyMs == 6 && quality.sampleCount == 3);
    prestatir::ClockDiagnostics stats;
    assert(!estimator.quality(4000, 500, 20, 8, quality, &stats));
    assert(stats.expired == 3 && stats.usable == 0 && stats.newestAgeMs == 990);
    assert(!estimator.quality(4000, 5000, 7, 8, quality, &stats));
    assert(stats.expired == 0 && stats.slow == 3 && stats.worstRecentRttMs == 8);
    assert(!estimator.quality(4000, 5000, 20, 5, quality, &stats));
    assert(stats.usable == 3 && stats.slow == 0 && stats.uncertaintyMs == 6);

    // C3 bench, request 77: one low-RTT sample aged out between state and command.
    prestatir::ClockSyncEstimator bench;
    assert(bench.addSample(72200, 58366, 58366, 72204));
    assert(bench.addSample(72701, 58868, 58868, 72714));
    assert(bench.addSample(73202, 59368, 59368, 73214));
    assert(bench.addSample(73703, 59873, 59873, 73711));
    assert(bench.quality(74192, 2000, 20, 8, quality));
    assert(!bench.quality(74206, 2000, 20, 8, quality, &stats));
    assert(stats.expired == 1 && stats.usable == 3 && stats.uncertaintyMs == 9);
}

static void seriesSessionLifecycle() {
    SeriesSession session;
    const SeriesConfig config{100, 100, 200, 1};
    assert(!session.prepare(0, config));
    assert(session.prepare(42, config));
    assert(session.state() == SeriesSessionState::Prepared);
    assert(session.sessionId() == 42);
    assert(session.prepare(42, config));
    assert(!session.prepare(42, {100, 100, 201, 1}));
    assert(!session.schedule(41, 100, 200));
    assert(!session.cancel(41, 100));

    assert(session.schedule(42, 100, 200));
    assert(session.state() == SeriesSessionState::Scheduled);
    assert(session.schedule(42, 150, 200));
    assert(!session.schedule(42, 150, 201));

    session.update(300);
    assert(session.engine().state() == SeriesState::Red);
    assert(!session.cancel(42, 320));
    assert(session.state() == SeriesSessionState::Running);
    assert(session.stop(42, 350));
    assert(session.state() == SeriesSessionState::Finished);
    assert(session.stop(42, 351));
    assert(!session.prepare(42, config));
    assert(session.prepare(43, config));
    assert(session.state() == SeriesSessionState::Prepared);
    assert(session.cancel(43, 351));
    assert(session.state() == SeriesSessionState::Idle);
    assert(session.sessionId() == 0);

    assert(session.prepare(44, config));
    assert(session.cancel(44, 352));
    assert(session.cancel(44, 353));
    assert(session.state() == SeriesSessionState::Idle);

    assert(session.prepare(45, config));
    assert(session.schedule(45, 1000, 1100));
    assert(session.cancel(45, 1050));
    assert(session.state() == SeriesSessionState::Idle);

    // A started series can still be cancelled while reloading, before any light.
    assert(session.prepare(47, config));
    assert(session.schedule(47, 2000, 2100));
    assert(session.cancel(47, 2150));
    assert(session.state() == SeriesSessionState::Idle);
    assert(session.sessionId() == 0);

    SeriesSession resettable;
    assert(resettable.prepare(46, config));
    assert(resettable.schedule(46, 1000, 1000));
    assert(resettable.stop(46, 1000));
    assert(resettable.reset(46, 1000));
    assert(resettable.state() == SeriesSessionState::Idle);
}

static void deferredActionsUseTheirDeadlineAndStopInvalidatesSkip() {
    SeriesSession session;
    assert(session.prepare(80, {60000, 2000, 3000, 2}));
    assert(session.schedule(80, 1000, 1000));
    assert(session.scheduleSkipReload(80, 1100, 1600));
    assert(session.scheduleSkipReload(80, 1200, 1600));
    assert(!session.scheduleSkipReload(80, 1200, 1700));
    session.update(1599);
    assert(session.engine().state() == SeriesState::Reloading);
    session.update(1800);
    assert(session.engine().state() == SeriesState::Red);
    assert(session.engine().remainingMs(1800) == 1800);
    assert(session.scheduleStop(80, 1800, 2300));
    session.update(2299);
    assert(session.engine().state() == SeriesState::Red);
    session.update(2300);
    assert(session.state() == SeriesSessionState::Finished);

    assert(session.prepare(81, {60000, 2000, 3000, 2}));
    assert(session.schedule(81, 3000, 3000));
    assert(session.scheduleSkipReload(81, 3100, 3600));
    assert(session.stop(81, 3200));
    session.update(5000);
    assert(session.state() == SeriesSessionState::Finished);
}

static void deferredActionsRejectNaturalBoundaryAndHandleWraparound() {
    SeriesSession session;
    assert(session.prepare(90, {1000, 1000, 1000, 1}));
    const uint32_t start = UINT32_MAX - 700;
    assert(session.schedule(90, start, start));
    assert(!session.scheduleSkipReload(90, start + 500, start + 1000));
    assert(session.scheduleSkipReload(90, start + 201, 0));
    session.update(UINT32_MAX);
    assert(session.engine().state() == SeriesState::Reloading);
    session.update(0);
    assert(session.engine().state() == SeriesState::Red);
    assert(session.engine().remainingMs(0) == 1000);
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
    seriesSessionLifecycle();
    deferredActionsUseTheirDeadlineAndStopInvalidatesSkip();
    deferredActionsRejectNaturalBoundaryAndHandleWraparound();
    puts("Series engine tests passed");
    return 0;
}
