# Generates src\calc.ico (16..256 px, PNG-compressed entries). Run once; the .ico is checked in.
param([string]$Out = "$PSScriptRoot\..\src\calc.ico")
Add-Type -AssemblyName System.Drawing
$sizes = 16, 24, 32, 48, 256
$pngs = @()
foreach ($s in $sizes) {
    $bmp = New-Object System.Drawing.Bitmap $s, $s
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.Clear([System.Drawing.Color]::Transparent)
    $r = [single]($s * 0.22)
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $w = [single]($s - 1)
    $path.AddArc(0, 0, $r, $r, 180, 90); $path.AddArc($w - $r, 0, $r, $r, 270, 90)
    $path.AddArc($w - $r, $w - $r, $r, $r, 0, 90); $path.AddArc(0, $w - $r, $r, $r, 90, 90); $path.CloseFigure()
    $g.FillPath((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 40, 40, 44))), $path)
    # display strip
    $m = [single]($s * 0.16)
    $g.FillRectangle((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 96, 205, 255))), $m, $m, $s - 2 * $m, [single]($s * 0.2))
    # 3x2 keys
    $kw = ($s - 2 * $m) / 3.0; $ky0 = $m + $s * 0.28; $kh = ($s - $m - $ky0) / 2.0; $gap = [Math]::Max(1.0, $s * 0.04)
    for ($row = 0; $row -lt 2; $row++) { for ($col = 0; $col -lt 3; $col++) {
        $c = if ($row -eq 1 -and $col -eq 2) { [System.Drawing.Color]::FromArgb(255, 96, 205, 255) } else { [System.Drawing.Color]::FromArgb(255, 110, 110, 118) }
        $g.FillRectangle((New-Object System.Drawing.SolidBrush $c), [single]($m + $col * $kw), [single]($ky0 + $row * $kh), [single]($kw - $gap), [single]($kh - $gap))
    } }
    $g.Dispose()
    if ($s -ge 256) {
        # large size: PNG (only decoded when Explorer asks for it)
        $ms = New-Object System.IO.MemoryStream
        $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
        $pngs += , $ms.ToArray()
    } else {
        # small sizes: uncompressed 32-bit DIB, so Windows never needs an image codec to show the app icon
        $ms = New-Object System.IO.MemoryStream; $w = New-Object System.IO.BinaryWriter $ms
        $w.Write([UInt32]40); $w.Write([Int32]$s); $w.Write([Int32]($s * 2)); $w.Write([UInt16]1); $w.Write([UInt16]32)
        $w.Write([UInt32]0); $w.Write([UInt32]0); $w.Write([Int32]0); $w.Write([Int32]0); $w.Write([UInt32]0); $w.Write([UInt32]0)
        for ($y = $s - 1; $y -ge 0; $y--) { for ($x = 0; $x -lt $s; $x++) { $c = $bmp.GetPixel($x, $y); $w.Write([byte]$c.B); $w.Write([byte]$c.G); $w.Write([byte]$c.R); $w.Write([byte]$c.A) } }
        $stride = [int]([math]::Ceiling($s / 32.0) * 4)          # AND mask (unused with alpha, all zero)
        $w.Write((New-Object byte[] ($stride * $s)))
        $w.Flush(); $pngs += , $ms.ToArray()
    }
    $bmp.Dispose()
}
$fs = [System.IO.File]::Create($Out)
$bw = New-Object System.IO.BinaryWriter $fs
$bw.Write([UInt16]0); $bw.Write([UInt16]1); $bw.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $s = $sizes[$i]; $d = if ($s -ge 256) { 0 } else { $s }
    $bw.Write([byte]$d); $bw.Write([byte]$d); $bw.Write([byte]0); $bw.Write([byte]0)
    $bw.Write([UInt16]1); $bw.Write([UInt16]32)
    $bw.Write([UInt32]$pngs[$i].Length); $bw.Write([UInt32]$offset)
    $offset += $pngs[$i].Length
}
foreach ($p in $pngs) { $bw.Write($p) }
$bw.Close()
Write-Host "Wrote $Out"
