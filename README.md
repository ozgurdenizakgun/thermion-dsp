# Thermion (`thermion-dsp`)

Thermion is a real-time saturation plug-in (VST3 / AU / Standalone) that solves the physics of a vacuum-tube gain stage and of magnetic tape in the time domain, instead of approximating them with a static wave shaper.

- **12AX7 triode stage**: Koren plate current, grid conduction, cathode bypass and non-linear Miller capacitance, solved as implicit ODEs (trapezoidal rule + damped Newton-Raphson with an analytic Jacobian).
- **Magnetic tape**: Jiles-Atherton hysteresis integrated with RK4, with wavelength-dependent self-demagnetisation.
- **1x / 4x / 8x oversampling** with a linear-phase FIR or a low-latency polyphase IIR, and exact latency reporting.
- **Real-time safe**: no allocation, lock, system call or exception in the audio path.

The DSP core in `src/dsp` is header-only C++17 with no dependencies. JUCE 8 is only used for the plug-in shell and the GUI.

![Thermion in FL Studio on Windows](docs/screenshot.png)

> **Status:** version 0.1.0, an early release. It has been tried by hand in GarageBand (macOS, Apple Silicon) and FL Studio (Windows 10). Other hosts are untested; see [Verification](#verification).

## Download and install

Get the archive for your system from the Releases page of this repository.

**macOS (Apple Silicon only).** Copy `Thermion.component` to `~/Library/Audio/Plug-Ins/Components` and `Thermion.vst3` to `~/Library/Audio/Plug-Ins/VST3`. The plug-ins are signed ad hoc and not notarised by Apple, so macOS blocks downloaded copies. If you trust the download, remove the quarantine flag:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Thermion.component ~/Library/Audio/Plug-Ins/VST3/Thermion.vst3
```

**Windows (64-bit).** Copy the folder `Thermion.vst3` to `C:\Program Files\Common Files\VST3`. The files are not code-signed, so SmartScreen may warn about the Standalone.

Then rescan the plug-ins in your DAW. You can also build from source, see below.

## Signal flow

```
            +-------------------- oversampled (1x / 4x / 8x) --------------------+
in -> drive -> up -> 12AX7 stage -> pre-emphasis -> J-A tape -> de-emphasis -> down -> DC block -> auto gain -+
  |                                                                                                           mix -> output
  +------------------------------ dry delay = reported latency ----------------------------------------------+
```

| Control | Range | What it changes |
|---|---|---|
| Drive | 0 … 30 dB | Level at the tube grid; 0 dBFS = 1 V at 0 dB |
| Bias | ±100 % | Cathode resistor, 4.5 kΩ (cold, cutoff) … 1.5 kΩ … 0.5 kΩ (hot, grid current) |
| Saturation | 0 … 100 % | Record head field, with the playback gain scaled inversely |
| Emphasis | 0 … 12 dB | 4 kHz high shelf before the tape and its exact inverse after it |
| Mix, Output | 0 … 100 %, ±24 dB | Latency-aligned dry/wet blend, final level |
| Auto gain | on / off | Matches the RMS level of the wet signal to the dry signal (300 ms) |
| Oversampling, filter | 1x / 4x / 8x, FIR / IIR | Quality and latency; not automatable |

### Factory presets

| Preset | Drive | Bias | Saturation | Emphasis | Mix |
|---|---|---|---|---|---|
| Default | 6 dB | 0 % | 35 % | 6 dB | 100 % |
| Clean Tube Warmth | 3 dB | +10 % | 5 % | 3 dB | 100 % |
| Bus Glue | 4 dB | 0 % | 45 % | 6 dB | 60 % |
| Hot Tape | 2 dB | 0 % | 75 % | 9 dB | 100 % |
| Cold Bias Crunch | 16 dB | -70 % | 30 % | 4 dB | 100 % |
| Parallel Drum Smash | 22 dB | +20 % | 80 % | 8 dB | 35 % |
| Overloaded Deck | 26 dB | +40 % | 100 % | 10 dB | 100 % |
| Vocal Warmth | 8 dB | 0 % | 12 % | 4 dB | 75 % |
| 808 Harmonics | 14 dB | +15 % | 60 % | 3 dB | 80 % |
| Drum Bus Punch | 4 dB | 0 % | 65 % | 6 dB | 42 % |
| Guitar Grit | 20 dB | -60 % | 45 % | 5 dB | 100 % |
| Master Tape Glue | 2 dB | 0 % | 25 % | 5 dB | 25 % |

The last five also switch oversampling to 8x; the others leave it unchanged. Levels assume that Auto Gain is on.

The display runs a private copy of the models with a 1 kHz sine at the current input level. It shows the resulting transfer loop, the harmonics H1 … H8 and the THD.

## The triode stage

### Device equations

Koren's model gives the plate current as a function of $V_{gk}$ and $V_{pk}$:

$$E_1 = \frac{V_{pk}}{K_p}\ln\left(1+\exp\left[K_p\left(\frac{1}{\mu}+\frac{V_{gk}}{\sqrt{K_{vb}+V_{pk}^2}}\right)\right]\right),\qquad I_p = \frac{2E_1^{E_x}}{K_{g1}}\quad (E_1>0)$$

with $\mu=100,\ E_x=1.4,\ K_{g1}=1060,\ K_p=600,\ K_{vb}=300$. Grid current follows a smooth power law, $I_g = G\,[\ln(1+e^{C V_{gk}})/C]^{\xi}$.

### Circuit equations

The stage has $V_b$ = 250 V, $R_p$ = 100 kΩ, $R_k$ = 1.5 kΩ, $C_k$ = 22 µF, $R_s$ = 33 kΩ and $R_g$ = 1 MΩ. Kirchhoff's current law at the grid, cathode and plate gives:

$$\frac{d}{dt}\Big[C_{gk}(V_g-V_k)+C_{gp}(V_g-V_p)\Big]=\frac{V_{in}-V_g}{R_s}-\frac{V_g}{R_g}-I_g$$

$$C_k\frac{dV_k}{dt}=I_p+I_g-\frac{V_k}{R_k}$$

$$0=\frac{V_p-V_b}{R_p}+I_p$$

The charge on $C_{gp}$ uses the solved plate voltage. The Miller capacitance $C_{gk}+C_{gp}(1+|A|)\approx 150$ pF is therefore a result of the model, not a parameter, and it shrinks when the stage clips. The current through $C_{gp}$ is neglected at the plate node, where it only matters far above the audio band.

### Discretisation

The trapezoidal rule (bilinear transform) turns each ODE $\dot q=f(x)$ into

$$\frac{2}{T}\left(q_{n+1}-q_n\right)-f(x_{n+1})-f(x_n)=0$$

It is second-order accurate and A-stable. Together with the plate equation this is an implicit system $F(V_g,V_k,V_p)=0$ for every sample.

### Newton-Raphson

Each iteration solves $J\,\Delta x=-F$ with analytic partial derivatives. The plate row is eliminated first, because its pivot $1/R_p+\partial I_p/\partial V_{pk}$ is always positive, which leaves a 2×2 system. The safeguards are:

- **Warm start** from the previous sample.
- **Step damping:** the whole step is scaled if a component exceeds its limit (200 V, 5 V, 300 V).
- **Knee guard:** one step may remove at most 75 % of $V_{pk}$. Without this the iterate can bounce across the kink of $I_p$ at $V_{pk}=0$ and never converge.
- **Hard limit of 8 iterations.** If the tolerance is not met, the last (bounded) iterate is used.
- **Fault recovery:** a non-finite result restores the DC operating point.

These measures make the solver robust, but they are not a mathematical proof of convergence within 8 iterations. Discontinuous inputs of tens of volts occasionally reach the limit.

## The tape model

With $h=H/a$, $m=M/M_s$, $q=h+\alpha_N m$ and the Langevin function $L(q)=\coth q-1/q$, the Jiles-Atherton equation is

$$\frac{dm}{dh}=\frac{\dfrac{(1-c)\,\delta_M\,(L(q)-m)}{(1-c)\,\delta\,k_N-\alpha_N\,(L(q)-m)}+c\,L'(q)}{1-\alpha_N\,c\,L'(q)}$$

Here $\delta=\mathrm{sign}(dh)$, and $\delta_M$ is 1 only while the irreversible part moves towards the anhysteretic curve. Otherwise it is 0, which avoids negative susceptibility after a field reversal.

- **Integration:** classical RK4 with $h$ as the integration variable. The field is taken as linear between two samples, so no numerical derivative of the input is needed. Steps larger than one unit of $h$ are subdivided.
- **Self-demagnetisation:** short wavelengths create an opposing field, $h_{\mathrm{eff}}=h-N\,\mathrm{HP}(m)$, with a 12 kHz corner (15 ips, 5 µm coating). The feedback loop is closed without a unit delay by a linearly implicit step that uses the local $dm/dh$.
- **AC bias** is not simulated as a carrier. Its linearising effect is represented by the effective parameters $c=0.7$ and $k_N=0.5$. These were tuned for the plug-in, not fitted to a particular tape.

The tube's asymmetry produces even and odd harmonics. The tape loop is symmetric, so on its own it produces only odd ones.

## Anti-aliasing

Each 2x stage is a half-band filter in polyphase form. The first stage is steep (pass-band to 0.4535 fs, stop-band from 0.5465 fs). The later ones are short, because their images lie far above the audio band.

| Filter | Design | Latency 4x / 8x | Phase |
|---|---|---|---|
| Linear-phase FIR | Kaiser, 155 + 27 + 19 taps, ≥ 100 dB | 84 / 86 samples | Linear |
| Low-latency IIR | Elliptic all-pass pairs, 10 + 4 + 3 sections, ≥ 120 dB | 6 / 6 samples | Non-linear near Nyquist |

A few samples of padding at the high rate round the total delay to whole samples. The FIR delay is exact. The IIR delay is exact to within 0.1 sample at low frequencies, so a partial Mix setting with the IIR filter causes some cancellation at the top of the band.

Changing the oversampling mode happens behind a 5 ms fade. The audio thread publishes the new latency through an atomic, and a message-thread timer passes it to `setLatencySamples()`, because that call may lock.

**Limits:** oversampling reduces aliasing, it does not remove it. See the table below for how it depends on drive. With the FIR filter the transition band folds onto 21.8 … 24 kHz (at 48 kHz), where the suppression is lower.

## Verification

The tests need no framework and no JUCE:

| Test | Checks |
|---|---|
| `test_solvers` | Derivatives, operating point, Miller roll-off, Newton convergence, hysteresis loop, demagnetisation |
| `test_oversampler` | Reported against measured latency, pass-band ripple, image rejection |
| `test_harmonics` | H2 / H3 at 1 kHz, aliasing below -80 dBc at 8x, auto gain |
| `test_realtime` | Hostile input (steps, impulses, noise, NaN, Inf), parameter jumps, heap allocations, bit-exact dry path, time per 512-sample block |

Aliasing is measured with a 1 kHz tone on an odd FFT bin. Folded harmonics then never coincide with true ones.

**Results.** All four tests pass with Apple clang 21 on an Apple M6. With MSVC on Windows all checks pass except the speed limit at 8x on the slow GitHub runner, see below. The harmonic and aliasing figures are for a 1 kHz sine at 48 kHz. The first two rows are printed by `test_harmonics`. The third was measured by running a JavaScript translation of the DSP headers, which agrees with the C++ build on the first two rows.

| Setting | H2 | H3 | Aliasing 1x | 4x | 8x FIR |
|---|---|---|---|---|---|
| -6 dBFS, drive 12 dB, saturation 50 % | -33 dBc | -18 dBc | -68 dBc | -95 dBc | -107 dBc |
| -6 dBFS, drive 24 dB, saturation 70 % | -27 dBc | -12 dBc | -51 dBc | -84 dBc | -105 dBc |
| 0 dBFS, drive 30 dB, saturation 100 % | -29 dBc | -12 dBc | -25 dBc | -48 dBc | **-67 dBc** |

Aliasing is the total inharmonic power from 20 Hz to 20 kHz. The -80 dB target is met at 8x for moderate and hard settings, but **not** with every control at maximum. Higher input frequencies also alias more. The automated test covers the first two rows.

Time per block of 512 stereo samples at 48 kHz (budget 10.67 ms), measured at low priority while other programs kept every core busy, so an idle machine should be faster:

| Oversampling | Median | Share of budget |
|---|---|---|
| 1x | 0.42 ms | 4 % |
| 4x | 1.35 ms | 13 % |
| 8x | 2.53 ms | 24 % |

On a shared GitHub Actions Windows runner the medians were 7 % (1x), 23 % (4x) and 42 % (8x). That is above the default limit of 33 %, so the workflow raises it with `-DTHERMION_BENCHMARK_LIMIT`. If 8x is too heavy for your machine, use 4x.

The engine made no heap allocation while processing. The Audio Unit passes `auval`. Beyond that, the plug-in was tried by hand in GarageBand on macOS and in FL Studio on Windows 10, without audible clicks or dropouts. There is no systematic host test yet.

## Building on macOS

Requirements: Xcode, CMake 3.22 or newer (`brew install cmake`), and an internet connection for the first configure, which downloads JUCE 8.0.18.

```bash
./scripts/build_macos.sh --install
```

This configures, builds, copies the plug-ins to your user plug-in folders and runs the tests. Other options:

```bash
./scripts/build_macos.sh --tests-only
```

```bash
JOBS=4 ./scripts/build_macos.sh
```

Without the script:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTHERMION_INSTALL_PLUGIN=ON
cmake --build build --config Release --parallel
ctest --test-dir build --build-config Release --output-on-failure
```

| CMake option | Default | |
|---|---|---|
| `THERMION_BUILD_PLUGIN` | `ON` | VST3, AU and Standalone |
| `THERMION_BUILD_TESTS` | `ON` | Offline tests |
| `THERMION_INSTALL_PLUGIN` | `OFF` | Copy to `~/Library/Audio/Plug-Ins` after building |
| `FETCHCONTENT_SOURCE_DIR_JUCE` | | Use a local JUCE checkout instead of downloading |

The build targets Apple Silicon. For a universal binary add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

## Building on Windows

Requirements: Windows 10 or 11 (64-bit), Visual Studio 2022 or newer with the "Desktop development with C++" workload, Git, and an internet connection for the first build. Put the project in a path without non-English letters, for example `C:\thermion-dsp`, because JUCE's build tool cannot open others. Then double-click `scripts\build_windows.bat`.

It builds the VST3 and the Standalone, writes `dist\Thermion-Windows-x64.zip` and runs the tests. To install, copy the folder `Thermion.vst3` to `C:\Program Files\Common Files\VST3`. The binaries are not code-signed, so SmartScreen may warn about the Standalone.

The workflow `.github/workflows/windows.yml` builds the same files on GitHub Actions.

## Using it in a DAW

### FL Studio

1. On macOS, build with `--install`. The files are copied to
   - `~/Library/Audio/Plug-Ins/VST3/Thermion.vst3`
   - `~/Library/Audio/Plug-Ins/Components/Thermion.component`
2. In FL Studio open **Options > Manage plugins** and click **Find installed plugins**.
3. Look for "Thermion" under effects, mark it as a favourite, and load it into a mixer slot.

### Logic Pro

Restart Logic after installing. To validate the Audio Unit by hand:

```bash
auval -v aufx Thrm Ozda
```

If the component is not found, run `killall -9 AudioComponentRegistrar` and try again. Plug-ins built on your own machine need no notarisation. Distributing binaries to others requires signing and notarising them.

## Project layout

```
LICENSE                   GNU AGPLv3
CMakeLists.txt            targets, JUCE via FetchContent
scripts/build_macos.sh    configure + build + sign + test
scripts/build_windows.bat configure + build + package + test
src/dsp/                  JUCE-independent DSP core (header-only)
  KorenTriode.h             device equations and derivatives
  TriodeStage.h             circuit ODEs, trapezoidal rule, Newton-Raphson
  JilesAthertonTape.h       hysteresis, RK4, demagnetisation
  HalfBandFilters.h         FIR and IIR half-band stages
  Oversampler.h             cascade and latency alignment
  EmphasisFilter.h          pre / de-emphasis pair
  AutoGain.h                level matching
  AnalogEngine.h            complete signal path
  TransferProbe.h           measurement for the display
src/PluginProcessor.*     parameters, smoothing, state, presets, latency
src/PluginEditor.*        editor
src/gui/                  look and feel, response display
tests/                    offline tests
```

## References

- N. Koren, "Improved vacuum tube models for SPICE simulations", *Glass Audio*, 1996.
- K. Dempwolf, U. Zölzer, "A physically-motivated triode model for circuit simulations", *DAFx-11*, 2011.
- D. C. Jiles, D. L. Atherton, "Theory of ferromagnetic hysteresis", *J. Magn. Magn. Mater.* 61, 1986.
- J. Chowdhury, "Real-time physical modelling for analog tape machines", *DAFx-19*, 2019.
- R. A. Valenzuela, A. G. Constantinides, "Digital signal processing schemes for efficient interpolation and decimation", *IEE Proc. G*, 1983.

## Licence

Thermion is free software, licensed under the GNU Affero General Public License, version 3. See [LICENSE](LICENSE). JUCE 8 is used under the terms of the same licence.
