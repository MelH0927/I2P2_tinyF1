#pragma once

#include <deque>
#include <string>
#include <vector>

#include "car/Car.h"

class Car;
class RaceDirector;

// Who is talking: the race engineer (white on the radio card) or our driver (team colour).
enum class Speaker { Engineer, Driver };

struct RadioMessage {
    std::string text;
    double timeLeft;  // seconds it stays on screen
    Speaker speaker = Speaker::Engineer;
};

// The race engineer. Watches the player's car and sends short messages.
// Also reports every DNF in the race.
// Questions that need a Y / N answer (team orders) are asked by TeamOrders.
class RadioSystem {
public:
    // seconds: how long it stays on the card (default 6; a question stays until it is answered).
    void say(const std::string& text, Speaker speaker = Speaker::Engineer, double seconds = 6.0);
    void driverSays(const std::string& text) { say(text, Speaker::Driver); }
    void update(double dt);
    void watch(const Car& player, const RaceDirector& director);

    const std::deque<RadioMessage>& messages() const { return messages_; }
    // Messages said since the last call, oldest first (for the radio sound).
    std::vector<RadioMessage> takeNew();

private:
    std::deque<RadioMessage> messages_;
    std::vector<RadioMessage> new_;

    // what the engineer has already said, so nothing repeats every frame
    bool started_ = false;
    bool stressWarned_ = false;
    bool powerCutSaid_ = false;
    bool pitRequested_ = false;
    int pitStops_ = 0;
    int lapsSeen_ = 0;
    bool finishedSaid_ = false;
    int duelSeen_ = 0;           // id of the last duel result we talked about
    int damageSeen_ = 0;         // 0 none, 1 light, 2 heavy
    bool overtakeExplained_ = false;
    std::vector<bool> retiredSaid_;  // by car id: every DNF gets a message
};
