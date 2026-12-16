# Lilium
Native Windows 10/11 x64 music player under the MIT license. In development.

Run ./bootstrap.ps1, cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release, then cmake --build build. Use LLVM-MinGW on PATH. Win32 and GDI+ avoid a GUI runtime. The visual reference is the [Xperia Z3 player](https://www.whathifi.com/sony/xperia-z3/review). No assets are reused.

SQLite amalgamation is [public domain](https://sqlite.org/copyright.html). FFmpeg 8.1 is dynamically linked from the [BtbN LGPL build](https://github.com/BtbN/FFmpeg-Builds). Keep it replaceable. Before distributing DLLs, archive matching sources, configuration, dependencies, notices and build scripts and review [FFmpeg obligations](https://ffmpeg.org/legal.html), LLVM runtime notices and codec patents. No binary redistribution clearance is implied.
