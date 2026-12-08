# LiteCalc installer. Run in PowerShell:
#
#   irm https://github.com/alternat0r/LiteCalc/releases/latest/download/install.ps1 | iex
#
# Downloads the latest release from GitHub, checks its SHA-256 against the release's
# SHA256SUMS.txt, and installs it for the current user (no admin needed). Running it again
# updates an existing installation in place, keeping settings and history.
# (Keep this file plain ASCII: it is executed through Invoke-Expression.)

& {
    $ErrorActionPreference = 'Stop'
    $ProgressPreference = 'SilentlyContinue'   # the progress bar makes downloads very slow in Windows PowerShell 5.1
    $base = 'https://github.com/alternat0r/LiteCalc/releases/latest/download'
    if ($env:LITECALC_BASE_URL) { $base = $env:LITECALC_BASE_URL.TrimEnd('/') }   # mirrors and testing

    function Say($text, $color = 'Gray') { Write-Host $text -ForegroundColor $color }

    try {
        $os = [Environment]::OSVersion.Version
        if ($os.Major -lt 10 -or $os.Build -lt 14393) { throw 'LiteCalc needs Windows 10 version 1607 or later, or Windows 11.' }
        if (-not [Environment]::Is64BitOperatingSystem) { throw 'This installer is for 64-bit Windows.' }
        # Windows PowerShell 5.1 may not offer TLS 1.2 by default; GitHub requires it.
        try { [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12 } catch { }

        Say 'Finding the latest LiteCalc release...'
        $sums = (Invoke-WebRequest "$base/SHA256SUMS.txt" -UseBasicParsing).Content
        if ($sums -is [byte[]]) { $sums = [Text.Encoding]::UTF8.GetString($sums) }
        $hash = $null; $name = $null
        foreach ($line in ($sums -split "`r?`n")) {
            if ($line -match '^([0-9a-fA-F]{64})\s+\*?(LiteCalc-[0-9.]+-x64\.exe)\s*$') { $hash = $Matches[1].ToLowerInvariant(); $name = $Matches[2]; break }
        }
        if (-not $name) { throw 'The release does not list a LiteCalc download in SHA256SUMS.txt.' }

        $tmp = Join-Path ([IO.Path]::GetTempPath()) ('LiteCalc-setup-' + [Guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $tmp | Out-Null
        try {
            # Not named calc.exe, so an existing "LiteCalc as default calculator" redirect cannot intercept it.
            $exe = Join-Path $tmp 'LiteCalc.exe'
            Say "Downloading $name..."
            Invoke-WebRequest "$base/$name" -OutFile $exe -UseBasicParsing
            $got = (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($got -ne $hash) { throw "Checksum mismatch: the download does not match SHA256SUMS.txt, so it was not installed.`n  expected $hash`n  got      $got" }
            Say 'Checksum OK. Installing...'

            $p = [Diagnostics.Process]::Start($exe, '--install --quiet')
            $p.WaitForExit()
            $code = $p.ExitCode
            if ($code -eq 2) { throw 'A newer LiteCalc is already installed, so nothing was changed.' }
            if ($code -ne 0) { throw "The installer reported an error (exit code $code)." }
        } finally {
            Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
        }

        $inst = Join-Path $env:LOCALAPPDATA 'Programs\LiteCalc\LiteCalc.exe'
        $ver = (Get-Item $inst).VersionInfo.FileVersion
        Say ''
        Say "LiteCalc $ver is installed." 'Green'
        Say '  Open it from Start ("LiteCalc Calculator"), with Win+R "litecalc", or the Calculator key.'
        Say "  To make it the default calculator for calc.exe:  & `"$inst`" --set-default"
        Say "  To uninstall:                                     & `"$inst`" --uninstall"
    } catch {
        Say ''
        Say "LiteCalc was not installed: $($_.Exception.Message)" 'Red'
    }
}
