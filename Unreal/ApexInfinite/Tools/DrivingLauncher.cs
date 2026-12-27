// Build from the repository root using the Windows .NET Framework compiler:
// & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /optimize+ /reference:System.Management.dll /reference:System.Windows.Forms.dll /out:output\DrivingLauncher.exe Unreal\ApexInfinite\Tools\DrivingLauncher.cs
// Shortcut arguments: "<UnrealEditor.exe>" "<ApexInfinite.uproject>" -game ...
// or "<packaged game's Binaries\Win64\ApexInfinite.exe>" ...
// Use --check before the executable to validate paths without starting a game.
using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Management;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

internal static class DrivingLauncher
{
    [DllImport("user32.dll")] private static extern bool IsIconic(IntPtr window);
    [DllImport("user32.dll")] private static extern bool ShowWindowAsync(IntPtr window, int command);
    [DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr CommandLineToArgvW(string line, out int count);
    [DllImport("kernel32.dll")] private static extern IntPtr LocalFree(IntPtr memory);

    private static readonly StringComparer IgnoreCase = StringComparer.OrdinalIgnoreCase;

    private static string[] SplitCommand(string line)
    {
        int count;
        IntPtr list = CommandLineToArgvW(line, out count);
        if (list == IntPtr.Zero) throw new InvalidOperationException("Invalid Windows command line.");
        try
        {
            var values = new string[count];
            for (int i = 0; i < count; i++)
                values[i] = Marshal.PtrToStringUni(Marshal.ReadIntPtr(list, i * IntPtr.Size));
            return values;
        }
        finally { LocalFree(list); }
    }

    // The input paths are full paths to files. Keep UE's original quoting
    // for every game flag, including -Key="path with spaces" and DDC graphs.
    private static string GameArguments(string command)
    {
        int i = 0;
        for (int token = 0; token < 2; token++)
        {
            while (i < command.Length && char.IsWhiteSpace(command[i])) i++;
            bool quoted = false;
            while (i < command.Length && (quoted || !char.IsWhiteSpace(command[i])))
                if (command[i++] == '"') quoted = !quoted;
        }
        return command.Substring(i).TrimStart();
    }

    private static bool IsGameSession(string line, string project)
    {
        if (String.IsNullOrEmpty(line)) return false;
        var args = SplitCommand(line);
        string[] automation = { "-unattended", "-renderoffscreen", "-nullrhi", "-testexit", "-execcmds", "-run" };
        if (args.Any(a => automation.Contains(a.Split('=')[0], IgnoreCase))) return false;
        return project == null || (args.Contains("-game", IgnoreCase) &&
            args.Any(a => IgnoreCase.Equals(a.Replace('/', '\\'), project)));
    }

    private static bool ActivateExisting(string exe, string project)
    {
        // A cold launch needs no WMI query. When UE is open, distinguish the
        // actual game from editing, commandlets and the test suite.
        int session = Process.GetCurrentProcess().SessionId;
        foreach (Process process in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(exe)))
        using (process)
        {
            try
            {
                if (process.SessionId != session) continue;
                using (var info = new ManagementObject("Win32_Process.Handle='" + process.Id + "'"))
                {
                    if (!IgnoreCase.Equals(info["ExecutablePath"] as string, exe) ||
                        !IsGameSession(info["CommandLine"] as string, project)) continue;
                }
                var window = process.MainWindowHandle;
                // A newly started renderer might still be creating its window.
                if (window != IntPtr.Zero)
                {
                    if (IsIconic(window)) ShowWindowAsync(window, 9); // SW_RESTORE
                    SetForegroundWindow(window);
                }
                if (!process.HasExited) return true;
            }
            catch (InvalidOperationException) { if (!process.HasExited) throw; }
            catch (ManagementException e) { if (e.ErrorCode != ManagementStatus.NotFound) throw; }
        }
        return false;
    }

    [STAThread]
    private static int Main(string[] args)
    {
        bool check = args.Length > 0 && args[0] == "--check";
        if (check) args = args.Skip(1).ToArray();
        try
        {
            if (args.Length < 1 || !Path.IsPathRooted(args[0]) || !File.Exists(args[0]))
                throw new FileNotFoundException("Cannot find the game executable. Check the shortcut.");
            string exe = Path.GetFullPath(args[0]);
            string name = Path.GetFileName(exe);
            string project = null;
            if (IgnoreCase.Equals(name, "UnrealEditor.exe"))
            {
                if (args.Length < 3 || !args.Contains("-game", IgnoreCase) ||
                    !IgnoreCase.Equals(Path.GetFileName(args[1]), "ApexInfinite.uproject") ||
                    !Path.IsPathRooted(args[1]) || !File.Exists(args[1]))
                    throw new FileNotFoundException("Expected ApexInfinite.uproject and -game.");
                project = Path.GetFullPath(args[1]);
            }
            else if (!IgnoreCase.Equals(name, "ApexInfinite.exe") &&
                     !IgnoreCase.Equals(name, "ApexInfinite-Win64-Shipping.exe"))
                throw new ArgumentException("Expected the Apex Infinite game executable.");
            if (check) return 0;

            using (var guard = new Mutex(false, @"Local\ApexInfinite.DrivingLaunch"))
            {
                try { if (!guard.WaitOne(2500)) return 0; }
                catch (AbandonedMutexException) { /* The previous launcher exited. */ }
                try
                {
                    if (ActivateExisting(exe, project)) return 0;
                    var start = new ProcessStartInfo(exe, GameArguments(Environment.CommandLine)) {
                        UseShellExecute = false, CreateNoWindow = true,
                        WorkingDirectory = Path.GetDirectoryName(project ?? exe)
                    };
                    // UE 5.9 TargetPlatformManagerModule checks this before
                    // running UBT's platform SDK probe. Set it only on the
                    // game process, leaving editor/build tools and saves alone.
                    if (project != null) start.EnvironmentVariables["UE_SKIP_UBT_SDK_SETUP"] = "1";
                    using (Process.Start(start)) { }
                }
                finally { guard.ReleaseMutex(); }
            }
            return 0;
        }
        catch (Exception e)
        {
            if (!check) MessageBox.Show(e.Message, "Apex Infinite", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}
