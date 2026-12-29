# From regional ice supply to local optical depth

Start with the [latitude survey](../../README.md#which-latitudes-can-supply-ice).
It estimates the ice retained by a rising parcel. To see how that ice
could affect light, give the planet a common equatorial wind speed and
an extinction coefficient per kilogram. These are experiment inputs.

## Read one column

Run from the Bodies checkout with `system`, `sample` and `jq`. The direction
`0 0.984807753012208 0.1736481776669304` points to 80° N on the zero
meridian. The final zero before the target ID requests a point sample.

```sh
build/bin/system 704 --with climate --set p2.level-ice-source=regional \
  --set 'p2.level-east-wind=25 m/s' --set 'p2.level-ice-extinction=0.25 m2/kg' |
  build/bin/sample p2 0 0.984807753012208 0.1736481776669304 36000 0 p2 |
  jq '.targets[0] | {
    localKgM2: ."bodies.column-epoch-ice".value,
    regionalKgM2: ."bodies.column-ice-supply".value,
    meanDepth: ."bodies.column-ice-optics".value,
    peakDepth: ."bodies.column-ice-sheet".value,
    phaseRad: ."bodies.column-ice-sheet".phaseRad,
    mask: ."bodies.column-ice-sheet".rgbaSha256,
    probe: ."bodies.column-ice-sheet".probe
  }'
```

| Reading at 36,000 s | Approximate result | How to interpret it |
| --- | ---: | --- |
| `localKgM2` | 0.331 | Ice from the [ascent trial](season.h) for the nearest 10° latitude |
| `regionalKgM2` | 3.713 | [Area-weighted mass](budget.h) per square metre of supported area |
| `meanDepth` | 0.928 | Regional mass per area multiplied by 0.25 m²/kg |
| `peakDepth` | 10.855 | Maximum of the [coarse optical depth map](regional.h) |
| `probe.opticalDepth` | 0.169 | Interpolated coarse depth at this longitude and wind phase |
| `probe.resolvedDepth` | 0.338 | Local depth including the [illustrative fine detail](sheet.h) |

Optical depths are dimensionless. Redistribution concentrates ice in
some locations and leaves gaps elsewhere. A local depth can therefore
differ from the latitude's mean even before adding fine detail.

## Check the limits

- Replace the direction with `0 0 1` to sample the equator.
  The [regional layer](../../sample/README.md#regional-ice-layer) keeps the same mean
  and peak. The local trial exceeds the dilute water limit. Its mass is
  null and the mask draws zero depth there. Read `probe.supplyStatus` and
  `probe.none` to distinguish this refusal from a supported zero.
- Try 36,001 s. The map digest stays fixed within this step while
  `phaseRad` advances. At 12,957,624 s the [orbital trial](../../sample/README.md#ice-at-the-query-epoch)
  selects another step. Returning to 36,000 s restores the original mask and phase.
- Set extinction to zero to keep the supply while omitting the visible
  layer. For positive optical depth, state a wind even for still air
  (`0 m/s`). One regional layer uses a common height, spread and wind.
  Select a [single band](../../sample/README.md#a-seasonal-ice-band) in a
  separate query for a latitude-specific vertical profile.

## Follow the implementation

The [epoch provider](../../sample/epoch_ice.h) runs the climate model at
the planet's orbital phase. The [supply provider](../../sample/supply.h)
combines supported cells. [Optics](../../sample/ice_optics.h) converts
mass to mean depth, and the [sheet provider](../../sample/sheet.h)
distributes it on the sphere. [Looks](../../looks/README.md#a-drifting-ice-sheet)
queries the same sheet for the globe view. It needs a renderer with
`sheet-depth16` to carry the regional mask. The [sampler](../../sample/README.md)
can report these values without Ray, a terrain probe or Life.
