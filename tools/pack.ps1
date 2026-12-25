param([string]$ImageFile="$PSScriptRoot/image.png")
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$b=[Drawing.Bitmap]::FromFile((Resolve-Path $ImageFile).Path)
if($b.Width -ne 720 -or $b.Height -ne 480){throw 'Need 720x480 RGB'}
$a=[byte[]]::new(720*480*3)
$i=0
for($y=0;$y -lt 480;$y++){for($x=0;$x -lt 720;$x++){
$c=$b.GetPixel($x,$y)
$a[$i++]=$c.R
$a[$i++]=$c.G
$a[$i++]=$c.B
}}
$b.Dispose()
[IO.File]::WriteAllBytes("$PSScriptRoot/input.rgb",$a)
py "$PSScriptRoot/encode.py"
exit $LASTEXITCODE
