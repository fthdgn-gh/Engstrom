#pragma once

// Free roam's whole city, checked as a car would find it: its collision
// walked from the start (docs/port/free-roam.md, "The whole city").

#include <string>

// Prints what was found. Throws std::runtime_error when a district cannot be
// reached.
void checkCity(const std::string& installDir);
