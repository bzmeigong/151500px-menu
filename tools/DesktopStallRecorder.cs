using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Diagnostics.Eventing.Reader;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Web.Script.Serialization;
using System.Xml.Linq;

internal static class DesktopStallRecorder
{
    private const int SampleMilliseconds = 2000;
    private const int SegmentBytes = 8 * 1024 * 1024;
    private const int SegmentCount = 4;
    private static readonly UTF8Encoding Utf8 = new UTF8Encoding(false);
    private static readonly JavaScriptSerializer Json = new JavaScriptSerializer();
    private static readonly HashSet<string> Watched = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
        "explorer", "dwm", "ShellExperienceHost", "StartMenuExperienceHost", "ChatGPT", "Codex", "OpenAI.Codex",
        "151500px-menu", "MenuHost", "HotkeyHost", "ControlHost", "Photoshop"
    };
    private static string folder;
    private static int session;

    private static int Main(string[] args)
    {
        try {
            string action = args.Length == 0 ? "start" : args[0].ToLowerInvariant();
            using (Process self = Process.GetCurrentProcess()) session = self.SessionId;
            folder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "151500px-DesktopStallRecorder", "session-" + session);
            if (args.Length > 1) {
                folder = Path.GetFullPath(args[1]);
                if (folder != Path.GetPathRoot(folder)) folder = folder.TrimEnd(Path.DirectorySeparatorChar);
            }
            Directory.CreateDirectory(folder);
            int seconds = args.Length > 2 ? int.Parse(args[2], CultureInfo.InvariantCulture) : 72 * 3600;
            if (seconds < 1 || seconds > 72 * 3600) throw new ArgumentOutOfRangeException("seconds");
            switch (action) {
                case "start": return Start(seconds);
                case "record": return Record(seconds);
                case "stop": return Stop();
                case "report": return Report();
                default: Console.Error.WriteLine("Usage: DesktopStallRecorder.exe [start|stop|report]"); return 2;
            }
        } catch (Exception error) {
            Console.Error.WriteLine(error.Message);
            return 1;
        }
    }

    private static string InstanceName(string suffix)
    {
        using (var sha = System.Security.Cryptography.SHA256.Create()) {
            string identity = Convert.ToBase64String(sha.ComputeHash(Utf8.GetBytes(folder.ToUpperInvariant())))
                .Replace('/', '_').Replace('+', '-');
            return @"Local\151500pxDesktopStallRecorder-" + identity + "-" + suffix;
        }
    }

    private static int Start(int seconds)
    {
        EventWaitHandle existing;
        if (EventWaitHandle.TryOpenExisting(InstanceName("stop"), out existing)) {
            existing.Dispose();
            Console.WriteLine("Recording is already running.");
            return 0;
        }
        string argumentPath = folder.EndsWith("\\", StringComparison.Ordinal) ? folder + "\\" : folder;
        var start = new ProcessStartInfo(typeof(DesktopStallRecorder).Assembly.Location,
            "record \"" + argumentPath + "\" " + seconds) {
            UseShellExecute = false, CreateNoWindow = true
        };
        using (Process child = Process.Start(start)) {
            for (int attempt = 0; attempt < 50; ++attempt) {
                if (EventWaitHandle.TryOpenExisting(InstanceName("ready"), out existing)) {
                    existing.Dispose();
                    Console.WriteLine("Recording started. Logs: " + folder);
                    return 0;
                }
                if (child.HasExited && child.ExitCode != 0) break;
                Thread.Sleep(100);
            }
        }
        Console.Error.WriteLine("Recorder did not confirm startup. See recorder-error.txt in " + folder);
        return 1;
    }

    private static int Stop()
    {
        EventWaitHandle stop;
        if (!EventWaitHandle.TryOpenExisting(InstanceName("stop"), out stop)) {
            Console.WriteLine("Recorder is already stopped.");
            return 0;
        }
        using (stop) stop.Set();
        for (int attempt = 0; attempt < 50; ++attempt) {
            if (!EventWaitHandle.TryOpenExisting(InstanceName("ready"), out stop)) {
                Console.WriteLine("Recording stopped. Logs are available for reporting.");
                return 0;
            }
            stop.Dispose();
            Thread.Sleep(100);
        }
        Console.Error.WriteLine("Stop was requested. Recorder exit has not been confirmed yet.");
        return 1;
    }

    private static int Record(int seconds)
    {
        bool created;
        using (var stop = new EventWaitHandle(false, EventResetMode.ManualReset, InstanceName("stop"), out created)) {
            if (!created) return 0;
            EventWaitHandle ready = null;
            try {
                using (var writer = new Timeline()) {
                    using (Process self = Process.GetCurrentProcess()) self.PriorityClass = ProcessPriorityClass.BelowNormal;
                    writer.Write("start", new { seconds, sample_ms = SampleMilliseconds, session,
                        recorder_pid = Process.GetCurrentProcess().Id, boot_uptime_ms = Native.GetTickCount64() });
                    ready = new EventWaitHandle(true, EventResetMode.ManualReset, InstanceName("ready"));
                    var elapsed = Stopwatch.StartNew();
                    long previous = -1;
                    long nextResources = 0;
                    Native.CpuTimes previousCpu = null;
                    while (!stop.WaitOne(0) && elapsed.Elapsed.TotalSeconds < seconds) {
                        long now = elapsed.ElapsedMilliseconds;
                        writer.Write("windows", SampleWindows(previous < 0 ? 0 : now - previous));
                        previous = now;
                        if (now >= nextResources) {
                            writer.Write("resources", SampleResources(ref previousCpu));
                            nextResources = now + 6000;
                        }
                        int wait = Math.Max(0, SampleMilliseconds - (int)(elapsed.ElapsedMilliseconds - now));
                        if (stop.WaitOne(wait)) break;
                    }
                    writer.Write("stop", new { requested = stop.WaitOne(0) });
                }
                return 0;
            } catch (Exception error) {
                File.WriteAllText(Path.Combine(folder, "recorder-error.txt"), error.ToString(), Utf8);
                throw;
            } finally { if (ready != null) ready.Dispose(); }
        }
    }

    private static object SampleWindows(long gap)
    {
        IntPtr shell = Native.GetShellWindow();
        IntPtr taskbar = Native.FindWindow("Shell_TrayWnd", null);
        IntPtr foreground = Native.GetForegroundWindow();
        Native.Point point;
        IntPtr pointed = Native.GetCursorPos(out point) ? Native.WindowFromPoint(point) : IntPtr.Zero;
        IntPtr hitRoot = pointed == IntPtr.Zero ? IntPtr.Zero : Native.GetAncestor(pointed, 2);
        return new {
            gap_ms = gap, shell = Window(shell), shell_probe = Native.Probe(shell),
            taskbar = Window(taskbar), taskbar_probe = Native.Probe(taskbar),
            foreground = Window(foreground), foreground_probe = foreground == shell || foreground == taskbar ? null : Native.Probe(foreground),
            under_pointer = Window(pointed), pointer_root = Window(hitRoot),
            pointer_matches_foreground = hitRoot != IntPtr.Zero && hitRoot == foreground
        };
    }

    private static object Window(IntPtr hwnd)
    {
        if (hwnd == IntPtr.Zero) return null;
        uint pid;
        if (Native.GetWindowThreadProcessId(hwnd, out pid) == 0) return null;
        string process = "";
        try { using (Process p = Process.GetProcessById((int)pid)) process = p.ProcessName; }
        catch (ArgumentException) { }
        catch (System.ComponentModel.Win32Exception) { }
        var kind = new StringBuilder(128);
        Native.GetClassName(hwnd, kind, kind.Capacity);
        IntPtr owner = Native.GetAncestor(hwnd, 3);
        return new { hwnd = hwnd.ToInt64(), pid, process, window_class = kind.ToString(),
            topmost = (Native.GetWindowLong(hwnd, -20) & 8) != 0, root_owner = owner.ToInt64() };
    }

    private static object SampleResources(ref Native.CpuTimes previousCpu)
    {
        Native.CpuTimes cpu = Native.ReadCpu();
        double? usage = cpu == null || previousCpu == null ? (double?)null : cpu.UsageSince(previousCpu);
        previousCpu = cpu;
        var processes = new List<object>();
        foreach (Process p in Process.GetProcesses()) {
            using (p) {
                try {
                    string name = p.ProcessName;
                    if (!Watched.Contains(name) || p.SessionId != session) continue;
                    object detail;
                    try {
                        detail = new { started_utc = Timestamp(p.StartTime), cpu_ms = p.TotalProcessorTime.TotalMilliseconds,
                            private_bytes = p.PrivateMemorySize64, working_set_bytes = p.WorkingSet64 };
                    } catch (System.ComponentModel.Win32Exception) { detail = null; }
                    processes.Add(new { name, pid = p.Id, detail });
                } catch (InvalidOperationException) { }
                catch (System.ComponentModel.Win32Exception) { }
            }
        }
        var memory = new Native.Memory();
        memory.Length = (uint)Marshal.SizeOf(typeof(Native.Memory));
        bool readable = Native.GlobalMemoryStatusEx(ref memory);
        return new { cpu_percent = usage, logical_cpus = Environment.ProcessorCount,
            available_bytes = readable ? memory.Available : (ulong?)null,
            total_bytes = readable ? memory.Total : (ulong?)null,
            monitors = Native.GetSystemMetrics(80), desktop_width = Native.GetSystemMetrics(78),
            desktop_height = Native.GetSystemMetrics(79), processes };
    }

    private static string Timestamp(DateTime value)
    {
        return value.ToUniversalTime().ToString("yyyy-MM-dd'T'HH:mm:ss.fff'Z'", CultureInfo.InvariantCulture);
    }

    private static string Row(string type, object data)
    {
        return Json.Serialize(new { utc = Timestamp(DateTime.UtcNow), type, data });
    }

    private static IEnumerable<string> Segments()
    {
        return Directory.GetFiles(folder, "timeline-*.jsonl")
            .Where(path => Regex.IsMatch(Path.GetFileName(path), @"^timeline-\d{17}-[0-9a-f]{8}\.jsonl$"))
            .OrderBy(path => path, StringComparer.Ordinal);
    }

    private sealed class Timeline : IDisposable
    {
        private StreamWriter output;
        private int bytes;

        public void Write(string type, object data)
        {
            string row = Row(type, data);
            int rowBytes = Utf8.GetByteCount(row) + 2;
            if (output == null || bytes + rowBytes > SegmentBytes) {
                Dispose();
                string name = DateTime.UtcNow.ToString("yyyyMMddHHmmssfff", CultureInfo.InvariantCulture) + "-" +
                    Guid.NewGuid().ToString("N").Substring(0, 8);
                output = new StreamWriter(new FileStream(Path.Combine(folder, "timeline-" + name + ".jsonl"),
                    FileMode.CreateNew, FileAccess.Write, FileShare.ReadWrite | FileShare.Delete), Utf8);
                output.AutoFlush = true;
                bytes = 0;
                var segments = Segments().ToArray();
                foreach (string old in segments.Take(Math.Max(0, segments.Length - SegmentCount))) File.Delete(old);
            }
            output.WriteLine(row);
            bytes += rowBytes;
        }

        public void Dispose() { if (output != null) { output.Dispose(); output = null; } }
    }

    private static int Report()
    {
        DateTime now = DateTime.UtcNow;
        string cutoff = Timestamp(now.AddHours(-2));
        string name = "DesktopStall-" + now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture) + "-" +
            Guid.NewGuid().ToString("N").Substring(0, 6) + ".zip";
        string path = Path.Combine(folder, name);
        using (var stream = new FileStream(path, FileMode.CreateNew))
        using (var archive = new ZipArchive(stream, ZipArchiveMode.Create)) {
            int rows = 0;
            var skipped = new List<string>();
            using (var output = Entry(archive, "timeline.jsonl")) {
                foreach (string file in Segments()) {
                    try {
                        using (var input = new StreamReader(new FileStream(file, FileMode.Open, FileAccess.Read,
                            FileShare.ReadWrite | FileShare.Delete), Utf8)) {
                            string line;
                            const string prefix = "{\"utc\":\"";
                            while ((line = input.ReadLine()) != null) {
                                if (!line.StartsWith(prefix, StringComparison.Ordinal) || !line.EndsWith("}") ||
                                    line.Length <= prefix.Length + cutoff.Length ||
                                    string.CompareOrdinal(line, prefix.Length, cutoff, 0, cutoff.Length) < 0) continue;
                                output.WriteLine(line);
                                ++rows;
                            }
                        }
                    } catch (IOException) { skipped.Add(Path.GetFileName(file)); }
                }
            }
            using (var output = Entry(archive, "windows-events.jsonl")) {
                ReadEvents(output, "Application", "(EventID=1000 or EventID=1001 or EventID=1002)");
                ReadEvents(output, "System", "(Provider[@Name='Display' or @Name='nvlddmkm' or @Name='amdkmdag' or @Name='amdwddmg' or @Name='igfx' or @Name='Microsoft-Windows-DxgKrnl' or @Name='Microsoft-Windows-Power-Troubleshooter'] or EventID=4101 or EventID=6005 or EventID=6006 or EventID=6008 or EventID=41 or EventID=1074)");
                ReadEvents(output, "Microsoft-Windows-Dwm-Core/Operational", "(Level=1 or Level=2 or Level=3)");
            }
            using (var output = Entry(archive, "report.json"))
                output.WriteLine(Json.Serialize(new { collected_utc = Timestamp(now), from_utc = cutoff,
                    local_time = now.ToLocalTime().ToString("o"), session, timeline_rows = rows, skipped_segments = skipped }));
        }
        Console.WriteLine(path);
        return 0;
    }

    private static StreamWriter Entry(ZipArchive archive, string name)
    {
        return new StreamWriter(archive.CreateEntry(name, CompressionLevel.Fastest).Open(), Utf8);
    }

    private static void ReadEvents(TextWriter output, string channel, string filter)
    {
        try {
            var query = new EventLogQuery(channel, PathType.LogName,
                "*[System[" + filter + " and TimeCreated[timediff(@SystemTime) <= 7200000]]]");
            query.ReverseDirection = true;
            using (var reader = new EventLogReader(query)) {
                for (int count = 0; count < 200; ++count) {
                    using (EventRecord row = reader.ReadEvent()) {
                        if (row == null) break;
                        var data = XElement.Parse(row.ToXml()).Descendants().Where(node => node.Name.LocalName == "Data").ToList();
                        var programs = Watched.Where(name => data.Any(node => Regex.IsMatch(node.Value,
                            @"(?:^|[\\/])" + Regex.Escape(name) + @"\.exe$", RegexOptions.IgnoreCase))).ToArray();
                        string eventName = data.Any(node => node.Value == "LiveKernelEvent") ? "LiveKernelEvent" : null;
                        var code = data.FirstOrDefault(node => (string)node.Attribute("Name") == "P1" &&
                            Regex.IsMatch(node.Value, @"^[0-9a-fA-F]{1,8}$"));
                        output.WriteLine(Json.Serialize(new { channel, provider = row.ProviderName, id = row.Id,
                            record_id = row.RecordId, level = row.Level, utc = row.TimeCreated.HasValue ? Timestamp(row.TimeCreated.Value) : null,
                            programs, event_name = eventName, kernel_code = eventName != null && code != null ? code.Value : null }));
                    }
                }
            }
        } catch (EventLogException error) {
            output.WriteLine(Json.Serialize(new { channel, unavailable = error.GetType().Name }));
        } catch (UnauthorizedAccessException) {
            output.WriteLine(Json.Serialize(new { channel, unavailable = "access_denied" }));
        }
    }

    private static class Native
    {
        [StructLayout(LayoutKind.Sequential)] internal struct Point { internal int X, Y; }
        [StructLayout(LayoutKind.Sequential)] internal struct Memory {
            internal uint Length, Load;
            internal ulong Total, Available, TotalPage, AvailablePage, TotalVirtual, AvailableVirtual, Extended;
        }

        internal sealed class CpuTimes
        {
            internal long Idle, Kernel, User;
            internal double? UsageSince(CpuTimes prior) {
                long total = Kernel + User - prior.Kernel - prior.User;
                if (total <= 0) return null;
                return Math.Round(100.0 * Math.Max(0, total - (Idle - prior.Idle)) / total, 2);
            }
        }

        internal static CpuTimes ReadCpu()
        {
            var sample = new CpuTimes();
            return GetSystemTimes(out sample.Idle, out sample.Kernel, out sample.User) ? sample : null;
        }

        internal static object Probe(IntPtr hwnd)
        {
            if (hwnd == IntPtr.Zero) return null;
            UIntPtr result;
            var watch = Stopwatch.StartNew();
            ClearLastError(0);
            bool ok = SendMessageTimeout(hwnd, 0, UIntPtr.Zero, IntPtr.Zero, 0x23, 100, out result) != IntPtr.Zero;
            int error = ok ? 0 : Marshal.GetLastWin32Error();
            string status = ok ? "returned" : error == 1460 ? "timeout" : error == 0 ? "no_response" : "unavailable";
            return new { status, elapsed_ms = Math.Round(watch.Elapsed.TotalMilliseconds, 2), win32_error = error };
        }

        [DllImport("user32.dll")] internal static extern IntPtr GetShellWindow();
        [DllImport("user32.dll")] internal static extern IntPtr GetForegroundWindow();
        [DllImport("user32.dll", CharSet = CharSet.Unicode)] internal static extern IntPtr FindWindow(string name, string title);
        [DllImport("user32.dll")] internal static extern bool GetCursorPos(out Point point);
        [DllImport("user32.dll")] internal static extern IntPtr WindowFromPoint(Point point);
        [DllImport("user32.dll")] internal static extern IntPtr GetAncestor(IntPtr hwnd, uint flag);
        [DllImport("user32.dll")] internal static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
        [DllImport("user32.dll", CharSet = CharSet.Unicode)] internal static extern int GetClassName(IntPtr hwnd, StringBuilder name, int count);
        [DllImport("user32.dll", EntryPoint = "GetWindowLongW")] internal static extern int GetWindowLong(IntPtr hwnd, int index);
        [DllImport("user32.dll")] internal static extern int GetSystemMetrics(int index);
        [DllImport("user32.dll", EntryPoint = "SendMessageTimeoutW", SetLastError = true)] private static extern IntPtr SendMessageTimeout(
            IntPtr hwnd, uint message, UIntPtr wParam, IntPtr lParam, uint flags, uint timeout, out UIntPtr result);
        [DllImport("kernel32.dll", EntryPoint = "SetLastError")] private static extern void ClearLastError(uint error);
        [DllImport("kernel32.dll")] private static extern bool GetSystemTimes(out long idle, out long kernel, out long user);
        [DllImport("kernel32.dll")] internal static extern bool GlobalMemoryStatusEx(ref Memory memory);
        [DllImport("kernel32.dll")] internal static extern ulong GetTickCount64();
    }
}
