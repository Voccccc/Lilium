# Lilium Acoustics research record

[Space](SPACE.md) documents the adaptive headphone processing, its scientific rationale, comparison tools and listening protocol.

An isolated research agent reviewed the [DSEE_HX_RE research reference](https://github.com/x1aoqv/DSEE_HX_RE#license--许可说明). No redistribution grant was established. No reference files, code, coefficients or proprietary binaries were supplied to the separate implementation context. Its workspace is restricted by instruction to the acoustics directory. This is procedural separation within one project, without a separate machine or filesystem sandbox. No Xperia binary analysis was needed to set these behavioral goals.

## Reviewed behavioral specification

Based on the [Sony DSEE overview](https://www.sony.com/electronics/support/wireless-headphones-bluetooth-headphones/wf-1000xm5/articles/00230269), [NW-A20 guide](https://helpguide.sony.net/dmp/nwa20/v1/en/print.html) and [bandwidth extension literature](https://arxiv.org/abs/2311.07363).

* Restore estimates missing upper frequencies on limited-bandwidth signals. Preserve existing music, silence, transients and stereo placement. Upsample before adding spectral content. This cannot recover the original waveform.
* Clarity is a one-switch tonal profile. Retain independent EQ settings as requested. Some Sony products instead suspend manual EQ.
* Depth changes the low end while controlling overload.
* Balance reduces perceived loudness spread and preserves short-term dynamics. Linked stereo level control is an approximation of track loudness normalization.
* Use deterministic arithmetic and synthetic signals for validation. Compare filtered and full-band signals, impulses, silence and level steps. Pending work includes blind listening, [BS.1770](https://www.itu.int/rec/R-REC-BS.1770/en) loudness and true-peak measurement and lawful hardware comparisons.

[EP3232438B1](https://patents.google.com/patent/EP3232438B1/en) and [US9691410B2](https://patents.google.com/patent/US9691410B2/en) concern bandwidth extension. A jurisdiction-specific claim review remains open. Independent implementation does not resolve patent risk. No Sony equivalence or affiliation is asserted.

## Local validation

Depth is a Clear Bass-inspired approximation. The UI exposes 0 through 10 with 5 as the initial value. The independent design uses a broad 75 Hz peak. The two channels share a peak envelope to preserve stereo balance during overload. The graphic EQ uses up to ten peaking filters with a separate parametric band. Frequencies at or above Nyquist are skipped. New filters crossfade over 20 ms.

The Release test measured 0.9 dB per Depth step at 75 Hz, up to 9.0 dB. A full-scale sine at the strongest setting reached 0.985 sample peak at each of seven sample rates from 8 to 192 kHz. The residual RMS ratio after settling stayed below 0.000001. These results describe a steady sine, with no guarantee about intersample peaks or distortion during attack. Every graphic band reached ±12 dB at its own center in isolation. A 6 dB boost at 1 kHz cancelled the independent parametric cut in the test. Simultaneous boosts can trigger gain reduction.

Run build/acoustics_test.exe to repeat the measurements. The tests also cover silence, overload, bypass, Clarity presence, Balance gain, Restore synthesis and preservation of an existing high-frequency component. No licensed reference capture has been compared. Listening tests, perceived loudness and true-peak validation remain open.

