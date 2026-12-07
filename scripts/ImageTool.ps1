<#
.SYNOPSIS
    Helper wrapper around the ImagePlayground PowerShell module
    (https://github.com/EvotecIT/ImagePlayground).

.DESCRIPTION
    One entry point for common image operations on png/jpg/etc:
    crop, rotate, flip, resize, adjust, blur, sharpen, convert, watermark,
    text, merge, thumbnail, auto-orient, skew, info, strip metadata, compare.

    - The module is installed automatically (CurrentUser) when it is missing.
    - Relative paths are resolved against the current PowerShell location.
    - Wildcards and multiple input files are supported (batch).
    - Output defaults to "<name>_<action><ext>" next to the source file.
      Use -OutputPath (single input) or -OutputDir (batch) to override.
      The output extension decides the output format.

.EXAMPLE
    .\ImageTool.ps1 Crop    a.png -X 10 -Y 20 -Width 300 -Height 200
.EXAMPLE
    .\ImageTool.ps1 Crop    a.png -Radius 100 -CenterX 150 -CenterY 150
.EXAMPLE
    .\ImageTool.ps1 Rotate  a.jpg -Degrees 90
.EXAMPLE
    .\ImageTool.ps1 Flip    *.png -FlipMode Horizontal -OutputDir .\out
.EXAMPLE
    .\ImageTool.ps1 Resize  a.png -Percentage 50
.EXAMPLE
    .\ImageTool.ps1 Resize  a.png -Width 800
.EXAMPLE
    .\ImageTool.ps1 Adjust  a.png -Brightness 1.2 -Contrast 1.1 -Saturation 0.8
.EXAMPLE
    .\ImageTool.ps1 Convert a.png -Format jpg -Quality 85
.EXAMPLE
    .\ImageTool.ps1 Watermark a.png -WatermarkPath logo.png -Placement BottomRight -Opacity 0.6
.EXAMPLE
    .\ImageTool.ps1 Text    a.png -Text 'Hello' -X 20 -Y 20 -FontSize 32 -Color Yellow
.EXAMPLE
    .\ImageTool.ps1 Merge   a.png -MergePath b.png -MergePlacement Right -OutputPath ab.png
.EXAMPLE
    .\ImageTool.ps1 Thumbnail .\photos -OutputDir .\thumbs -Width 200
.EXAMPLE
    .\ImageTool.ps1 Info    a.png
.EXAMPLE
    .\ImageTool.ps1 Compare a.png -ComparePath b.png -OutputPath diff.png
#>
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [ValidateSet('Help', 'Crop', 'Rotate', 'Flip', 'Resize', 'Adjust', 'Blur', 'Sharpen', 'Convert',
        'Watermark', 'Text', 'Merge', 'Thumbnail', 'AutoOrient', 'Skew', 'Info', 'StripMetadata', 'Compare')]
    [string]$Action = 'Help',

    # Input file(s) (wildcards allowed). For Thumbnail: the source directory.
    [Parameter(Position = 1)]
    [string[]]$Path,

    # Output file (single input only) / output directory (batch).
    [string]$OutputPath,
    [string]$OutputDir,

    # Crop (rectangle: X/Y/Width/Height, circle: CenterX/CenterY/Radius)
    [int]$X, [int]$Y,
    [int]$Width, [int]$Height,
    [float]$CenterX, [float]$CenterY, [float]$Radius,

    # Rotate: clockwise degrees (90/180/270 use lossless quarter turns, any other angle allowed)
    [float]$Degrees,

    # Flip
    [ValidateSet('Horizontal', 'Vertical', 'Both')]
    [string]$FlipMode = 'Horizontal',

    # Resize
    [int]$Percentage,
    [switch]$IgnoreAspectRatio,

    # Adjust (1.0 = unchanged)
    [float]$Brightness, [float]$Contrast, [float]$Lightness,
    [float]$Saturation, [float]$Sepia, [float]$Opacity,

    # Blur / Sharpen
    [float]$Amount,

    # Convert
    [string]$Format,
    [int]$Quality,
    [int]$CompressionLevel,

    # Watermark
    [string]$WatermarkPath,
    [ValidateSet('TopLeft', 'TopRight', 'BottomLeft', 'BottomRight', 'Middle')]
    [string]$Placement,
    [float]$Padding,
    [int]$WatermarkPercentage,

    # Text
    [string]$Text,
    [float]$FontSize,
    [string]$FontFamily,
    [string]$Color,

    # Merge
    [string]$MergePath,
    [ValidateSet('Bottom', 'Right', 'Top', 'Left')]
    [string]$MergePlacement,
    [switch]$ResizeToFit,

    # Skew
    [float]$SkewX, [float]$SkewY,

    # Compare
    [string]$ComparePath
)

$ErrorActionPreference = 'Stop'

function Show-Usage {
    @'
ImageTool.ps1 <Action> <Path...> [options]

Action         Required options                      Other options
-------------  ------------------------------------  ----------------------------------------
Crop           -Width -Height  | -Radius             -X -Y | -CenterX -CenterY
Rotate         -Degrees                              (90/180/270 = quarter turn, else any angle)
Flip           (none)                                -FlipMode Horizontal|Vertical|Both
Resize         -Width and/or -Height | -Percentage   -IgnoreAspectRatio
Adjust         at least one of the options           -Brightness -Contrast -Lightness -Saturation -Sepia -Opacity
Blur           -Amount
Sharpen        -Amount
Convert        -Format png|jpg|bmp|gif|webp|...      -Quality -CompressionLevel
Watermark      -WatermarkPath                        -Placement -Opacity -Padding -WatermarkPercentage -X -Y
Text           -Text                                 -X -Y -FontSize -FontFamily -Color
Merge          -MergePath                            -MergePlacement Bottom|Right|Top|Left -ResizeToFit
Thumbnail      Path = directory, -OutputDir          -Width -Height -IgnoreAspectRatio
AutoOrient     (none)                                fixes EXIF orientation
Skew           -SkewX and/or -SkewY                  degrees
Info           (none)                                prints size/format/metadata
StripMetadata  (none)                                removes EXIF/XMP/IPTC/ICC/C2PA
Compare        -ComparePath                          -OutputPath (diff image)

Common: -OutputPath <file> (single input)  -OutputDir <dir> (batch)
Default output name: <name>_<action><ext> next to the source.
Details: Get-Help .\ImageTool.ps1 -Examples
'@ | Write-Host
}

function Resolve-Full([string]$p) {
    $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($p)
}

function Initialize-Module {
    if (Get-Module -Name ImagePlayground) { return }
    if (-not (Get-Module -ListAvailable -Name ImagePlayground)) {
        Write-Host 'ImagePlayground module not found. Installing for CurrentUser...'
        [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
        if (-not (Get-PackageProvider -Name NuGet -ListAvailable -ErrorAction SilentlyContinue |
                Where-Object { $_.Version -ge [version]'2.8.5.201' })) {
            Install-PackageProvider -Name NuGet -MinimumVersion 2.8.5.201 -Force -Scope CurrentUser | Out-Null
        }
        Install-Module -Name ImagePlayground -Scope CurrentUser -Force -AllowClobber
    }
    Import-Module ImagePlayground
}

function Get-InputFiles {
    if (-not $Path) { throw 'Path is required.' }
    $files = foreach ($p in $Path) {
        $items = @(Get-Item -Path (Resolve-Full $p) -ErrorAction SilentlyContinue)
        if ($items.Count -eq 0) { $items = @(Get-Item -LiteralPath (Resolve-Full $p) -ErrorAction SilentlyContinue) }
        if ($items.Count -eq 0) { throw "File not found: $p" }
        $items | Where-Object { -not $_.PSIsContainer }
    }
    $files = @($files)
    if ($files.Count -eq 0) { throw 'No input files.' }
    if ($OutputPath -and $files.Count -gt 1) { throw '-OutputPath works with a single input only; use -OutputDir for batch.' }
    $files
}

# Output path for one input file. $Suffix is appended to the base name; $Ext overrides the extension.
function Get-OutFile([System.IO.FileInfo]$File, [string]$Suffix, [string]$Ext) {
    if ($OutputPath) {
        $out = Resolve-Full $OutputPath
    } else {
        $dir = if ($OutputDir) { Resolve-Full $OutputDir } else { $File.DirectoryName }
        $extension = if ($Ext) { $Ext } else { $File.Extension }
        $out = Join-Path $dir ($File.BaseName + '_' + $Suffix + $extension)
    }
    $parent = Split-Path -Parent $out
    if (-not (Test-Path -LiteralPath $parent)) { New-Item -ItemType Directory -Path $parent -Force | Out-Null }
    $out
}

# $PSBoundParameters is not visible inside functions, so capture the script-level table.
$script:BoundParams = $PSBoundParameters
function Test-Bound([string]$n) { $script:BoundParams.ContainsKey($n) }

# Copy only the parameters the user really supplied into a splat table.
function Add-Bound([hashtable]$Splat, [string[]]$Names) {
    foreach ($n in $Names) { if (Test-Bound $n) { $Splat[$n] = (Get-Variable -Name $n -Scope Script -ValueOnly) } }
}

# Load -> mutate -> save -> dispose, for operations exposed as Image methods (flip, orient, skew).
function Edit-Image([string]$In, [string]$Out, [scriptblock]$Mutate) {
    $img = Get-Image -FilePath $In
    try {
        & $Mutate $img
        Save-Image -Image $img -FilePath $Out
    } finally {
        $img.Dispose()
    }
}

function Invoke-PerFile([string]$Suffix, [scriptblock]$Op, [string]$Ext) {
    foreach ($f in Get-InputFiles) {
        $out = Get-OutFile $f $Suffix $Ext
        & $Op $f.FullName $out
        Write-Host ("{0}: {1} -> {2}" -f $Action, $f.Name, $out)
    }
}

if ($Action -eq 'Help') { Show-Usage; return }

Initialize-Module

switch ($Action) {

    'Crop' {
        $circle = Test-Bound 'Radius'
        if (-not $circle -and -not ((Test-Bound 'Width') -and (Test-Bound 'Height'))) {
            throw 'Crop needs -Width and -Height (rectangle) or -Radius (circle).'
        }
        Invoke-PerFile 'crop' {
            param($in, $out)
            $a = @{ FilePath = $in; OutputPath = $out }
            if ($circle) { Add-Bound $a @('CenterX', 'CenterY', 'Radius') }
            else { Add-Bound $a @('X', 'Y', 'Width', 'Height') }
            New-ImageCrop @a
        }
    }

    'Rotate' {
        if (-not (Test-Bound 'Degrees')) { throw 'Rotate needs -Degrees.' }
        $norm = (($Degrees % 360) + 360) % 360
        if ($norm -eq 0) { throw 'Rotation of 0/360 degrees changes nothing.' }
        Invoke-PerFile 'rot' {
            param($in, $out)
            switch ($norm) {
                90      { Set-ImageRotation -FilePath $in -OutputPath $out -RotateMode Rotate90 }
                180     { Set-ImageRotation -FilePath $in -OutputPath $out -RotateMode Rotate180 }
                270     { Set-ImageRotation -FilePath $in -OutputPath $out -RotateMode Rotate270 }
                default { Set-ImageRotation -FilePath $in -OutputPath $out -Degrees $norm }
            }
        }
    }

    'Flip' {
        Invoke-PerFile ('flip' + $FlipMode.Substring(0, 1).ToLower()) {
            param($in, $out)
            Edit-Image $in $out {
                param($img)
                # Strings are converted to the module's FlipMode enum (works across module versions).
                if ($FlipMode -in 'Horizontal', 'Both') { $img.Flip('Horizontal') }
                if ($FlipMode -in 'Vertical', 'Both') { $img.Flip('Vertical') }
            }
        }
    }

    'Resize' {
        if (-not ((Test-Bound 'Percentage') -or (Test-Bound 'Width') -or (Test-Bound 'Height'))) {
            throw 'Resize needs -Percentage, or -Width and/or -Height.'
        }
        Invoke-PerFile 'resize' {
            param($in, $out)
            $a = @{ FilePath = $in; OutputPath = $out }
            if (Test-Bound 'Percentage') { $a.Percentage = $Percentage }
            else {
                Add-Bound $a @('Width', 'Height')
                if ($IgnoreAspectRatio) { $a.DontRespectAspectRatio = $true }
            }
            Resize-Image @a
        }
    }

    'Adjust' {
        $names = @('Brightness', 'Contrast', 'Lightness', 'Saturation', 'Sepia', 'Opacity')
        if (-not ($names | Where-Object { Test-Bound $_ })) { throw "Adjust needs at least one of: $($names -join ', ')." }
        Invoke-PerFile 'adjust' {
            param($in, $out)
            $a = @{ FilePath = $in; OutputPath = $out }
            Add-Bound $a $names
            Set-ImageAdjust @a
        }
    }

    'Blur' {
        if (-not (Test-Bound 'Amount')) { throw 'Blur needs -Amount.' }
        Invoke-PerFile 'blur' { param($in, $out) Set-ImageBlur -FilePath $in -OutputPath $out -Amount $Amount }
    }

    'Sharpen' {
        if (-not (Test-Bound 'Amount')) { throw 'Sharpen needs -Amount.' }
        Invoke-PerFile 'sharp' { param($in, $out) Set-ImageSharpen -FilePath $in -OutputPath $out -Amount $Amount }
    }

    'Convert' {
        if (-not $Format -and -not $OutputPath) { throw 'Convert needs -Format (png, jpg, ...) or -OutputPath.' }
        $ext = if ($Format) { '.' + $Format.TrimStart('.') } else { $null }
        Invoke-PerFile 'conv' {
            param($in, $out)
            $a = @{ FilePath = $in; OutputPath = $out }
            Add-Bound $a @('Quality', 'CompressionLevel')
            ConvertTo-Image @a
        } $ext
    }

    'Watermark' {
        if (-not $WatermarkPath) { throw 'Watermark needs -WatermarkPath.' }
        $wm = Resolve-Full $WatermarkPath
        if (-not (Test-Path -LiteralPath $wm)) { throw "Watermark file not found: $WatermarkPath" }
        Invoke-PerFile 'wm' {
            param($in, $out)
            $a = @{ FilePath = $in; OutputPath = $out; WatermarkPath = $wm }
            if ((Test-Bound 'X') -or (Test-Bound 'Y')) { Add-Bound $a @('X', 'Y') }
            else { Add-Bound $a @('Placement', 'Padding') }
            Add-Bound $a @('Opacity', 'WatermarkPercentage')
            Add-ImageWatermark @a
        }
    }

    'Text' {
        if (-not $Text) { throw 'Text needs -Text.' }
        Invoke-PerFile 'text' {
            param($in, $out)
            $a = @{ FilePath = $in; OutputPath = $out; Text = $Text; X = [float]$X; Y = [float]$Y }
            Add-Bound $a @('FontSize', 'FontFamily', 'Color')
            Add-ImageText @a
        }
    }

    'Merge' {
        if (-not $MergePath) { throw 'Merge needs -MergePath.' }
        $other = Resolve-Full $MergePath
        if (-not (Test-Path -LiteralPath $other)) { throw "File not found: $MergePath" }
        Invoke-PerFile 'merge' {
            param($in, $out)
            $a = @{ FilePath = $in; FilePathToMerge = $other; FilePathOutput = $out }
            if ($ResizeToFit) { $a.ResizeToFit = $true }
            if (Test-Bound 'MergePlacement') { $a.Placement = $MergePlacement }
            Merge-Image @a
        }
    }

    'Thumbnail' {
        if (-not $Path -or $Path.Count -ne 1) { throw 'Thumbnail needs one source directory as Path.' }
        if (-not $OutputDir) { throw 'Thumbnail needs -OutputDir.' }
        $src = Resolve-Full $Path[0]
        if (-not (Test-Path -LiteralPath $src -PathType Container)) { throw "Not a directory: $($Path[0])" }
        $dst = Resolve-Full $OutputDir
        New-Item -ItemType Directory -Path $dst -Force | Out-Null
        $a = @{ DirectoryPath = $src; OutputDirectory = $dst }
        Add-Bound $a @('Width', 'Height')
        if ($IgnoreAspectRatio) { $a.DontRespectAspectRatio = $true }
        New-ImageThumbnail @a
        Write-Host "Thumbnail: $src -> $dst"
    }

    'AutoOrient' {
        Invoke-PerFile 'orient' { param($in, $out) Edit-Image $in $out { param($img) $img.AutoOrient() } }
    }

    'Skew' {
        if (-not ((Test-Bound 'SkewX') -or (Test-Bound 'SkewY'))) { throw 'Skew needs -SkewX and/or -SkewY.' }
        Invoke-PerFile 'skew' { param($in, $out) Edit-Image $in $out { param($img) $img.Skew($SkewX, $SkewY) } }
    }

    'Info' {
        foreach ($f in Get-InputFiles) {
            $img = Get-Image -FilePath $f.FullName
            try {
                [pscustomobject]@{
                    File   = $f.FullName
                    Width  = $img.Width
                    Height = $img.Height
                    Format = $f.Extension.TrimStart('.').ToLower()
                    Bytes  = $f.Length
                }
            } finally { $img.Dispose() }
            Get-ImageMetadata -FilePath $f.FullName
        }
    }

    'StripMetadata' {
        Invoke-PerFile 'nometa' { param($in, $out) Remove-ImageMetadata -FilePath $in -OutputPath $out -All }
    }

    'Compare' {
        if (-not $ComparePath) { throw 'Compare needs -ComparePath.' }
        $other = Resolve-Full $ComparePath
        if (-not (Test-Path -LiteralPath $other)) { throw "File not found: $ComparePath" }
        foreach ($f in Get-InputFiles) {
            if ($OutputPath) {
                Compare-Image -FilePath $f.FullName -FilePathToCompare $other -OutputPath (Resolve-Full $OutputPath)
                Write-Host "Diff image: $(Resolve-Full $OutputPath)"
            } else {
                Compare-Image -FilePath $f.FullName -FilePathToCompare $other
            }
        }
    }
}
