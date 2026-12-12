# UART acquisition primitives shared by the F446 runner and offline fault tests.
# Never turn a read exception into an empty poll or replace undecoded input.
function Read-HilSerialChunk {
    param(
        [Parameter(Mandatory)] $SerialPort,
        [Parameter(Mandatory)][byte[]] $Buffer,
        [Parameter(Mandatory)][IO.MemoryStream] $Raw,
        [Parameter(Mandatory)][System.Text.StringBuilder] $TextBuffer,
        [Parameter(Mandatory)][System.Collections.Generic.List[string]] [AllowEmptyCollection()] $Chunks,
        [Parameter(Mandatory)][Diagnostics.Stopwatch] $Clock
    )
    if (-not $SerialPort.IsOpen) { throw 'serial port closed during capture' }
    $available = $SerialPort.BytesToRead
    if ($available -eq 0) { return 0 }

    $count = $SerialPort.Read($Buffer, 0, [Math]::Min($Buffer.Length, $available))
    if ($count -le 0) { throw 'serial read returned no bytes after reporting available input' }
    $offset = $Raw.Length
    $Raw.Write($Buffer, 0, $count)
    $Chunks.Add("$($Clock.ElapsedTicks),$offset,$count")
    # All HIL control markers are ASCII. The actual file is written from Raw.
    $null = $TextBuffer.Append([Text.Encoding]::ASCII.GetString($Buffer, 0, $count))
    return $count
}

function Get-HilReviewFrameError {
    param([AllowEmptyString()][string] $Text, [switch] $RequireReview)
    if (-not $RequireReview -and $Text -notmatch '(?m)^REVIEW\|') { return }
    if ([regex]::Matches($Text, '(?m)^System init done\r?$').Count -ne 1 -or
        [regex]::Matches($Text, '(?m)^REVIEW\|START\|').Count -ne 1) {
        return 'missing or repeated review boot marker'
    }
    if (-not $Text.StartsWith("System init done") -or
        [regex]::Matches($Text, '(?m)^REVIEW\|DONE\|').Count -ne 1 -or
        $Text -cnotmatch '(?m)^REVIEW\|DONE\|checks=\d+\|failures=\d+\r?\n\z') {
        return 'missing, truncated or repeated review end marker, or trailing bytes'
    }
    $end = [regex]::Match($Text, '(?m)^REVIEW\|DONE\|checks=(\d+)\|failures=(\d+)\r?$')
    $results = [regex]::Matches($Text, '(?m)^REVIEW\|(?:PASS|FAIL)\|')
    $failures = [regex]::Matches($Text, '(?m)^REVIEW\|FAIL\|')
    if ($results.Count.ToString() -ne $end.Groups[1].Value -or
        $failures.Count.ToString() -ne $end.Groups[2].Value) {
        return 'review count mismatch'
    }
    # Timing records are not counted by REVIEW|DONE. Check their presence
    # even on hosts using only PowerShell. check_review.py validates values.
    $expected = @('outside','snapshot|basic=0','snapshot|basic=1','expiry',
                  'pool|indexed=0','pool|indexed=1')
    if ($Text -cmatch '(?m)^REVIEW\|START\|tcb=148\|node=52\|kernel=244\r?$') {
        $expected = @('outside','snapshot|basic=0','expiry','pool|indexed=0')
    }
    $records = [regex]::Matches($Text, '(?m)^RIPC\|[^\r\n]+')
    if ($records.Count -ne $expected.Count) { return 'missing or repeated review measurement' }
    for ($i = 0; $i -lt $expected.Count; ++$i) {
        if (-not $records[$i].Value.StartsWith("RIPC|$($expected[$i])|", [StringComparison]::Ordinal)) {
            return 'unexpected review measurement order'
        }
    }
}
