# Clear gas over a solid surface

For the same planet, halve the surface pressure or supply a separate
absorption spectrum. Run from the Bodies checkout.

```sh
build/bin/system --find 'pressure>2 carbon-dioxide>0.95' --seeds 16
build/bin/system 16 --inspect p3.gas-scatter
build/bin/system 16 --set 'p3.pressure=1.34291 bar' --inspect p3.gas-scatter
build/bin/system 16 --set p3.gas-absorb-640=1 --set p3.gas-absorb-550=0 \
  --set p3.gas-absorb-440=0 --inspect p3.gas-absorb
```

The search finds 16 p3 with a pressure of 2.68582 bar and 95.96% CO₂.
Halving pressure halves the number of molecules per square metre and
the scattering optical depths. The last command instead adds red
absorption while leaving scattering and incident light unchanged.

| Property | Unit | 16 p3 before edits |
|---|---|---|
| `gas-column` | molecule/m² | 3.60806 × 10²⁹ |
| `gas-height` | m | 5684.93 |
| `gas-scatter` | vertical optical depth, 640 / 550 / 440 nm | 0.219955, 0.408884, 1.02774 |
| `gas-absorb` | vertical optical depth, same wavelengths | Unknown |

[The registered provider](molecular.h) uses the initial gas mixture
of a planet or moon that retains gas above ground. Generated pressures
and gas fractions are estimates. The residual fraction uses nitrogen
as a proxy. Pressure and composition changes from the optional climate
solver are excluded so the fractions and total pressure refer to the
same state. The scale height is `air-height` converted to metres, using
the equilibrium temperature as an isothermal reference.

Under [hydrostatic balance](https://climate.ucdavis.edu/ATM241Spring2020/ATM241-Spring2020-Lecture04a.pdf)
the molecular column is `P × N_A / (g × M)` using Pa, m/s² and kg/mol.
Each scattering depth is this column times the mole-fraction-weighted
cross section at that wavelength. Inconsistent fractions, unknown gas,
missing gravity and absent ground leave the estimate unavailable.

| Rayleigh cross section, 10⁻³¹ m² per molecule | 640 nm | 550 nm | 440 nm |
|---|---:|---:|---:|
| N₂ | 2.50339 | 4.63457 | 11.5557 |
| CO₂ | 6.24747 | 11.6145 | 29.1972 |
| CH₄ | 5.33611 | 9.91943 | 24.9567 |

The table uses [He et al., equations 1 and 10](https://acp.copernicus.org/articles/21/14927/2021/acp-21-14927-2021.html)
for the Rayleigh equation and methane dispersion,
[Sneep and Ubachs, equations 10–12 and 14](https://doi.org/10.1016/j.jqsrt.2004.07.025)
for nitrogen dispersion and the N₂ and CO₂ King factors, and
[Bideau-Mehu for CO₂ dispersion](https://refractiveindex.info/?shelf=main&book=CO2&page=Bideau-Mehu).
The reference number density for N₂ and CH₄ is 2.546899 × 10²⁵ m⁻³.
CO₂ uses ideal gas density at 273.15 K and 101325 Pa. The methane
King factor is 1. The table retains digits for reproducibility.

This global dilute-gas reference omits aerosols, dense gas corrections,
vertical chemistry and local weather. Absorption can matter even in
clear gas. Its three depths remain unknown until all are supplied.
The [scene adapter](../looks/README.md#atmosphere-and-surface-ice)
reports any display approximation separately.
