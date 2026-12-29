# Survey a submerged bed

`bodies.surface.liquid` reads the local interface and the same bounded
terrain grid as the [landscape survey](../../sample/README.md#survey-the-horizon-and-potential-drainage).
It requires a rocky host with a partial liquid water sea and a confirmed
wet centre. The graph adapter checks these requirements. The calculation
in [shelf.h](shelf.h) only needs heights, spacing and a liquid level on
the same datum. It makes no additional terrain requests.

| Observation | Interpretation |
| --- | --- |
| `bodies.liquid-depth` | Mean level minus centre elevation in metres at the source filter width. Zero marks contact at the shoreline. |
| `bodies.bed-grade` | Magnitude of centred east and north differences over two grid intervals. Adjacent samples can be dry. |
| `bodies.bed-parent` | Mineral parent assumed from the rocky host. The exposed coating, grain size and mobility remain unknown. |
| `bodies.liquid-reach` | Metres along N, NE, E, SE, S, SW, W and NW to the first interpolated crossing or last sample. |
| `bodies.liquid-edge` | Parallel flags. At 1 the entire sampled path stayed wet. At 0 a shore was detected, even if the last sample lies exactly at sea level. |

The last four observations require positive thickness. A dry centre has
no liquid column. Missing or inconsistent surveys preserve their status.
Neither an assumed parent nor a surface observation resolves the broader
substrate. Whole seas lack a compatible bed survey.

Diagonal steps span √2 times the grid spacing. Narrow barriers can fall
between samples. The estimate excludes waves and tides. A path ending at
the edge gives a lower bound within this grid. Wind direction, forcing
and a longer search would be needed to estimate effective fetch.
