# What the loader's command loop does with a CodeR.pul, per region, without the game:
#  - "word-by-word": the loader's way of skipping the other call's commands (one word at a time, the rest read as commands)
#  - "whole commands": each command skipped or applied as the linker wrote it
# Lists what the word-by-word way does that no command asks for (stray), and commands it never applies (lost).
param([Parameter(Mandatory = $true)][string]$Pul, [switch]$Details)
$ErrorActionPreference = 'Stop'
$src = @'
using System;
using System.Collections.Generic;
using System.Text;
public static class SimCheck {
    static uint B32(byte[] d, long o) { return (uint)(d[o] << 24 | d[o + 1] << 16 | d[o + 2] << 8 | d[o + 3]); }
    public const uint Text = 0x80400000;
    public static List<string> Sloppy(byte[] d, long start, long end, bool isDol, uint relStart) {
        var ev = new List<string>(); long input = start;
        while (input < end) {
            uint cmdHeader = B32(d, input); input += 4;
            uint cmd = cmdHeader >> 24; uint address = cmdHeader & 0xFFFFFF;
            if (address == 0xFFFFFE) { address = B32(d, input); if (address < relStart && !isDol) continue; else if (address >= relStart && isDol) continue; input += 4; }
            else { if (!isDol) continue; address += Text; }
            switch (cmd) {
                case 1: case 4: case 5: case 6: case 10: case 32: case 33: case 34: case 64: case 65:
                    ev.Add(string.Format("cmd {0} at {1:x8} arg {2:x8}", cmd, address, B32(d, input))); input += 4; break;
                case 35: case 36: case 37: case 38:
                    ev.Add(string.Format("cmd {0} at {1:x8} args {2:x8} {3:x8}", cmd, address, B32(d, input), B32(d, input + 4))); input += 8; break;
                default: break;
            }
        }
        return ev;
    }
    public static string Exact(byte[] d, long start, long end, uint relStart, List<string> dol, List<string> rel) {
        long input = start;
        while (input < end) {
            uint cmdHeader = B32(d, input); input += 4;
            uint cmd = cmdHeader >> 24; uint address = cmdHeader & 0xFFFFFF; bool abs = address == 0xFFFFFE;
            if (abs) { address = B32(d, input); input += 4; } else address += Text;
            int args;
            switch (cmd) { case 1: case 4: case 5: case 6: case 10: case 32: case 33: case 34: case 64: case 65: args = 4; break; case 35: case 36: case 37: case 38: args = 8; break; default: return string.Format("unknown id {0} at stream offset {1}", cmd, input - start); }
            string e = args == 4 ? string.Format("cmd {0} at {1:x8} arg {2:x8}", cmd, address, B32(d, input)) : string.Format("cmd {0} at {1:x8} args {2:x8} {3:x8}", cmd, address, B32(d, input), B32(d, input + 4));
            input += args;
            if (abs && address >= relStart) rel.Add(e); else dol.Add(e);
        }
        return input == end ? "ok" : "overruns the end by " + (input - end);
    }
    static string Diff(List<string> got, List<string> wanted, bool details, out int stray, out int lost) {
        var want = new Dictionary<string, int>(); foreach (var e in wanted) { int n; want.TryGetValue(e, out n); want[e] = n + 1; }
        var sb = new StringBuilder(); stray = 0; lost = 0;
        foreach (var e in got) { int n; if (want.TryGetValue(e, out n) && n > 0) want[e] = n - 1; else { stray++; if (details) sb.AppendFormat("   stray: {0}\n", e); } }
        foreach (var k in want) if (k.Value > 0) { lost += k.Value; if (details) sb.AppendFormat("   LOST:  {0}\n", k.Key); }
        return sb.ToString();
    }
    public static string Run(byte[] file, int region, uint relStart, bool details) {
        long off = 16; for (int i = 0; i < region; i++) off += B32(file, i * 4);
        uint len = B32(file, region * 4);
        var d = new byte[len + 64]; Array.Copy(file, off, d, 0, len);
        long code = B32(d, 0xC), cmds = 32 + code;
        var dol = new List<string>(); var rel = new List<string>();
        string parse = Exact(d, cmds, len, relStart, dol, rel);
        var sb = new StringBuilder();
        sb.AppendFormat("commands as written: {0}; {1} for the first call, {2} for the second\n", parse, dol.Count, rel.Count);
        int stray, lost;
        string t = Diff(Sloppy(d, cmds, len, true, relStart), dol, details, out stray, out lost);
        sb.AppendFormat(" first call, word-by-word:              stray {0}, lost {1}\n{2}", stray, lost, t);
        t = Diff(Sloppy(d, 32, len, false, relStart), rel, details, out stray, out lost);
        sb.AppendFormat(" second call from the code's start:     stray {0}, lost {1}\n{2}", stray, lost, t);
        t = Diff(Sloppy(d, cmds, len, false, relStart), rel, details, out stray, out lost);
        sb.AppendFormat(" second call over the commands alone:   stray {0}, lost {1}\n{2}", stray, lost, t);
        return sb.ToString();
    }
}
'@
if (-not ('SimCheck' -as [type])) { Add-Type -TypeDefinition $src }
$file = [IO.File]::ReadAllBytes($Pul)
$rel = @([Convert]::ToUInt32('80510238', 16), [Convert]::ToUInt32('8050bf50', 16), [Convert]::ToUInt32('8050fc50', 16), [Convert]::ToUInt32('804fe2f0', 16))
$names = 'P', 'E', 'J', 'K'
for ($r = 0; $r -lt 4; $r++) { "== $($names[$r]): " + [SimCheck]::Run($file, $r, $rel[$r], ($Details -and $r -eq 0)) }