#pragma once

// How generous the career is (docs/port/career-options.md): Engstrom's own,
// for mods. Without a config/career-options.toml everything is the game's.
// The factors apply where money and respect are quoted, paid and given; the
// career's records keep the game's own amounts, so a career can change its
// options at any time.

#include "assets/career/career_files.h"

#include <string>

namespace game::career {

struct CareerOptions {
    float prizes = 1;       // times the prize money and the crew challenges' rewards
    float prices = 1;       // times what things cost, and what a car sells for
    float respectGain = 1;  // times the respect earned
    float respectLoss = 1;  // times the respect lost
                            // Hosting offers pink slips (docs/port/career-options.md); with any crew:
    // its rights not asked for one.
    bool hostPinkSlips = false;
    bool pinkSlipsAnyCrew = false;
    int startingMoney = 40000;  // a new career's; also the most the bail-out gives

    // The game's amounts as this career has them, to the dollar.
    int prize(int amount) const;
    int price(int amount) const;
    // A change of respect. The car collection's follows the garage's value up
    // and down, so both ways count alike (`respectGain`): else selling cars
    // and buying them back would earn or cost respect each time.
    float respect(float change) const { return change * (change > 0 ? respectGain : respectLoss); }
    float respect(assets::RespectCategory category, float change) const;
    int respect(int change) const;
};

// One file's keys over `to`. Throws core::ParseError on a wrong one.
void addCareerOptions(CareerOptions& to, const std::string& text, const std::string& source);
// Every mod's config/career-options.toml, later ones over earlier ones; a
// wrong file is reported and skipped.
CareerOptions readCareerOptions();

} // namespace game::career
