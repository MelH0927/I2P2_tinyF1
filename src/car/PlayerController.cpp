#include "car/PlayerController.h"

#include <allegro5/allegro.h>

#include "car/Car.h"
#include "race/RaceContext.h"

void PlayerController::onKeyDown(int keycode) {
    pressed_.push_back(keycode);
}

void PlayerController::think(Car& car, const RaceContext& ctx, double /*dt*/) {
    for (int key : pressed_) {
        switch (key) {
            case ALLEGRO_KEY_SPACE: car.pressBrake(); break;
            case ALLEGRO_KEY_W: car.pressStraightMode(ctx.rng); break;
            case ALLEGRO_KEY_E: car.cycleEnergyMode(); break;
            case ALLEGRO_KEY_Q: car.pressBoost(); break;
            case ALLEGRO_KEY_P: car.togglePitRequest(); break;
            case ALLEGRO_KEY_ENTER: car.confirmPitTyre(); break;  // the pit tyre is final
            // Left / right: the duel side while a duel prompt is open, otherwise the pit tyre.
            case ALLEGRO_KEY_LEFT:
                if (car.duelOpen()) car.chooseDuelSide(Side::Left);
                else car.cyclePitTyre(-1);
                break;
            case ALLEGRO_KEY_RIGHT:
                if (car.duelOpen()) car.chooseDuelSide(Side::Right);
                else car.cyclePitTyre(+1);
                break;
            case ALLEGRO_KEY_R: car.pressOvertake(); break;
            // Y / N (team radio) arrive with team orders.
            default: break;
        }
    }
    pressed_.clear();
}
