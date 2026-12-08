#pragma once

#include <chrono>

// Presentation clock for the service's remaining_ms snapshot.
class ManagerDiagnosticClock {
    using Clock=std::chrono::steady_clock;
    Clock::time_point deadline{};
public:
    using TimePoint=Clock::time_point;

    void observe(bool collecting,int remainingMs,TimePoint received) {
        deadline=collecting && remainingMs>0 && remainingMs<=30000?
            received+std::chrono::milliseconds(remainingMs):TimePoint{};
    }

    int seconds(TimePoint now) const {
        if(deadline==TimePoint{} || now>=deadline)return 0;
        return int(std::chrono::ceil<std::chrono::seconds>(deadline-now).count());
    }
};
