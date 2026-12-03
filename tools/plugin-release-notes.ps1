function Get-PluginReleaseNotes([string]$Markdown, [string]$Version) {
    $text = $Markdown.TrimStart([char]0xFEFF) -creplace "\r\n?", "`n"
    $heading = [regex]::Escape($Version)
    $matches = [regex]::Matches($text, "(?m)^##[ `t]+$heading[ `t]*$")
    if ($matches.Count -ne 1) {
        throw "CHANGELOG.md must contain exactly one '## $Version' heading."
    }
    $tail = $text.Substring($matches[0].Index + $matches[0].Length)
    $next = [regex]::Match($tail, '(?m)^##[ \t]+')
    $body = if ($next.Success) { $tail.Substring(0, $next.Index).Trim() } else { $tail.Trim() }
    if ([string]::IsNullOrWhiteSpace($body)) {
        throw "The '## $Version' entry in CHANGELOG.md needs release notes."
    }
    return "## $Version`n`n$body"
}

function Read-PluginArchiveReleaseNotes([string]$ArchivePath, [string]$Version) {
    $archive = [IO.Compression.ZipFile]::OpenRead($ArchivePath)
    try {
        $entries = @($archive.Entries | Where-Object { $_.FullName -ceq 'CHANGELOG.md' })
        if ($entries.Count -ne 1 -or $entries[0].Length -lt 1 -or $entries[0].Length -gt 256KB) {
            throw 'The plugin package must contain one CHANGELOG.md of at most 256 KiB.'
        }
        $reader = [IO.StreamReader]::new($entries[0].Open(), [Text.UTF8Encoding]::new($false, $true), $false)
        try {
            return Get-PluginReleaseNotes $reader.ReadToEnd() $Version
        } finally {
            $reader.Dispose()
        }
    } finally {
        $archive.Dispose()
    }
}
