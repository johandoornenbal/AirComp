# AirComp Studio

A native UI for **Airwindows Dynamics3, Pressure6, BeziComp, StoneFireComp,
Pop3, X2Buss and Dynamics2**, following the cream, charcoal and brass design of
[AirEq Studio](https://github.com/johandoornenbal/AirEq).
**Dynamics3 is the default.** Built with JUCE as a **VST3 for Apple Silicon Macs
(M2 and later)**, macOS 11+. Independent adaptation; original DSP by Chris Johnson / Airwindows.

![Dynamics3 editor](docs/ui-dynamics3.png)

Choose the algorithm at the top. Each has its own automatable controls,
input/output trims, gain link, learned LUFS adjustment, Match ON/OFF and
Original/Processed setting. Switching retains each model's values; the DAW
session saves them all, together with the selected algorithm and interface size.

Model selection takes effect at the next audio block. The entering engine resets
to its original initial state with the retained parameter values applied. Switch
with playback stopped or at a quiet point to avoid a discontinuity and let the
host update latency compensation. The plugin has its own identity and installs
alongside AirEq; AirEq sessions and binaries are separate.

## ADClip9 pre-clipper

ADClip9 is an optional Airwindows stage between input trim and the selected
compressor. It starts off. Boost and Match both range from 0 to 18 dB. Noise and
Ceiling apply in all three modes. The DAW session saves the stage settings.

- **Boosted Output** uses Boost to drive the clipper and keeps that gain in the output.
- **Level-Matched Output** uses Match to drive the clipper and subtracts that same gain
  in dB after clipping. It runs independently of the compressor's LUFS Match.
- **Difference Only** uses Boost to drive the clipper and sends the native clipping
  residue into the compressor.

The scope overlays the driven input, clipped signal and their sample-aligned
difference over roughly one third of a second in every mode. The difference includes the
clipper's native waveform shaping. Enabling the clipper adds one sample of
reported latency.

## Original controls and defaults

All native controls retain the original 0–1 mappings, displayed as percentages.
These are not invented dB thresholds, attack/release times, frequency readouts or
conventional numerical ratios. Tooltips describe the controls. Double-click a
knob to restore its plugin default, or type a percentage below it.

| Model | Native controls | Defaults |
| --- | --- | --- |
| Dynamics3 | Threshold, Attack, Release, Inv/Wet | 100%, 38.2%, 61.8%, 0% (dry) |
| Pressure6 | Compression, Ratio | 0%, 100% |
| BeziComp | Compression, Speed, Dry/Wet | 50%, 50%, 50% |
| StoneFireComp | Fire threshold/attack/release/level; Stone threshold/attack/release/level; Range; Ratio | Both thresholds and Ratio 100%; other controls 50% |
| Pop3 | Compressor threshold/ratio/attack/release; Gate threshold/ratio/sustain/release | Compressor threshold 100%; Gate threshold 0%; other controls 50% |
| X2Buss | Four EQ levels, four frequency controls, Threshold, Fader | Threshold 100%; other controls 50% |
| Dynamics2 | Threshold, Attack, Release, Gate | 100%, 50%, 50%, 0% |

**Dynamics3:** the original 100% Threshold default activates the algorithm's own
compression bypass. Lower Threshold to engage its dynamics. Inv/Wet retains the
native inverse/dry/compressed mapping, displayed as a bipolar percentage: −100% is full expansion (left), 0% is dry (12 o’clock), and +100% is full compression (right). The plugin default and double-click/reset value are 0% (native 0.5); the upstream engine itself is unchanged. Existing saved values and automation retain their native mapping.
The native threshold bypass still applies to all Inv/Wet settings.
[Expansion meter preview](docs/ui-dynamics3-expansion.png).

**Pressure6:** its original nonlinear blend is retained, including at the 0%
Compression default. No extra bypass or gain normalization is inserted.

**BeziComp:** the native Dry/Wet blend comes before its original ClipOnly2 output
stage. Even 0% Dry/Wet passes through that stage. Use Original A/B for untouched
input, aligned to its fixed one-sample delay.

**StoneFireComp:** Fire and Stone controls are grouped on separate rows, with the
original Range and Ratio controls on the right. The Kalman split, gain mappings
and compressor behavior are unchanged.

**Pop3:** compressor controls occupy the top row; gate controls occupy the lower
row. The original gate threshold, ratio, sustain and release behavior is retained.

**X2Buss:** its original EQ, dynamics, fader and ClipOnly3 output remain together.
Frequency controls preserve their interacting normalized mappings. Fader is the
native control before ClipOnly3, separate from the wrapper Output trim. Host-block
boundaries are preserved so the original block-based fader smoothing is unchanged.
Upstream float and double paths differ: the double path includes an additional
Console transfer. Each precision path is retained as written, rather than made
to sound identical. Its original output has one sample of fixed small-signal latency.

**Dynamics2:** the original fast/slow Bezier dynamics and gate are retained,
including the native 100% Threshold and 0% Gate defaults.

Previews: [Pressure6](docs/ui-pressure6.png) · [BeziComp](docs/ui-bezicomp.png) ·
[StoneFireComp](docs/ui-stonefirecomp.png) · [Pop3](docs/ui-pop3.png) ·
[X2Buss](docs/ui-x2buss.png) · [Dynamics2](docs/ui-dynamics2.png)

**Reset to Default** resets only the selected model's original parameters and
wrapper trims. It preserves learned matching, Match ON/OFF, Original/Processed,
linking and the other models' controls. Relearn matching after changing settings.

## Studio controls

Input and Output trims are separate wrapper gains from −24 to +24 dB, default
0 dB, with 20 ms ramps. Input precedes the native engine; Output follows it and
precedes LUFS compensation. Double-click either trim for unity.

**Link Input / Output** makes editor Input edits move Output by the opposite dB
amount, preserving their current sum. Output edits establish a new reference.
Compensation clamps at the output range and recovers the reference when Input
returns within range. Both changes are reported to the host with balanced
parameter gestures. Host automation, generic parameter controls and session
recall keep independent values and do not compensate twice. Each model remembers
its link setting, default off. Linking affects the wrapper trims; it does not
rewrite native parameters such as X2Buss Fader. Compression can still change
perceived loudness, so gain linking does not replace LUFS matching.

Select Small (75%), Medium (100%) or Large (125%) at the top right. The whole
interface scales, and its size is saved per plugin instance.

## Gain reduction and expansion meters

The analogue faces now show **native dynamics gain changes**, with 0 dB at rest.
Reduction moves the needle left. The scale runs from 0 to 30 dB; the numerical
readout continues to 60 dB and displays `>=60` above that limit. Display damping
uses 30 ms attack and 250 ms release and does not affect audio.

- Dynamics3, Pressure6, BeziComp, Pop3, X2Buss and Dynamics2 show Left/Right gain
  reduction. Stereo-linked detectors naturally give matching readings.
- **Dynamics3 inverse mode switches both faces to Expansion**, measuring the native
  increase in gain. Normal compression mode switches them back to gain reduction.
  Its native threshold bypass still produces 0 dB, including in inverse mode.
- **StoneFireComp shows Fire and Stone** separately, taking the stronger stereo
  reduction in each band. Its band-level gains are normalized out; the two meters
  are not combined into a misleading broadband reduction value.
- Pop3 and Dynamics2 readings include their native gate attenuation.

These are peak gain-control-envelope readings per audio block, taken through
read-only observers. They exclude makeup gain, EQ, fader levels, nonlinear output
color, clipping, wrapper Output trim and LUFS compensation. Dynamics3/BeziComp
wet/dry blending and Pressure6's native output blend come afterwards, so the
meters show the processed dynamics path even when mixed with dry audio. They
continue during Original A/B because the native engine keeps running; host bypass
returns them to 0 dB. Very brief native startup gain changes may appear as peaks.
Opening an editor reads current block activity rather than an old held peak.

The observer taps do not change any native audio calculation. Stereo input/output
and float/double processing are retained. BeziComp and X2Buss report one sample
of fixed latency; the other models report zero.

## LUFS comparison and matching

Play a representative section and click **Learn Match**. Learning compares the
original input with native output including wrapper trims, before compensation.
It collects 15 seconds of audible, input-gated windows, about 15.3 seconds of
continuous audio. Silence pauses the clock. **Finish Learning** can finish after
three seconds of accepted windows, about 3.3 seconds of continuous audio.

The lower strip shows the signed adjustment and measured input/processed LUFS.
Analysis uses stereo BS.1770 K-weighting, 400 ms windows, 100 ms hops and absolute/
relative loudness gates, checked against independent libebur128 results. The
learned gain is fixed, ramps over 20 ms and is capped at ±24 dB. It is not
continuous AGC or a limiter. Positive gain may exceed available headroom.
Relearn after changing the source, native settings or wrapper trims.

- **Match ON/OFF** applies or disables the selected model's saved adjustment.
- **Listen: Original / Listen: Processed** compares untouched input with the processed path,
  including trims and enabled compensation, using a 5 ms crossfade. Original and
  host bypass receive a one-sample delay for BeziComp/X2Buss to align with their
  original output stages. The native engine keeps running during Original A/B.
- **Reset Match** clears only that model's learned result, preserving controls,
  trims, linking, Match ON/OFF and A/B preferences.

Changing model cancels incomplete learning and preserves the last successful
result. Host bypass pauses measurement. Silent, short or failed measurements
preserve the previous successful match. New instances open on Processed with
matching enabled but unity compensation until learning succeeds.

## Settings A/B and blind comparison

Set up a sound and learn its LUFS match if desired, then click **Save A**.
Repeat for **Save B**. Click **A** or **B** to switch between the snapshots.
Each snapshot includes the selected compressor, all compressor settings and
trims, the ADClip9 settings and enable switch, and each model's learned LUFS
compensation and Match ON/OFF state.
Saving to an occupied slot replaces that snapshot.

With both slots saved, **Blind Compare** randomly assigns A and B to buttons
**1** and **2** with equal odds for either assignment, then starts playback of
slot **1**. The assignment stays fixed while you switch between the two
numbered buttons. Only **1**, **2**, and **Reveal** are visible. **Reveal**
restores the interface, highlights the active A/B slot, and keeps it playing.
Each new blind session draws a fresh assignment.

The DAW project saves both snapshots. Projects reopen in the normal view.

## Build, sign and install on your Mac

Install Xcode Command Line Tools (`xcode-select --install`) and CMake 3.22+
(`brew install cmake`), close your DAW, then run from the repository:

```sh
bash scripts/build-sign-install-mac.sh
```

Following AirEq's workflow, this builds and tests the native arm64 VST3, ad-hoc
signs a staged copy, verifies its signature, and installs to:

`~/Library/Audio/Plug-Ins/VST3/AirComp Studio.vst3`

An existing AirComp installation is replaced only after the new copy passes
signing and verification. On replacement failure, the script attempts to restore
the previous installation. No `sudo` is used. Restart your DAW or rescan plugins.
Run from a native Apple Silicon terminal with Rosetta disabled. Supported Macs
are M2 and later; Intel/universal releases are not built. Ad-hoc signed, not
notarized. This target is VST3; Logic Pro requires AU and cannot load it.

To sign and install an already downloaded and extracted bundle:

```sh
bash scripts/build-sign-install-mac.sh --install-only "/path/to/AirComp Studio.vst3"
```

Optional `AIRCOMP_BUILD_DIR` and `AIRCOMP_INSTALL_DIR` override the directories.
Extra CMake arguments pass through, for example `-DJUCE_PATH=/absolute/path/to/JUCE`.
The first configure downloads pinned JUCE 8.0.12 unless supplied locally.
The default output is:

`build-mac/AirCompStudio_artefacts/Release/VST3/AirComp Studio.vst3`

GitHub Actions builds, tests, signs, verifies and archives the macOS arm64 VST3
on pushes. Native macOS compilation, signing and DAW playback require a Mac;
Linux validation does not establish those results.

## Development checks

DSP and LUFS checks without JUCE or GUI dependencies:

```sh
cmake -S . -B build-dsp -DAIRCOMP_DSP_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-dsp --parallel 3
ctest --test-dir build-dsp --output-on-failure
```

For full development checks in the managed Debian Linux instance, run
`bash scripts/setup-cloud.sh`, then source `scripts/cloud-env.sh` in new shells.
The script installs pinned tools/JUCE and signed development packages into a
rootless sysroot outside the repository, then builds the Linux test VST3.
Linux binaries are development checks; release builds target Apple Silicon Macs.

Reference tests compile untouched upstream source with matched noise seeds and
cover both precisions, 44.1–192 kHz, silence, varied signal levels, parameter
changes, variable block sizes and reset. Wrapper tests verify plugin defaults,
model routing, X2Buss fader automation with original host-block boundaries,
trims/link gestures, latency/bypass, UI bindings, all three sizes, resets and
session recall. Matching checks exercise each model's learning, fixed gain,
relearning, aligned A/B, recall, reset isolation, switch cancellation, host bypass,
silence and automatic completion. Editor checks write screenshots for all models
and sizes into the build directory.

Dry scratch buffers are prepared for at least 65,536 samples so ordinary host
blocks do not allocate during processing. If a host supplies a block exceeding
the prepared capacity, the scratch buffer grows once to preserve the full native
block and audio rather than truncate it or change DSP behavior.

## Licenses

Airwindows DSP and wrapper/UI: MIT. JUCE is separately licensed under AGPLv3 or
commercial terms; the wrapper license does not relicense JUCE.
See [THIRD_PARTY.md](THIRD_PARTY.md) for attribution and source pins.

## Validation in this development instance

Linux Release VST3 compilation passed with all eleven CTest suites passing.
All seven engines passed 96 exact upstream comparisons each (672 total, maximum
absolute error 0). LUFS analysis matched independent libebur128 results at
44.1/48/96/192 kHz. Gain-reduction tests cover every model, calibration, expansion switching, native
gates and exclusion of makeup/fader/clipping gain. All seven editors rendered at all three sizes; the screenshots
above come from the actual editor at the plugin defaults. Wrapper checks
include exact X2Buss float/double routing and native fader automation across
original host-block boundaries.

The Mac installer passed shell syntax checks and simulated success, signature
verification failure and replacement failure checks, preserving the previous
installation in both failure cases. Simulation does not validate Apple's signing
tools. Native macOS compilation, signing and DAW playback have not been run in
this Linux instance. The macOS workflow is provided for native build validation.
