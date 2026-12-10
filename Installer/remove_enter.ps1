# PastePlus handler: joins the text of the clip into one line (removes every line break and the trailing spaces)
# and copies it to the clipboard.
# Usage: remove_enter.ps1 $clip $type   (ClipMaster replaces the two variables before it starts the script;
#        a parameter is passed only when the PH handler text contains its variable)
#   $clip  folder holding the clip as files: text.txt when the clip has text
#   $type  text | image | audio | html | file | device | all (the type chosen for the PH row)
param([string]$Clip, [string]$Type)
if (-not $Clip) {
    Write-Output 'No clip folder. Register this handler as: remove_enter.ps1 $clip $type'
    exit 1
}
$path = Join-Path $Clip 'text.txt'
if (-not (Test-Path -LiteralPath $path)) {
    Write-Output "The $Type clip has no text."
    exit 1
}
$text = [IO.File]::ReadAllText($path, [Text.UTF8Encoding]::new($false))
$line = ($text -replace "`r`n|`r|`n", '') -replace '[ \t]+$', ''
if ($line.Length -eq 0) {
    Write-Output "The $Type clip has no text."
    exit 1
}
Set-Clipboard -Value $line
Write-Output "The $Type clip was joined into one line and copied to the clipboard."
