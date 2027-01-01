# Validate the individual release artifacts against the format-1 schema.
[CmdletBinding()]
param(
    [Parameter(Mandatory, ParameterSetName='Files')][string[]] $Archive,
    [Parameter(Mandatory, ParameterSetName='Candidate')][string] $Candidate
)
$ErrorActionPreference = 'Stop'
if ($PSCmdlet.ParameterSetName -eq 'Candidate') {
    $Archive = @(Get-ChildItem -LiteralPath (Join-Path $Candidate 'dist') -File -Filter '*.zip' |
        ForEach-Object { $_.FullName })
    if (!$Archive.Count) { throw 'No individual ZIPs in candidate' }
    $bundle = Join-Path $Candidate 'bundle/bundle.json'
    if (Test-Path -LiteralPath $bundle) {
        $bundleSchema = Join-Path $PSScriptRoot '../docs/packages/bundle.schema.json'
        if (!(Test-Json -Json (Get-Content -Raw -LiteralPath $bundle) -SchemaFile $bundleSchema)) {
            throw 'Invalid bundle.json'
        }
    }
}
$schema = Join-Path $PSScriptRoot '../docs/packages/package.schema.json'
$owned = @{}
function Assert-Package([bool] $Condition, [string] $Message) {
    if (!$Condition) { throw $Message }
}

function Get-EntryDigest($Entry) {
    $stream = $Entry.Open()
    try { return (Get-FileHash -Algorithm SHA256 -InputStream $stream).Hash.ToLowerInvariant() }
    finally { $stream.Dispose() }
}

foreach ($path in $Archive) {
    $item = Get-Item -LiteralPath $path
    $sum = (Get-FileHash -Algorithm SHA256 -LiteralPath $item.FullName).Hash.ToLowerInvariant()
    $check = (Get-Content -Raw -LiteralPath "$($item.FullName).sha256").TrimEnd()
    Assert-Package ($check -ceq "$sum  $($item.Name)") "Invalid ZIP digest: $path"
    $zip = [IO.Compression.ZipFile]::OpenRead($item.FullName)
    try {
        $records = @($zip.Entries | Where-Object { $_.FullName.StartsWith('packages/') })
        Assert-Package ($records.Count -eq 1) "Expected one package record: $path"
        $reader = [IO.StreamReader]::new($records[0].Open(), [Text.UTF8Encoding]::new($false, $true))
        try { $json = $reader.ReadToEnd() } finally { $reader.Dispose() }
        Assert-Package (Test-Json -Json $json -SchemaFile $schema) "Schema violation: $path"
        $info = ConvertFrom-Json -InputObject $json -AsHashtable
        $slot = switch ($info.id) {
            'engine' { "engine/$($info.version)" }
            'dictionary' { "dictionary/$($info.dictionaryId)" }
            default { $info.id }
        }
        $record = "packages/$slot.json"
        Assert-Package ($records[0].FullName -ceq $record) "Incorrect record path: $path"
        $outside = Get-FileHash -LiteralPath (Join-Path $item.DirectoryName $record) -Algorithm SHA256
        Assert-Package ((Get-EntryDigest $records[0]) -eq $outside.Hash) "Record mismatch: $path"
        $files = @{}
        foreach ($file in $info.files) {
            Assert-Package (!$files.ContainsKey($file.path)) "Duplicate record: $($file.path)"
            $files[$file.path] = $file
        }
        foreach ($entry in $zip.Entries) {
            $name = $entry.FullName
            Assert-Package (!$owned.ContainsKey($name)) "Duplicate destination: $name"
            $owned[$name] = $info.id
            if ($name -ceq $record) { continue }
            $file = $files[$name]
            Assert-Package ($file.path -ceq $name -and $file.size -eq $entry.Length) "Unexpected file or size mismatch: $name"
            Assert-Package ((Get-EntryDigest $entry) -ceq $file.sha256) "Invalid digest: $name"
            if ($info.id -eq 'engine') {
                Assert-Package ($name.StartsWith("nesora/$($info.version)/") -or $name.StartsWith("licenses/$slot/")) "Wrong engine path: $name"
            }
            if ($info.id -eq 'dictionary') {
                Assert-Package ($name.StartsWith("dictionaries/$($info.dictionaryId)/") -or $name.StartsWith("licenses/$slot/")) "Wrong dictionary path: $name"
            }
            $files.Remove($name)
        }
        Assert-Package ($files.Count -eq 0) "Missing files: $($files.Keys)"
        Write-Output "PASS $($item.Name) ($($info.files.Count) files)"
    } finally { $zip.Dispose() }
}
