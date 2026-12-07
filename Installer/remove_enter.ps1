# PastePlus handler: joins the text of the clip into one line (removes every line break and the trailing spaces)
# and copies it to the clipboard.
# Usage: remove_enter.ps1 <clip> <type> <number> (the three parameters are added by ClipMaster)
#   clip   folder holding the clip as files: text.txt when the clip has text
#   type   Text | Image | Audio | HTML | File | Device | All (the type chosen for the PH row)
#   number 0 for the newest clip of that type, 1 for the next older one, ...
param([string]$ClipDir, [string]$Type, [int]$Number)
$path = Join-Path $ClipDir 'text.txt'
if (-not (Test-Path -LiteralPath $path)) {
    Write-Output "Clip $Number ($Type) has no text."
    exit 1
}
$text = [IO.File]::ReadAllText($path, [Text.UTF8Encoding]::new($false))
$line = ($text -replace "`r`n|`r|`n", '') -replace '[ \t]+$', ''
if ($line.Length -eq 0) {
    Write-Output "Clip $Number ($Type) has no text."
    exit 1
}
Set-Clipboard -Value $line
Write-Output "Clip $Number ($Type) was joined into one line and copied to the clipboard."
