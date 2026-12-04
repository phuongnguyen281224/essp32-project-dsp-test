# Chạy OpenOCD + GDB trên một app rồi dọn dẹp. Dùng: .\tools\debug.ps1 01_fft [kịch_bản.gdb]
# Tự dừng sau $TimeoutSec giây để kịch bản sai không làm treo agent.
param([Parameter(Mandatory)][string]$App, [string]$Script, [int]$TimeoutSec = 90)
$project = Join-Path (Split-Path $PSScriptRoot) "apps\$App"
# env.ps1 đổi thư mục, nên phải đổi đường dẫn tương đối thành tuyệt đối trước đó.
$Script = (Resolve-Path ($Script ? $Script : "$project\debug.gdb") -ErrorAction Stop).Path
. "$PSScriptRoot\env.ps1"
Set-Location $project -ErrorAction Stop
$elf = (Get-ChildItem build\*.elf -ErrorAction Stop | Select-Object -First 1).FullName
$log = Join-Path $PWD 'build\openocd.log'
$ocd = Start-Process openocd -ArgumentList '-f', 'board/esp32s3-builtin.cfg' -PassThru -WindowStyle Hidden -RedirectStandardError $log -RedirectStandardOutput "$log.out"
$gdb = $null
try {
    $deadline = (Get-Date).AddSeconds(20)
    while (-not (Select-String -Path $log -Pattern 'port 3333' -Quiet -ErrorAction Ignore)) {
        if ($ocd.HasExited -or (Get-Date) -gt $deadline) { Get-Content $log -Tail 20; throw 'OpenOCD không khởi động được.' }
        Start-Sleep -Milliseconds 300
    }
    $gdb = Start-Process xtensa-esp32s3-elf-gdb -ArgumentList '-batch', '-nx', '-x', "`"$Script`"", "`"$elf`"" -PassThru -NoNewWindow
    if (-not $gdb.WaitForExit($TimeoutSec * 1000)) { throw "GDB quá $TimeoutSec giây, đã dừng." }
    $code = $gdb.ExitCode
} finally {
    if ($gdb -and -not $gdb.HasExited) { $gdb.Kill($true) }
    if (-not $ocd.HasExited) { $ocd.Kill() }
}
exit $code
