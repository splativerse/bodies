// The stars around a star, and the way to the center of its galaxy. All of it is made up
// from a seed, by how many stars of each brightness there are near the Sun and how they
// thin out above the plane of the galaxy. No catalog is in here.
//
// A stand-in. Once a galaxy is a scope of its own it knows where its stars are, and it can
// fill the same Sky. So whoever reads one takes what is in it and nothing about how it was drawn.
#pragma once
#include "../system/places.h"
#include <cstdint>
#include <string>
#include <vector>

namespace neighborhood {
using places::Vec;

struct Star {
    std::string id;         // the same for the same star, however faint one looks
    Vec toward;             // of length 1, in the axes of the system (system/places.h)
    double distance = 0;    // in parsecs
    double magnitude = 0;   // as seen from the system, without any air
    double absolute = 0;    // and from 10 parsecs
    double temperature = 0; // in K
    std::string kind;       // O B A F G K M
    bool giant = false;
    std::uint64_t systemSeed = 0; // local system generation key, exact in JSON doubles
};
struct Sky {
    std::vector<Star> stars; // the brightest first
    Vec center;              // toward the center of the galaxy
    double centerDistance = 0;
    Vec pole;                // at a right angle to the plane of the galaxy
};

constexpr double visible = 6.5, close = 5; // all stars down to this magnitude, and all within so many parsecs
Sky of(std::uint64_t seed, double faintest = visible);

// Move to a named host in the same finite catalogue. Home replaces
// the host and the directions and apparent magnitudes change together.
bool centerOn(Sky& sky, const std::string& host, double homeTemperature, double homeLight);

double lux(double magnitude); // of the light that arrives
} // namespace neighborhood
