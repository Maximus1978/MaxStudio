# Generate the multi-resolution Windows resource from the MaxStudio waveform monogram.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$sizes=16,20,24,32,40,48,64,96,128,256
$stream=[IO.MemoryStream]::new()
$writer=[IO.BinaryWriter]::new($stream)
$writer.Write([uint16]0);$writer.Write([uint16]1);$writer.Write([uint16]$sizes.Count)
$offset=6+16*$sizes.Count
$icons=foreach($n in $sizes){
    $bmp=[Drawing.Bitmap]::new($n,$n)
    $g=[Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode='AntiAlias'
    $g.ScaleTransform(($n/256.0),($n/256.0))
    $shape=[Drawing.Drawing2D.GraphicsPath]::new()
    $shape.AddArc(4,4,108,108,180,90);$shape.AddArc(144,4,108,108,270,90)
    $shape.AddArc(144,144,108,108,0,90);$shape.AddArc(4,144,108,108,90,90);$shape.CloseFigure()
    $bg=[Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Rectangle]::new(0,0,256,256),[Drawing.Color]::FromArgb(43,55,72),[Drawing.Color]::FromArgb(13,19,29),65)
    $g.FillPath($bg,$shape)
    $wave=[Drawing.Pen]::new([Drawing.Color]::FromArgb(88,227,203),24)
    $wave.StartCap='Round';$wave.EndCap='Round';$wave.LineJoin='Round'
    $g.DrawLines($wave,[Drawing.Point[]]@([Drawing.Point]::new(30,142),[Drawing.Point]::new(54,142),[Drawing.Point]::new(80,63),[Drawing.Point]::new(126,189),[Drawing.Point]::new(172,63),[Drawing.Point]::new(197,142),[Drawing.Point]::new(225,142)))
    $g.FillEllipse([Drawing.Brushes]::White,111,62,30,30)
    $png=[IO.MemoryStream]::new();$bmp.Save($png,[Drawing.Imaging.ImageFormat]::Png)
    $writer.Write([byte]($n%256));$writer.Write([byte]($n%256));$writer.Write([uint16]0)
    $writer.Write([uint16]1);$writer.Write([uint16]32);$writer.Write([uint32]$png.Length);$writer.Write([uint32]$offset)
    $offset+=$png.Length
    ,$png.ToArray()
    foreach($object in $png,$wave,$bg,$shape,$g,$bmp){$object.Dispose()}
}
foreach($icon in $icons){$writer.Write([byte[]]$icon)}
[IO.File]::WriteAllBytes((Join-Path $PSScriptRoot '../src/MaxStudio.ico'),$stream.ToArray())
$writer.Dispose();$stream.Dispose()
