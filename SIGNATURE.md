# Signature

Start in Acoustics → Equalizer → Signature. Choose the exact model, pads and operating mode where available. Open a brand to see its models, or type part of a brand, series or model to search the whole catalogue. Inside a brand, typing narrows its results. Back returns to your place in the brand list. Arrow keys and Enter select a result. The target picker offers both listening preferences and other headphones from the same group. If your headphones are missing, use Manual EQ.

The thin line shows the original relative tonal balance and the heavier line shows the selected comparison. Read left to right from bass to treble. Both curves share a scale. The intermediate strokes are decorative. A keeps the same headroom allowance as B while bypassing the fitted filters. This keeps gain staging consistent, but perceived loudness can still change. Switching to Manual EQ restores its saved graphic and advanced filters. Signature does not stack with either. Pure ignores both tabs.

## Scope and provenance

- **522 AutoEq estimates.** [AutoEq](https://github.com/jaakkopasanen/AutoEq/tree/7ae0f56d53074872b028649617a22bbb4232feb7/results/oratory1990/over-ear) by Jaakko Pasanen, based on oratory1990 over-ear measurements. Only the ten-filter tables from the published model README documents are used under the repository's [MIT license](https://github.com/jaakkopasanen/AutoEq/blob/7ae0f56d53074872b028649617a22bbb4232feb7/LICENSE), reproduced below. We invert the documented shelf and peak responses at 48 kHz to estimate departures from AutoEq's Harman-style over-ear reference. Harman here means matching that reference as closely as the published correction permits. Smoothing, upstream fitting, boost limits and sample rate affect these estimates. No original oratory1990 traces, raw third-party CSV measurements or proprietary target files are bundled.
- **16 paired SBAF measurements.** Credit to [Super Best Audio Friends, Headphone Database](https://github.com/superbestaudiofriends/headphone-measurements-frequency-response/tree/7b33e41be47ccb57a59e1a88c48b367eb7329494), [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/). Only cEAR32, MiniDSP EARS with compensation 3.2, is used. We average left and right in dB, resample, center and round. Two incomplete pairs are excluded. Zero represents the publisher's neutral compensation. The Harman option is omitted in this group because no verified conversion between fixtures is assumed.
- Each profile represents a variant, so a name can occur in both groups. Emulation never crosses groups. We estimate a difference in tonal balance. Fit, seal, hearing, unit variation, distortion, isolation, maximum output and spatial presentation cannot be reproduced by these filters. No affiliation or endorsement is implied.

The application code remains GPL-3.0-only. The above notices apply to the respective third-party material. For maintainers, run `python acoustics/catalogue.py` from the project root with an empty build cache to regenerate the read-only table from the pinned documentation and paired files. Normal builds and playback require neither Python nor network access.

## Method and limits

55 samples at sixth-octave intervals cover 20 Hz through 10.24 kHz. Each curve is centered over 508–1437 Hz and quantized to 0.1 dB. Series labels are inferred from model prefixes. Neutral reduces the AutoEq bass shelf by up to 5.5 dB. Warm adds a broad 4 dB low lift and softens highs by up to 1.5 dB relative to Neutral. Bass lift adds up to 7 dB to Neutral and Bright adds up to 2 dB above it. These are Lilium voicings.

On selection or intensity changes, weighted matching pursuit picks up to eight peak filters followed by four gain refinement passes. High frequencies have less weight and narrower boost allowances. Gain requests are bounded to −9 through +6 dB before intensity scaling. Individual peaks are limited to −8 through +5 dB and Q 0.5–2.8. The 48 kHz preview represents the EQ alone, before overall attenuation. The player builds coefficients at the actual client rate and omits centers above 46% of that rate. Results at very low rates can differ substantially from the preview.

Shared playback reserves the greater of the A and B boost estimates across 321 frequencies including Depth and Clarity, plus 0.4 dB. A linked sample peak follower catches transients before Space. This is sample protection, not an intersample true-peak guarantee. The existing live path crossfades banks over 20 ms. The audio callback neither searches nor fits profiles. Restore and tagged track gain stay upstream.

## AutoEq notice

MIT License

Copyright (c) 2018-2022 Jaakko Pasanen

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
