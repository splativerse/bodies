# Can water melt under the ice?

Try Europa twice, changing just the shape of its orbit.

```sh
./build/bin/system - --why europa.heat-below < system/sun.jsonl
./build/bin/system - --why europa.buried-water < system/sun.jsonl
./build/bin/system - --set europa.eccentricity=0 --why europa.buried-water < system/sun.jsonl
```

| Case in the model | Rock heat | Tidal heat | Equivalent ice inventory | Ice lid | Buried water |
| --- | ---: | ---: | ---: | ---: | --- |
| Europa in the example system | 3.8 mW/m² | 44.8 mW/m² | 138 km | 14 km | possible |
| Same body, circular orbit | 3.8 mW/m² | 0 | 138 km | 138 km | frozen |

These are model outputs. The 14 km result depends strongly on assumed tidal dissipation.
The difference between the two columns of ice gives no reliable depth for a sea.

The [bodies.geology.ice extension](geology.h) declares its graph inputs for planets
and moons. It makes no random draws and leaves the generated system and the surface
climate unchanged. `water` asks about the surface. `buried-water` asks if a cold ice
lid reaches melting before the inventory runs out. Search with
`./build/bin/system --find 'buried-water=possible' --seeds 1000`.

## From mass and orbit to heat flux

* `heat-rock` estimates the radioactive power of the silicate fraction per square
  metre of surface. We interpolate logarithmically between 34 pW/kg at formation
  and 3.4 pW/kg at 4.5 Gyr, extrapolating the same decline for older bodies.
  [Nimmo and Pappalardo (2016)](https://agupubs.onlinelibrary.wiley.com/doi/full/10.1002/2016JE005081)
  give the approximate endpoints and the conductivity used below.
* `heat-tide` divides the synchronous eccentricity tide power
  `(21/2) (k₂/Q) G M² R⁵ n e² / a⁶` by the same surface area.
  Here M is the parent mass, R the body's radius, n the orbital angular frequency,
  e the eccentricity and a the semimajor axis. We use k₂/Q = 0.003 from
  `lock-time` for all solid bodies. The leading term in
  [Wisdom (2008), equation 1](https://groups.csail.mit.edu/mac/users/wisdom/dissipation.pdf)
  assumes a synchronous spin and ignores obliquity. We cut off at e > 0.1 by choice.
* `heat-below` sums these fluxes in W/m². A missing tide leaves a radiogenic-only
  estimate with a note. A computed zero for a circular synchronous orbit is distinct
  from a missing tide. A hydrogen envelope leaves the surface flux undefined.

## How far down the ice goes

`ice-column` spreads the entire bulk water inventory over the surface at 917 kg/m³.
For a cold surface, combine the radiative balance temperature and internal flux F
using `Ts⁴ = balance⁴ + F/σ`. A steady conductive slab with conductivity 651/T
warms with depth z according to `ln(T/Ts) = F z / 651` in SI units.
Pressure increases by `ρ g z` above the atmospheric contribution. The melting
temperature follows a straight line between the ice Ih endpoints in the
[IAPWS melting curve](https://iapws.org/public/documents/MdUFK/MeltSub2011.pdf)
at 273.16 K and 611.657 Pa, and 251.165 K and 208.566 MPa.

`ice-shell` in km stops at the first melt or the end of the column. If the shell
reaches 10% of the radius or exceeds the pressure range first, the result stays
unknown, with the reason available through `--why`. The radius cutoff limits the
flat slab approximation. The test also declines dry bodies, warm surfaces and
cases where pressure cannot support liquid at the crossing.

This is a steady global estimate. It omits stored heat, orbital evolution,
convection, local fractures, salts, volatile loss and greenhouse warming.
The surface check uses `water-by-light` and the radiative balance so the optional
climate solve never changes these rows. A buried melt candidate is a reason for
a closer look at an interior. It makes no claim about a connected ocean.
