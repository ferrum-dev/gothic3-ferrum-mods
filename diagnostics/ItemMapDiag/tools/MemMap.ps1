# MemMap.ps1 - read-only address-space map of a running 32-bit process (Gothic3.exe by default).
# Uses only OpenProcess(QUERY_INFORMATION|VM_READ), VirtualQueryEx and GetMappedFileName: nothing is written into
# the game. Every -IntervalSec seconds it appends one summary line to memmap.csv and a detailed breakdown to
# memmap_details.txt (in -OutDir). Waits for the process to start; stops when it exits (or with -Once).
#
#   powershell -NoProfile -File MemMap.ps1 [-ProcessName Gothic3] [-IntervalSec 120] [-OutDir <dir>] [-Once] [-ProcessId N]

param(
    [string]$ProcessName = 'Gothic3',
    [int]$ProcessId = 0,
    [int]$IntervalSec = 120,
    [string]$OutDir = (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)),
    [switch]$Once,
    [double]$WaitHours = 6
)

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public class MemMap
{
    [StructLayout(LayoutKind.Sequential)]
    public struct MBI64
    {
        public ulong BaseAddress; public ulong AllocationBase; public uint AllocationProtect; public uint __a1;
        public ulong RegionSize; public uint State; public uint Protect; public uint Type; public uint __a2;
    }
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr VirtualQueryEx(IntPtr h, IntPtr addr, out MBI64 mbi, IntPtr len);
    [DllImport("psapi.dll", CharSet = CharSet.Unicode)] static extern uint GetMappedFileNameW(IntPtr h, IntPtr addr, StringBuilder name, uint size);

    const uint MEM_COMMIT = 0x1000, MEM_RESERVE = 0x2000, MEM_FREE = 0x10000;
    const uint MEM_PRIVATE = 0x20000, MEM_MAPPED = 0x40000, MEM_IMAGE = 0x1000000;

    public class Result
    {
        public ulong Free, LargestFree, FreeOver64MB, Image, Mapped, PrivCommit, PrivReserve, MappedCommit;
        public int FreeBlocks1MB, Regions;
        public Dictionary<string, ulong> ImageByModule = new Dictionary<string, ulong>();
        public Dictionary<string, ulong> MappedByFile = new Dictionary<string, ulong>();
        public Dictionary<string, ulong> PrivBySize = new Dictionary<string, ulong>();   // allocation-size bucket -> bytes
        public Dictionary<string, int> PrivCountBySize = new Dictionary<string, int>();
        public List<ulong> BigPrivAllocs = new List<ulong>();                          // allocations >= 64 MB
        public string Error;
    }

    static string Bucket(ulong size)
    {
        if (size < 1UL << 20) return "<1MB";
        if (size < 4UL << 20) return "1-4MB";
        if (size < 16UL << 20) return "4-16MB";
        if (size < 64UL << 20) return "16-64MB";
        return ">=64MB";
    }

    static string FileName(IntPtr h, ulong addr)
    {
        StringBuilder sb = new StringBuilder(1024);
        uint n = GetMappedFileNameW(h, new IntPtr((long)addr), sb, 1024);
        if (n == 0) return "(unnamed)";
        string s = sb.ToString();
        int i = s.LastIndexOf('\\');
        return i >= 0 ? s.Substring(i + 1) : s;
    }

    static void Add(Dictionary<string, ulong> d, string k, ulong v) { ulong o; d.TryGetValue(k, out o); d[k] = o + v; }

    public static Result Scan(int pid)
    {
        Result r = new Result();
        IntPtr h = OpenProcess(0x0400 | 0x0010, false, pid);
        if (h == IntPtr.Zero) { r.Error = "OpenProcess failed " + Marshal.GetLastWin32Error(); return r; }
        try
        {
            ulong addr = 0x10000, end = 0x100000000UL;
            Dictionary<ulong, ulong> privAlloc = new Dictionary<ulong, ulong>(); // AllocationBase -> total size
            Dictionary<ulong, string> fileCache = new Dictionary<ulong, string>();
            while (addr < end)
            {
                MBI64 m;
                if (VirtualQueryEx(h, new IntPtr((long)addr), out m, (IntPtr)Marshal.SizeOf(typeof(MBI64))) == IntPtr.Zero) break;
                if (m.RegionSize == 0) break;
                ulong size = m.RegionSize;
                if (m.BaseAddress + size > end) size = end - m.BaseAddress;
                r.Regions++;
                if (m.State == MEM_FREE)
                {
                    r.Free += size;
                    if (size > r.LargestFree) r.LargestFree = size;
                    if (size >= 1UL << 20) r.FreeBlocks1MB++;
                    if (size >= 64UL << 20) r.FreeOver64MB += size;
                }
                else if (m.Type == MEM_IMAGE)
                {
                    r.Image += size;
                    string n;
                    if (!fileCache.TryGetValue(m.AllocationBase, out n)) { n = FileName(h, m.AllocationBase); fileCache[m.AllocationBase] = n; }
                    Add(r.ImageByModule, n, size);
                }
                else if (m.Type == MEM_MAPPED)
                {
                    r.Mapped += size;
                    if (m.State == MEM_COMMIT) r.MappedCommit += size;
                    string n;
                    if (!fileCache.TryGetValue(m.AllocationBase, out n)) { n = FileName(h, m.AllocationBase); fileCache[m.AllocationBase] = n; }
                    Add(r.MappedByFile, n, size);
                }
                else // private
                {
                    if (m.State == MEM_COMMIT) r.PrivCommit += size; else r.PrivReserve += size;
                    ulong o; privAlloc.TryGetValue(m.AllocationBase, out o); privAlloc[m.AllocationBase] = o + size;
                }
                addr = m.BaseAddress + m.RegionSize;
            }
            foreach (KeyValuePair<ulong, ulong> kv in privAlloc)
            {
                string b = Bucket(kv.Value);
                Add(r.PrivBySize, b, kv.Value);
                int c; r.PrivCountBySize.TryGetValue(b, out c); r.PrivCountBySize[b] = c + 1;
                if (kv.Value >= 64UL << 20) r.BigPrivAllocs.Add(kv.Value);
            }
            r.BigPrivAllocs.Sort(); r.BigPrivAllocs.Reverse();
        }
        finally { CloseHandle(h); }
        return r;
    }
}
'@

function MB([UInt64]$b) { [math]::Round($b / 1MB) }

$csv = Join-Path $OutDir 'memmap.csv'
$details = Join-Path $OutDir 'memmap_details.txt'
if (-not (Test-Path $csv)) {
    'Time,PID,UsedMB,FreeMB,LargestFreeMB,FreeBlocks1MB,ImageMB,MappedMB,PrivCommitMB,PrivReserveMB,Priv64MBplusMB,Regions' |
        Out-File -FilePath $csv -Encoding utf8
}

$since = (Get-Date).AddMinutes(-5)
$p = $null
$waitStart = Get-Date
while (-not $p) {
    if ($ProcessId) { $p = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue }
    else { $p = Get-Process $ProcessName -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -gt $since } | Select-Object -First 1 }
    if (-not $p) {
        if (((Get-Date) - $waitStart).TotalHours -gt $WaitHours) { return }
        Start-Sleep -Seconds 5
    }
}
"=== $($p.ProcessName) PID $($p.Id) started $($p.StartTime.ToString('yyyy-MM-dd HH:mm:ss')) ===" | Out-File -FilePath $details -Append -Encoding utf8

while ($true) {
    $p.Refresh()
    if ($p.HasExited) { "=== PID $($p.Id) exited $(Get-Date -Format HH:mm:ss) ===" | Out-File -FilePath $details -Append -Encoding utf8; break }
    $r = [MemMap]::Scan($p.Id)
    $t = Get-Date -Format HH:mm:ss
    if ($r.Error) { "$t error: $($r.Error)" | Out-File -FilePath $details -Append -Encoding utf8 }
    else {
        $big = 0; foreach ($b in $r.BigPrivAllocs) { $big += $b }
        $used = 4096 - (MB $r.Free) - 0  # 4 GB LAA address space, minus first 64 KB (ignored)
        "$t,$($p.Id),$used,$(MB $r.Free),$(MB $r.LargestFree),$($r.FreeBlocks1MB),$(MB $r.Image),$(MB $r.Mapped),$(MB $r.PrivCommit),$(MB $r.PrivReserve),$(MB $big),$($r.Regions)" |
            Out-File -FilePath $csv -Append -Encoding utf8

        $lines = @("--- $t  used $used MB, free $(MB $r.Free) MB (largest block $(MB $r.LargestFree) MB, blocks>=1MB: $($r.FreeBlocks1MB)), regions $($r.Regions)")
        $lines += "    image $(MB $r.Image) MB | mapped $(MB $r.Mapped) MB (committed $(MB $r.MappedCommit)) | private committed $(MB $r.PrivCommit) MB, reserved $(MB $r.PrivReserve) MB"
        $lines += '    private allocations by size: ' + (($r.PrivBySize.GetEnumerator() | Sort-Object Value -Descending | ForEach-Object { "$($_.Key) $(MB $_.Value) MB x$($r.PrivCountBySize[$_.Key])" }) -join '; ')
        $lines += '    private allocations >=64MB: ' + (($r.BigPrivAllocs | ForEach-Object { MB $_ }) -join ', ')
        $lines += '    top mapped files: ' + (($r.MappedByFile.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 12 | ForEach-Object { "$($_.Key) $(MB $_.Value)" }) -join '; ')
        $lines += '    top modules: ' + (($r.ImageByModule.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 15 | ForEach-Object { "$($_.Key) $(MB $_.Value)" }) -join '; ')
        $lines | Out-File -FilePath $details -Append -Encoding utf8
    }
    if ($Once) { break }
    for ($i = 0; $i -lt $IntervalSec; $i += 5) { Start-Sleep -Seconds 5; $p.Refresh(); if ($p.HasExited) { break } }
}
