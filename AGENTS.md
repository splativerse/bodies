# Working on Bodies

Read [the module overview](README.md) and the relevant provider README.
The atlas, system generator, surface samplers and scene adapters have
different responsibilities. Keep each usable with its declared dependencies.

- Declare required graph properties, kinds and edges at registration. Test
  by extension identity. Preserve units, coordinate frame, sample footprint,
  time, provenance and the difference between zero and unavailable data.
- Resolve populations before mesh budgets. Keep plant morphology in Life,
  geology independent of Life and resource serialization in Looks.
  Run `ctest --test-dir build -R 'region-|coastal-placement|looks-fragment|looks-stream-replay|substrate|lithos|landscape|liquid-shelf|soil|regolith|system-loose-survey|sampled-loose|slope-mobility'`.
  For shared loose material transfer run `loose-exchange` and
  `sampled-loose`. Check page cuts, dry limits and mass balance.
  For [finite deposits](modules/regolith/README.md#measure-a-finite-deposit),
  check a shifted footprint, depleted receiver, missing strength and sea
  clipping. Run the application’s `tests/deposit.py` against the same build.
  For projected area run `ctest --test-dir build -R 'sampled-substrate|substrate-registration|shoreline|scene-anchors'`.
  Compare dry, mixed and submerged footprints. Keep projected cover,
  placement budgets and physically available loose depth distinct.
  For fragment shape changes compare the scene resource ID and the
  placement digest separately. Check both solid and planted surfaces.
  Check the rotated seam, clock reversal, linked parent and identical records
  with inspection on and off. Confirm solid support with Life disabled.
  Use the standard launcher at arbitrary sites for visual checks.

- For mineral blocks check relief at fixed grade, datum shifts, rotated
  banks, hidden area and legacy replay. For the intermediate heights
  compare an uninterrupted rise with the same edge across a dip, a
  thin ledge and the dry ice control. Run `substrate-fragments`,
  `looks-fragments` and `looks-stream-replay`. Compare the application
  block survey against complete searches including the empty disk.
  Run `substrate-registration` and `landscape` when changing the
  bank queries. Keep surveyed rise available without the placement
  worker. Check that an unbound cell cannot produce a fragment count.

- For rock wear, run `lithos-abrasion` at both mesh levels. Compare
  identical joints within a level. Keep abrasion evidence independent
  from contact with a liquid, present grade and elapsed clock time.

- Keep companion phase properties independent of observed phase and
  coverage. Resolve requested physical sources from registered graph
  relationships, even when no scene adapter is installed.
- For orbital climate changes run the climate, scene-anchors and
  paused-epoch tests. Compare the independent sky and seasonal clocks
  with the application's `tests/epoch_ice.py`. Preserve rejected steps
  and verify unknown orbital inputs before solving.
  For regional ice run `regional-ice`, `climate-parcel` and the application's
  `tests/regional_ice.py`. Check both poles, the known dry control, and
  unsupported neighbours. Keep the field independent of probe direction.
  For regional optics include `regional-mask` and `looks-sheet`. Check
  the spherical budget after filtering, both sides of unsupported edges,
  packed high and low bytes and the omission on older readers. Run the
  application's `tests/region_flight.py` at fixed exposure.
  For dry parcel changes use `envelope`, `scene-anchors` and `looks-sheet`.
  Resolve molar mass and dry exponent through the same observations for
  lift and inventory. On [276/p1](sample/README.md#dry-ascent), compare
  all nine levels and both ice histories with equal stated inputs. Check
  the missing mixture, a separate pressure level and a stated mass alone.
  A stated exponent overrides the estimate without changing the mass.
  For climate-driven optics run `ice-supply`, `envelope`, `sheet-mask` and
  `looks-sheet`. Use `./splat journey particles` in the application to
  separate ice mass from particle count. Check
  conservation after filtering, both poles, the source latitude and
  a distant probe. Preserve the supplied parcel path independently.
  For ascent drift, test the first saturation crossing and interval mass
  with `sheet-mask`. Run the application's `tests/ice_slip.py` and
  `./splat journey slip`. Check both angular rates against the same
  profile and hold the seasonal radii fixed over each orbital year.
  For `level-wind-source=ascent` run the application's `tests/ascent_wind.py`.
  Replay the signed speed without the source and compare the field and probe.
  For shared flow verify equal coarse depths, independent detail, row
  integrals and rewind with `sheet-mask`, `envelope` and `looks-sheet`.
  Run `looks-haze` independently of ice and check both shell boundaries
  against any emitted band at scene and shader precision.

- Model causes before adding a classification. Hold a seed fixed, vary
  one physical input and inspect the resulting graph explanation. Keep
  interior estimates separate from visible surface state.
- Treat illumination and medium as independent inputs. Preserve a vacuum
  control and report unsupported render forms and approximations. Supply
  data for maps and diagnostics without deciding UI colors or scheduling.
- Keep standalone diagnostics callable alongside the application
  [tool registry](https://github.com/splativerse/splativerse/blob/main/programs/README.md#tool-registration-and-composition).
  Compare selected sites with identical inputs and document model limits.
- Configure and build as in README.md. Pick the affected CTest area such
  as atlas, system, scene-anchors, looks, neighborhood or regions. Use
  ./build/bin/system --schema to inspect the assembled system vocabulary.
- Keep the optional Life profile in the system, sample and looks adapters. Compare ordinary
  output with and without `-DLIFE=...`. Run `ctest --test-dir build -R
  'system-biosphere|sampled-land'` in each build and inspect `system --with biosphere --schema`
  in the enabled build. Preserve missing climate evidence and stable generator
  keys. A scenario draw supplies occupancy independently of local site cover.
  For coastal placement run `coastal-placement` in the enabled build and
  compare the resource ID with Ray's accepted roots after a restart.
  Keep soil resolution and tuft establishment upstream of mesh selection.
  When changing root spacing, compare the same level-zero border at both
  detail levels. Exercise legacy replay, rotated seams and all eight
  vertices with `region-seams` and `looks-stream-replay`.
  Run `soil` and compare the actual `surface-mix` bytes across display
  budgets, including a reader without scatter support.

For a change to the neighborhood, compare the signpost host and system
seed with `looks --crossing 190 s16-1`. Changing route output affects
saved crossings. Keep unit conversion, sampling and visibility proxies
in the provider. Run the looks-program test for placement and route changes.
