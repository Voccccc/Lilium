$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force deps | Out-Null
function Install-Archive($url,$file,$hash){
 curl.exe -fsSL $url -o $file
 if($LASTEXITCODE -or (Get-FileHash $file).Hash -ne $hash){throw "Check upstream revision and digest for $file"}
 tar -xf $file -C deps --strip-components 1
 if($LASTEXITCODE){throw 'Extraction failed'}
}
Install-Archive https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip deps/sql.zip 1D3049DD0F830A025A53105FC79FD2AB9431AEA99E137809D064D8EE8356B032
Install-Archive https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/latest/ffmpeg-n8.1-latest-win64-lgpl-shared-8.1.zip deps/ff.zip E95D94FD5D171A8EBE05809D6B0B74FAE5F14D3A1AFE5E0617A36409E42339E8
Get-ChildItem deps -Recurse -File | Where-Object LastWriteTime -gt (Get-Date) | ForEach-Object { $_.LastWriteTime=Get-Date }
