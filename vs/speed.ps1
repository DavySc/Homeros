# The times of tests/speed.sh as Visual Studio does the same on SQLite: to the first stop in main, and 300 lines stepped over in its
# interpreter. Through automation, where every call and every look at "has it stopped" costs time of its own: an upper bound.
# usage: speed.ps1 <sql.exe>; prints "stop vs <ms>" and "lines vs <ms>", five of each
param($exe)
. "$PSScriptRoot/dte.ps1"
# (a call that waits for the stop has come back before it, now and then: the look at the mode is the second lock)
function Wait($dte) { for ($w = 0; $w -lt 60000 -and (Again { $dte.Debugger.CurrentMode }) -ne 2; $w++) { Start-Sleep -Milliseconds 1 } }
foreach ($round in 1..5) {
  $dte = Dte
  if (-not $dte) { "no Visual Studio"; exit 1 }
  try {
    Again { $dte.SuppressUI = $true }
    Again { $dte.ExecuteCommand('File.OpenProject', "`"$exe`"") }
    $t = [Diagnostics.Stopwatch]::StartNew()
    Again { $dte.Debugger.StepInto($true) }; Wait $dte
    "stop vs $($t.ElapsedMilliseconds)"
    Again { $dte.Debugger.Breakpoints.Add('sqlite3VdbeExec') } | Out-Null
    Again { $dte.Debugger.Go($true) }; Wait $dte
    $t = [Diagnostics.Stopwatch]::StartNew()
    foreach ($n in 1..300) { Again { $dte.Debugger.StepOver($true) }; Wait $dte }
    "lines vs $($t.ElapsedMilliseconds)"
    "at $(Place $dte)"
  } catch { "FAILED: $_" }
  try { $dte.Debugger.Stop($true) } catch {}
  try { $dte.Quit() } catch {}
  Start-Sleep -Seconds 5
}
