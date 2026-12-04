# Dot-source: . .\tools\env.ps1   Nạp môi trường ESP-IDF rồi vào thư mục dự án.
$env:IDF_PATH = 'E:\esp\esp-idf'
$env:IDF_TOOLS_PATH = 'E:\esp\tools'
$env:PYTHONUTF8 = '1'
# Không gọi python theo PATH: pyenv trỏ tới bản khác với bản dùng để cài IDF.
$env:IDF_PYTHON_ENV_PATH = 'E:\esp\tools\python_env\idf5.5_py3.11_env'
$env:PATH = "$env:IDF_PYTHON_ENV_PATH\Scripts;$env:PATH"
Remove-Item Env:MSYSTEM -ErrorAction Ignore
. "$env:IDF_PATH\export.ps1" *> $null
Set-Location (Split-Path $PSScriptRoot)
