# Rebuild the tray icons on Windows with the built-in .NET drawing library.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function New-KeycapFrame([int]$Size, [bool]$Paused) {
    # Work in 16-unit coordinates. Render at 4x for smooth small curves.
    $large = [Drawing.Bitmap]::new(4 * $Size, 4 * $Size)
    $bitmap = [Drawing.Bitmap]::new($Size, $Size)
    $g = [Drawing.Graphics]::FromImage($large)
    $out = [Drawing.Graphics]::FromImage($bitmap)
    $body = [Drawing.Drawing2D.GraphicsPath]::new()
    $glyph = [Drawing.Drawing2D.GraphicsPath]::new()
    $pen = [Drawing.Pen]::new([Drawing.Color]::White, 1.375)
    $fill = if ($Paused) {
        [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#656F81'))
    } else {
        [Drawing.Drawing2D.LinearGradientBrush]::new(
            [Drawing.Rectangle]::new(0, 0, 16, 16),
            [Drawing.ColorTranslator]::FromHtml('#367AFF'),
            [Drawing.ColorTranslator]::FromHtml('#4631D9'), 90.0)
    }
    $png = [IO.MemoryStream]::new()
    try {
        $g.SmoothingMode = 'AntiAlias'
        $g.PixelOffsetMode = 'Half'
        $g.ScaleTransform($Size / 4, $Size / 4)
        $body.AddArc(0, 0, 8, 8, 180, 90)
        $body.AddArc(8, 0, 8, 8, 270, 90)
        $body.AddArc(8, 8, 8, 8, 0, 90)
        $body.AddArc(0, 8, 8, 8, 90, 90)
        $body.CloseFigure()
        $g.FillPath($fill, $body)
        if ($Paused) {
            $g.FillRectangle([Drawing.Brushes]::White, 4.5, 4, 2.5, 8)
            $g.FillRectangle([Drawing.Brushes]::White, 9, 4, 2.5, 8)
        } else {
            # Join four three-quarter circles with their common tangents.
            $glyph.AddArc(3, 3, 3, 3, 0, -270)
            $glyph.AddArc(10, 3, 3, 3, 90, -270)
            $glyph.AddArc(10, 10, 3, 3, 180, -270)
            $glyph.AddArc(3, 10, 3, 3, 270, -270)
            $glyph.CloseFigure()
            $g.DrawPath($pen, $glyph)
        }
        $out.InterpolationMode = 'HighQualityBicubic'
        $out.PixelOffsetMode = 'Half'
        $out.DrawImage($large, 0, 0, $Size, $Size)
        $bitmap.Save($png, [Drawing.Imaging.ImageFormat]::Png)
        return ,$png.ToArray()
    } finally {
        $png, $fill, $pen, $glyph, $body, $out, $g, $bitmap, $large |
            ForEach-Object { $_.Dispose() }
    }
}

function Write-KeycapIcon([string]$Name, [bool]$Paused, [int[]]$Sizes) {
    $frames = foreach ($size in $Sizes) { New-KeycapFrame $size $Paused }
    $file = [IO.BinaryWriter]::new([IO.File]::Create((Join-Path $PSScriptRoot $Name)))
    try {
        # ICONDIR followed by one 16-byte ICONDIRENTRY per PNG.
        $file.Write([uint16]0)
        $file.Write([uint16]1)
        $file.Write([uint16]$Sizes.Count)
        $offset = 6 + 16 * $Sizes.Count
        for ($i = 0; $i -lt $Sizes.Count; $i++) {
            $file.Write([byte[]]@($Sizes[$i], $Sizes[$i], 0, 0))
            $file.Write([uint16]1)
            $file.Write([uint16]32)
            $file.Write($frames[$i].Length)
            $file.Write($offset)
            $offset += $frames[$i].Length
        }
        foreach ($frame in $frames) { $file.Write($frame) }
    } finally { $file.Dispose() }
}

Write-KeycapIcon 'cmd.ico' $false @(16, 20, 24, 32, 48, 64)
Write-KeycapIcon 'paused.ico' $true @(16, 20, 24, 32)
