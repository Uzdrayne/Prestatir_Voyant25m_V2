#include "VoyantController.h"
#include <Sync/Deadline.h>

namespace prestatir {

void VoyantController::setBatteryStatus(const BatteryStatus& status, uint32_t nowMs) {
    if (status.state != battery_.state) this->groupAnnouncement_.request();
    if (status.state == BatteryState::Shutdown && battery_.state != BatteryState::Shutdown) {
        abortSeries(seriesSession_.sessionId(), nowMs);
        seriesPreparedConfirmed_ = false;
        setOutput(Output::Off);
        // Do not turn a local power failure into a group-wide rollback.
        if (operation_.running) {
            for (size_t i = 0; i < operation_.count; ++i) {
                auto& target = operation_.targets[i];
                if (target.mac == this->self_ || target.confirmation == Confirmation::Pending) {
                    target.confirmation = Confirmation::Unconfirmed;
                    target.result = Result::Unavailable;
                }
            }
            operation_.result = Result::Unavailable;
            operation_.running = false;
        }
    }
    battery_ = status;
}

void VoyantController::resetParticipant(uint32_t nowMs) {
    groupBrightnessKnown_ = false;
    appliedRequest_ = 0;
    const uint32_t sessionId = seriesSession_.sessionId();
    if (seriesSession_.state() == SeriesSessionState::Prepared
        || seriesSession_.state() == SeriesSessionState::Scheduled) {
        if (!seriesSession_.cancel(sessionId, nowMs)) {
            if (seriesSession_.state() == SeriesSessionState::Running) {
                seriesSession_.stop(sessionId, nowMs);
                seriesSession_.reset(sessionId, nowMs);
            } else if (seriesSession_.state() == SeriesSessionState::Finished) {
                seriesSession_.reset(sessionId, nowMs);
            }
        }
    } else if (seriesSession_.state() == SeriesSessionState::Running) {
        seriesSession_.stop(sessionId, nowMs);
        seriesSession_.reset(sessionId, nowMs);
    } else if (seriesSession_.state() == SeriesSessionState::Finished) {
        seriesSession_.reset(sessionId, nowMs);
    }
}

SeriesReport VoyantController::localReport() const {
    SeriesReport report;
    report.quality = ReportQuality::Current;
    report.sessionId = seriesSession_.sessionId();
    report.state = seriesSession_.state();
    report.phase = seriesSession_.engine().state();
    return report;
}

void VoyantController::fillProgress(network::GroupProgress& progress) {
    if (role() != Role::Follower) return;
    published_ = localReport();
    if (++reportRevision_ == 0) ++reportRevision_;
    progress.revision = reportRevision_;
    progress.context = published_.sessionId;
    progress.request = appliedRequest_;
    progress.stage = static_cast<uint8_t>(published_.state);
    progress.phase = static_cast<uint8_t>(published_.phase);
}

void VoyantController::updateParticipant(uint32_t nowMs) {
    if (identifying_ && nowMs - identifyStartedMs_ >= 2000) {
        identifying_ = false;
    }
    seriesSession_.update(nowMs);
    if (role() == Role::Follower && (published_.sessionId != seriesSession_.sessionId()
        || published_.state != seriesSession_.state() || published_.phase != seriesSession_.engine().state()))
        groupAnnouncement_.request();
}

Result VoyantController::requireIdle(uint32_t nowMs, bool ownLeader) {
    if (ownLeader && seriesSession_.state() == SeriesSessionState::Finished)
        seriesSession_.reset(seriesSession_.sessionId(), nowMs);
    return seriesSession_.state() == SeriesSessionState::Idle ? Result::Ok : Result::Busy;
}

Result VoyantController::admitCore(network::GroupRequest request, uint32_t nowMs, bool ownLeader) {
    if (!batteryReady(battery_) && request != network::GroupRequest::Release) return Result::Unavailable;
    return request == network::GroupRequest::Clock ? Result::Ok : requireIdle(nowMs, ownLeader);
}

Result VoyantController::applyCommand(const VoyantMessage& message, uint32_t nowMs, bool ownLeader) {
    const auto result = applyLocal(message, nowMs, ownLeader);
    if (result == Result::Ok && VoyantProtocol::needsSession(message.command)) {
        appliedRequest_ = message.sequence;
        groupAnnouncement_.request();
    }
    return result;
}

Result VoyantController::applyLocal(const VoyantMessage& message, uint32_t nowMs, bool ownLeader) {
    const auto command = message.command;
    if (!batteryReady(battery_) && command != VoyantCommand::SeriesCancel
        && command != VoyantCommand::SeriesStop && command != VoyantCommand::SeriesAbort
        && command != VoyantCommand::GreenOff) {
        return Result::Unavailable;
    }
    if (!VoyantProtocol::needsSession(command) && requireIdle(nowMs, ownLeader) != Result::Ok)
        return Result::Busy;
    if (command == VoyantCommand::Identify) {
        identify(nowMs);
        return Result::Ok;
    }
    if (command == VoyantCommand::SeriesPrepare) {
        if (!SeriesEngine::validConfig(message.seriesConfig)) {
            return Result::Invalid;
        }
        if (!seriesSession_.prepare(message.sessionId, message.seriesConfig)) {
            return Result::Busy;
        }
        groupRedPercent_ = message.redPercent;
        groupGreenPercent_ = message.greenPercent;
        groupBrightnessKnown_ = true;
        setOutput(Output::Waiting);
        return Result::Ok;
    }
    if (command == VoyantCommand::SeriesCancel) {
        return seriesSession_.cancel(message.sessionId, nowMs) ? Result::Ok : Result::Busy;
    }
    if (command == VoyantCommand::SeriesStart) {
        if (!Deadline{message.startAtMs}.hasLead(nowMs, seriesStartMinLeadMs)) {
            return Result::Invalid;
        }
        if (!seriesSession_.schedule(message.sessionId, nowMs, message.startAtMs)) {
            return Result::Busy;
        }
        setOutput(Output::Waiting);
        return Result::Ok;
    }
    if (command == VoyantCommand::SeriesSkipReload) {
        if (!Deadline{message.startAtMs}.hasLead(nowMs, seriesStartMinLeadMs)) return Result::Invalid;
        if (!seriesSession_.scheduleSkipReload(message.sessionId, nowMs, message.startAtMs)) {
            return Result::Busy;
        }
        return Result::Ok;
    }
    if (command == VoyantCommand::SeriesStop) {
        if (!Deadline{message.startAtMs}.hasLead(nowMs, seriesStartMinLeadMs)) return Result::Invalid;
        if (!seriesSession_.scheduleStop(message.sessionId, nowMs, message.startAtMs)) return Result::Busy;
        return Result::Ok;
    }
    if (command == VoyantCommand::SeriesAbort) {
        if (!abortSeries(message.sessionId, nowMs)) return Result::Busy;
        return Result::Ok;
    }
    if (command == VoyantCommand::GreenOn || command == VoyantCommand::GreenOff) {
        setOutput(command == VoyantCommand::GreenOn ? Output::Green : Output::Off);
    } else {
        return Result::Invalid;
    }
    return Result::Ok;
}

bool VoyantController::ledOverride(uint32_t nowMs, uint8_t& red, uint8_t& green) const {
    if (identifying_ && nowMs - identifyStartedMs_ < 2000) {
        red = 0;
        green = (nowMs - identifyStartedMs_) % 500 < 250 ? 255 : 0;
        return true;
    }
    if (output_ == Output::Waiting) {
        return false;
    }
    red = 0;
    green = output_ == Output::Green ? 255 : 0;
    return true;
}

void VoyantController::ledBrightness(uint8_t& redPercent, uint8_t& greenPercent) const {
    const bool followed = this->role() == Role::Follower && groupBrightnessKnown_;
    redPercent = followed ? groupRedPercent_ : ownRedPercent_;
    greenPercent = followed ? groupGreenPercent_ : ownGreenPercent_;
}

} // namespace prestatir
