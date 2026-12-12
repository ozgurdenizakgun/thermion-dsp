First public release of Thermion, a tube and tape saturation plug-in that solves a 12AX7 triode stage and Jiles-Atherton tape hysteresis in real time.

- 12AX7 stage with grid conduction, cathode bypass and non-linear Miller capacitance
- Tape hysteresis with self-demagnetisation
- 1x / 4x / 8x oversampling, linear-phase FIR or low-latency IIR
- 12 factory presets, live transfer loop and harmonics display

## Downloads

- **macOS, Apple Silicon:** AU, VST3, Standalone. Tried in GarageBand.
- **Windows, 64-bit:** VST3, Standalone. Tried in FL Studio on Windows 10.

Installation steps are in the README.

## Known limits

- The macOS build is not notarised and the Windows build is not code-signed, so both systems may warn. The README explains what to do.
- No Intel Mac build.
- Only the two hosts above have been tried.
- 8x oversampling is CPU-heavy: about 24 % of the real-time budget on an Apple M6 and 42 % on a slow shared Windows server. Use 4x if needed.
- With every control at maximum, aliasing at 8x is about -67 dBc; at moderate and hard settings it is below -100 dBc.

Licence: GNU AGPLv3. The source for these binaries is this repository at the tag `v0.1.0`.
