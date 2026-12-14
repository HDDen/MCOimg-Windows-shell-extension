using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Principal;
using System.Text;

namespace McoimgShell.Deployment {
    // Used only after explicit interactive consent. No startup code or process
    // termination runs when this source is compiled/loaded.
    public sealed class ShellSession : IDisposable {
        [StructLayout(LayoutKind.Sequential)] struct Luid { public uint Low; public int High; }
        [StructLayout(LayoutKind.Sequential)] struct PrivilegeSet { public uint Count, Control; public Luid Id; public uint Attributes; }
        [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] struct Startup {
            public uint Size; public string Reserved, Desktop, Title;
            public uint X,Y,Width,Height,CharsX,CharsY,Fill,Flags;
            public ushort Show, ReservedSize; public IntPtr ReservedBytes, Input, Output, Error;
        }
        [StructLayout(LayoutKind.Sequential)] struct ProcessInfo { public IntPtr Process, Thread; public uint Id, ThreadId; }
        [DllImport("user32.dll")] static extern IntPtr GetShellWindow();
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint id);
        [DllImport("kernel32.dll", SetLastError=true)] static extern IntPtr OpenProcess(uint access, bool inherit, uint id);
        [DllImport("kernel32.dll", SetLastError=true)] static extern bool CloseHandle(IntPtr handle);
        [DllImport("kernel32.dll", SetLastError=true)] static extern bool ProcessIdToSessionId(uint id, out uint session);
        [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool QueryFullProcessImageNameW(IntPtr process, uint flags, StringBuilder path, ref uint length);
        [DllImport("kernel32.dll", SetLastError=true)] static extern bool TerminateProcess(IntPtr process, uint code);
        [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr handle, uint timeout);
        [DllImport("kernel32.dll", SetLastError=true)] static extern bool GetExitCodeProcess(IntPtr process, out uint code);
        [DllImport("advapi32.dll", SetLastError=true)] static extern bool OpenProcessToken(IntPtr process, uint access, out IntPtr token);
        [DllImport("advapi32.dll", SetLastError=true)] static extern bool DuplicateTokenEx(IntPtr source, uint access, IntPtr attributes, int level, int type, out IntPtr token);
        [DllImport("advapi32.dll", SetLastError=true)] static extern bool GetTokenInformation(IntPtr token, int kind, IntPtr data, uint length, out uint required);
        [DllImport("advapi32.dll")] static extern IntPtr GetSidSubAuthorityCount(IntPtr sid);
        [DllImport("advapi32.dll")] static extern IntPtr GetSidSubAuthority(IntPtr sid, uint index);
        [DllImport("advapi32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool LookupPrivilegeValueW(string system, string name, out Luid id);
        [DllImport("advapi32.dll", SetLastError=true)] static extern bool PrivilegeCheck(IntPtr token, ref PrivilegeSet privileges, out bool enabled);
        [DllImport("userenv.dll", SetLastError=true)] static extern bool CreateEnvironmentBlock(out IntPtr environment, IntPtr token, bool inherit);
        [DllImport("userenv.dll")] static extern bool DestroyEnvironmentBlock(IntPtr environment);
        [DllImport("advapi32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool CreateProcessWithTokenW(
            IntPtr token, uint logonFlags, string application, StringBuilder command, uint flags, IntPtr environment,
            string directory, ref Startup startup, out ProcessInfo process);
        IntPtr token, environment;
        // CreateProcessWithTokenW can also require the two adjustment rights.
        // These are handle access rights; no token groups/privileges are enabled.
        const uint LaunchTokenAccess = 0x0001 | 0x0002 | 0x0008 | 0x0080 | 0x0100;
        public int SessionId { get; private set; }
        public string UserSid { get; private set; }
        ShellSession() { }
        static void Check(bool success) { if (!success) throw new Win32Exception(Marshal.GetLastWin32Error()); }
        static void CheckLaunch(bool success, string stage) {
            if (!success) {
                int error = Marshal.GetLastWin32Error();
                throw new Win32Exception(error, stage + " failed (Win32 " + error + "): " + new Win32Exception(error).Message);
            }
        }
        static string Sid(IntPtr handle) { using (var identity = new WindowsIdentity(handle)) return identity.User.Value; }
        static uint Integrity(IntPtr handle) {
            uint size; GetTokenInformation(handle,25,IntPtr.Zero,0,out size);
            if (size == 0 || size > 65536) throw new InvalidOperationException("Invalid shell token information.");
            IntPtr data = Marshal.AllocHGlobal((int)size);
            try {
                Check(GetTokenInformation(handle,25,data,size,out size));
                IntPtr sid = Marshal.ReadIntPtr(data);
                byte count = Marshal.ReadByte(GetSidSubAuthorityCount(sid));
                if (count == 0) throw new InvalidOperationException("Invalid shell integrity SID.");
                return unchecked((uint)Marshal.ReadInt32(GetSidSubAuthority(sid,(uint)(count-1))));
            } finally { Marshal.FreeHGlobal(data); }
        }
        static void VerifyProcess(IntPtr process, uint id, string expected, string sid, int session) {
            uint actualSession; Check(ProcessIdToSessionId(id,out actualSession));
            if (actualSession != session) throw new InvalidOperationException("Process belongs to another Windows session.");
            var path = new StringBuilder(32768); uint length = (uint)path.Capacity;
            Check(QueryFullProcessImageNameW(process,0,path,ref length));
            if (!String.Equals(Path.GetFileName(path.ToString()),expected + ".exe",StringComparison.OrdinalIgnoreCase))
                throw new InvalidOperationException("Process identity changed.");
            IntPtr handle; Check(OpenProcessToken(process,8,out handle));
            try { if (Sid(handle) != sid) throw new InvalidOperationException("Process belongs to another user."); }
            finally { CloseHandle(handle); }
        }
        public static ShellSession Capture() {
            IntPtr window = GetShellWindow(); uint id;
            if (window == IntPtr.Zero || GetWindowThreadProcessId(window,out id) == 0)
                throw new InvalidOperationException("No desktop Explorer is available to prepare a normal-user restart.");
            var result = new ShellSession();
            using (var current = WindowsIdentity.GetCurrent()) {
                result.UserSid = current.User.Value;
                PrivilegeSet privileges = new PrivilegeSet { Count=1, Control=1, Attributes=2 };
                Check(LookupPrivilegeValueW(null,"SeImpersonatePrivilege",out privileges.Id));
                bool enabled; Check(PrivilegeCheck(current.Token,ref privileges,out enabled));
                if (!enabled) throw new InvalidOperationException("Normal-user Explorer restart privilege is unavailable; processes were not stopped.");
            }
            using (var currentProcess = Process.GetCurrentProcess()) result.SessionId = currentProcess.SessionId;
            IntPtr process = OpenProcess(0x1000,false,id);
            if (process == IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error());
            try {
                VerifyProcess(process,id,"explorer",result.UserSid,result.SessionId);
                IntPtr original; Check(OpenProcessToken(process,10,out original));
                try {
                    uint integrity = Integrity(original);
                    if (integrity < 0x2000 || integrity >= 0x3000) throw new InvalidOperationException("Desktop Explorer must run at normal-user integrity.");
                    Check(DuplicateTokenEx(original,LaunchTokenAccess,IntPtr.Zero,2,1,out result.token));
                } finally { CloseHandle(original); }
                Check(CreateEnvironmentBlock(out result.environment,result.token,false));
                result.ValidateLaunch();
                return result;
            } catch { result.Dispose(); throw; }
            finally { CloseHandle(process); }
        }
        void ValidateLaunch() {
            // Read-only, short-lived launch with exactly the prepared token and
            // environment. Reject launch failures before closing any shell host.
            string windows = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            // /d disables AutoRun; the fixed exit command reads/writes no files
            // and needs no console input/output handles in CREATE_NO_WINDOW.
            string exe = Path.Combine(windows,"System32","cmd.exe");
            Startup startup = new Startup { Size=(uint)Marshal.SizeOf(typeof(Startup)), Desktop="winsta0\\default", Flags=1, Show=0 };
            ProcessInfo process;
            CheckLaunch(CreateProcessWithTokenW(token,0,exe,new StringBuilder("\"" + exe + "\" /d /c exit 0"),0x08000400,environment,windows,ref startup,out process),"Normal-user launch preflight");
            try {
                if (WaitForSingleObject(process.Process,5000) != 0) {
                    Check(TerminateProcess(process.Process,1));
                    throw new InvalidOperationException("Normal-user launch preflight timed out; shell hosts were not stopped.");
                }
                uint code; Check(GetExitCodeProcess(process.Process,out code));
                if (code != 0) throw new InvalidOperationException("Normal-user launch preflight exited with " + code + "; shell hosts were not stopped.");
            } finally { CloseHandle(process.Thread); CloseHandle(process.Process); }
        }
        public void Stop(uint id, string name) {
            name = name.ToLowerInvariant();
            if (name != "explorer" && name != "prevhost") throw new InvalidOperationException("Unsupported process name.");
            IntPtr process = OpenProcess(0x1000 | 0x100000 | 1,false,id);
            if (process == IntPtr.Zero) {
                int error = Marshal.GetLastWin32Error();
                if (error == 87 || error == 1168) return;
                throw new Win32Exception(error);
            }
            try {
                if (WaitForSingleObject(process,0) == 0) return;
                VerifyProcess(process,id,name,UserSid,SessionId);
                Check(TerminateProcess(process,0));
                if (WaitForSingleObject(process,5000) != 0) throw new InvalidOperationException("Shell process did not exit within five seconds.");
            } finally { CloseHandle(process); }
        }
        public void RestoreExplorer() {
            // Windows may already have restarted the desktop automatically.
            if (GetShellWindow() != IntPtr.Zero) return;
            if (token == IntPtr.Zero) throw new InvalidOperationException("Shell restart token was not prepared.");
            string windows = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            string exe = Path.Combine(windows,"explorer.exe");
            Startup startup = new Startup { Size=(uint)Marshal.SizeOf(typeof(Startup)), Desktop="winsta0\\default" };
            ProcessInfo process;
            CheckLaunch(CreateProcessWithTokenW(token,0,exe,new StringBuilder("\"" + exe + "\""),0x400,environment,windows,ref startup,out process),"Explorer restart");
            CloseHandle(process.Thread); CloseHandle(process.Process);
            var elapsed = Stopwatch.StartNew();
            while (GetShellWindow() == IntPtr.Zero && elapsed.ElapsedMilliseconds < 10000) System.Threading.Thread.Sleep(100);
            if (GetShellWindow() == IntPtr.Zero) throw new InvalidOperationException("Explorer started but the desktop shell did not appear within ten seconds.");
        }
        public void Dispose() {
            if (environment != IntPtr.Zero) { DestroyEnvironmentBlock(environment); environment = IntPtr.Zero; }
            if (token != IntPtr.Zero) { CloseHandle(token); token = IntPtr.Zero; }
        }
    }
}
