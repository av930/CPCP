# PastePlus handler: reads the text in the clip image and copies it to the clipboard.
# Usage: extract_text.ps1 <clip> <type> <number> (the three parameters are added by ClipMaster)
#   clip   folder holding the clip as files: image.png when the clip has an image
#   type   Text | Image | Audio | HTML | File | Device | All (the type chosen for the PH row)
#   number 0 for the newest clip of that type, 1 for the next older one, ...
param([string]$ClipDir, [string]$Type, [int]$Number)
$ErrorActionPreference = 'Stop'
$image = Join-Path $ClipDir 'image.png'
if (-not (Test-Path -LiteralPath $image)) {
    Write-Output "Clip $Number ($Type) has no image."
    exit 1
}
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$null = [Windows.Storage.StorageFile, Windows.Storage, ContentType = WindowsRuntime]
$null = [Windows.Storage.Streams.IRandomAccessStream, Windows.Storage.Streams, ContentType = WindowsRuntime]
$null = [Windows.Graphics.Imaging.BitmapDecoder, Windows.Graphics.Imaging, ContentType = WindowsRuntime]
$null = [Windows.Graphics.Imaging.SoftwareBitmap, Windows.Graphics.Imaging, ContentType = WindowsRuntime]
$null = [Windows.Media.Ocr.OcrEngine, Windows.Media.Ocr, ContentType = WindowsRuntime]
$null = [Windows.Globalization.Language, Windows.Globalization, ContentType = WindowsRuntime]

$asTask = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
    $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
} | Select-Object -First 1
function Await($operation, [Type]$type) {
    $task = $asTask.MakeGenericMethod($type).Invoke($null, @($operation))
    $task.Wait(-1) | Out-Null
    $task.Result
}

$file = Await ([Windows.Storage.StorageFile]::GetFileFromPathAsync($image)) ([Windows.Storage.StorageFile])
$stream = Await ($file.OpenAsync([Windows.Storage.FileAccessMode]::Read)) ([Windows.Storage.Streams.IRandomAccessStream])
$decoder = Await ([Windows.Graphics.Imaging.BitmapDecoder]::CreateAsync($stream)) ([Windows.Graphics.Imaging.BitmapDecoder])
$bitmap = Await ($decoder.GetSoftwareBitmapAsync()) ([Windows.Graphics.Imaging.SoftwareBitmap])

$engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromUserProfileLanguages()
if (-not $engine) {
    $engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromLanguage([Windows.Globalization.Language]::new((Get-Culture).Name))
}
if (-not $engine) {
    Write-Output 'No OCR language is installed for the current Windows profile.'
    exit 1
}
$recognized = (Await ($engine.RecognizeAsync($bitmap)) ([Windows.Media.Ocr.OcrResult])).Text

# Post-processing: drop every character the system ANSI code page (the character code set of this Windows)
# cannot represent, and the control characters other than tab and line breaks.
$encoding = [Text.Encoding]::GetEncoding([Text.Encoding]::Default.CodePage,
    (New-Object Text.EncoderReplacementFallback ([string][char]1)), [Text.DecoderFallback]::ReplacementFallback)
$text = [regex]::Replace($encoding.GetString($encoding.GetBytes($recognized)), '[\x00-\x08\x0B\x0C\x0E-\x1F\x7F]', '')
$removed = $recognized.Length - $text.Length

if ([string]::IsNullOrWhiteSpace($text)) {
    Write-Output "No recognizable text was found in the image of clip $Number ($Type)."
    exit 1
}
Set-Clipboard -Value $text
Write-Output "Text of clip $Number ($Type) was extracted and copied to the clipboard ($removed unrecognized characters removed)."
