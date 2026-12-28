#include "career_flyer.h"

#include "assets/frontend/languages.h"
#include "career_text.h"
#include "core/text.h"
#include "game/career/career_race.h"
#include "game/hud/accessibility.h"

#include <algorithm>
#include <cstdio>

namespace engstrom {

namespace {

using game::career::Event;
using game::career::EventType;

void textColour(play::FrontEndWindow& w, const std::string& id, uint32_t c) {
    const float f[4] = {float((c >> 16) & 0xff) / 255.0f, float((c >> 8) & 0xff) / 255.0f, float(c & 0xff) / 255.0f,
                        float(c >> 24) / 255.0f};
    w.screen().setTextColour(id, f);
}

constexpr uint32_t kAttendOnlyText = 0xffecec00, kNoEntryText = 0xffff3232;

} // namespace

void fillCareerFlyer(play::FrontEndWindow& w, game::career::Career& career, const std::vector<std::string>& strings,
                     const Event& e) {
    const auto line = [&](int n) { return n >= 0 && size_t(n) < strings.size() ? strings[size_t(n)] : std::string(); };
    // docs/formats/career.md, "The flyer".
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career.data();
    const auto show = [&](const char* id, bool on) { s.setVisible(id, on); };
    for (const auto& el : s.window().elements) {
        if (el.id.find("FLYER") != std::string::npos) s.setVisible(el.id, true);
    }
    // The text colour: by the event, else the host crew's flyer colour.
    uint32_t colour = 0xffffffff;
    if (e.pinkSlip || e.crewChallenge)
        colour = 0xffd4d4d4;
    else if (e.partsPrizeOn)
        colour = 0xffffffff;
    else if (e.prototype)
        colour = 0xffff3232;
    else if ((e.country || e.make) && e.host != 0)
        colour = 0xffffffff;
    else if (e.host != 0)
        colour = d.flyerColours[e.host];
    // Open: a player-hosted event's colour is its crew logo's (PlayerFontColour);
    // the port leaves it white.
    const auto text = [&](const char* id, const std::string& t) {
        s.setText(id, t);
        textColour(w, id, colour);
    };
    show("EventFee", e.host != 0);
    show("FlyerClass", e.host != 0);
    show("FlyerBHP", e.host != 0);
    show("EventPlayerFee", e.host == 0);
    show("FlyerPlayerClass", e.host == 0);
    show("FlyerPlayerLogo", e.host == 0);
    static const char* const kFlyers[9] = {"",
                                           "ui_flyer_UrbanMaulerz",
                                           "ui_flyer_AWB",
                                           "ui_flyer_Vixens",
                                           "ui_flyer_WildCats",
                                           "ui_flyer_OmegaTau",
                                           "ui_flyer_UrbanChaos",
                                           "ui_flyer_Lords",
                                           "ui_flyer_Legion"};
    std::string main = e.host >= 1 && e.host <= 8 ? kFlyers[e.host] : "ui_flyer_player1";
    if (e.partsPrizeOn) {
        main = "ui_flyer_PartSponsor";
        static const char* const kParts[10] = {
            "ui_part_suspension", "ui_part_backbox", "ui_part_nitro", "ui_part_turbo",     "ui_part_",
            "ui_part_brakes",     "ui_part_tyres",   "ui_part_",      "ui_part_airfilter", "ui_part_"};
        s.setTexture("FLYERMOD", e.prizeCategory >= 1 && e.prizeCategory <= 9 ? kParts[e.prizeCategory] : kParts[0]);
    }
    show("FLYERMOD", e.partsPrizeOn != 0);
    for (const char* id : {"FlyerCarMake", "FlyerCarTerritory", "FlyerSpecial", "FlyerSpecial2", "FlyerProt"})
        show(id, false);
    if (e.pinkSlip) {
        main = "ui_flyer_PinkSlip";
        text("FLYERPROT", line(1814));
        show("FLYERPROT", true);
    }
    if (e.country && e.host != 0 && !e.pinkSlip) {
        main = "ui_flyer_CarSponsor";
        show("FLYERCARTERRITORY", true);
        s.setTexture("FLYERCARTERRITORY", e.country == 2   ? "ui_flag_usa"
                                          : e.country == 3 ? "ui_flag_euro"
                                          : e.country == 4 ? "ui_flag_oz"
                                                           : "ui_flag_japan");
    }
    static const char* const kMakes[18] = {"ui_None",    "ui_Honda",   "ui_Toyota", "ui_Mitsubishi", "ui_Mazda",
                                           "ui_Nissan",  "ui_Subaru",  "ui_Ford",   "ui_Fiat",       "ui_VW",
                                           "ui_Peugeot", "ui_Renault", "ui_opel",   "ui_Chevy",      "ui_Pontiac",
                                           "ui_Dodge",   "ui_Holden",  "ui_Acura"};
    if (e.make && e.host != 0 && !e.pinkSlip) {
        main = "ui_flyer_CarSponsor";
        show("FLYERCARMAKE", true);
        s.setTexture("FLYERCARMAKE", e.make >= 0 && e.make < 18        ? std::string(kMakes[e.make])
                                     : size_t(e.make) < d.makes.size() ? "ui_" + core::toLower(d.makes[size_t(e.make)])
                                                                       : std::string(kMakes[0]));
    }
    if (e.model && e.host != 0) {
        main = "ui_flyer_CarSponsor";
        const int make = e.model > 0 && size_t(e.model) < d.cars.size() ? d.cars[size_t(e.model)].make : 0;
        text("FLYERSPECIAL2", d.makeText(make, line) + " " + d.carText(e.model, line));
        s.setMultiline("FLYERSPECIAL2", true);
        show("FLYERSPECIAL2", true);
        show("FLYERCARMAKE", true);
        s.setTexture("FLYERCARMAKE", kMakes[std::clamp(make, 0, 17)]);
    }
    // Can the player go?
    for (const char* id : {"FlyerNoEntry", "FlyerNoEntryText", "FlyerNoEntryText2"}) show(id, false);
    const game::career::Entry x = career.entry(e);
    if (x.allowed && (x.reason == 0 || x.reason == 1 || x.reason == 4 || x.reason == 7)) {
        show("FLYERNOENTRY", true);
        show("FLYERNOENTRYTEXT", true);
        s.setText("FLYERNOENTRYTEXT", x.reason == 4 ? line(1884) + "  " + line(1880) : line(1880 + x.reason));
        s.setMultiline("FLYERNOENTRYTEXT", true);
        textColour(w, "FLYERNOENTRYTEXT", game::accessibility().argb(game::Signal::Caution, kAttendOnlyText));
        if (x.reason == 1) {
            s.setText("FLYERNOENTRYTEXT2", e.country ? line(1966)
                                           : e.make  ? line(1965)
                                                     : line(1935) + std::to_string(e.carClass + 1));
            textColour(w, "FLYERNOENTRYTEXT2", game::accessibility().argb(game::Signal::Caution, kAttendOnlyText));
            s.setMultiline("FLYERNOENTRYTEXT2", true);
            show("FLYERNOENTRYTEXT2", true);
        }
    } else if (!x.allowed) {
        show("FLYERNOENTRY", true);
        show("FLYERNOENTRYTEXT", true);
        s.setMultiline("FLYERNOENTRYTEXT", true);
        s.setText("FLYERNOENTRYTEXT", line(1880 + x.reason));
        textColour(w, "FLYERNOENTRYTEXT", game::accessibility().argb(game::Signal::Bad, kNoEntryText));
        if (x.reason == 3) {
            s.setMultiline("FLYERNOENTRYTEXT2", true);
            s.setText("FLYERNOENTRYTEXT2", line(1519 + e.host));
            textColour(w, "FLYERNOENTRYTEXT2", game::accessibility().argb(game::Signal::Bad, kNoEntryText));
            show("FLYERNOENTRYTEXT2", true);
        }
    }
    if (e.partsPrizeOn) {
        text("FLYERSPECIAL", line(1797));
        s.setMultiline("FLYERSPECIAL", true);
        show("FLYERSPECIAL", true);
        text("FLYERSPECIAL2", line(1794));
        s.setMultiline("FLYERSPECIAL2", true);
        show("FLYERSPECIAL2", true);
    }
    if (e.prototype) {
        main = "ui_flyer_Prototype";
        text("FLYERPROT", line(1796));
        show("FLYERPROT", true);
        text("FLYERSPECIAL2", line(1795));
        s.setMultiline("FLYERSPECIAL2", true);
        show("FLYERSPECIAL2", true);
    }
    s.setTexture("FLYERMAIN", main);
    text("FLYERRACETYPE", line(147 + e.type));
    // The power range of the class.
    if (e.carClass == 8) {
        show("FLYERBHP", false);
    } else {
        text("FLYERBHP",
             std::to_string(careerClassLow(e.carClass)) + "-" + std::to_string(careerClassHigh(e.carClass)) + " bhp");
    }
    text("FLYERCLASS", line(604 + std::clamp(e.carClass, 0, 8)));
    if (e.type == int(EventType::ShowOff) || e.crewChallenge) show("FLYERCLASS", false);
    s.setText("FLYERPLAYERCLASS", line(604 + std::clamp(e.carClass, 0, 8)));
    if (e.race.driversPerCrew > 1) {
        text("FLYERTEAM", line(491 + e.race.driversPerCrew));
    } else {
        show("FLYERTEAM", false);
    }
    char laps[64];
    if (e.type == int(EventType::Sprint) || e.type == int(EventType::PointToPoint)) {
        std::snprintf(laps, sizeof laps, "%.1fkm", double(e.race.km));
        text("FLYERLAPS", laps);
    } else {
        std::snprintf(laps, sizeof laps, " %d (%.1fkm)", int(int8_t(e.race.laps)), double(e.race.km));
        text("FLYERLAPS", line(174) + laps);
    }
    s.setMultiline("FLYERLAPS", false);
    if (e.type == int(EventType::ShowOff)) {
        text("FLYERLAPS", line(1819));
        s.setMultiline("FLYERLAPS", true);
    }
    if (game::career::isElimination(career, e)) {
        text("FLYERRACETYPE", assets::portText("elimination.menu"));
        text("FLYERLAPS",
             assets::portText(e.type == int(EventType::Circuit) ? "elimination.laps" : "elimination.timed"));
        s.setMultiline("FLYERLAPS", true);
    }
    if (const int races = game::career::championshipRaces(career, e); races > 1) {
        text("FLYERRACETYPE", assets::portText("championship.menu"));
        text("FLYERLAPS", assets::portText("championship.flyer") + " - " + assets::portText("championship.races") +
                              " " + std::to_string(races));
        s.setMultiline("FLYERLAPS", true);
    }
    const std::string fee = e.fee == 0 ? line(165) : careerMoney(career.feeOf(e));
    text("EVENTFEE", fee);
    text("EVENTPLAYERFEE", fee);
}

} // namespace engstrom
