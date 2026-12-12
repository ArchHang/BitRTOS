# Offline tests for byte-oriented F446 capture. No COM port or probe required.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'serial_capture.ps1')

function Assert-HilSerialTest {
    param([bool] $Condition, [string] $Name)
    if (-not $Condition) { throw "Failed: $Name" }
    Write-Output "PASS $Name"
}

$raw = [IO.MemoryStream]::new()
$text = [Text.StringBuilder]::new()
$chunks = [System.Collections.Generic.List[string]]::new()
$buffer = [byte[]]::new(16)
$clock = [Diagnostics.Stopwatch]::StartNew()
$mock = [pscustomobject]@{
    IsOpen=$true; BytesToRead=0; Block=[byte[]]@(65,0,128,255); Fault=''; Calls=0
}
$mock | Add-Member ScriptMethod Read {
    param($destination, $offset, $requested)
    $this.Calls++
    if ($this.Fault -eq 'io') { throw 'injected read failure' }
    if ($this.Fault -eq 'empty') { return 0 }
    if ($requested -gt $destination.Length) { throw 'read past buffer' }
    [Array]::Copy($this.Block, 0, $destination, $offset, $this.Block.Length)
    return $this.Block.Length
}
function Read-HilMockPort {
    Read-HilSerialChunk $mock $buffer $raw $text $chunks $clock
}

try {
    $result = Read-HilMockPort
    Assert-HilSerialTest ($result -eq 0 -and $mock.Calls -eq 0) 'empty poll'
    $mock.BytesToRead = 999
    $result = Read-HilMockPort
    Assert-HilSerialTest ($result -eq 4 -and $chunks[0] -match ',0,4$') 'short read'
    $mock.BytesToRead = 0
    $result = Read-HilMockPort
    Assert-HilSerialTest ($result -eq 0 -and $raw.Length -eq 4) 'no repeated prefix on silence'
    $mock.BytesToRead = 2
    $mock.Block = [byte[]]@(13,10)
    $result = Read-HilMockPort
    Assert-HilSerialTest ($result -eq 2 -and $chunks[1] -match ',4,2$' -and
        [BitConverter]::ToString($raw.ToArray()) -eq '41-00-80-FF-0D-0A') 'raw bytes and offsets'
    foreach ($fault in 'io','empty','closed') {
        $mock.Fault = $fault
        $mock.IsOpen = $fault -ne 'closed'
        $rejected = $false
        try { $null = Read-HilMockPort } catch { $rejected = $true }
        Assert-HilSerialTest ($rejected -and $raw.Length -eq 6 -and $chunks.Count -eq 2) $fault
    }
} finally {
    $raw.Dispose()
}

$path = Join-Path $PSScriptRoot 'evidence/2026-12-12/raw'
$good = [IO.File]::ReadAllText((Join-Path $path 'log_replay3.txt'))
$bad = [IO.File]::ReadAllText((Join-Path $path 'log_final3.txt'))
Assert-HilSerialTest (-not (Get-HilReviewFrameError -Text $good)) 'valid frame'
Assert-HilSerialTest ([bool](Get-HilReviewFrameError -Text $bad)) 'archived double prefix'
Assert-HilSerialTest ([bool](Get-HilReviewFrameError -Text ($bad + $good))) 'reboot then pass'
Assert-HilSerialTest ([bool](Get-HilReviewFrameError -Text ($good + $good))) 'two runs'
Assert-HilSerialTest ([bool](Get-HilReviewFrameError -Text $good.TrimEnd())) 'partial terminator'
Assert-HilSerialTest ([bool](Get-HilReviewFrameError -Text $good.Replace('checks=42','checks=41'))) 'wrong count'
$lost = $good -creplace '(?m)^RIPC\|expiry\|[^\n]*\n', ''
Assert-HilSerialTest ([bool](Get-HilReviewFrameError -Text $lost)) 'lost timing line with complete DONE'
$repeated = $good.Replace('pool|indexed=1','pool|indexed=0')
Assert-HilSerialTest ([bool](Get-HilReviewFrameError -Text $repeated)) 'duplicate timing index'
Assert-HilSerialTest ([bool](Get-HilReviewFrameError -Text '' -RequireReview)) 'missing witness run'
Assert-HilSerialTest (-not (Get-HilReviewFrameError -Text 'OTHER|DONE')) 'unrelated protocol'
