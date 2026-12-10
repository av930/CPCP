# PastePlus handler: reads the text in the clip image and copies it to the clipboard.
# Usage: extract_text.ps1 $clip $type   (ClipMaster replaces the two variables before it starts the script;
#        a parameter is passed only when the PH handler text contains its variable)
#   $clip  folder holding the clip as files: image.png when the clip has an image
#   $type  text | image | audio | html | file | device | all (the type chosen for the PH row)
param([string]$Clip, [string]$Type)
$ErrorActionPreference = 'Stop'
if (-not $Clip) {
    Write-Output 'No clip folder. Register this handler as: extract_text.ps1 $clip $type'
    exit 1
}
$image = Join-Path $Clip 'image.png'
if (-not (Test-Path -LiteralPath $image)) {
    Write-Output "The $Type clip has no image."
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
    Write-Output "No recognizable text was found in the image of the $Type clip."
    exit 1
}
Set-Clipboard -Value $text
Write-Output "Text of the $Type clip was extracted and copied to the clipboard ($removed unrecognized characters removed)."
