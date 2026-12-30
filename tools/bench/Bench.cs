// The benchmark of OverRosa: one portable program (docs/bench.md).
//
// It starts the real game server and the real client, makes the test mods itself, runs the tests at the limits of
// src/common/content_limits.h, and writes a log with the numbers. With no argument it shows a small window. With
// arguments it runs in the console and exits with 0 when every test passes.
//
// Build: tools\bench\build.bat. It uses the C# compiler of .NET Framework 4, which is part of Windows (the same as the
// launcher). C# 5 only: no $"" strings, no ?. operator.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace OverRosaBench
{
    // The numbers of one run: how many files of each kind the mod brings.
    class Counts
    {
        public int Items, Sounds, Textures, Models;
        public int ModelVerts = 8;

        public override string ToString()
        {
            return "items=" + Items + " sounds=" + Sounds + " textures=" + Textures + " models=" + Models + " model_verts=" + ModelVerts;
        }
    }

    class Settings
    {
        public Counts Limits = new Counts();      // the counts of the test "limits"
        public bool OwnCounts;                    // the user gave the counts: the test "limits" uses them
        public int Seconds = 10;
        public string Out = "";
        public string Game = "";
        public string ServerExe = "";
        public string ClientExe = "";
        public bool Headless;
        public int TimeoutSeconds = 600;
    }

    // The values of "#define NAME number" in content_limits.h.
    class Header
    {
        public Dictionary<string, int> Values = new Dictionary<string, int>();
        public string Path = "";

        public static Header Find(string folder)
        {
            string[] candidates = new string[] {
                System.IO.Path.Combine(folder, "content_limits.h"),
                System.IO.Path.GetFullPath(System.IO.Path.Combine(folder, "..\\..\\src\\common\\content_limits.h")),
                System.IO.Path.GetFullPath(System.IO.Path.Combine(folder, "..\\src\\common\\content_limits.h")) };
            foreach (string candidate in candidates)
            {
                if (!File.Exists(candidate)) continue;
                Header header = new Header();
                header.Path = candidate;
                foreach (Match m in Regex.Matches(File.ReadAllText(candidate), @"^#define\s+(CONTENT_\w+)\s+(\d+)", RegexOptions.Multiline))
                    header.Values[m.Groups[1].Value] = int.Parse(m.Groups[2].Value, CultureInfo.InvariantCulture);
                return header;
            }
            throw new InvalidOperationException("content_limits.h is not next to the program or in src\\common");
        }

        public int Get(string name)
        {
            int value;
            if (!Values.TryGetValue(name, out value)) throw new InvalidOperationException(name + " is not in " + Path);
            return value;
        }

        // The most that each kind can hold: the free numbers of its table, and never more than a registry holds.
        public Counts Defaults()
        {
            Counts c = new Counts();
            int registry = Get("CONTENT_REGISTRY_MAX");
            c.Items = Get("CONTENT_ITEM_TYPES") - Get("CONTENT_ITEM_TYPES_BASE");
            c.Sounds = Math.Min(registry, Get("CONTENT_SOUND_TABLE") - Get("CONTENT_SOUND_FIRST"));
            c.Textures = Math.Min(registry, Get("CONTENT_TEXTURE_END") - Get("CONTENT_TEXTURE_FIRST"));
            c.Models = Math.Min(registry, Get("CONTENT_MODEL_TABLE") - Get("CONTENT_MODEL_FIRST"));
            return c;
        }
    }

    // The files of the test mods. Every file is valid for the rules of media_check.c.
    static class ModMaker
    {
        static uint[] crcTable;

        static uint Crc32(byte[] data, int start, int count)
        {
            if (crcTable == null)
            {
                crcTable = new uint[256];
                for (uint n = 0; n < 256; n++)
                {
                    uint c = n;
                    for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                    crcTable[n] = c;
                }
            }
            uint crc = 0xFFFFFFFFu;
            for (int i = start; i < start + count; i++) crc = crcTable[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
            return crc ^ 0xFFFFFFFFu;
        }

        static void Be(Stream s, uint value)
        {
            s.WriteByte((byte)(value >> 24)); s.WriteByte((byte)(value >> 16)); s.WriteByte((byte)(value >> 8)); s.WriteByte((byte)value);
        }

        static void PngChunk(Stream s, string kind, byte[] body)
        {
            byte[] block = new byte[4 + body.Length];
            Encoding.ASCII.GetBytes(kind, 0, 4, block, 0);
            Array.Copy(body, 0, block, 4, body.Length);
            Be(s, (uint)body.Length);
            s.Write(block, 0, block.Length);
            Be(s, Crc32(block, 0, block.Length));
        }

        // A 16 by 16 picture. The colour follows the number, so each file has its own hash.
        public static byte[] Png(int number)
        {
            const int size = 16;
            byte[] rows = new byte[(1 + size * 3) * size];
            for (int y = 0; y < size; y++)
            {
                int at = y * (1 + size * 3);
                rows[at] = 0;
                for (int x = 0; x < size; x++)
                {
                    rows[at + 1 + x * 3] = (byte)(number * 7);
                    rows[at + 2 + x * 3] = (byte)(number / 3 + x * 8);
                    rows[at + 3 + x * 3] = (byte)(number / 251 + y * 8);
                }
            }
            MemoryStream deflated = new MemoryStream();
            using (DeflateStream z = new DeflateStream(deflated, CompressionMode.Compress, true)) z.Write(rows, 0, rows.Length);
            uint a = 1, b = 0;
            foreach (byte v in rows) { a = (a + v) % 65521; b = (b + a) % 65521; }
            MemoryStream idat = new MemoryStream();
            idat.WriteByte(0x78); idat.WriteByte(0x01);
            idat.Write(deflated.GetBuffer(), 0, (int)deflated.Length);
            Be(idat, (b << 16) | a);
            MemoryStream png = new MemoryStream();
            byte[] signature = new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
            png.Write(signature, 0, signature.Length);
            MemoryStream ihdr = new MemoryStream();
            Be(ihdr, size); Be(ihdr, size);
            ihdr.WriteByte(8); ihdr.WriteByte(2); ihdr.WriteByte(0); ihdr.WriteByte(0); ihdr.WriteByte(0);
            PngChunk(png, "IHDR", ihdr.ToArray());
            PngChunk(png, "IDAT", idat.ToArray());
            PngChunk(png, "IEND", new byte[0]);
            return png.ToArray();
        }

        // A short sound of silence (16 bit, mono, 22050 Hz). One sample follows the number, so each file is its own.
        public static byte[] Wav(int number)
        {
            const int samples = 1102;
            MemoryStream m = new MemoryStream();
            BinaryWriter w = new BinaryWriter(m);
            w.Write(Encoding.ASCII.GetBytes("RIFF")); w.Write(36 + samples * 2);
            w.Write(Encoding.ASCII.GetBytes("WAVEfmt ")); w.Write(16); w.Write((short)1); w.Write((short)1);
            w.Write(22050); w.Write(44100); w.Write((short)2); w.Write((short)16);
            w.Write(Encoding.ASCII.GetBytes("data")); w.Write(samples * 2);
            for (int i = 0; i < samples; i++) w.Write((short)(i == 0 ? number : 0));
            w.Flush();
            return m.ToArray();
        }

        // A model of the format CSM version 2: "verts" points on a ring and "verts" triangles of a fan around it.
        public static byte[] Csm(int number, int verts)
        {
            if (verts < 3) verts = 3;
            MemoryStream m = new MemoryStream();
            BinaryWriter w = new BinaryWriter(m);
            w.Write(Encoding.ASCII.GetBytes("CSMo")); w.Write(2);
            w.Write(Encoding.ASCII.GetBytes("VERT")); w.Write(verts * 12);
            for (int i = 0; i < verts; i++)
            {
                double angle = i * 2.0 * Math.PI / verts;
                w.Write((float)Math.Cos(angle)); w.Write((float)Math.Sin(angle)); w.Write((float)(0.01 * (number % 100)));
            }
            w.Write(Encoding.ASCII.GetBytes("TRIS")); w.Write(verts * 12);
            for (int i = 0; i < verts; i++) { w.Write(i); w.Write((i + 1) % verts); w.Write((i + 2) % verts); }
            w.Write(Encoding.ASCII.GetBytes("TEXC")); w.Write(verts * 24);
            for (int i = 0; i < verts; i++) { w.Write(0f); w.Write(0f); w.Write(1f); w.Write(0f); w.Write(0f); w.Write(1f); }
            w.Flush();
            return m.ToArray();
        }

        public static void Write(string folder, Counts c)
        {
            string mod = Path.Combine(folder, "bench.mod");
            Directory.CreateDirectory(Path.Combine(mod, "sound"));
            Directory.CreateDirectory(Path.Combine(mod, "texture"));
            Directory.CreateDirectory(Path.Combine(mod, "model"));
            File.WriteAllText(Path.Combine(mod, "mod.ini"), "id=bench.mod\nname=Bench\nversion=1.0\nformat=2\nrequired=false\n", Encoding.ASCII);
            for (int i = 0; i < c.Sounds; i++) File.WriteAllBytes(Path.Combine(mod, "sound\\bench_s" + i.ToString("D4") + ".wav"), Wav(i));
            for (int i = 0; i < c.Textures; i++) File.WriteAllBytes(Path.Combine(mod, "texture\\bench_t" + i.ToString("D4") + ".png"), Png(i));
            for (int i = 0; i < c.Models; i++) File.WriteAllBytes(Path.Combine(mod, "model\\bench_m" + i.ToString("D4") + ".csm"), Csm(i, c.ModelVerts));
        }
    }

    // The numbers of one process while it runs.
    class ProcessWatch
    {
        public double PeakPrivateMb, PeakWorkingMb;
        public TimeSpan Cpu;
        Process process;
        Thread thread;
        volatile bool stop;

        public ProcessWatch(Process p)
        {
            process = p;
            thread = new Thread(Loop);
            thread.IsBackground = true;
            thread.Start();
        }

        void Loop()
        {
            while (!stop)
            {
                Sample();
                Thread.Sleep(250);
            }
        }

        void Sample()
        {
            try
            {
                process.Refresh();
                if (process.HasExited) return;
                PeakPrivateMb = Math.Max(PeakPrivateMb, process.PrivateMemorySize64 / 1048576.0);
                PeakWorkingMb = Math.Max(PeakWorkingMb, process.WorkingSet64 / 1048576.0);
                Cpu = process.TotalProcessorTime;
            }
            catch (InvalidOperationException) { }
        }

        public void Stop() { stop = true; thread.Join(); Sample(); }
    }

    // One game process with its output in a file.
    class Child
    {
        public Process Process;
        public ProcessWatch Watch;
        StreamWriter log;
        public Stopwatch Clock = Stopwatch.StartNew();

        public static Child Start(string exe, string arguments, string folder, Dictionary<string, string> env, string logPath)
        {
            ProcessStartInfo info = new ProcessStartInfo(exe, arguments);
            info.WorkingDirectory = folder;
            info.UseShellExecute = false;
            info.RedirectStandardOutput = true;
            info.RedirectStandardError = true;
            info.CreateNoWindow = true;
            foreach (KeyValuePair<string, string> pair in env) info.EnvironmentVariables[pair.Key] = pair.Value;
            Child child = new Child();
            child.log = new StreamWriter(logPath, false, Encoding.UTF8);
            child.log.AutoFlush = true;
            child.Process = new Process();
            child.Process.StartInfo = info;
            DataReceivedEventHandler write = delegate(object sender, DataReceivedEventArgs e)
            {
                if (e.Data == null) return;
                lock (child.log) child.log.WriteLine(e.Data);
            };
            child.Process.OutputDataReceived += write;
            child.Process.ErrorDataReceived += write;
            child.Process.Start();
            child.Process.BeginOutputReadLine();
            child.Process.BeginErrorReadLine();
            child.Watch = new ProcessWatch(child.Process);
            return child;
        }

        public void Kill()
        {
            try { if (!Process.HasExited) { Process.Kill(); Process.WaitForExit(10000); } } catch (InvalidOperationException) { }
        }

        public void Close()
        {
            Watch.Stop();
            lock (log) log.Dispose();
        }
    }

    class Check
    {
        public string Name; public bool Ok; public string Detail;
        public Check(string name, bool ok, string detail) { Name = name; Ok = ok; Detail = detail; }
    }

    class TestResult
    {
        public string Name;
        public Counts Counts;
        public List<Check> Checks = new List<Check>();
        public SortedDictionary<string, string> Numbers = new SortedDictionary<string, string>();
        public bool Ok { get { return Checks.All(c => c.Ok); } }
    }

    static class Machine
    {
        [StructLayout(LayoutKind.Sequential)]
        struct MemoryStatus
        {
            public uint Length, Load;
            public ulong TotalPhys, AvailPhys, TotalPage, AvailPage, TotalVirtual, AvailVirtual;
        }

        [DllImport("kernel32.dll")]
        static extern bool GlobalMemoryStatusEx(ref MemoryStatus status);

        static string Reg(string key, string name)
        {
            try
            {
                object value = Registry.GetValue(key, name, null);
                return value == null ? "unknown" : value.ToString().Trim();
            }
            catch (Exception) { return "unknown"; }
        }

        public static string Describe()
        {
            MemoryStatus status = new MemoryStatus();
            status.Length = (uint)Marshal.SizeOf(typeof(MemoryStatus));
            GlobalMemoryStatusEx(ref status);
            StringBuilder s = new StringBuilder();
            s.AppendLine("cpu=" + Reg("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString"));
            s.AppendLine("logical_processors=" + Environment.ProcessorCount);
            s.AppendLine("ram_mb=" + (status.TotalPhys / 1048576));
            s.AppendLine("os=" + Reg("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "ProductName") + " build " +
                         Reg("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "CurrentBuild"));
            s.AppendLine("gpu=" + Reg("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0000", "DriverDesc"));
            return s.ToString();
        }
    }

    class Runner
    {
        const int ServerPort = 27584;   // the port that the client uses for the Direct IP field
        const string ServerName = "BenchServer";

        int runNumber;
        readonly Settings settings;
        readonly Header header;
        readonly string home;
        readonly Action<string> say;

        public Runner(Settings settings, Header header, string home, Action<string> say)
        {
            this.settings = settings; this.header = header; this.home = home; this.say = say;
        }

        // The folder of the game data: the option, a folder "game" next to the program, or the folder of the repository.
        public string FindGame()
        {
            List<string> candidates = new List<string>();
            if (settings.Game.Length > 0) candidates.Add(settings.Game);
            candidates.Add(Path.Combine(home, "game"));
            candidates.Add(Path.GetFullPath(Path.Combine(home, "..\\client_test")));
            foreach (string c in candidates)
                if (File.Exists(Path.Combine(c, "data\\city.sbc")) && Directory.Exists(Path.Combine(c, "data\\block"))) return c;
            throw new InvalidOperationException("no game data: use --game <folder> (it holds data\\city.sbc) or put the folder game next to the program");
        }

        string FindExe(string option, params string[] names)
        {
            if (option.Length > 0) { if (File.Exists(option)) return Path.GetFullPath(option); throw new InvalidOperationException("missing " + option); }
            foreach (string name in names)
            {
                string at = Path.Combine(home, name);
                if (File.Exists(at)) return at;
            }
            throw new InvalidOperationException("missing " + names[0] + " next to the program");
        }

        static void CopyFolder(string from, string to, string skip)
        {
            Directory.CreateDirectory(to);
            foreach (string file in Directory.GetFiles(from)) File.Copy(file, Path.Combine(to, Path.GetFileName(file)), true);
            foreach (string dir in Directory.GetDirectories(from))
            {
                if (skip != null && string.Equals(Path.GetFileName(dir), skip, StringComparison.OrdinalIgnoreCase)) continue;
                CopyFolder(dir, Path.Combine(to, Path.GetFileName(dir)), null);
            }
        }

        public TestResult Run(string name, Counts counts, string work)
        {
            TestResult result = new TestResult();
            result.Name = name;
            result.Counts = counts;
            say("test " + name + ": " + counts);
            string game = FindGame();
            string serverExe = FindExe(settings.ServerExe, "opensubrosa_server.exe");
            string clientExe = FindExe(settings.ClientExe, "overrosa_client_native_smoke.exe");

            // The smoke driver of the client takes a capture path of at most 90 characters, so the folders have short names.
            string run = Path.Combine(work, "t" + (++runNumber));
            if (Directory.Exists(run)) Directory.Delete(run, true);
            string serverDir = Path.Combine(run, "server"), clientDir = Path.Combine(run, "client");
            Directory.CreateDirectory(serverDir);
            CopyFolder(game, clientDir, "overrosa");
            File.Copy(serverExe, Path.Combine(serverDir, Path.GetFileName(serverExe)));
            foreach (string folder in new string[] { "block", "building", "texture", "weapon" })
                CopyFolder(Path.Combine(game, "data\\" + folder), Path.Combine(serverDir, "data\\" + folder), null);
            File.Copy(Path.Combine(game, "data\\city.sbc"), Path.Combine(serverDir, "data\\city.sbc"));
            byte[] secret = new byte[8];
            new Random().NextBytes(secret);
            File.WriteAllText(Path.Combine(serverDir, "config.txt"),
                "servername=" + ServerName + "\nserverpassword=" + BitConverter.ToString(secret).Replace("-", "") + "\nport=" + ServerPort +
                "\nservermaxbytespersecond=100000\ngametype=3\nmaxnumofplayers=16\nroundtime=7\nsetcpuaffinity=0\n", Encoding.ASCII);
            ModMaker.Write(Path.Combine(serverDir, "overrosa\\mods"), counts);

            Dictionary<string, string> serverEnv = new Dictionary<string, string>();
            serverEnv["SV_STATUS_MS"] = "5000";
            string serverLog = Path.Combine(run, "server.log");
            Child server = Child.Start(Path.Combine(serverDir, Path.GetFileName(serverExe)), "", serverDir, serverEnv, serverLog);
            Child client = null;
            try
            {
                if (!WaitFor(serverLog, "Server started on port", 60, server))
                {
                    result.Checks.Add(new Check("server_start", false, "the server did not start (see " + serverLog + ")"));
                    return result;
                }
                Thread.Sleep(2000);
                string clientOut = Path.Combine(run, "o");
                if (clientOut.Length > 80) throw new InvalidOperationException("the folder of the program is too deep (the client takes a path of 90 characters at most): " + clientOut);
                Directory.CreateDirectory(clientOut);
                Dictionary<string, string> env = new Dictionary<string, string>();
                env["SR_SMOKE"] = "bench";
                env["SR_SMOKE_OUTPUT"] = clientOut;
                env["SR_SMOKE_JOIN"] = "127.0.0.1";
                env["SR_SMOKE_SERVER_NAME"] = ServerName;
                env["SR_BENCH_SECONDS"] = settings.Seconds.ToString(CultureInfo.InvariantCulture);
                if (settings.Headless) env["SR_SMOKE_HIDDEN"] = "1";
                string clientLog = Path.Combine(run, "client.log");
                client = Child.Start(Path.GetFullPath(clientExe), "--run", clientDir, env, clientLog);
                bool finished = client.Process.WaitForExit(settings.TimeoutSeconds * 1000);
                if (!finished) client.Kill();
                string text = ReadAll(clientLog);
                Evaluate(result, counts, text, finished, client, server, serverLog);
            }
            finally
            {
                if (client != null) { client.Kill(); client.Close(); }
                server.Kill();
                server.Close();
            }
            return result;
        }

        static string ReadAll(string path)
        {
            using (FileStream f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            using (StreamReader r = new StreamReader(f)) return r.ReadToEnd();
        }

        static bool WaitFor(string path, string text, int seconds, Child child)
        {
            Stopwatch clock = Stopwatch.StartNew();
            while (clock.Elapsed.TotalSeconds < seconds && !child.Process.HasExited)
            {
                try { if (ReadAll(path).Contains(text)) return true; } catch (IOException) { }
                Thread.Sleep(250);
            }
            return false;
        }

        void Evaluate(TestResult result, Counts counts, string clientText, bool finished, Child client, Child server, string serverLog)
        {
            Dictionary<string, double> bench = new Dictionary<string, double>();
            foreach (Match m in Regex.Matches(clientText, @"^BENCH (\w+) (-?[\d.]+)\s*$", RegexOptions.Multiline))
                bench[m.Groups[1].Value] = double.Parse(m.Groups[2].Value, CultureInfo.InvariantCulture);
            bool crashed = clientText.Contains("CRASH code=");
            bool passed = clientText.Contains("SMOKE PASS bench");
            string reason = "";
            Match fail = Regex.Match(clientText, @"^SMOKE (FAIL|TIMEOUT) .*$", RegexOptions.Multiline);
            if (fail.Success) reason = fail.Value.Trim();
            result.Checks.Add(new Check("client_finished", finished, finished ? "" : "the client ran longer than " + settings.TimeoutSeconds + " seconds"));
            result.Checks.Add(new Check("client_no_crash", !crashed, crashed ? Regex.Match(clientText, @"^CRASH code=.*$", RegexOptions.Multiline).Value.Trim() : ""));
            result.Checks.Add(new Check("client_joined_and_ran", passed, passed ? "" : reason));
            result.Checks.Add(new Check("server_alive", !server.Process.HasExited, server.Process.HasExited ? "the server stopped" : ""));
            CheckRegistered(result, "sounds", counts.Sounds, bench, "registered_kind0");
            CheckRegistered(result, "textures", counts.Textures, bench, "registered_kind1");
            CheckRegistered(result, "models", counts.Models, bench, "registered_kind2");
            if (counts.Items > 0)
                result.Checks.Add(new Check("items", true, "not tested: no mod can add an item before slice S3; the table of " +
                                            header.Get("CONTENT_ITEM_TYPES") + " types is in the memory numbers"));

            foreach (KeyValuePair<string, double> pair in bench)
                result.Numbers["client." + pair.Key] = pair.Value.ToString("0.###", CultureInfo.InvariantCulture);
            result.Numbers["client.peak_private_mb"] = client.Watch.PeakPrivateMb.ToString("0.0", CultureInfo.InvariantCulture);
            result.Numbers["client.peak_working_set_mb"] = client.Watch.PeakWorkingMb.ToString("0.0", CultureInfo.InvariantCulture);
            result.Numbers["server.peak_private_mb"] = server.Watch.PeakPrivateMb.ToString("0.0", CultureInfo.InvariantCulture);
            result.Numbers["server.peak_working_set_mb"] = server.Watch.PeakWorkingMb.ToString("0.0", CultureInfo.InvariantCulture);
            ServerTicks(result, serverLog);
        }

        static void CheckRegistered(TestResult result, string kind, int wanted, Dictionary<string, double> bench, string key)
        {
            double got;
            if (!bench.TryGetValue(key, out got)) got = -1;
            bool ok = wanted == 0 || (int)got == wanted;
            string detail = ok ? "" : "the mod has " + wanted + " " + kind + ", the client holds " + (int)got;
            result.Checks.Add(new Check("registered_" + kind, ok, detail));
        }

        // The status lines of the server: with the client in the game (players 1 or more) and before it (players 0).
        static void ServerTicks(TestResult result, string serverLog)
        {
            double sumWith = 0, maxWith = 0, sumIdle = 0, maxIdle = 0;
            int with = 0, idle = 0;
            foreach (Match m in Regex.Matches(ReadAll(serverLog), @"Server status: ([\d.]+) ticks/s, (\d+) players, \d+ bots, tick (\d+) us on average, (\d+) us at most"))
            {
                double average = double.Parse(m.Groups[3].Value, CultureInfo.InvariantCulture), worst = double.Parse(m.Groups[4].Value, CultureInfo.InvariantCulture);
                if (int.Parse(m.Groups[2].Value) > 0) { sumWith += average; maxWith = Math.Max(maxWith, worst); with++; }
                else { sumIdle += average; maxIdle = Math.Max(maxIdle, worst); idle++; }
            }
            if (with > 0) { result.Numbers["server.tick_avg_us_with_client"] = (sumWith / with).ToString("0", CultureInfo.InvariantCulture); result.Numbers["server.tick_max_us_with_client"] = maxWith.ToString("0", CultureInfo.InvariantCulture); }
            if (idle > 0) { result.Numbers["server.tick_avg_us_idle"] = (sumIdle / idle).ToString("0", CultureInfo.InvariantCulture); result.Numbers["server.tick_max_us_idle"] = maxIdle.ToString("0", CultureInfo.InvariantCulture); }
            result.Checks.Add(new Check("server_ticks_measured", with > 0, with > 0 ? "" : "no status line of the server with a player (run longer than 5 seconds)"));
        }
    }

    static class Report
    {
        public static string Text(Settings s, Header h, string game, List<TestResult> results, DateTime started)
        {
            StringBuilder o = new StringBuilder();
            o.AppendLine("OverRosa benchmark");
            o.AppendLine("started=" + started.ToString("yyyy-MM-dd HH:mm:ss"));
            o.AppendLine();
            o.AppendLine("[machine]");
            o.Append(Machine.Describe());
            o.AppendLine();
            o.AppendLine("[settings]");
            o.AppendLine("limits_file=" + h.Path);
            o.AppendLine("game_data=" + game);
            o.AppendLine("seconds_per_test=" + s.Seconds);
            o.AppendLine("headless=" + s.Headless);
            foreach (string key in new string[] { "CONTENT_ITEM_TYPES", "CONTENT_ITEM_TYPES_BASE", "CONTENT_REGISTRY_MAX", "CONTENT_SOUND_FIRST", "CONTENT_SOUND_TABLE",
                "CONTENT_TEXTURE_FIRST", "CONTENT_TEXTURE_END", "CONTENT_MODEL_FIRST", "CONTENT_MODEL_TABLE", "CONTENT_MODEL_MAX_VERTS", "CONTENT_MODEL_MAX_TRIS" })
                o.AppendLine(key + "=" + h.Get(key));
            bool all = true;
            foreach (TestResult r in results)
            {
                o.AppendLine();
                o.AppendLine("[test " + r.Name + "] " + (r.Ok ? "PASS" : "FAIL"));
                o.AppendLine("counts: " + r.Counts);
                foreach (Check c in r.Checks) o.AppendLine("  " + (c.Ok ? "pass " : "FAIL ") + c.Name + (c.Detail.Length > 0 ? ": " + c.Detail : ""));
                foreach (KeyValuePair<string, string> n in r.Numbers) o.AppendLine("  " + n.Key + "=" + n.Value);
                all &= r.Ok;
            }
            o.AppendLine();
            o.AppendLine("result=" + (all ? "PASS" : "FAIL"));
            return o.ToString();
        }
    }

    static class Cli
    {
        [DllImport("kernel32.dll")]
        static extern bool AttachConsole(int pid);

        public static Settings Parse(string[] args, Header header)
        {
            Settings s = new Settings();
            Counts d = header.Defaults();
            s.Limits = d;
            for (int i = 0; i < args.Length; i++)
            {
                string a = args[i];
                if (a == "--headless") { s.Headless = true; continue; }
                if (i + 1 >= args.Length) throw new ArgumentException("the option " + a + " needs a value");
                string v = args[++i];
                int n;
                switch (a)
                {
                    case "--items": s.Limits.Items = Number(a, v); s.OwnCounts = true; break;
                    case "--sounds": s.Limits.Sounds = Number(a, v); s.OwnCounts = true; break;
                    case "--textures": s.Limits.Textures = Number(a, v); s.OwnCounts = true; break;
                    case "--models": s.Limits.Models = Number(a, v); s.OwnCounts = true; break;
                    case "--model-verts": n = Number(a, v); s.Limits.ModelVerts = Math.Min(n, header.Get("CONTENT_MODEL_MAX_VERTS")); break;
                    case "--seconds": s.Seconds = Math.Max(6, Number(a, v)); break;
                    case "--timeout": s.TimeoutSeconds = Math.Max(60, Number(a, v)); break;
                    case "--out": s.Out = v; break;
                    case "--game": s.Game = v; break;
                    case "--server-exe": s.ServerExe = v; break;
                    case "--client-exe": s.ClientExe = v; break;
                    default: throw new ArgumentException("unknown option " + a);
                }
            }
            return s;
        }

        static int Number(string option, string value)
        {
            int n;
            if (!int.TryParse(value, NumberStyles.None, CultureInfo.InvariantCulture, out n)) throw new ArgumentException("the value of " + option + " is not a number");
            return n;
        }

        public const string Usage =
            "overrosa_bench [--items N] [--sounds N] [--textures N] [--models N] [--model-verts N] [--seconds S] [--out FILE]\n" +
            "               [--game FOLDER] [--server-exe FILE] [--client-exe FILE] [--timeout S] [--headless]\n" +
            "No argument: the window. Without counts: the limits of content_limits.h.";

        public static int Execute(Settings s, Header header, string home, Action<string> say)
        {
            DateTime started = DateTime.Now;
            string work = Path.Combine(home, "work");
            Directory.CreateDirectory(work);
            Runner runner = new Runner(s, header, home, say);
            List<TestResult> results = new List<TestResult>();
            string game = "";
            try
            {
                game = runner.FindGame();
                // A host offers nothing without a file, and the client then shows no consent screen. So the baseline
                // is the smallest offer: one file of each kind.
                Counts least = new Counts();
                least.Sounds = least.Textures = least.Models = 1;
                least.ModelVerts = s.Limits.ModelVerts;
                results.Add(runner.Run("baseline", least, work));
                results.Add(runner.Run(s.OwnCounts ? "counts" : "limits", s.Limits, work));
            }
            catch (Exception e)
            {
                TestResult broken = new TestResult();
                broken.Name = "setup";
                broken.Counts = new Counts();
                broken.Checks.Add(new Check("run", false, e.Message));
                results.Add(broken);
            }
            string text = Report.Text(s, header, game, results, started);
            string path = s.Out.Length > 0 ? s.Out : Path.Combine(home, "bench-" + started.ToString("yyyyMMdd-HHmmss") + ".log");
            File.WriteAllText(path, text, Encoding.UTF8);
            say(text);
            say("log: " + path);
            return results.All(r => r.Ok) ? 0 : 1;
        }

        public static int Run(string[] args)
        {
            AttachConsole(-1);
            string home = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
            try
            {
                if (args.Length == 1 && (args[0] == "--help" || args[0] == "-h")) { Console.WriteLine(Usage); return 0; }
                Header header = Header.Find(home);
                Settings s = Parse(args, header);
                return Execute(s, header, home, delegate(string line) { Console.WriteLine(line); });
            }
            catch (Exception e)
            {
                Console.WriteLine("error: " + e.Message);
                Console.WriteLine(Usage);
                return 2;
            }
        }
    }

    static class Program
    {
        [STAThread]
        static int Main(string[] args)
        {
            if (args.Length > 0) return Cli.Run(args);
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new BenchForm());
            return 0;
        }
    }

    // The window: the counts, the seconds, the game folder, one button and the output.
    class BenchForm : Form
    {
        readonly NumericUpDown items = Field(0), sounds = Field(0), textures = Field(0), models = Field(0), seconds = Field(10);
        readonly TextBox game = new TextBox(), output = new TextBox();
        readonly CheckBox headless = new CheckBox();
        readonly Button start = new Button(), browse = new Button();
        Header header;
        string home;

        static NumericUpDown Field(int value)
        {
            NumericUpDown n = new NumericUpDown();
            n.Minimum = 0; n.Maximum = 100000; n.Value = value; n.Width = 80;
            return n;
        }

        public BenchForm()
        {
            Text = "OverRosa benchmark";
            ClientSize = new Size(640, 460);
            StartPosition = FormStartPosition.CenterScreen;
            home = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
            try
            {
                header = Header.Find(home);
                Counts d = header.Defaults();
                items.Value = d.Items; sounds.Value = d.Sounds; textures.Value = d.Textures; models.Value = d.Models;
            }
            catch (Exception e) { header = null; Load += delegate { Append("error: " + e.Message); }; }
            string[] names = new string[] { "Items", "Sounds", "Textures", "Models", "Seconds" };
            NumericUpDown[] fields = new NumericUpDown[] { items, sounds, textures, models, seconds };
            for (int i = 0; i < names.Length; i++)
            {
                Label l = new Label(); l.Text = names[i]; l.Left = 12 + i * 120; l.Top = 12; l.Width = 100;
                fields[i].Left = 12 + i * 120; fields[i].Top = 32;
                Controls.Add(l); Controls.Add(fields[i]);
            }
            Label g = new Label(); g.Text = "Game"; g.Left = 12; g.Top = 66; g.Width = 60;
            game.Left = 72; game.Top = 62; game.Width = 450;
            browse.Text = "..."; browse.Left = 530; browse.Top = 60; browse.Width = 40;
            browse.Click += delegate
            {
                FolderBrowserDialog dialog = new FolderBrowserDialog();
                if (dialog.ShowDialog() == DialogResult.OK) game.Text = dialog.SelectedPath;
            };
            headless.Text = "Hidden"; headless.Left = 12; headless.Top = 94; headless.Width = 80;
            start.Text = "Start"; start.Left = 540; start.Top = 90; start.Width = 88;
            start.Click += OnStart;
            output.Multiline = true; output.ReadOnly = true; output.ScrollBars = ScrollBars.Both; output.WordWrap = false;
            output.Left = 12; output.Top = 124; output.Width = 616; output.Height = 324;
            output.Font = new Font(FontFamily.GenericMonospace, 8.5f);
            output.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(g); Controls.Add(game); Controls.Add(browse); Controls.Add(headless); Controls.Add(start); Controls.Add(output);
        }

        void Append(string line)
        {
            if (InvokeRequired) { BeginInvoke(new Action<string>(Append), line); return; }
            output.AppendText(line.Replace("\r\n", "\n").Replace("\n", "\r\n") + "\r\n");
        }

        void OnStart(object sender, EventArgs e)
        {
            if (header == null) return;
            Settings s = new Settings();
            s.Limits = new Counts();
            s.Limits.Items = (int)items.Value; s.Limits.Sounds = (int)sounds.Value; s.Limits.Textures = (int)textures.Value; s.Limits.Models = (int)models.Value;
            s.OwnCounts = true;
            s.Seconds = Math.Max(6, (int)seconds.Value);
            s.Game = game.Text.Trim();
            s.Headless = headless.Checked;
            start.Enabled = false;
            output.Clear();
            Thread worker = new Thread(delegate()
            {
                try { Cli.Execute(s, header, home, Append); }
                catch (Exception ex) { Append("error: " + ex.Message); }
                BeginInvoke(new Action(delegate { start.Enabled = true; }));
            });
            worker.IsBackground = true;
            worker.Start();
        }
    }
}
