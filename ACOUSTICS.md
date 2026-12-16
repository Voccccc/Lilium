# Lilium Acoustics research record

An isolated research agent reviewed the [DSEE_HX_RE research reference](https://github.com/x1aoqv/DSEE_HX_RE#license--许可说明). No redistribution grant was established. No reference files, code, coefficients or proprietary binaries were supplied to the separate implementation context. Its workspace is restricted by instruction to the acoustics directory. This is procedural separation within one project, without a separate machine or filesystem sandbox. No Xperia binary analysis was needed to set these behavioral goals.

## Reviewed behavioral specification

Based on the [Sony DSEE overview](https://www.sony.com/electronics/support/wireless-headphones-bluetooth-headphones/wf-1000xm5/articles/00230269), [NW-A20 guide](https://helpguide.sony.net/dmp/nwa20/v1/en/print.html) and [bandwidth extension literature](https://arxiv.org/abs/2311.07363).

* Restore estimates missing upper frequencies on limited-bandwidth signals. Preserve existing music, silence, transients and stereo placement. Upsample before adding spectral content. This cannot recover the original waveform.
* Clarity is a one-switch tonal profile. Retain independent EQ settings as requested. Some Sony products instead suspend manual EQ.
* Depth changes the low end while controlling overload.
* Balance reduces perceived loudness spread and preserves short-term dynamics. Linked stereo level control is an approximation of track loudness normalization.
* Use deterministic arithmetic and synthetic signals for validation. Compare filtered and full-band signals, impulses, silence and level steps. Pending work includes blind listening, [BS.1770](https://www.itu.int/rec/R-REC-BS.1770/en) loudness and true-peak measurement and lawful hardware comparisons.

[EP3232438B1](https://patents.google.com/patent/EP3232438B1/en) and [US9691410B2](https://patents.google.com/patent/US9691410B2/en) concern bandwidth extension. A jurisdiction-specific claim review remains open. Independent implementation does not resolve patent risk. No Sony equivalence or affiliation is asserted.
