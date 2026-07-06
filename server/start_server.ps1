$logFile = "C:\AI_Workspace\my_stackchan\AIAvatarStackChan\examples\server\server_out.log"
$workDir = "C:\AI_Workspace\my_stackchan\AIAvatarStackChan\examples\server"

# Kill any existing server on port 8000
Get-NetTCPConnection -LocalPort 8000 -ErrorAction SilentlyContinue | ForEach-Object {
    $procId = $_.OwningProcess
    taskkill /F /PID $procId 2>$null
}
Start-Sleep -Seconds 2

# Remove old log
if (Test-Path $logFile) { Remove-Item $logFile -Force }

# Start karen_bridge proxy (replaces old AIAvatarServer run.py)
# Forwards FW WebSocket connections to karen_server in WSL
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = "python"
$psi.Arguments = "-m uvicorn proxy_server:app --host 0.0.0.0 --port 8000"
$psi.WorkingDirectory = $workDir
$psi.UseShellExecute = $false
$psi.RedirectStandardOutput = $true
$psi.RedirectStandardError = $true
$p = [System.Diagnostics.Process]::Start($psi)

Write-Output "karen_bridge started with PID: $($p.Id)"
Write-Output "Log: $logFile"
Write-Output "WSL karen_server auto-detected on startup"
