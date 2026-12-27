Add-Type -AssemblyName System.Drawing

$size = 256
$bitmap = [System.Drawing.Bitmap]::new($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$graphics.Clear([System.Drawing.Color]::Transparent)

$orbRect = [System.Drawing.RectangleF]::new(8, 8, 240, 240)
$orbPath = [System.Drawing.Drawing2D.GraphicsPath]::new()
$orbPath.AddEllipse($orbRect)
$baseBrush = [System.Drawing.Drawing2D.PathGradientBrush]::new($orbPath)
$baseBrush.CenterPoint = [System.Drawing.PointF]::new(90, 68)
$baseBrush.CenterColor = [System.Drawing.Color]::FromArgb(255, 43, 62, 255)
$baseBrush.SurroundColors = @([System.Drawing.Color]::FromArgb(255, 7, 9, 56))
$graphics.FillPath($baseBrush, $orbPath)
$graphics.SetClip($orbPath)

$panels = @(
  @{ P=@(91,7,143,5,170,54,106,58,70,32); C='blue' },
  @{ P=@(155,9,199,21,222,64,177,54,158,34); C='blue' },
  @{ P=@(42,37,84,54,115,97,60,94,29,63); C='blue' },
  @{ P=@(113,63,173,56,207,94,143,107,105,93); C='blue' },
  @{ P=@(180,70,228,79,251,122,202,117,167,97); C='blue' },
  @{ P=@(21,83,69,96,101,137,45,141,10,116); C='blue' },
  @{ P=@(79,112,118,103,128,157,96,193,64,156); C='blue' },
  @{ P=@(124,113,179,97,225,124,216,167,154,174,123,148); C='blue' },
  @{ P=@(20,146,69,139,108,179,80,227,33,206); C='blue' },
  @{ P=@(108,166,156,155,194,193,167,246,112,227,98,196); C='blue' },
  @{ P=@(185,171,233,164,258,207,232,246,194,224); C='blue' },
  @{ P=@(64,215,100,181,119,233,105,273,59,256); C='blue' },
  @{ P=@(124,226,171,243,191,277,126,280,103,247); C='blue' }
)
foreach ($panel in $panels) {
  $points = [System.Drawing.PointF[]]::new($panel.P.Count / 2)
  for ($i = 0; $i -lt $points.Length; $i++) {
    $points[$i] = [System.Drawing.PointF]::new([float]$panel.P[$i * 2], [float]$panel.P[$i * 2 + 1])
  }
  $path = [System.Drawing.Drawing2D.GraphicsPath]::new()
  $path.AddPolygon($points)
  $rect = $path.GetBounds()
  if ($panel.C -eq 'steel') {
    $brush = [System.Drawing.Drawing2D.LinearGradientBrush]::new($rect, [System.Drawing.Color]::FromArgb(255,196,255,240), [System.Drawing.Color]::FromArgb(255,8,124,114), 45)
  } else {
    $brush = [System.Drawing.Drawing2D.LinearGradientBrush]::new($rect, [System.Drawing.Color]::FromArgb(255,113,131,255), [System.Drawing.Color]::FromArgb(255,17,20,131), 45)
  }
  $graphics.FillPath($brush, $path)
  $graphics.DrawPath([System.Drawing.Pens]::MidnightBlue, $path)
  $brush.Dispose(); $path.Dispose()
}
$cross = [System.Drawing.Drawing2D.GraphicsPath]::new()
$cross.AddPolygon([System.Drawing.PointF[]]@(
  [System.Drawing.PointF]::new(95, 40), [System.Drawing.PointF]::new(116, 48),
  [System.Drawing.PointF]::new(139, 103), [System.Drawing.PointF]::new(181, 139),
  [System.Drawing.PointF]::new(173, 158), [System.Drawing.PointF]::new(128, 128),
  [System.Drawing.PointF]::new(106, 81)
))
$crossBrush = [System.Drawing.Drawing2D.LinearGradientBrush]::new([System.Drawing.RectangleF]::new(95,40,86,118), [System.Drawing.Color]::FromArgb(255,196,255,240), [System.Drawing.Color]::FromArgb(255,8,124,114), 45)
$graphics.FillPath($crossBrush, $cross)
$graphics.DrawPath([System.Drawing.Pens]::MidnightBlue, $cross)
$shine = [System.Drawing.Drawing2D.GraphicsPath]::new()
$shine.AddEllipse(48, 23, 82, 25)
$shineBrush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(72, 213, 255, 242))
$graphics.FillPath($shineBrush, $shine)
$graphics.ResetClip()
$graphics.DrawEllipse([System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 52, 75, 255), 4), 8, 8, 240, 240)
$bitmap.Save((Join-Path $PSScriptRoot 'easyhammer.png'), [System.Drawing.Imaging.ImageFormat]::Png)

$iconData = [System.Collections.Generic.List[byte]]::new()
$iconData.AddRange([byte[]](0,0,1,0,1,0))
$iconData.AddRange([byte[]](0,0,0,0,1,0,32,0))
$imageSize = 40 + ($size * $size * 4) + ($size * ($size / 8))
$offset = 22
$iconData.AddRange([BitConverter]::GetBytes([uint32]$imageSize))
$iconData.AddRange([BitConverter]::GetBytes([uint32]$offset))
$header = [System.Collections.Generic.List[byte]]::new()
$header.AddRange([BitConverter]::GetBytes([uint32]40))
$header.AddRange([BitConverter]::GetBytes([int32]$size))
$header.AddRange([BitConverter]::GetBytes([int32]($size * 2)))
$header.AddRange([BitConverter]::GetBytes([uint16]1))
$header.AddRange([BitConverter]::GetBytes([uint16]32))
$header.AddRange([BitConverter]::GetBytes([uint32]0))
$header.AddRange([BitConverter]::GetBytes([uint32]($size * $size * 4)))
$header.AddRange([byte[]](0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0))
$iconData.AddRange($header)
for ($y = $size - 1; $y -ge 0; $y--) {
  for ($x = 0; $x -lt $size; $x++) {
    $c = $bitmap.GetPixel($x, $y)
    $iconData.AddRange([byte[]]@($c.B, $c.G, $c.R, $c.A))
  }
}
$iconData.AddRange([byte[]]::new($size * ($size / 8)))
[System.IO.File]::WriteAllBytes((Join-Path $PSScriptRoot 'easyhammer.ico'), $iconData.ToArray())
$graphics.Dispose(); $bitmap.Dispose(); $orbPath.Dispose(); $baseBrush.Dispose(); $shine.Dispose(); $shineBrush.Dispose(); $cross.Dispose(); $crossBrush.Dispose()
