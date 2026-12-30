// SPDX-License-Identifier: AGPL-3.0-only
// Windows x64 file checks shared by the temporary installer and the removal guard.
using System;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Collections.Generic;
using Microsoft.Win32;
using Microsoft.Win32.SafeHandles;

[assembly: AssemblyCompany("Wiseman")]
[assembly: AssemblyProduct("SuzEQ")]
[assembly: AssemblyTitle("SuzEQ VST3 file checks")]

internal static class Setup
{
    const string Name = "SuzEQ.vst3";
    const string Backups = "SuzEQ Backups";
    const string Module = @"Contents\x86_64-win\SuzEQ.vst3";
    const string Info = @"Contents\Resources\moduleinfo.json";
    const string Legacy = "1F7E0F5678DBBB334B09C285ED9F2785229AFFA643D728DC49864AB620B23D84";
    static readonly StringComparer Equal = StringComparer.OrdinalIgnoreCase;
    static readonly string Current = "B" + Package.Binary + Package.Metadata;
    static string common, vst, target;
    static readonly HashSet<string> users = new HashSet<string>(Equal);

    sealed class Problem : IOException { internal Problem(string text) : base(text) {} }
    static void Require(bool ok, string error) { if (!ok) throw new Problem(error); }

    [StructLayout(LayoutKind.Sequential)]
    struct FileInfoNative {
        internal uint attributes, cl, ch, al, ah, wl, wh, volume, high, low, links, indexHigh, indexLow;
    }
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool GetFileInformationByHandle(SafeFileHandle h, out FileInfoNative info);

    // Check every existing component. Missing descendants are fine on first install.
    static bool Direct(string path)
    {
        string parent = Path.GetDirectoryName(path);
        if (!String.IsNullOrEmpty(parent) && !Direct(parent)) return false;
        try {
            Require((File.GetAttributes(path) & FileAttributes.ReparsePoint) == 0,
                    "Setup cannot use a linked file or folder. Check " + path);
            return true;
        }
        catch (FileNotFoundException) { return false; }
        catch (DirectoryNotFoundException) { return false; }
    }

    static string Hash(string path)
    {
        Require(Direct(path), "A file is missing. Check " + path);
        using (var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.None))
        using (var sha = SHA256.Create()) {
            FileInfoNative info;
            Require(GetFileInformationByHandle(file.SafeFileHandle, out info) && info.links == 1,
                    "Setup cannot replace a linked file. Check " + path);
            return BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "");
        }
    }

    static void Exact(string path, params string[] expected)
    {
        Require(Direct(path), "Incomplete SuzEQ folder. Check " + path);
        var names = new HashSet<string>(expected, StringComparer.Ordinal);
        foreach (var child in Directory.GetFileSystemEntries(path))
            Require(names.Remove(Path.GetFileName(child)), "Unexpected item. Move the entire folder to safety first. Check " + path);
        Require(names.Count == 0, "A required item is missing. Check " + path);
    }

    static string Inspect(string path)
    {
        Require(Direct(path), "SuzEQ is missing. Return to Welcome to check again.");
        if (!Directory.Exists(path)) return "F" + Hash(path);
        Exact(path, "Contents");
        Exact(Path.Combine(path,"Contents"), "x86_64-win","Resources");
        Exact(Path.Combine(path,@"Contents\x86_64-win"), Name);
        Exact(Path.Combine(path,@"Contents\Resources"), "moduleinfo.json");
        return "B" + Hash(Path.Combine(path, Module)) + Hash(Path.Combine(path, Info));
    }

    static string VersionOf(string id)
    {
        if (id == Current) return Package.Number;
        if (id == "F" + Legacy) return "1.0.0";
        foreach (string entry in Package.Known) {
            var fields = entry.Split(' ');
            if (id == "B" + fields[0] + fields[1] && new Version(fields[2]) <= new Version(Package.Number))
                return fields[2];
        }
        throw new Problem("Unknown, modified or newer SuzEQ. Use its matching installer or move the complete copy outside all scan folders.");
    }

    static bool TestBuild(string path)
    {
        string name = Path.GetFileName(path);
        if (name != "SuzEQ 1.1 Test.vst3" && name != "SuzEQ 2.0 Test.vst3") return false;
        string key = Hash(Path.Combine(path, @"Contents\x86_64-win", name)) + Hash(Path.Combine(path, Info));
        return name == "SuzEQ 1.1 Test.vst3"
            ? key == "6240F9E69FD5E980753CD929C26C0CB5E1CD1134835A4E2D6BE613256550EA04AFC3861C4489982D1DE655F62FCC07CC88A7E9A0A03F5B7A855E7D8E8F442A93"
            : key == "6259756B1FF2A20129E645BE2AC75482D53948BCC24634F0BFDFB3B0E6F9588C7E7EB83C6CF1C1C542267F582522F5FE87C26C3032B7AAEAF37FC983D97F455B";
    }

    static void Conflicts(string dir, bool system)
    {
        if (!Direct(dir)) return;
        foreach (string p in Directory.GetFileSystemEntries(dir)) {
            string name = Path.GetFileName(p);
            if (name.EndsWith(".vst3", StringComparison.OrdinalIgnoreCase)) {
                if (name.IndexOf("SuzEQ", StringComparison.OrdinalIgnoreCase) < 0) continue;
                if (system && p == target || TestBuild(p)) continue;
                throw new Problem("Another SuzEQ copy was found. Move it outside the scan folders and retry. Check " + p);
            }
            var attributes = File.GetAttributes(p);
            if ((attributes & FileAttributes.Directory) == 0) continue;
            // Do not follow other products' linked data folders. A redirected
            // scan root, SuzEQ folder or bundle still requires manual review.
            if ((attributes & FileAttributes.ReparsePoint) != 0 &&
                name.IndexOf("SuzEQ", StringComparison.OrdinalIgnoreCase) < 0) continue;
            Conflicts(p, false);
        }
    }

    static string Scan()
    {
        Require(Direct(common), "The Common Files folder is unavailable.");
        foreach (var path in users) Conflicts(path, false);
        Conflicts(vst, true);
        if (!Direct(target)) return "fresh";
        string id = Inspect(target);
        VersionOf(id);
        return id;
    }

    static void Match(string expected)
    {
        Require(Scan() == expected, "The installation changed. Go back to Welcome and check again.");
    }

    static string NewFolder(string parent, string prefix)
    {
        Direct(parent);
        Directory.CreateDirectory(parent);
        Require(Direct(parent), "The destination is unavailable.");
        string dir = Path.Combine(parent, prefix + Guid.NewGuid().ToString("N"));
        Require(!Direct(dir), "This location already exists. Retry setup.");
        Directory.CreateDirectory(dir);
        Require(Direct(dir), "Cannot create a safe folder.");
        return dir;
    }

    static void Move(string from, string to)
    {
        if (Directory.Exists(from)) Directory.Move(from,to);
        else File.Move(from,to);
    }

    // Only remove the exact two-file bundle or the known legacy file.
    // Never delete a directory recursively.
    static void Discard(string path, string id)
    {
        Require(Inspect(path) == id, "File changed. Check " + path);
        if (id[0] == 'F') File.Delete(path);
        else {
            File.Delete(Path.Combine(path,Module));
            File.Delete(Path.Combine(path,Info));
            Directory.Delete(Path.Combine(path,@"Contents\x86_64-win"));
            Directory.Delete(Path.Combine(path,@"Contents\Resources"));
            Directory.Delete(Path.Combine(path,"Contents"));
            Directory.Delete(path);
        }
        Directory.Delete(Path.GetDirectoryName(path));
    }

    static string Hold(string id, bool keep)
    {
        string folder = keep ? NewFolder(Path.Combine(common,Backups),
            VersionOf(id) + " - " + DateTime.UtcNow.ToString("yyyyMMdd-HHmmss") + "-")
            : NewFolder(common, ".suzeq-old-");
        string saved = Path.Combine(folder, Name);
        try {
            Match(id);
            Move(target,saved);
        } catch { Directory.Delete(folder); throw; }
        try {
            Require(Inspect(saved) == id, "The previous copy could not be verified.");
            Match("fresh");
            return saved;
        } catch {
            Restore(saved);
            throw;
        }
    }

    static void Restore(string saved)
    {
        try {
            Require(Direct(saved) && !Direct(target), "Check the recovery copy.");
            Move(saved,target);
            Directory.Delete(Path.GetDirectoryName(saved));
        } catch { throw new Problem("Check the recovery copy at " + saved); }
    }

#if REMOVE
    static void Run(string[] args)
    {
        Require(args.Length == 1 && (args[0]=="check" || args[0]=="remove"), "Use Installed apps to remove SuzEQ.");
        string id = Scan();
        if (id == "fresh") return;
        Require(id==Current, "The installed plug-in changed. Keep it in place.");
        if (args[0]=="remove") Discard(Hold(id,false),id);
    }
#else
    static void WritePart(string stage, string relative, string resource)
    {
        string path = Path.Combine(stage, relative);
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        Direct(Path.GetDirectoryName(path));
        using (var input=typeof(Setup).Assembly.GetManifestResourceStream(resource))
        using (var file=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None)) {
            input.CopyTo(file);
            file.Flush(true);
        }
    }

    static void ClearStage(string stage)
    {
        foreach (var name in new[]{Module,Info,@"Contents\x86_64-win",@"Contents\Resources","Contents",""}) {
            string path=Path.Combine(stage,name);
            if (!Direct(path)) continue;
            if (name==Module || name==Info) File.Delete(path);
            else Directory.Delete(path);
        }
        Directory.Delete(Path.GetDirectoryName(stage));
    }

    static string Apply(string id, bool keep)
    {
        string stage=Path.Combine(NewFolder(common,".suzeq-new-"), Name);
        string saved="";
        bool placed=false;
        try {
            WritePart(stage,Module,"binary");
            WritePart(stage,Info,"metadata");
            Require(Inspect(stage)==Current,"The new bundle did not pass verification. Get a fresh installer.");
            Directory.CreateDirectory(vst);
            Match(id);
            if (id!="fresh") saved=Hold(id,keep);
            // Both names are on the same volume. A file cannot atomically
            // replace a directory, so retain the original through registration.
            Match("fresh");
            Directory.Move(stage,target);
            placed=true;
            Match(Current);
            Directory.Delete(Path.GetDirectoryName(stage));
            return saved;
        } catch {
            if (placed) {
                try { Directory.Move(target,stage); }
                catch { throw new Problem("Cannot undo the change. Check " + target + " and " + saved); }
            }
            if (saved!="") Restore(saved);
            ClearStage(stage);
            throw;
        }
    }

    static void Finish(string id, string saved, bool undo)
    {
        if (id!="fresh") {
            string parent=Path.GetDirectoryName(saved);
            string baseDir=Path.GetDirectoryName(parent);
            string folder=Path.GetFileName(parent);
            bool keep=Equal.Equals(baseDir,Path.Combine(common,Backups));
            string prefix=keep ? VersionOf(id)+" - " : ".suzeq-old-";
            Guid suffix;
            Require(Path.GetFullPath(saved)==saved && Path.GetFileName(saved)==Name &&
                (keep || Equal.Equals(baseDir,common)) && folder.StartsWith(prefix,StringComparison.Ordinal) &&
                folder.Length==prefix.Length+(keep ? 16 : 0)+32 &&
                Guid.TryParseExact(folder.Substring(folder.Length-32),"N",out suffix) && Inspect(saved)==id,
                "Invalid recovery copy. Check " + saved);
            if (!undo) {
                Require(Scan()==Current, "Check the installation and the recovery copy.");
                if (!keep) Discard(saved,id);
                return;
            }
        }
        if (!undo) return;
        Match(Current);
        string pending=Hold(Current,false);
        if (id!="fresh") {
            try { Restore(saved); }
            catch { if (!Direct(target)) Restore(pending); throw; }
        }
        Discard(pending,Current);
    }

    static void Run(string[] args)
    {
        if (args.Length==3 && (args[0]=="finish" || args[0]=="undo")) {
            Finish(args[1],args[2],args[0]=="undo");
            return;
        }
        string id=Scan();
        if (args.Length==1 && args[0]=="scan") {
            string version=id=="fresh" ? "new" : VersionOf(id);
            string action=id=="fresh" ? "Install" : version==Package.Number ? "Reinstall" : "Update";
            File.WriteAllText(Result, id+"\r\n"+action+"\r\n"+version,System.Text.Encoding.UTF8);
            return;
        }
        Require(args.Length==2 && args[1]==id,"The installation changed. Go back to Welcome.");
        Require(id=="fresh" ? args[0]=="fresh" : args[0]=="yes" || args[0]=="no",
                "Choose Yes or No before replacing SuzEQ.");
        string saved=Apply(id,args[0]=="yes");
        try { File.WriteAllText(Result,saved,System.Text.Encoding.UTF8); }
        catch { Finish(id,saved,true); throw; }
    }
#endif

    static readonly string Result=typeof(Setup).Assembly.Location+".txt";
    static void Locations()
    {
        common=Environment.GetFolderPath(Environment.SpecialFolder.CommonProgramFiles);
        string local=Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        Require(Environment.Is64BitProcess && common!="" && local!="","Windows x64 and standard program folders are required.");
        users.Add(Path.Combine(local,@"Programs\Common\VST3"));
        // Over-the-shoulder elevation can change the active account. Check
        // the standard per-user location for other local profiles as well.
        using (var profiles=Registry.LocalMachine.OpenSubKey(@"SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList")) {
            foreach (string sid in profiles.GetSubKeyNames()) {
                if (!sid.StartsWith("S-1-5-21-") && !sid.StartsWith("S-1-12-1-")) continue;
                using (var key=profiles.OpenSubKey(sid)) {
                    var path=key.GetValue("ProfileImagePath") as string;
                    if (!String.IsNullOrEmpty(path) && Path.IsPathRooted(path) && !path.StartsWith(@"\\"))
                        users.Add(Path.Combine(path,@"AppData\Local\Programs\Common\VST3"));
                }
            }
        }
    }

    static int Main(string[] args)
    {
        try {
            Locations();
            vst=Path.Combine(common,"VST3");
            target=Path.Combine(vst,Name);
            Run(args);
            return 0;
        }
#if REMOVE
        catch (Exception) {
#else
        catch (Exception ex) {
            int code=ex.HResult & 65535;
            string message=ex is Problem ? ex.Message :
                (code==32 || code==33) ? "SuzEQ is in use. Close the audio host and try again." :
                "Check folder permissions, free space and open files. Close the host and retry.";
            try { File.WriteAllText(Result,message.Replace('\r',' ').Replace('\n',' '),System.Text.Encoding.UTF8); }
            catch { }
#endif
            return 1;
        }
    }
}
