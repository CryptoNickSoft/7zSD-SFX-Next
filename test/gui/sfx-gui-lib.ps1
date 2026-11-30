$ErrorActionPreference = 'Stop'

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;

public static class SfxWin
{
    public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h, int id);
    [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int idx);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll", EntryPoint = "SendMessageW", CharSet = CharSet.Unicode)] public static extern IntPtr SendMessageS(IntPtr h, uint msg, IntPtr w, string l);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);

    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }

    public static List<IntPtr> Top(int pid)
    {
        var list = new List<IntPtr>();
        EnumWindows(delegate(IntPtr h, IntPtr l)
        {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == (uint)pid && IsWindowVisible(h)) list.Add(h);
            return true;
        }, IntPtr.Zero);
        return list;
    }

    public static string Cls(IntPtr h)
    {
        var sb = new StringBuilder(256); GetClassName(h, sb, 256); return sb.ToString();
    }

    public static string Txt(IntPtr h)
    {
        var sb = new StringBuilder(2048); GetWindowText(h, sb, 2048); return sb.ToString();
    }

    public static List<IntPtr> Kids(IntPtr h)
    {
        var list = new List<IntPtr>();
        EnumChildWindows(h, delegate(IntPtr c, IntPtr l) { list.Add(c); return true; }, IntPtr.Zero);
        return list;
    }

    public static int Id(IntPtr h) { return GetDlgCtrlID(h); }
    public static int Style(IntPtr h) { return GetWindowLong(h, -16); }
    public static IntPtr Send(IntPtr h, uint m, IntPtr w, IntPtr l) { return SendMessage(h, m, w, l); }
    public static void SetText(IntPtr h, string s) { SendMessageS(h, 0x000C, IntPtr.Zero, s); }
    public static void Click(IntPtr h) { SendMessage(h, 0x00F5, IntPtr.Zero, IntPtr.Zero); }
    public static IntPtr ById(IntPtr h, int id) { return GetDlgItem(h, id); }

    public static string Bounds(IntPtr h)
    {
        RECT r; GetWindowRect(h, out r);
        return string.Format("{0}x{1}", r.Right - r.Left, r.Bottom - r.Top);
    }

    public static bool Shot(IntPtr h, string path)
    {
        RECT r; if (!GetWindowRect(h, out r)) return false;
        int w = Math.Max(1, r.Right - r.Left), ht = Math.Max(1, r.Bottom - r.Top);
        using (var bmp = new Bitmap(w, ht))
        {
            using (var g = Graphics.FromImage(bmp))
            {
                IntPtr hdc = g.GetHdc();
                bool ok = PrintWindow(h, hdc, 2);
                g.ReleaseHdc(hdc);
                if (!ok)
                {
                    hdc = g.GetHdc();
                    ok = PrintWindow(h, hdc, 0);
                    g.ReleaseHdc(hdc);
                }
                if (!ok) return false;
            }
            bmp.Save(path, ImageFormat.Png);
        }
        return true;
    }
}
'@

function Wait-SfxDialog {
    param([int]$ProcessId, [int]$TimeoutMs = 20000)
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $TimeoutMs) {
        foreach ($h in [SfxWin]::Top($ProcessId)) {
            if ([SfxWin]::Cls($h) -eq '#32770') { return $h }
        }
        Start-Sleep -Milliseconds 25
    }
    return [IntPtr]::Zero
}

function Wait-SfxDialogText {
    param([int]$ProcessId, [string]$Expect, [int]$TimeoutMs = 30000)
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $TimeoutMs) {
        foreach ($h in [SfxWin]::Top($ProcessId)) {
            if ([SfxWin]::Cls($h) -ne '#32770') { continue }
            $t = [SfxWin]::ById($h, 1202)
            if ($t -eq [IntPtr]::Zero) { continue }
            if ([SfxWin]::Txt($t) -like "*$Expect*") { return $h }
        }
        Start-Sleep -Milliseconds 25
    }
    return [IntPtr]::Zero
}

function Get-DialogReport {
    param([IntPtr]$Hwnd)
    $kids = @()
    foreach ($k in [SfxWin]::Kids($Hwnd)) {
        $kids += [pscustomobject]@{
            Id    = [SfxWin]::Id($k)
            Class = [SfxWin]::Cls($k)
            Text  = ([SfxWin]::Txt($k) -replace "`r?`n", ' ')
            Style = ('0x{0:X4}' -f [SfxWin]::Style($k))
        }
    }
    [pscustomobject]@{
        Caption = [SfxWin]::Txt($Hwnd)
        Size    = [SfxWin]::Bounds($Hwnd)
        Kids    = $kids
    }
}

function Test-SfxBanner {
    param([IntPtr]$Hwnd)
    $b = [SfxWin]::ById($Hwnd, 3001)
    if ($b -eq [IntPtr]::Zero) {
        return [pscustomobject]@{ Present = $false; BitmapStyle = $false; Image = $false; Note = 'no control 3001' }
    }
    $style = [SfxWin]::Style($b)
    $img = [SfxWin]::Send($b, 0x0173, [IntPtr]::Zero, [IntPtr]::Zero)
    [pscustomobject]@{
        Present     = $true
        BitmapStyle = (($style -band 0x0F) -eq 0x0E)
        Image       = ($img -ne [IntPtr]::Zero)
        Note        = ('style=0x{0:X4} himg=0x{1:X}' -f $style, [long]$img)
    }
}
