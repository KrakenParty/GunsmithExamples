$filePath = $args[0]
$version = $args[1]
$jsonField = $args[2]

if (!$jsonField) { $jsonField = "EngineVersion" }

$config = [System.IO.File]::ReadAllLines($filePath) | ConvertFrom-Json
$config | Add-Member -NotePropertyName $jsonField -NotePropertyValue "$version" -Force
$config | ConvertTo-Json -Depth 10 | Out-File $filePath -Encoding utf8
