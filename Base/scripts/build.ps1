param([switch]$Dma, [string]$DmaLibDir = '', [switch]$Test, [switch]$Clean)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vsPath = & $vswhere -latest -products * -property installationPath
$cmake = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
if (!(Test-Path -LiteralPath $cmake)) { throw 'Install Visual Studio Desktop development with C++ and CMake tools.' }
$variant = if ($Dma) { 'dma' } else { 'base' }
$buildDir = Join-Path $projectRoot $(if ($Test) { "tests\.build\$variant" } else { ".build\$variant" })
if (!$DmaLibDir) { $DmaLibDir = Join-Path $projectRoot 'runtime\lib' }
$dmaOption = if ($Dma) { 'ON' } else { 'OFF' }
$testOption = if ($Test) { 'ON' } else { 'OFF' }
& $cmake -S $projectRoot -B $buildDir -A x64 "-DENABLE_DMA=$dmaOption" "-DDMA_LIB_DIR=$DmaLibDir" "-DBUILD_TESTING=$testOption"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
$buildArguments = @('--build', $buildDir, '--config', 'Release', '--parallel')
if ($Clean) { $buildArguments += '--clean-first' }
& $cmake @buildArguments
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
if ($Test) {
    $ctest = Join-Path (Split-Path $cmake -Parent) 'ctest.exe'
    & $ctest --test-dir $buildDir -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
} else {
    $releaseDir = Join-Path $projectRoot 'build'
    & $cmake --install $buildDir --config Release --prefix $releaseDir
    if ($LASTEXITCODE -ne 0) { throw 'Release packaging failed' }
    if (!$Dma) {
        foreach ($name in 'dma_backend.dll','vmm.dll','leechcore.dll','FTD3XX.dll','FTD3XXWU.dll','info.db') {
            $staleFile = Join-Path $releaseDir $name
            if (Test-Path -LiteralPath $staleFile) { Remove-Item -LiteralPath $staleFile -Force }
        }
    }
    Write-Host "Executable: $releaseDir\ArcDMA.exe"
}
