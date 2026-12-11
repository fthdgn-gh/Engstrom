#pragma once

// The career screens' shared texts (docs/formats/career.md, "The screens"):
// money and dates as the game writes them in each language.

#include "game/career/career_state.h"

#include <string>
#include <vector>

namespace engstrom {

// "$5,000" (French "5.000 $", Italian "$5.000").
std::string careerMoney(int value);
// "5,000" ("5.000" in French and Italian): the game's thousands.
std::string careerThousands(int value);
// "1st JANUARY" (French "1er", Spanish "1 de  JANUARY"); `strings`: the
// language's english.txt lines.
std::string careerDate(const game::career::Date& date, const std::vector<std::string>& strings);
// The power range of class 0..7 ("1".."8"): 800-1200 .. 0-199 bhp.
int careerClassLow(int carClass);
int careerClassHigh(int carClass);
// A crew leader's portrait (`ui_leader_*`; crew 0 the player's crew's).
const char* careerLeaderTexture(int crew);

} // namespace engstrom
