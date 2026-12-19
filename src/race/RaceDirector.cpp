#include "race/RaceDirector.h"

#include <algorithm>
#include <cmath>

#include "car/Car.h"
#include "core/Random.h"
#include "race/RaceContext.h"
#include "track/Track.h"

namespace {

constexpr double kLightInterval = 0.8;  // one red light every 0.8 s
constexpr double kBucket = 10.0;        // metres per gap-timing bucket
constexpr double kBucketOffset = 400.0; // the grid starts behind distance 0
constexpr double kBlueFlagRange = 30.0; // a lapped car this close ahead moves over

}  // namespace

RaceDirector::RaceDirector(const Track& track, std::vector<std::unique_ptr<Car>>& cars, int totalLaps,
                           Random& rng)
    : track_(track), cars_(cars), totalLaps_(totalLaps) {
    // All five lights, then a random hold before they go out.
    lightsOutAt_ = kLights * kLightInterval + rng.uniform(0.4, 1.6);
    duels_.setDemo(isDemoRace(totalLaps_));

    const size_t n = cars_.size();
    positionById_.assign(n, 0);
    lapsSeen_.assign(n, 0);
    lastBucket_.assign(n, -1);
    const size_t buckets =
        static_cast<size_t>((kBucketOffset + (totalLaps_ + 2) * track_.length()) / kBucket) + 1;
    passTimes_.assign(n, std::vector<float>(buckets, 0.0f));

    // Teammates share a pit box (double stack).
    for (auto& car : cars_) {
        for (auto& other : cars_) {
            if (other != car && other->teamIndex() == car->teamIndex()) car->setTeammate(other.get());
        }
    }

    updateOrder();
}

void RaceDirector::update(double dt, Random& rng) {
    if (phase_ == Phase::StartLights) {
        lightsTimer_ += dt;
        if (lightsTimer_ >= lightsOutAt_) {
            phase_ = Phase::Racing;
            raceTime_ = 0.0;
            for (auto& car : cars_) car->startLapClock(0.0);
        }
        return;
    }

    raceTime_ += dt;
    const RaceContext ctx{track_, *this, rng, raceTime_, totalLaps_};
    findCarsAhead(false);
    for (auto& car : cars_) car->update(dt, ctx);
    findCarsAhead(true);
    const bool firstLap = leader() == nullptr || leader()->lapsCompleted() == 0;
    duels_.update(dt, cars_, track_, rng, raceTime_, firstLap);

    checkLaps();
    recordPassTimes();
    updateOrder();
}

int RaceDirector::lightsOn() const {
    if (phase_ != Phase::StartLights) return 0;
    return std::min(kLights, static_cast<int>(lightsTimer_ / kLightInterval));
}

bool RaceDirector::allFinished() const {
    return std::all_of(cars_.begin(), cars_.end(),
                       [](const std::unique_ptr<Car>& car) { return car->finished() || car->retired(); });
}

void RaceDirector::checkLaps() {
    for (auto& car : cars_) {
        const int id = car->id();
        if (car->retired()) continue;  // a stopped car never takes the flag
        const int done = car->lapsCompleted();
        while (lapsSeen_[id] < done) {
            ++lapsSeen_[id];
            car->completeLap(raceTime_);
            // The leader takes the flag after the last lap; everyone else at their next crossing.
            if (!car->finished() && (chequered_ || lapsSeen_[id] >= totalLaps_)) {
                chequered_ = true;
                car->finishRace(++finishedCount_, raceTime_);
                // Every car must use at least two compounds (one stop minimum).
                if (car->compoundsUsed() < 2) car->disqualify();
            }
        }
    }
}

// No car drives through the one ahead of it. Before the tick each car learns which car it is
// racing directly behind (and does not drive into it); after the tick a bigger overlap, e.g.
// from merging out of the pit lane, is pushed back. Lapped cars move over (blue flag).
void RaceDirector::findCarsAhead(bool afterMove) {
    const auto onTrack = [](const Car* c) { return !c->outOfRace() && !c->finished() && !c->inPitLane(); };
    std::vector<Car*> running;
    for (auto& car : cars_) {
        if (onTrack(car.get())) running.push_back(car.get());
        else if (!afterMove) car->setCarAhead(nullptr, 0.0);
    }
    // Front to back, so a queue settles in one pass.
    std::sort(running.begin(), running.end(),
              [](const Car* a, const Car* b) { return a->totalDistance() > b->totalDistance(); });

    for (Car* car : running) {
        const Car* ahead = nullptr;   // racing for position (same lap or laps ahead)
        Car* lapped = nullptr;        // physically ahead but a lap or more behind
        double aheadGap = 0.0, lappedGap = 0.0;
        for (Car* other : running) {
            if (other == car) continue;
            const double gap = track_.wrap(other->totalDistance() - car->totalDistance());
            if (other->totalDistance() > car->totalDistance()) {
                if (ahead == nullptr || gap < aheadGap) {
                    ahead = other;
                    aheadGap = gap;
                }
            } else if (lapped == nullptr || gap < lappedGap) {
                lapped = other;
                lappedGap = gap;
            }
        }
        if (afterMove) {
            if (ahead != nullptr && !car->passing(*ahead)) car->keepBehind(*ahead, aheadGap);
        } else {
            car->setCarAhead(ahead, aheadGap);
            if (lapped != nullptr && lappedGap < kBlueFlagRange) lapped->giveWay(car->lateral() >= 0.0 ? -1.0 : 1.0);
        }
    }
}

void RaceDirector::recordPassTimes() {
    for (auto& car : cars_) {
        const int id = car->id();
        const int bucket = static_cast<int>((car->totalDistance() + kBucketOffset) / kBucket);
        const int last = std::min(bucket, static_cast<int>(passTimes_[id].size()) - 1);
        while (lastBucket_[id] < last) {
            ++lastBucket_[id];
            passTimes_[id][lastBucket_[id]] = static_cast<float>(raceTime_);
        }
    }
}

void RaceDirector::updateOrder() {
    order_.clear();
    for (auto& car : cars_) order_.push_back(car.get());
    // 0: running or finished, 1: retired (DNF), 2: disqualified (DSQ)
    const auto group = [](const Car* c) { return c->disqualified() ? 2 : c->retired() ? 1 : 0; };
    std::stable_sort(order_.begin(), order_.end(), [&group](const Car* a, const Car* b) {
        if (group(a) != group(b)) return group(a) < group(b);
        if (group(a) == 1) return a->totalDistance() > b->totalDistance();  // the later DNF ranks higher
        // Finished cars: more laps first, then the order they took the flag. A lapped car can
        // cross the line right after the winner, but it is still classified behind the cars on the lead lap.
        if (a->finished() && b->finished()) {
            if (a->lapsAtFinish() != b->lapsAtFinish()) return a->lapsAtFinish() > b->lapsAtFinish();
            return a->finishPlace() < b->finishPlace();
        }
        // One finished, one still running: the runner finishes at its next crossing, with one more lap.
        if (a->finished()) return a->lapsAtFinish() > b->lapsCompleted();
        if (b->finished()) return a->lapsCompleted() >= b->lapsAtFinish();
        return a->totalDistance() > b->totalDistance();
    });
    for (size_t i = 0; i < order_.size(); ++i) positionById_[order_[i]->id()] = static_cast<int>(i) + 1;
}

int RaceDirector::positionOf(const Car& car) const {
    return positionById_[car.id()];
}

double RaceDirector::timeAtDistance(const Car& car, double totalDistance) const {
    const int bucket = static_cast<int>((totalDistance + kBucketOffset) / kBucket);
    if (bucket < 0 || bucket > lastBucket_[car.id()]) return -1.0;
    return passTimes_[car.id()][bucket];
}

double RaceDirector::gapAhead(const Car& car) const {
    const int pos = positionOf(car);
    if (pos <= 1 || phase_ != Phase::Racing || car.outOfRace()) return -1.0;
    const Car& ahead = *order_[pos - 2];
    const double t = timeAtDistance(ahead, car.totalDistance());
    return t < 0.0 ? -1.0 : raceTime_ - t;
}

double RaceDirector::gapBehind(const Car& car) const {
    const int pos = positionOf(car);
    if (pos >= static_cast<int>(order_.size()) || phase_ != Phase::Racing) return -1.0;
    if (order_[pos]->outOfRace()) return -1.0;  // nobody racing behind
    return gapAhead(*order_[pos]);
}

double RaceDirector::gapToLeader(const Car& car) const {
    const Car* first = leader();
    if (first == nullptr || first == &car || phase_ != Phase::Racing) return 0.0;
    if (car.finished()) return car.finishTime() - first->finishTime();
    const double t = timeAtDistance(*first, car.totalDistance());
    return t < 0.0 ? 0.0 : raceTime_ - t;
}

int RaceDirector::lapsBehindLeader(const Car& car) const {
    const Car* first = leader();
    if (first == nullptr) return 0;
    if (car.finished()) return std::max(0, totalLaps_ - car.lapsAtFinish());
    // Once the leader has finished it keeps driving a cool-down lap, so compare with the race distance.
    const double leaderDistance = first->finished() ? totalLaps_ * track_.length() : first->totalDistance();
    return std::max(0, static_cast<int>(std::floor((leaderDistance - car.totalDistance()) / track_.length())));
}
