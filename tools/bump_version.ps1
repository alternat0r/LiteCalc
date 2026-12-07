# Increments VER_MINOR in src\version.h (called before every build).
# Usage: bump_version.ps1 [-Part minor|major|patch]
param([ValidateSet('major', 'minor', 'patch')][string]$Part = 'minor')
$file = Join-Path $PSScriptRoot '..\src\version.h'
$text = [IO.File]::ReadAllText($file)
function Get-Num($name) { [int]([regex]::Match($text, "#define $name (\d+)").Groups[1].Value) }
$maj = Get-Num 'VER_MAJOR'; $min = Get-Num 'VER_MINOR'; $pat = Get-Num 'VER_PATCH'
switch ($Part) {
    'major' { $maj++; $min = 0; $pat = 0 }
    'minor' { $min++; $pat = 0 }
    'patch' { $pat++ }
}
$text = $text -replace '#define VER_MAJOR \d+', "#define VER_MAJOR $maj" `
              -replace '#define VER_MINOR \d+', "#define VER_MINOR $min" `
              -replace '#define VER_PATCH \d+', "#define VER_PATCH $pat" `
              -replace '#define VER_STRING "[^"]*"', "#define VER_STRING `"$maj.$min.$pat`"" `
              -replace '#define VER_WSTRING L"[^"]*"', "#define VER_WSTRING L`"$maj.$min.$pat`""
[IO.File]::WriteAllText($file, $text)
Write-Host "LiteCalc version $maj.$min.$pat"
