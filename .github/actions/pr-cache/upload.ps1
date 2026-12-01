$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[System.Net.WebRequest]::DefaultWebProxy = $null

for ($attempt = 1; $attempt -le 4; $attempt++) {
    try {
        Invoke-WebRequest -UseBasicParsing -Method Put -Uri $env:CACHE_URL `
            -Headers @{ 'X-JFrog-Art-Api' = $env:BART_API_KEY } `
            -InFile $env:CACHE_ARCHIVE -TimeoutSec 480 | Out-Null
        exit 0
    } catch {
        if ($attempt -eq 4) { throw }
        Write-Warning "BART cache upload failed on attempt $attempt; retrying."
        Start-Sleep -Seconds (2 * $attempt)
    }
}
