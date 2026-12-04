# Build, nạp, đọc log rồi kiểm tra PASS/FAIL. Dùng: .\tools\run.ps1 01_fft [-Seconds 9] [-Port COM3] [-BuildOnly]
param([Parameter(Mandatory)][string]$App, [int]$Seconds = 9, [string]$Port = 'COM3', [switch]$BuildOnly)
$project = Join-Path (Split-Path $PSScriptRoot) "apps\$App"
. "$PSScriptRoot\env.ps1"
Set-Location $project -ErrorAction Stop

$out = idf.py build 2>&1
if ($LASTEXITCODE) { $out | Select-Object -Last 40; Write-Output 'BUILD LỖI'; exit 1 }
Write-Output 'BUILD OK'
if ($BuildOnly) { exit 0 }

$out = idf.py -p $Port flash 2>&1
if ($LASTEXITCODE) { $out | Select-Object -Last 20; Write-Output 'NẠP LỖI'; exit 1 }
Write-Output 'NẠP OK'

$log = py -3.11 "$PSScriptRoot\readlog.py" $Port $Seconds 2>&1
$log
if ($LASTEXITCODE) { Write-Output 'ĐỌC LOG LỖI'; exit 1 }
if ($log -cmatch '\bFAIL\b') { Write-Output 'KẾT QUẢ: FAIL'; exit 1 }
if (-not ($log -cmatch '\bPASS\b')) { Write-Output 'KẾT QUẢ: không thấy PASS trong log'; exit 2 }
Write-Output 'KẾT QUẢ: PASS'
exit 0
