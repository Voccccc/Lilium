# Space

Space is an optional headphone effect in Lilium Acoustics. It starts off. In Shared mode the switch looks for spatial differences already in a stereo recording. In Pure mode Lilium never sends the samples through Space. The effect has no room model, delay line, reflected copies, reverb or synthetic surround channels.

## What the research supports

- [Best et al., Sound Externalization](https://journals.sagepub.com/doi/10.1177/2331216520948390) review the influence of listener-specific spectral cues, motion, reflections and the listening context. Ordinary stereo rarely provides all of these. A static effect cannot reliably put sounds outside every listener's head.
- [Mason, Brookes and Rumsey](https://pubmed.ncbi.nlm.nih.gov/15807022/) found that the relationship between interaural correlation and apparent width varies with frequency. This motivates measuring different regions separately. Recording channels are an imperfect proxy for ear signals. Lilium does not infer perceived width from a single correlation number.
- [Optimizing Sound Localization with Hearing Aids](https://pmc.ncbi.nlm.nih.gov/articles/PMC4172152/) discusses low-frequency interaural time differences, level differences, spectral cues and the importance of onsets. Space leaves the original signal in place and tapers its contribution towards the extremes. It adds no interchannel delay. The filters do have phase response, and changing the side signal can alter both time and level cues.
- [Linear estimation of primary and ambient components](https://ieeexplore.ieee.org/abstract/document/6698287) motivates asking whether a difference between channels represents independent material or simply a single source at unequal gains. Space uses that distinction to control a small correction. It does not isolate individual instruments.

These papers inform design choices. They do not validate Space, the selected settings, or an improvement in a particular pair of headphones.

## Design

Let M be half the channel sum and S half their difference. A pair of broad second-order filters at 920 Hz and 3.9 kHz (Q 0.93 and 0.72) analyzes both M and S. The upper center stays below 36% of sample rate. Both bands use the same filter on the two components. No resampling or lookahead is needed.

For each band we estimate mean squares MM and SS and the cross moment MS with 140 ms smoothing. A panned mono voice has a side signal predictable from the mid signal. Its covariance matrix is nearly rank one. The normalized determinant, 1 − MS²/(MM × SS + ε), then approaches zero. This also avoids treating a hard pan as diffuse sound. This statistic cannot perfectly separate a vocal from simultaneous instruments or identify every type of stereo microphone technique.

Every millisecond, the controller combines this measure with local and full-band side energy fractions and a signal floor. It eases back near mono. Local gain tapers between 34% and 68% side energy, allowing a wide instrument against a narrower backing. Overall width uses a slower 480 ms estimate with a smooth taper between 21% and 42%. A 4 ms power estimate can reduce the target by up to 32% during attacks. The lower and higher correction coefficients have maxima of 0.56 and 0.76, with 65 ms rise and 45 ms retreat. These are engineering choices tuned on measurements.

The filtered side contributions are added to left and subtracted from right. The dry mid remains unchanged up to rounding. Earlier tuning suppressed spatial detail on repeated hits even with spare headroom. A linked reserve now compares the actual correction with 80% of the smaller remaining channel margin. It reacts immediately to peaks that exceed that allowance and recovers with a 65 ms time constant. This protects in-range samples. It cannot repair upstream clipping or guarantee reconstructed true peaks across all DACs.

A 35 ms smooth ramp follows the switch in either direction. Space retains its history across changes to other controls and through compatible gapless transitions. Switching Space alone leaves the tone filters running. The audio callback uses fixed storage, has no locks, and bypasses analysis once the effect has faded out. No new playback dependency was added.

## Candidate comparison

The offline tool compares a constant 1.2× side gain, a one-pole low-band crossfeed and the adaptive controller. A fixed boost treats strong existing width and a solo pan the same as independent details. Crossfeed can soften hard pans, but in this implementation it also reduces low-frequency stereo differences. The adaptive version was selected to retain the mono sum and concentrate changes in selected bands and mixes. The listening outcome is still open. See [measurements](BENCHMARKS.md#space--recording-comparison).

Build the optional target with `cmake --build build --target space_compare`. Decode excerpts to little-endian stereo 44.1 kHz float32 with FFmpeg, for example `ffmpeg -ss 5 -i input.flac -t 20 -ar 44100 -ac 2 -f f32le excerpt.raw`. Run `space_compare.exe excerpt.raw` in a local test directory. It emits CSV and writes the processed signal to `excerpt.raw.space`. Use nonempty, finite audio. The bass metric is a first-order low-pass of the side signal, not a listening score. The test executable is excluded from the player package.

## Listening protocol

1. Use the same headphones, fit, quiet location and comfortable hardware level throughout a block. Disable other processing and loudness changes. Record headphone model, output and sample rate. Include ordinary closed headphones and earbuds. Use an open pair as an independent reference if available.
2. Measure the original and Space renders separately with FFmpeg loudnorm. Take the reported input integrated LUFS and true peak. Apply a constant trim to each version to match the quieter one, with at least 2 dB true-peak headroom. Recheck within 0.1 LU. Do not independently normalize short passages or dynamically compress either version.
3. Randomize A and B, hide their identities and randomly assign X to one of them. Synchronize both streams. Allow repeated switches at the same musical instant. Check an identical mono control separately and exclude it from scoring. Include a wide mix where little change is expected.
4. Before revealing the labels, write down the X choice, preferred version or no preference, vocal position, bass weight, attack, stereo stability, instrument separation, perceived distance and fatigue. Listen for a moving center, sibilance, hollow vocals and image pumping. Stop if uncomfortable.
5. Preselect the number of trials and recordings. For a single predeclared block, 12 or more correct out of 16 independent forced choices has one-sided chance probability about 0.038. Report all blocks, including misses, and account for multiple comparisons. Detectability alone does not imply preference. Repeat with multiple listeners and unfamiliar recordings before making perceptual claims.

One listener reported difficulty distinguishing the initial tuning on two headphones. The same listener reported improved soundstage in informal use with the revised tuning. Controlled listening remains open. The local ABX page is an evaluation aid. Its browser audio path can resample and is separate from Pure verification.
