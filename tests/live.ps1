# Runs the real program on a real desktop, moves a real mouse and looks at what happens. Only for GitHub's computers.
param([string]$Exe, [string]$Out)
$ErrorActionPreference = 'Stop'
if (-not $env:GITHUB_ACTIONS) { throw 'This moves the mouse and takes pictures of the screen; it only runs on GitHub.' }
Add-Type -ReferencedAssemblies System.Drawing, System.Windows.Forms @'
using System;
using System.Drawing;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Threading;
public static class Live {
    [StructLayout(LayoutKind.Sequential)] struct INPUT { public int type, pad; public int dx, dy, data, flags, time, pad2; public IntPtr extra; }
    [StructLayout(LayoutKind.Sequential)] struct ICONINFO { public bool icon; public int x, y; public IntPtr mask, color; }
    [StructLayout(LayoutKind.Sequential)] struct BITMAP { public int type, width, height, stride; public short planes, bpp; public IntPtr bits; }
    [StructLayout(LayoutKind.Sequential)] struct CURSORINFO { public int size, flags; public IntPtr cursor; public int x, y; }
    [DllImport("user32")] static extern uint SendInput(uint n, INPUT[] i, int size);
    [DllImport("user32")] static extern IntPtr LoadCursorW(IntPtr m, IntPtr id);
    [DllImport("user32")] static extern bool GetIconInfo(IntPtr c, out ICONINFO i);
    [DllImport("gdi32")] static extern int GetObjectW(IntPtr h, int n, out BITMAP b);
    [DllImport("gdi32")] static extern bool DeleteObject(IntPtr h);
    [DllImport("user32")] static extern bool GetCursorInfo(ref CURSORINFO c);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowW(string c, string t);
    [DllImport("user32")] static extern bool IsWindowVisible(IntPtr w);
    [DllImport("user32")] static extern bool PostMessageW(IntPtr w, int m, IntPtr a, IntPtr b);
    [DllImport("user32")] static extern int GetSystemMetrics(int i);
    [DllImport("user32")] static extern bool SetProcessDPIAware();
    [DllImport("winmm")] static extern int timeBeginPeriod(int ms);
    static void Send(int flags, double x, double y) {
        int w = GetSystemMetrics(0), h = GetSystemMetrics(1);
        if (1 != SendInput(1, new[] { new INPUT { dx = (int)(x * 65535 / (w - 1)), dy = (int)(y * 65535 / (h - 1)), flags = flags } }, Marshal.SizeOf(typeof(INPUT)))) throw new Exception("the mouse could not be moved");
    }
    public static void Init() { SetProcessDPIAware(); timeBeginPeriod(1); }
    public static void Move(double x, double y) { Send(0x8001, x, y); }
    [DllImport("user32")] static extern void keybd_event(byte key, byte scan, int flags, IntPtr extra);
    [DllImport("kernel32", CharSet = CharSet.Unicode)] public static extern bool WritePrivateProfileStringW(string section, string key, string value, string path);
    public static void Picker() {
        foreach (byte key in new byte[] { 0x11, 0x12, 0x4a }) keybd_event(key, 0, 0, IntPtr.Zero);
        foreach (byte key in new byte[] { 0x4a, 0x12, 0x11 }) keybd_event(key, 0, 2, IntPtr.Zero);
    }
    public static void Ctrl(bool down) { keybd_event(0x11, 0, down ? 0 : 2, IntPtr.Zero); }
    public static bool Visible(string windowClass) { return IsWindowVisible(FindWindowW(windowClass, null)); }
    public static void Button(bool down) { Send(down ? 2 : 4, 0, 0); }
    // "width x hotspot", and "blank" when nothing of it can be seen
    public static string Arrow() { return Describe(LoadCursorW(IntPtr.Zero, (IntPtr)32512)); }
    // the one on screen, which need not be the arrow
    public static string Shown() {
        var c = new CURSORINFO(); c.size = Marshal.SizeOf(typeof(CURSORINFO));
        GetCursorInfo(ref c);
        return Describe(c.cursor);
    }
    static string Describe(IntPtr cursor) {
        ICONINFO i; BITMAP b;
        if (!GetIconInfo(cursor, out i)) return "none";
        GetObjectW(i.color != IntPtr.Zero ? i.color : i.mask, Marshal.SizeOf(typeof(BITMAP)), out b);
        string s = b.width + " hot " + i.x + "," + i.y + (i.color == IntPtr.Zero ? " blank" : "");
        if (i.color != IntPtr.Zero) DeleteObject(i.color);
        DeleteObject(i.mask);
        return s;
    }
    public static string OnScreen() {
        var c = new CURSORINFO(); c.size = Marshal.SizeOf(typeof(CURSORINFO));
        GetCursorInfo(ref c);
        return "flags " + c.flags + (c.cursor == LoadCursorW(IntPtr.Zero, (IntPtr)32512) ? " arrow" : " other");
    }
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr GetPropW(IntPtr w, string name);
    public static bool Blur() { IntPtr w = FindWindowW("FrostPointerBlur", null); return IsWindowVisible(w) && GetPropW(w, "FrostSeen") != IntPtr.Zero; }
    public static bool Running() { return FindWindowW("FrostPointerHost", null) != IntPtr.Zero; }
    public static void Close() { PostMessageW(FindWindowW("FrostPointerHost", null), 0x10, IntPtr.Zero, IntPtr.Zero); }
    public static void Shot(string file) {
        using (var b = new Bitmap(GetSystemMetrics(0), GetSystemMetrics(1))) {
            using (var g = Graphics.FromImage(b)) g.CopyFromScreen(0, 0, 0, 0, b.Size);
            b.Save(file, System.Drawing.Imaging.ImageFormat.Png);
        }
    }
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int l, t, r, b; }
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr w, out RECT r);
    // How evenly the blur follows a fast movement: new pictures in a second, and the longest waits between two of them
    public static string Even(double seconds, double turns, double r) {
        double cx = GetSystemMetrics(0) / 2.0, cy = GetSystemMetrics(1) / 2.0, at = 0;
        var gaps = new System.Collections.Generic.List<double>();
        IntPtr blur = FindWindowW("FrostPointerBlur", null);
        RECT was = new RECT(), now;
        Move(cx + r, cy); Thread.Sleep(300);
        var w = Stopwatch.StartNew();
        while (w.Elapsed.TotalSeconds < seconds) {
            double t = w.Elapsed.TotalSeconds, a = t * turns * 2 * Math.PI;
            Move(cx + r * Math.Cos(a), cy + r * Math.Sin(a));
            GetWindowRect(blur, out now);
            if (now.l != was.l || now.t != was.t || now.r != was.r || now.b != was.b) { if (t > .5) gaps.Add((t - at) * 1000); at = t; was = now; }
            Thread.Sleep(1);
        }
        gaps.Sort();
        return Math.Round(gaps.Count / (seconds - .5)) + " " + Math.Round(gaps[gaps.Count / 2], 1) + " " + Math.Round(gaps[gaps.Count * 95 / 100], 1) + " " + Math.Round(gaps[gaps.Count - 1], 1);
    }
    // Round and round for some seconds; gives how often the blur was there and how often the pointer was hidden
    public static string Circle(double seconds, double turns, double r, string shot) {
        int seen = 0, blank = 0, n = 0; bool taken = string.IsNullOrEmpty(shot);
        double cx = GetSystemMetrics(0) / 2.0, cy = GetSystemMetrics(1) / 2.0;
        // the way to the circle does not count
        Move(cx + r, cy);
        Thread.Sleep(400);
        var w = Stopwatch.StartNew();
        while (w.Elapsed.TotalSeconds < seconds) {
            double a = w.Elapsed.TotalSeconds * turns * 2 * Math.PI;
            Move(cx + r * Math.Cos(a), cy + r * Math.Sin(a));
            n++; if (Blur()) seen++; if (Shown().EndsWith("blank")) blank++;
            if (!taken && w.Elapsed.TotalSeconds > seconds * .6) { taken = true; Shot(shot); }
            Thread.Sleep(2);
        }
        return (100 * seen / n) + " " + (100 * blank / n);
    }
}
'@
$bad = 0
function Check($name, $ok, $detail) {
    Write-Host ("{0}  {1}  ({2})" -f $(if ($ok) { 'ok  ' } else { 'FAIL' }), $name, $detail)
    if (-not $ok) { $script:bad++ }
}
function WaitFor($ms, [scriptblock]$what) {
    $t = [Diagnostics.Stopwatch]::StartNew()
    while ($t.ElapsedMilliseconds -lt $ms) { if (& $what) { return $t.ElapsedMilliseconds }; Start-Sleep -Milliseconds 5 }
    return -1
}
[Live]::Init()
New-Item -ItemType Directory -Force $Out | Out-Null
$form = New-Object Windows.Forms.Form -Property @{ FormBorderStyle = 'None'; StartPosition = 'Manual'; Left = 40; Top = 40; Width = 900; Height = 620; BackColor = 'SteelBlue'; TopMost = $true }
$form.Show(); [Windows.Forms.Application]::DoEvents()
[Live]::Move(300, 300); Start-Sleep -Milliseconds 300
$before = [Live]::Arrow()
Check 'this computer shows a pointer at all' ([Live]::OnScreen() -like 'flags 1*') "$before, $([Live]::OnScreen())"

$guard = Start-Process $Exe -PassThru
$ms = WaitFor 15000 { [Live]::Running() -and [Live]::Arrow() -ne $before }
Check 'the program starts and changes the pointer' ($ms -ge 0) "$ms ms, $([Live]::Arrow())"
Start-Sleep 1
$ours = [Live]::Arrow()
$child = Get-CimInstance Win32_Process -Filter "ParentProcessId=$($guard.Id)" | Where-Object Name -eq (Split-Path $Exe -Leaf)
$p = Get-Process -Id $child.ProcessId

$slow = [Live]::Circle(2, .08, 120, $null)
Check 'moving slowly shows no blur' ([int]($slow -split ' ')[0] -le 2) "blur, hidden: $slow %"
$c0 = $p.TotalProcessorTime.TotalMilliseconds; $t = [Diagnostics.Stopwatch]::StartNew()
$fast = [Live]::Circle(3, 2.2, 200, $null)
$p.Refresh(); $cpu = 100 * ($p.TotalProcessorTime.TotalMilliseconds - $c0) / $t.ElapsedMilliseconds
Check 'moving fast shows the blur instead of the pointer' ([int]($fast -split ' ')[0] -ge 80 -and [int]($fast -split ' ')[1] -ge 80) "blur, hidden: $fast %; $([math]::Round($cpu,1)) % of one core"
$ms = WaitFor 1000 { -not [Live]::Blur() -and [Live]::Arrow() -eq $ours }
Check 'the pointer comes back when it stops' ($ms -ge 0) "$ms ms, $([Live]::Arrow())"

[Live]::Move(300, 300); Start-Sleep -Milliseconds 300
[Live]::Button($true)
$drag = [Live]::Circle(1.2, 2.2, 200, $null)
$ms = WaitFor 1000 { -not [Live]::Blur() -and [Live]::Shown() -notmatch 'blank' }
Start-Sleep -Milliseconds 400
Check 'it also comes back while the button is still down' ([int]($drag -split ' ')[0] -ge 70 -and $ms -ge 0 -and [Live]::Shown() -notmatch 'blank') "blur, hidden before: $drag %; $ms ms, $([Live]::Shown())"
[Live]::Button($false)
$ms = WaitFor 1500 { [Live]::Arrow() -eq $ours }
Check 'releasing brings the pointer to rest' ($ms -ge 0) "$ms ms"

# the other windows of the program: the pressed screen, and the ring
[Live]::Move(500, 400); Start-Sleep -Milliseconds 600
[Live]::Button($true)
$ms = WaitFor 1500 { [Live]::Visible('FrostPointer') }
Start-Sleep -Milliseconds 300
[Live]::Button($false)
$back = WaitFor 2000 { -not [Live]::Visible('FrostPointer') }
Check 'the screen sinks in with a press and rises again' ($ms -ge 0 -and $back -ge 0) "in $ms ms, out $back ms"
Start-Sleep -Milliseconds 500
[Live]::Ctrl($true); Start-Sleep -Milliseconds 80
[Live]::Button($true); Start-Sleep -Milliseconds 60; [Live]::Button($false)
[Live]::Ctrl($false)
$ms = WaitFor 3000 { [Live]::Visible('FrostPointerMenu') }
$sank = [Live]::Visible('FrostPointer')
Start-Sleep -Milliseconds 800
Check 'Ctrl and a click open the ring and do not press the screen' ($ms -ge 0 -and -not $sank) "$ms ms"
[Live]::Move(850, 600); Start-Sleep -Milliseconds 100
[Live]::Button($true); Start-Sleep -Milliseconds 60; [Live]::Button($false)
$ms = WaitFor 3000 { -not [Live]::Visible('FrostPointerMenu') }
Check 'a click beside the ring closes it' ($ms -ge 0) "$ms ms"

Start-Sleep 2
$p.Refresh(); $c0 = $p.TotalProcessorTime.TotalMilliseconds; $h0 = $p.HandleCount
Start-Sleep 6
$p.Refresh(); $cpu = 100 * ($p.TotalProcessorTime.TotalMilliseconds - $c0) / 6000
Check 'it is quiet at rest' ($cpu -lt 2) "$([math]::Round($cpu,2)) % of one core, $([math]::Round($p.WorkingSet64/1MB,1)) MB"

[Live]::Close()
$ms = WaitFor 5000 { $guard.HasExited }
Check 'it closes and Windows has its own pointer again' ($ms -ge 0 -and [Live]::Arrow() -eq $before) "$ms ms, $([Live]::Arrow())"

$settings = Join-Path $env:LOCALAPPDATA 'FrostPointer/settings.ini'
[void][Live]::WritePrivateProfileStringW('frost', 'shortcut3', '74', $settings)
$guard = Start-Process $Exe -PassThru
[void](WaitFor 15000 { [Live]::Running() -and [Live]::Arrow() -ne $before })
[Live]::Picker()
$ms = WaitFor 4000 { [Live]::Visible('FrostPointerColor') }
Check 'the executable reads the picker shortcut on restart' ($ms -ge 0) "$ms ms"
[void][Live]::WritePrivateProfileStringW('frost', 'shortcut3', $null, $settings)
Get-CimInstance Win32_Process -Filter "ParentProcessId=$($guard.Id)" | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
$ms = WaitFor 5000 { $guard.HasExited }
Check 'the pointer also comes back when it is killed' ($ms -ge 0 -and [Live]::Arrow() -eq $before) "$ms ms, $([Live]::Arrow())"

# the longest streak there is
New-Item -ItemType Directory -Force "$env:LOCALAPPDATA/FrostPointer" | Out-Null
Set-Content "$env:LOCALAPPDATA/FrostPointer/settings.ini" "[frost]`r`nblurTime=120`r`nblurStrength=100" -Encoding Unicode
# started the way an update starts it
$ready = New-Object Threading.EventWaitHandle($false, 'ManualReset', "Local\FrostReady$PID")
Set-Content "$Exe.old" 'old'
$guard = Start-Process $Exe -ArgumentList "--updated $PID" -PassThru
Check 'after an update it says that it is there' $ready.WaitOne(15000)
Check 'and clears the old version away' ((WaitFor 8000 { -not (Test-Path "$Exe.old") }) -ge 0)
[void](WaitFor 15000 { [Live]::Running() -and [Live]::Arrow() -ne $before })
Start-Sleep 1
$child = Get-CimInstance Win32_Process -Filter "ParentProcessId=$($guard.Id)" | Where-Object Name -eq (Split-Path $Exe -Leaf)
$p = Get-Process -Id $child.ProcessId; $c0 = $p.TotalProcessorTime.TotalMilliseconds
$even = [Live]::Even(4, 3, 320) -split ' '
$p.Refresh(); $cpu = 100 * ($p.TotalProcessorTime.TotalMilliseconds - $c0) / 4300
Check 'the longest blur follows evenly' ([double]$even[0] -ge 50 -and [double]$even[2] -lt 34) "$($even[0]) pictures a second; between two: half under $($even[1]) ms, 95 % under $($even[2]) ms, longest $($even[3]) ms; $([math]::Round($cpu,1)) % of one core"
[Live]::Circle(.5, 3, 320, (Join-Path $Out 'blur-live.png')) | Out-Null
[Live]::Close(); [void](WaitFor 5000 { $guard.HasExited })
Remove-Item "$env:LOCALAPPDATA/FrostPointer/settings.ini"
if ($bad) { Write-Host "$bad failed"; exit 1 }
Write-Host 'all passed'
