#include "shore.h"
#include <iostream>
#include <limits>

using graph::Status, graph::Value;
using substrate::shoreContact, substrate::shoreHost;
#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

int main() try {
    const auto host = shoreHost("rock",.6,.4,"water","liquid");
    CHECK(host.status == Status::Available);
    // The first centre is exposed even if a neighbouring cell is wet.
    // Only the height changes. Equality counts as sea coverage.
    for (double ground : {-.5,-1.,-1.5}) {
        const auto contact = shoreContact(host,ground,-1.);
        CHECK(contact.material.status == Status::Available && contact.phase.status == Status::Available);
        CHECK(contact.material.value.text == (ground > -1 ? "mineral" : "water"));
        CHECK(contact.phase.value.text == (ground > -1 ? "solid" : "liquid"));
        CHECK(!contact.material.validity.empty() && !contact.phase.validity.empty());
    }

    const auto missing = Value::nothing("No measurement");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const auto checkAbsent = [](substrate::ShoreHost invalid, Status expected) {
        CHECK(invalid.status == expected);
        for (double ground : {-1.,1.}) {
            const auto contact = shoreContact(invalid,ground,0.);
            CHECK(contact.material.status == expected && contact.phase.status == expected);
            CHECK(!contact.material.value.is() && !contact.phase.value.is());
            CHECK(contact.material.value.none == invalid.reason);
        }
    };
    checkAbsent(shoreHost("ice and rock",.6,.4,"water","liquid"),Status::Unsupported);
    checkAbsent(shoreHost("rock",0.,.4,"water","liquid"),Status::Unsupported);
    checkAbsent(shoreHost("rock",.6,0.,"water",missing),Status::Unsupported);
    checkAbsent(shoreHost("rock",.6,1.,"water","liquid"),Status::Unsupported);
    checkAbsent(shoreHost("rock",.6,.4,"methane",missing),Status::Unsupported);
    checkAbsent(shoreHost("rock",.6,.4,"water","solid"),Status::Unsupported);
    checkAbsent(shoreHost(missing,.6,.4,"water","liquid"),Status::Unknown);
    checkAbsent(shoreHost("rock",missing,.4,"water","liquid"),Status::Unknown);
    checkAbsent(shoreHost("rock",1.2,.4,"water","liquid"),Status::Unknown);
    checkAbsent(shoreHost("rock",.6,nan,"water","liquid"),Status::Unknown);
    checkAbsent(shoreHost("rock",.6,"0.4","water","liquid"),Status::Unknown);
    checkAbsent(shoreHost("rock",.6,.4,missing,"liquid"),Status::Unknown);
    checkAbsent(shoreHost("rock",.6,.4,"water",missing),Status::Unknown);
    CHECK(shoreContact(host,std::nullopt,0.).material.status == Status::Unknown);
    CHECK(shoreContact(host,1.,std::nullopt).phase.status == Status::Unknown);
    CHECK(shoreContact(host,nan,0.).material.status == Status::Unknown);
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
