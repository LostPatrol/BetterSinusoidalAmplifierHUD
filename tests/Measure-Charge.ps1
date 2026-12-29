# Compare the coloured waves, excluding the centre crosshair and weapon-specific reticles.
#Requires -Version 7.4
param([Parameter(Mandatory)][string]$Run,[switch]$MeasureOnly)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$frames=@(Get-ChildItem -LiteralPath (Join-Path $Run 'Host') -Filter '*.request-slot*.png'|Sort-Object Name)
if($frames.Count -ne 4){throw 'Expected four peak-charge frames'}
$results=foreach($i in 0..3){
    $file=$frames[$i]
    if(!$file.BaseName.EndsWith("slot$i")){throw "Missing frame $i"}
    $image=[Drawing.Bitmap]::new($file.FullName)
    try{
        if($image.Width -ne 1280 -or $image.Height -ne 720){throw 'Use Full, 1280 x 720'}
        foreach($side in 'Left','Right'){
            $x0=if($side -eq 'Left'){552}else{659}
            $xs=@(); $ys=@(); $centres=@()
            foreach($x in $x0..($x0+68)){
                foreach($y in 324..395){
                    $c=$image.GetPixel($x,$y)
                    if($c.G -lt 130 -or $c.G-$c.R -lt 12 -or $c.G-$c.B -lt 32){continue}
                    $xs+=$x
                    $ys+=$y
                    if($y -eq 360){$centres+=$x}
                }
            }
            $bands=0
            $previous=-1
            foreach($x in $centres){
                if($x -gt $previous+1){$bands++}
                $previous=$x
            }
            if($bands -ne 4){throw "$($file.Name) $side expected four green waves, saw $bands"}
            $xrange=$xs|Measure-Object -Minimum -Maximum
            $yrange=$ys|Measure-Object -Minimum -Maximum
            [pscustomobject]@{
                frame=$i;side=$side;left=$xrange.Minimum;right=$xrange.Maximum
                top=$yrange.Minimum;bottom=$yrange.Maximum
                width=$xrange.Maximum-$xrange.Minimum+1;height=$yrange.Maximum-$yrange.Minimum+1
                centreLine=$centres -join ','
            }
        }
    }finally{$image.Dispose()}
}
$results
if(!$MeasureOnly){
    foreach($row in $results){
        $ref=if($row.side -eq 'Left'){$results[0]}else{$results[1]}
        foreach($key in 'left','right','top','bottom','width','height'){
            # The outer fade may shift a thresholded, antialiased edge by one pixel.
            if([math]::Abs($row.$key-$ref.$key) -gt 1){throw "Frame $($row.frame) $($row.side) changed $key"}
        }
        if($row.centreLine -ne $ref.centreLine){throw "Wave positions changed in frame $($row.frame) $($row.side)"}
    }
}
