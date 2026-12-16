# SPDX-License-Identifier: GPL-3.0-only
param([switch]$Offline)
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force deps | Out-Null
function Install-Archive($url,$file,$hash){
 if(!$Offline){curl.exe -fsSL $url -o $file; if($LASTEXITCODE){throw "Download failed for $file"}}
 if((Get-FileHash $file).Hash -ne $hash){throw "Check upstream revision and digest for $file"}
 tar -xf $file -C deps --strip-components 1
 if($LASTEXITCODE){throw 'Extraction failed'}
}
Install-Archive https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip deps/sql.zip 1D3049DD0F830A025A53105FC79FD2AB9431AEA99E137809D064D8EE8356B032
# Fixture encoder for development only. The player uses codecs.ps1.
if(!$Offline){Install-Archive https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/autobuild-2026-12-16-13-58/ffmpeg-n8.1.4-41-gffe6cbcbb3-win64-lgpl-shared-8.1.zip deps/ff.zip A0191B4FEFE52E6F80478B59A81C04FF00EFF0A61533211DF8BC9FABE6E84088}
Get-ChildItem deps -Recurse -File | Where-Object LastWriteTime -gt (Get-Date) | ForEach-Object { $_.LastWriteTime=Get-Date }

if($Offline -and !(Test-Path deps/ffmpeg-source.tar.gz)){throw 'Extract the library source ZIP first'}
./codecs.ps1
if(!$Offline){curl.exe -fsSL https://taglib.org/releases/taglib-2.3.2.tar.gz -o deps/taglib.tar.gz;if($LASTEXITCODE){throw 'TagLib download failed'}}
if((Get-FileHash deps/taglib.tar.gz).Hash -ne '3CA2D8AFAA7F1CF7F6ED10E511EBC368BFACD6DCAA3DBFA690B89E502E8963DC'){throw 'Check TagLib source'}
tar -xf deps/taglib.tar.gz -C deps
cmake -S deps/taglib-2.3.2 -B deps/tagbuild -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DBUILD_BINDINGS=OFF -DWITH_ZLIB=OFF -DWITH_APE=OFF -DWITH_ASF=OFF -DWITH_DSF=OFF -DWITH_MATROSKA=OFF -DWITH_MOD=OFF -DWITH_SHORTEN=OFF -DWITH_TRUEAUDIO=OFF -DCMAKE_INSTALL_PREFIX="$PWD/deps/tag"; if($LASTEXITCODE){throw 'TagLib configure failed'}; cmake --build deps/tagbuild -j 4 | Out-File deps/tagbuild.log; if($LASTEXITCODE){Get-Content deps/tagbuild.log -Tail 12;throw 'TagLib build failed'}; cmake --install deps/tagbuild | Out-Null
