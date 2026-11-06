#pragma once
#include <algorithm>
#include <cmath>
// Display damping only; never part of audio processing.
class MeterBallistics {
public:
    static constexpr double attackSeconds=.03,releaseSeconds=.25;
    void reset(float value=0) { db=clamp(value); }
    float advance(float reductionDb,double elapsedSeconds) {
        if(!std::isfinite(elapsedSeconds) || elapsedSeconds<=0) return db;
        const auto target=clamp(reductionDb);
        const auto tau=target>db?attackSeconds:releaseSeconds;
        db+=static_cast<float>(-std::expm1(-elapsedSeconds/tau)*(target-db));
        if(db<.005f && target==0.f) db=0;
        return db;
    }
    float getReductionDb() const { return db; }
private:
    static float clamp(float value) { return std::isfinite(value)?std::clamp(value,0.f,60.f):0.f; }
    float db=0;
};
