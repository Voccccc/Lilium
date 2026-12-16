$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force deps | Out-Null
function Install-Archive($url,$file,$hash){
 curl.exe -fsSL $url -o $file
 if($LASTEXITCODE -or (Get-FileHash $file).Hash -ne $hash){throw "Check upstream revision and digest for $file"}
 tar -xf $file -C deps --strip-components 1
 if($LASTEXITCODE){throw 'Extraction failed'}
}
Install-Archive https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip deps/sql.zip 1D3049DD0F830A025A53105FC79FD2AB9431AEA99E137809D064D8EE8356B032
Install-Archive https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/autobuild-2026-12-16-13-58/ffmpeg-n8.1.4-41-gffe6cbcbb3-win64-lgpl-shared-8.1.zip deps/ff.zip A0191B4FEFE52E6F80478B59A81C04FF00EFF0A61533211DF8BC9FABE6E84088
Get-ChildItem deps -Recurse -File | Where-Object LastWriteTime -gt (Get-Date) | ForEach-Object { $_.LastWriteTime=Get-Date }

curl.exe -fsSL https://www.gnu.org/licenses/gpl-3.0.txt -o deps/GPL.txt
if($LASTEXITCODE -or (Get-FileHash deps/GPL.txt).Hash -ne '3972DC9744F6499F0F9B2DBF76696F2AE7AD8AF9B23DDE66D6AF86C9DFB36986'){throw 'Check GPL text'}
