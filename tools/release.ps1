# Builds, tests, packages and publishes a LiteCalc release on GitHub.
# Usage (normally through release.bat):  release.ps1 [draft] [prerelease] [nobump] [dryrun]
$ErrorActionPreference = 'Stop'
$Repo = 'alternat0r/LiteCalc'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$opts = @($args | ForEach-Object { "$_".ToLowerInvariant() })
$draft = $opts -contains 'draft'; $pre = $opts -contains 'prerelease'
$dry = $opts -contains 'dryrun';  $nobump = ($opts -contains 'nobump') -or $dry
foreach ($o in $opts) { if ($o -notin 'draft','prerelease','nobump','dryrun') { throw "Unknown option '$o'. Use: draft, prerelease, nobump, dryrun" } }

function Step($m) { Write-Host "`n==> $m" -ForegroundColor Cyan }
function Fail($m) { Write-Host "`nRELEASE STOPPED: $m" -ForegroundColor Red; exit 1 }
function GitOk { & git @args; if ($LASTEXITCODE) { Fail "git $($args -join ' ') failed" } }
# plain `git push` may have no credentials configured; borrow the gh login just for this call
function GitPush { & git -c credential.helper= -c 'credential.helper=!gh auth git-credential' push @args; if ($LASTEXITCODE) { Fail "git push $($args -join ' ') failed" } }
function Version { if ((Get-Content src\version.h -Raw) -match '#define VER_STRING\s+"([^"]+)"') { $Matches[1] } else { Fail 'VER_STRING not found in src\version.h' } }

# ---------- 1. preflight ----------
Step 'Checking prerequisites'
if (-not (Get-Command git -ErrorAction SilentlyContinue)) { Fail 'git is not installed' }
if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { Fail 'GitHub CLI (gh) is not installed: https://cli.github.com/' }
& gh auth status *> $null; if ($LASTEXITCODE) { Fail 'gh is not logged in. Run: gh auth login' }
$branch = (& git rev-parse --abbrev-ref HEAD).Trim()
if (-not $dry) {
    if (& git status --porcelain) { Fail 'the working tree has uncommitted changes. Commit or stash them first.' }
    & git -c credential.helper= -c 'credential.helper=!gh auth git-credential' fetch --quiet --tags origin
    if ($LASTEXITCODE) { Fail 'could not fetch from origin' }
    $ErrorActionPreference = 'Continue'
    $behind = [int](& git rev-list --count "HEAD..origin/$branch" 2>$null)
    $ErrorActionPreference = 'Stop'
    if ($behind -gt 0) { Fail "branch '$branch' is $behind commit(s) behind origin. Pull first." }
}
Write-Host "branch $branch, repo $Repo$(if ($dry) { ' (dry run)' })"

# ---------- 2. build ----------
Step $(if ($nobump) { 'Building (version unchanged)' } else { 'Building (minor version bump)' })
if ($nobump) { & "$root\build.bat" nobump } else { & "$root\build.bat" }
if ($LASTEXITCODE) { if (-not $nobump) { & git checkout -- src/version.h }; Fail 'build failed' }
$ver = Version; $tag = "v$ver"
if (-not $dry) {
    if (& git tag --list $tag) { & git checkout -- src/version.h; Fail "tag $tag already exists locally" }
    if (& git ls-remote --tags origin "refs/tags/$tag") { & git checkout -- src/version.h; Fail "tag $tag already exists on GitHub" }
}

# ---------- 3. tests ----------
Step 'Running engine tests'
& "$root\build.bat" test
if ($LASTEXITCODE) { if (-not $nobump) { & git checkout -- src/version.h }; Fail 'tests failed' }

# ---------- 4. package ----------
Step "Packaging LiteCalc $ver"
$dist = Join-Path $root "dist\$tag"
if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory -Force $dist | Out-Null
$exe = Join-Path $dist "LiteCalc-$ver-x64.exe"
Copy-Item build\calc.exe $exe
$stage = Join-Path $dist 'stage'; New-Item -ItemType Directory $stage | Out-Null
Copy-Item build\calc.exe (Join-Path $stage 'calc.exe'); Copy-Item README.md $stage
$zip = Join-Path $dist "LiteCalc-$ver-x64.zip"
Compress-Archive -Path "$stage\*" -DestinationPath $zip
Remove-Item -Recurse -Force $stage
$installer = Join-Path $dist 'install.ps1'
Copy-Item install.ps1 $installer
if ([IO.File]::ReadAllBytes($installer) | Where-Object { $_ -gt 127 }) { Fail 'install.ps1 must be plain ASCII (it runs through Invoke-Expression)' }
$sums = Join-Path $dist 'SHA256SUMS.txt'
$sumText = (Get-ChildItem $exe, $zip, $installer | ForEach-Object { "$((Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant())  $($_.Name)" }) -join "`n"
[IO.File]::WriteAllText($sums, "$sumText`n")
Get-ChildItem $dist | ForEach-Object { '{0,-32} {1,10:N0} bytes' -f $_.Name, $_.Length }

# ---------- 5. release notes ----------
$ErrorActionPreference = 'Continue'
$prev = (& git describe --tags --abbrev=0 --match 'v*' 2>$null)
$ErrorActionPreference = 'Stop'
$range = if ($prev) { "$prev..HEAD" } else { 'HEAD' }
$changes = @(& git log $range --no-merges --format='- %s' | Where-Object { $_ -notmatch '^- Release v' })
if (-not $changes) { $changes = @('- Maintenance build') }
$kb = [math]::Round((Get-Item $exe).Length / 1KB)
$notes = @"
## LiteCalc $ver

A tiny native Windows calculator (~$kb KB) that opens instantly. Standard, Scientific, Programmer, Converter and Date modes.

### Changes$(if ($prev) { " since $prev" })
$($changes -join "`n")

### Download
| File | Use |
|---|---|
| ``LiteCalc-$ver-x64.exe`` | The program itself. Portable: run it from anywhere |
| ``LiteCalc-$ver-x64.zip`` | The same exe as ``calc.exe``, with the README |
| ``install.ps1`` | The one-line installer script |

### Install
In PowerShell (no admin needed):
``````powershell
irm https://github.com/$Repo/releases/latest/download/install.ps1 | iex
``````
This downloads the exe, checks its SHA-256 and installs it for your user (Start menu, Win+R ``litecalc``, Calculator key).
Run it again later to update; settings and history are kept. Or download the exe and run ``LiteCalc-$ver-x64.exe --install``.

**Requires** Windows 10 version 1607 or later (any edition), or Windows 11. 64-bit.

### SHA-256
``````
$sumText
``````
"@
$notesFile = Join-Path $dist 'RELEASE_NOTES.md'
[IO.File]::WriteAllText($notesFile, $notes, (New-Object Text.UTF8Encoding $false))

if ($dry) {
    Step 'Dry run finished'
    Write-Host "Nothing was committed, tagged or pushed. Package and notes: $dist"
    exit 0
}

# ---------- 6. commit, tag, push, publish ----------
Step "Publishing $tag"
& git diff --quiet -- src/version.h
if ($LASTEXITCODE) { GitOk add src/version.h; GitOk commit -q -m "Release $tag" }
GitOk tag -a $tag -m "LiteCalc $ver"
GitPush origin $branch
GitPush origin $tag
$ghArgs = @('release', 'create', $tag, $exe, $zip, $installer, $sums, '--repo', $Repo, '--title', "LiteCalc $ver", '--notes-file', $notesFile, '--verify-tag')
if ($draft) { $ghArgs += '--draft' }
if ($pre) { $ghArgs += '--prerelease' }
& gh @ghArgs
if ($LASTEXITCODE) { Fail "the tag $tag was pushed but creating the GitHub release failed. Fix the problem, then run: gh release create $tag `"$exe`" `"$zip`" `"$installer`" `"$sums`" --notes-file `"$notesFile`"" }
Write-Host "`nReleased LiteCalc $ver$(if ($draft) { ' (draft)' })$(if ($pre) { ' (pre-release)' })" -ForegroundColor Green
Write-Host "https://github.com/$Repo/releases/tag/$tag"
