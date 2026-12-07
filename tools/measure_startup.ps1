# Measures LiteCalc startup: ms from process creation to wWinMain and to the end of the first paint.
# Build the profiling exe first:  build.bat timing     then:  powershell -File tools\measure_startup.ps1
param([string]$Exe = "$PSScriptRoot\..\build\calc_timing.exe", [int]$N = 25, [string]$Label = "calc_timing.exe")
$f = "$env:TEMP\litecalc_timing.txt"; Remove-Item $f -ErrorAction SilentlyContinue
$dir = Split-Path $Exe
for ($i = 0; $i -lt $N + 3; $i++) {
  $p = Start-Process $Exe -PassThru; $null = $p.WaitForInputIdle(5000); Start-Sleep -Milliseconds 150; $p.Kill(); $p.WaitForExit(); Start-Sleep -Milliseconds 100
}
$rows = Get-Content $f | Select-Object -Skip 3 | ForEach-Object { $a = $_ -split ' '; [pscustomobject]@{ main = [double]$a[0]; paint = [double]$a[1] } }
function Med($v) { $s = $v | Sort-Object; $s[[int]($s.Count / 2)] }
"{0,-28} to wWinMain {1,6:N2} ms | to first paint {2,6:N2} ms (median of {3})" -f $Label, (Med $rows.main), (Med $rows.paint), $rows.Count
