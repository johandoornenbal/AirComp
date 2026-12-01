# Third-party provenance

## Airwindows compressor and bus algorithms

Source: https://github.com/airwindows/airwindows
Commit: `7fd5f5cae262a41e6dd7d9a83d60c46e84d3092a` (retrieved 2026-11-06).
The original `plugins/WinVST/` headers, wrappers and processing sources for
Dynamics3, Pressure6, BeziComp, StoneFireComp, Pop3, X2Buss and Dynamics2 are
retained unchanged under `third_party/airwindows/`, with the upstream MIT license.
Copyright Chris Johnson / Airwindows.

The corresponding `Source/*Engine.*` files adapt VST2 metadata/state management
to standalone C++ engines. Their original float/double audio calculations are unchanged. Clearly marked
read-only gain-observer blocks are added to the adapted copies for metering;
removing those blocks reproduces the original processing bodies apart from
class/type names. Exact upstream comparisons verify unchanged audio output. Initialization is exposed as
`reset(sampleRate)`, normalized setters clamp to 0–1, and per-instance noise seeds
are fixed at `0x12345678` / `0x87654321` for deterministic tests. This changes noise/
dither sequences relative to an arbitrary randomly seeded upstream instance.
The independently written VST2 test interface in `tests/shim/audioeffectx.h`
compiles untouched upstream sources for exact numerical comparison. No VST2 SDK
is used.

All original defaults, gate/dynamics curves, makeup gains, mix controls, filter
states, clipping stages and dithering are retained. BeziComp retains ClipOnly2;
X2Buss retains its EQ/dynamics, native fader ramp and ClipOnly3. Each engine
receives the original host block intact, preserving X2Buss's block-dependent
smoothing. The upstream X2Buss double path includes a Console transfer absent
from its float path; both are retained as written rather than reconciled.

BeziComp and X2Buss have measured one-sample small-signal latency at 44.1–192 kHz.
The wrapper reports that delay and aligns dry A/B and host bypass by one sample.
The other engines report zero fixed latency. No additional delay, limiter,
normalization, EQ, compressor or algorithm-switch crossfade is inserted into the
native processing path. Wrapper trims and learned LUFS gain are separate stages.

## Dynamics metering

`GainReductionTap` observes native gain-control coefficients without writing to
native DSP state or audio samples. It accumulates peak reduction (or peak gain
increase for Dynamics3 inverse/expansion mode) within each original host block.
Dynamics3 captures the consecutive old/new gain factors; Pressure6 captures the
old gain and the updated squared gain, excluding its threshold makeup. BeziComp
uses its Bezier control gain before makeup and wet/dry mixing. StoneFireComp
normalizes the Fire/Stone branch gains and reports each band's stronger stereo
reduction. Pop3 and Dynamics2 include their native gate coefficients. X2Buss uses
its fast/slow Bezier compression gain before fader, Console color and clipping.
Readings are not input/output level ratios. The GUI converts the coefficients to
dB and applies display-only damping. No DSP source in `third_party` is modified.

## AirEq / Tape / ButterComp UI and utilities

The JUCE wrapper, rotary/analogue meter style, metering, level matching, gesture
linking, test structure, and build/sign/install scripts are adapted from
https://github.com/johandoornenbal/AirEq at
`0a36cd156151415ba630f46c83f19f3f7bb0dcf8` (MIT).
AirEq's foundation is ToTape Studio,
https://github.com/johandoornenbal/tape at
`aae9dbe86de5334558ca6c9e3f7cd89ef5874499` (MIT).
Their copyright notice is retained in LICENSE.

The initial style originated in ButterComp Studio,
https://github.com/johandoornenbal/codex-tryout,
commit `3d2daf0d2f350d73640bd03d3f9210cd1b09bbf6` (MIT).
Its level matching originated at
`c60fa1b798b02b158287f14783efa18aaa85b721`.
The license notice is retained in `third_party/ButterComp-LICENSE`.

## Loudness reference

Stereo BS.1770 K-weighting filter design follows libebur128 by Jan Kokemueller
(MIT), pinned at `67b33abe1558160ed76ada1322329b0e9e058b02` from
https://github.com/jiixyj/libebur128.
Original C source/license under `third_party/libebur128` provides an independent
test oracle and is not linked into the plugin. Queue compatibility code retains
its BSD notices. `Source/LoudnessMatch.h` uses bounded 400 ms windows, 100 ms hops,
a −70 LUFS absolute gate and −10 LU relative gate.

## JUCE and VST3

JUCE 8.0.12: `29396c22c93392d6738e021b83196283d6e4d850`.
https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md

JUCE is dual-licensed under AGPLv3 and commercial terms. Distribution must comply
with the applicable JUCE license, including corresponding source obligations when
using AGPLv3, or use an appropriate commercial license. The wrapper's MIT license
does not relicense JUCE. Retain the VST3 SDK notices bundled with JUCE.
This is an independent adaptation, not an official Airwindows or JUCE product.

## ADClip9

ADClip9's original LinuxVST files are retained unchanged under
`third_party/airwindows/ADClip9/` from the Airwindows MIT-licensed repository at
commit `9ee15bc3f2d6461bdf2d7830c4544c71f300c341`. AirComp compiles the original
float and double processing methods against standalone state in all three native
output modes. The wrapper supplies deterministic initial noise seeds and a separate
waveform display, which never writes to the audio path.
