# Terrain exposure

[exposure.h](exposure.h) estimates the upper horizon at one grid centre.
It requires only C++17. A survey can be reused for several source directions.

```cpp
const auto site = exposure::analyze(n, spacingM, elevationM, seaLevelM, referenceRadiusM);
const double incidence = exposure::direct(site, east, up, north);
```

Supply an odd square grid with at least three samples per side. Index
`y*n+x` increases eastward with x and northward with y. Treat offsets from
the centre as azimuth and arc distance on the reference sphere. Spacing,
reference radius, ground elevations and sea level are in metres. Both
heights use the same radial datum. Pass `std::nullopt` for a dry surface.
If sea coverage is unknown the caller must retain that uncertainty.

| Survey field | Meaning |
| --- | --- |
| `gradeEast`, `gradeNorth` | Dimensionless ground rise/run, positive uphill, over two grid intervals |
| `radiusM` | Common ray reach in metres, half the distance between the outer rows |
| `horizonDeg` | 72 elevation angles in degrees above horizontal, at 5° steps clockwise from north |
| `skyView` | Fraction of cosine-weighted upper sky visible to a horizontal receiver, from zero to one |

For the horizon only, raise submerged nodes to sea level. Sample the
bilinear surface at each crossed grid line and at the survey radius.
For central angle θ, sample radius r and centre radius R, the tangent
projection has rise r cos θ − R and run r sin θ. Use the largest elevation
angle, with a floor of zero. The mean of cos² of these angles estimates
the view factor for uniform sky radiance. This ignores openings below
horizontal. Narrow ridges, shorelines within a cell, relief between rays
and obstructions beyond the disk are unresolved.

`direct` takes a vector **toward** a point source, in local east, radial up,
north order. It returns zero at or below the linearly interpolated horizon.
Above it, the result is the positive cosine of incidence on the estimated
ground normal, between zero and one. The geometry excludes atmospheric
transmission, refraction, source extent, surface phase and vegetation.

Use `exposure::project` to retrieve the incidence together with elevation
and visibility. A source can be below horizontal, blocked by terrain,
behind the slope normal or lighting the slope. For a vertical direction
the bearing and corresponding horizon angle are undefined. Both optional
fields are then empty.

Invalid inputs throw `std::invalid_argument`. Supply finite heights giving
positive surface radii, a positive reference radius and spacing, a disk
within the local hemisphere and a centre strictly above any supplied sea
level. The source direction must have finite nonzero length.

Run [the standalone checks](test.cpp) from this folder.

```sh
c++ -std=c++17 -Wall -Wextra -pedantic test.cpp -o /tmp/check-exposure
/tmp/check-exposure
```
