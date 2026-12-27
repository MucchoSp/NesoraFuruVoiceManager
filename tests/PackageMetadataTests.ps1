# Run with PowerShell 7.7 or later.
$ErrorActionPreference = 'Stop'
$base = Join-Path $PSScriptRoot '../docs/packages'
$examples = Join-Path $base 'examples'
$packageSchema = Join-Path $base 'package.schema.json'
$bundleSchema = Join-Path $base 'bundle.schema.json'

function Read-ExampleJson([string] $Path) {
    Get-Content -Raw -Encoding utf8 -LiteralPath (Join-Path $examples $Path) | ConvertFrom-Json -AsHashtable
}

function Assert-Example([bool] $Valid, [string] $Label) {
    if (!$Valid) { throw "Failed: $Label" }
}

function Test-InvalidExample([string] $Label, [string] $Path, [scriptblock] $Edit) {
    $schema = if ($Path -eq 'bundle.json') { $bundleSchema } else { $packageSchema }
    $sample = Read-ExampleJson $Path
    & $Edit $sample
    $text = ConvertTo-Json -InputObject $sample -Depth 20 -Compress
    if (Test-Json -Json $text -SchemaFile $schema -ErrorAction SilentlyContinue) {
        throw "Unexpectedly accepted: $Label"
    }
}

$bundle = Read-ExampleJson 'bundle.json'
Assert-Example (Test-Json -LiteralPath "$examples/bundle.json" -SchemaFile $bundleSchema) 'bundle'
$owned = @{}
$parts = @{}
foreach ($item in $bundle.packages) {
    $slot = switch ($item.id) {
        'engine' { "engine/$($item.version)" }
        'dictionary' { "dictionary/$($item.dictionaryId)" }
        default { $item.id }
    }
    $path = "packages/$slot.json"
    Assert-Example (Test-Json -LiteralPath "$examples/$path" -SchemaFile $packageSchema) $path
    $info = Read-ExampleJson $path
    Assert-Example ($info.id -ceq $item.id -and $info.version -ceq $item.version -and
        $info.dictionaryId -ceq $item.dictionaryId -and $info.platform -cin @('any', $bundle.platform)) $slot
    $parts[$info.id] = $info
    foreach ($file in $info.files) {
        Assert-Example (!$owned.ContainsKey($file.path)) "duplicate path $($file.path)"
        $owned[$file.path] = $info.id
    }
}
$manifest = Read-ExampleJson "nesora/$($parts.engine.version)/manifest.json"
Assert-Example ($manifest.version -ceq $parts.engine.version -and $manifest.id -ceq 'NesoraFuru' -and
    $manifest.library -ceq 'NesoraFuruLib.dll') 'engine manifest'
foreach ($id in 'voice-maker', 'prosody-maker') {
    $need = $parts[$id].requires.preview
    Assert-Example ($need.dictionaryId -ceq $parts.dictionary.dictionaryId -and
        $need.engine.abiVersion -eq $manifest.abiVersion -and
        $need.engine.voiceFormatVersion -in $manifest.voiceFormatVersions -and
        [version]$manifest.version.Substring(4) -ge [version]$need.engine.minimumVersion.Substring(4)) "preview $id"
    foreach ($feature in $need.engine.features) {
        Assert-Example ($feature -cin $manifest.features) "missing $feature"
    }
}

$manager = 'packages/manager.json'
Test-InvalidExample 'unrecognized version' $manager { $args[0].formatVersion = 2 }
Test-InvalidExample 'character not a package' $manager { $args[0].id = 'character' }
Test-InvalidExample 'voice data' $manager { $args[0].files[0].path = 'voices/A/profile.json' }
Test-InvalidExample 'another app' $manager { $args[0].files[0].path = 'applications/VoiceMaker/NesoraFuruVoiceMaker.exe' }
Test-InvalidExample 'traversal' $manager { $args[0].files[0].path = 'docs/../voices/A/voice.json' }
Test-InvalidExample 'self reference' $manager { $args[0].files[0].path = 'packages/manager.json' }
Test-InvalidExample 'invalid digest' $manager { $args[0].files[0].sha256 = 'abcd' }
Test-InvalidExample 'invalid size' $manager { $args[0].files[0].size = -1 }
Test-InvalidExample 'missing preview' 'packages/voice-maker.json' { $args[0].requires = @{} }
Test-InvalidExample 'engine version' 'packages/engine/0-4.0.4.0.json' { $args[0].version = '0.4.0' }
Test-InvalidExample 'dictionary ID required' 'packages/dictionary/open_jtalk_dic_utf_8-1.11.json' { $args[0].Remove('dictionaryId') }
Test-InvalidExample 'duplicate ID' 'bundle.json' { $args[0].packages[1].id = 'manager' }
Test-InvalidExample 'character list' 'bundle.json' { $args[0].characters = @() }
Test-InvalidExample 'month' 'bundle.json' { $args[0].version = '2026.13.1' }
Test-InvalidExample 'archive path' 'bundle.json' { $args[0].packages[0].archive = '../manager.zip' }
Write-Output "PASS: bundle, $($parts.Count) packages, $($owned.Count) file entries, preview requirements and invalid examples."
