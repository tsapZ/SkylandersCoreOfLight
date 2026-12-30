<#
.SYNOPSIS
Takes the spaces off the end of the texts in a setup's file properties (Properties > Details in Explorer).

.DESCRIPTION
Inno Setup writes its own texts over long blanks in a finished program, so "Core of Light" has 47 spaces behind it.
SignPath compares the product name and version exactly and refused the setup for them (2026-12-30).
Changed in place: the spaces become zeros and the text's length is corrected. The file keeps its size and everything
else in it stays where it is, which Inno Setup needs (it finds its packed files by their place in the file).
Run it before the file is signed. Throws when the product name or version isn't found or isn't clean afterwards.
#>
param([Parameter(Mandatory = $true)][string]$Setup)
$ErrorActionPreference = "Stop"
$path = (Resolve-Path $Setup).Path
$bytes = [System.IO.File]::ReadAllBytes($path)
# One character per byte, so that IndexOf finds places in the file.
$text = [System.Text.Encoding]::GetEncoding(28591).GetString($bytes)

# An entry of the version information (MSDN: "String"): its length, the length of the text in characters with the zero
# at its end, the type (1 = text), the name with a zero, up to the next multiple of 4, the text.
foreach ($name in "CompanyName", "FileDescription", "FileVersion", "LegalCopyright", "OriginalFileName", "ProductName", "ProductVersion", "Comments") {
  $key = -join ($name.ToCharArray() | ForEach-Object { "$_$([char]0)" })
  $key += "$([char]0)$([char]0)"
  $at = -1
  while (($at = $text.IndexOf($key, $at + 1, [System.StringComparison]::Ordinal)) -ge 0) {
    $entry = $at - 6
    if ($entry -lt 0 -or $entry % 4 -ne 0) { continue }
    $size = [BitConverter]::ToUInt16($bytes, $entry)
    $length = [BitConverter]::ToUInt16($bytes, $entry + 2)
    $value = $at + $key.Length
    $value += (4 - $value % 4) % 4
    if ([BitConverter]::ToUInt16($bytes, $entry + 4) -ne 1 -or $length -eq 0 -or $value + 2 * $length -gt $entry + $size + 2) { continue }
    $old = [System.Text.Encoding]::Unicode.GetString($bytes, $value, 2 * $length)
    $new = $old.TrimEnd([char]0, ' ')
    if ($new.Length -eq 0 -or $new -eq $old.TrimEnd([char]0)) { continue }
    for ($i = $value + 2 * $new.Length; $i -lt $value + 2 * $length; ++$i) { $bytes[$i] = 0 }
    [BitConverter]::GetBytes([uint16]($new.Length + 1)).CopyTo($bytes, $entry + 2)
  }
}
[System.IO.File]::WriteAllBytes($path, $bytes)

$info = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($path)
foreach ($p in "ProductName", "ProductVersion") {
  if (-not $info.$p -or $info.$p -ne $info.$p.TrimEnd()) { throw "${Setup}: $p is [$($info.$p)]" }
}
"$(Split-Path -Leaf $path): [$($info.ProductName)] [$($info.ProductVersion)] [$($info.FileDescription)]"
