param([string]$Toolchain = 'C:\msys64\mingw64\bin', [string[]]$Only = @())
$ErrorActionPreference = 'Stop'
$oldPath = $env:PATH
Push-Location (Join-Path $PSScriptRoot 'bsnes')
try {
  $env:PATH = "$Toolchain;$env:SystemRoot\System32;$env:SystemRoot"
  $compiler = Join-Path $Toolchain 'g++.exe'
  $gbVersion = ((Get-Content 'gb/version.mk' | Select-String '^VERSION\s*:=') -split ':=',2)[1].Trim()
  $flags = @('-I.', '-I..', '-O2', '-DBUILD_RELEASE', '-fopenmp',
    '-fno-strict-aliasing', '-fwrapv', '-Wno-trigraphs', '-DGB_INTERNAL',
    '-DGB_DISABLE_DEBUGGER', '-DGB_DISABLE_CHEATS', '-D_GNU_SOURCE',
    ('-DGB_VERSION="' + $gbVersion + '"'), '-DNDEBUG', '-Wno-multichar')
  New-Item -ItemType Directory -Force 'obj-native','out' | Out-Null
  $units = [ordered]@{'hiro-windows'='../hiro/hiro.cpp'; 'ruby'='../ruby/ruby.cpp'}
  foreach($makefile in @('GNUmakefile','sfc/GNUmakefile','gb/GNUmakefile','processor/GNUmakefile','target-bsnes/GNUmakefile')) {
    foreach($line in Get-Content $makefile) {
      if($line -match '^obj/([\w-]+)\.o:\s+(\S+\.(?:cpp|c))') {
        $name = $Matches[1]; $source = $Matches[2].Replace('$(ui)','target-bsnes')
        if($name -match '^gb-(debugger|sm83_disassembler|symbol_hash)$') { continue }
        if($name -match '^processor-' -and $name -notmatch '^processor-(arm7tdmi|spc700|wdc65816)$') { continue }
        $units[$name] = $source
      }
    }
  }
  $objects = @()
  foreach($unit in $units.GetEnumerator()) {
    Write-Host "Compiling $($unit.Value)"
    $object = "obj-native/$($unit.Key).o"
    if($Only.Count -and $unit.Key -notin $Only -and (Test-Path $object)) {
      $objects += $object
      continue
    }
    $language = if($unit.Value.EndsWith('.c')) { @('-x','c','-std=c11') } else { @('-x','c++','-std=gnu++17') }
    $extra = @()
    if($unit.Key -eq 'hiro-windows') { $extra = @('-DHIRO_WINDOWS') }
    if($unit.Key -eq 'ruby') {
      $extra = @('VIDEO_WGL','VIDEO_DIRECT3D','VIDEO_DIRECTDRAW','VIDEO_GDI',
        'AUDIO_ASIO','AUDIO_WASAPI','AUDIO_XAUDIO2','AUDIO_DIRECTSOUND','AUDIO_WAVEOUT',
        'INPUT_WINDOWS') | ForEach-Object { "-D$_" }
    }
    & $compiler @language @flags @extra -c $unit.Value -o $object
    if($LASTEXITCODE -ne 0) { throw "Compile failed: $($unit.Value)" }
    $objects += $object
  }
  & (Join-Path $Toolchain 'windres.exe') target-bsnes/resource/bsnes.rc obj-native/hiro-resource.o
  if($LASTEXITCODE -ne 0) { throw 'Resource compilation failed' }
  $objects += 'obj-native/hiro-resource.o'
  $libraries = @('-lkernel32','-luser32','-lgdi32','-ladvapi32','-lole32',
    '-lcomctl32','-lcomdlg32','-luxtheme','-lmsimg32','-lshlwapi','-ldwmapi',
    '-ld3d9','-lddraw','-lopengl32','-ldsound','-luuid','-lavrt','-lwinmm',
    '-lbcrypt','-ldinput8','-ldxguid','-lws2_32','-lshell32','-lwinhttp','-lpthread')
  & $compiler -o out/bsnesX.exe @objects -fopenmp -mthreads -static -static-libgcc -static-libstdc++ -mwindows @libraries
  if($LASTEXITCODE -ne 0) { throw 'Link failed' }
  Write-Host 'Build succeeded: bsnes/out/bsnesX.exe'
} finally {
  $env:PATH = $oldPath
  Pop-Location
}
