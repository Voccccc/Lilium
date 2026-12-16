# Lilium development preview

This local x64 build is an engineering preview. Milestone commits record increments, not certification of every acceptance criterion. Tests and timings were added progressively. A full benchmark was not run for every commit.

## Release evidence

LLVM-MinGW Clang 22.1.8 with Ninja, CMake Release, Intel Xeon E3-1505M v5 at 2.80 GHz, eight logical processors. The benchmark measures from wWinMain to offscreen rendering with an empty in-memory database. It excludes OS launch, DLL loading and a cold disk-backed library. Playback uses generated 44.1 kHz stereo WAV, volume zero, Windows shared mixing at 48 kHz and five track boundaries in six seconds. CPU is process time divided by wall time and logical processors. The renderer uses a 1040 × 700 offscreen buffer. Measurements exclude desktop composition.

Before optimizing redraws, playback took 2.17% CPU. Restricting progress redraws reduced that to 1.04% in one run. With cached fallback art another run measured 1.25%, 18,904 KiB idle and 28,928 KiB sampled playback working set. There were zero starvation observations. First frame took 140 ms. Sorting 100,004 in-memory tracks took 78 ms and filtering plus sorting 3,664 matches took 109 ms. These short tests are sensitive to host load. Sustained sub-1% CPU, cold startup, large disk-backed libraries and full-window performance remain unverified.

## Coverage and limits

* Generated WAV data are compared byte for byte after 16-bit and packed 24-bit decoding. Seeking is checked at 500 ms on WAV, FLAC, ALAC and AIFF. MP3, AAC, Vorbis and Opus are checked for finite output and approximate duration. Test coverage includes 2× sample count, DSP bypass, gain, stability, silence, stereo and treble processing. SQLite queue round-trip is tested in memory.
* Pure requires integer mono or stereo in the exact supported format. No exclusive hardware capture or physical bit-perfect verification was performed. Some endpoints require extensible formats or aligned buffers that this build cannot negotiate. Device removal stops output with an error. Reselect a device to restart. No automatic endpoint migration. Shared mode can resample in Windows. No high-priority or event-driven render scheduling yet.
* Sequential playback chains up to 128 compatible following tracks of the same codec and format. Different formats, CUE segments, shuffle, repeat-one and shared ReplayGain can reopen the stream. The test counts uninterrupted stream transitions. It does not measure acoustic gaps or encoder padding for every format.
* Tags are library overrides only. M3U expects UTF-8. CUE uses millisecond timing and a subset of directives. Albums are grouped by title. The watcher rescans roots on changes and may miss inaccessible files. Large imports and playlist loading need further profiling. Online cover retrieval requires a release ID and has not been tested against a live release. No fuzzy matching.
* Media keys use WM_APPCOMMAND. Windows system media session metadata, complete screen reader exposure, full keyboard parity, animation, extensive interactive testing and polished standalone settings and playlist views remain unfinished. Native screenshots were inspected using the app renderer. They omit child controls and window chrome.
* All Acoustics effects are independent approximations. No Sony reference output comparisons were performed. See ACOUSTICS.md.
* Keep this unsigned package local. The FFmpeg build is LGPLv3 with replaceable DLLs, upstream build configuration and license texts. Matching dependency source distribution, transitive notices, patents and public release review are pending. The four general-purpose FFmpeg DLLs dominate the footprint. No installer, public upload or signing was performed.

## Latest integration run

Both first-run and profile reopen tests passed after correcting startup database initialization order.

    Init through first frame (ms after wWinMain) 78
    Idle working set KiB 18844
    Elapsed seconds 6.344
    Sampled playback peak KiB 29056
    CPU % of 8 logical CPUs 0.646526
    Starvation observations 0
    Transitions 5
    Sort 100k ms 31
    Filter and sort ms 47 hits 3664
