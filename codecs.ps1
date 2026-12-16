# SPDX-License-Identifier: GPL-3.0-only
# Run from the repository root in PowerShell 7. Git Bash, LLVM-MinGW and GNU Make required.
$ErrorActionPreference='Stop'
$revision='ffe6cbcbb34c2e352d18ca16b998e4887354a418'
$archive='deps/ffmpeg-source.tar.gz'
if(!(Test-Path $archive)){
  curl.exe -fLsS "https://codeload.github.com/FFmpeg/FFmpeg/tar.gz/$revision" -o $archive
  if($LASTEXITCODE){throw 'Download of FFmpeg source failed'}
}
if((Get-FileHash $archive).Hash -ne 'E7E48A9ECA97A6D4FC084E81A2E924716EAE6D7F40117383BC11C3D0CA62D99B'){throw 'Unexpected FFmpeg source digest'}
$bash=Join-Path (Split-Path (Split-Path (Get-Command git.exe).Source)) 'bin/bash.exe'
New-Item -ItemType Directory -Force deps/audio-build | Out-Null
tar.exe -xf $archive -C deps/audio-build --strip-components 1
if($LASTEXITCODE){throw 'Extraction failed'}
Push-Location deps/audio-build
try {
 & $bash -c 'export PATH="/usr/bin:$PATH"; ./configure --prefix=./local --target-os=mingw32 --arch=x86_64 --cc=clang --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib --strip=llvm-strip --windres=llvm-windres --disable-x86asm --disable-autodetect --disable-network --disable-everything --disable-programs --disable-doc --disable-debug --disable-static --enable-shared --disable-avdevice --disable-avfilter --disable-swscale --enable-protocol=file --enable-demuxer=wav,aiff,flac,ogg,mp3,mov,aac --enable-parser=aac,flac,mpegaudio,opus,vorbis --enable-decoder=aac,alac,flac,mp3float,mp3,opus,vorbis,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_s32be,pcm_u8,pcm_s8,pcm_f32le,pcm_f32be,pcm_f64le,pcm_f64be'
 if($LASTEXITCODE){throw 'FFmpeg configuration failed'}
 & $bash -c 'export PATH="/usr/bin:$PATH"; mingw32-make SHELL=sh -j4'
 if($LASTEXITCODE){throw 'FFmpeg build failed'}
}finally{Pop-Location}
