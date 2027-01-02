using System;
using System.IO;
using System.IO.Compression;
using System.Diagnostics;
using System.Threading;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Globalization;
using System.Linq;

namespace TS3VR {
public sealed partial class Engine {
    // All keys and expected digests are compile-time data. Never take a name from a save or a mod.

    static readonly object GenerationLock=new object();
    static string cacheSource;
    static Dictionary<string,byte[]> prepared;
    static bool Derived(string key){return Array.IndexOf(Bundle.Derived,key)>=0;}
    Stream Content(string key) {
        if(!Derived(key))return typeof(Engine).Assembly.GetManifestResourceStream(key);
        return new MemoryStream(Prepare(null)[key],false);
    }
    static string Quote(string s){
        Check(!s.Contains("\""),"Invalid path");
        return "\""+s+"\"";
    }
    static int Phase(string root) {
        try {
            int n;
            if(Int32.TryParse(File.ReadAllText(Path.Combine(root,"phase")),out n)&&n>=1&&n<=6)return n;
        }catch{}
        return 0;
    }
    Dictionary<string,byte[]> Prepare(Action<int,string> progress){
        lock(GenerationLock) {
            if(prepared!=null&&Same(Game,cacheSource))return prepared;
            Check(Environment.Is64BitOperatingSystem,Ui.L("Local asset creation needs 64-bit Windows.","Für die lokalen Spielgrafiken ist 64-Bit-Windows erforderlich."));
            string path=Path.Combine(local,"Build-"+Guid.NewGuid().ToString("N"));
            string output=Path.Combine(path,"out");
            Guard(path);
            Check(!Directory.Exists(path)&&!File.Exists(path),"Temporary path is occupied");
            var owned=new List<string>();
            var directories=new HashSet<string>();
            int stage=0;
            try {
                if(progress!=null)progress(1,Ui.L("Preparing local files…","Lokale Dateien vorbereiten …"));
                Directory.CreateDirectory(output);
                Guard(output);
                directories.Add(path);directories.Add(output);
                using(var s=typeof(Engine).Assembly.GetManifestResourceStream("Generator.zip")){
                    Check(s!=null && Digest(s)==Bundle.GeneratorHash,"Generator integrity");
                    s.Position=0;
                    using(var archive=new ZipArchive(s,ZipArchiveMode.Read)){
                        foreach(var entry in archive.Entries){
                            var file=Path.GetFullPath(Path.Combine(path,entry.FullName.Replace('/','\\')));
                            if(!file.StartsWith(path+"\\",StringComparison.OrdinalIgnoreCase)||file.Contains(":\\..")||
                                file.Substring(path.Length).Contains(":")||entry.Length>64000000)throw new InvalidDataException();
                            var parent=Path.GetDirectoryName(file);
                            Directory.CreateDirectory(parent);
                            for(var d=parent;d.Length>path.Length;d=Path.GetDirectoryName(d))directories.Add(d);
                            using(var read=entry.Open())
                            using(var dst=new FileStream(file,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
                                owned.Add(file);read.CopyTo(dst);
                            }
                        }
                    }
                }
                var cfg=new ProcessStartInfo(Path.Combine(path,"python.exe"),
                    "-I -S -B Generate.py "+Quote(Game)+" "+Quote(output)){
                    UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=path,
                    RedirectStandardError=true,RedirectStandardOutput=true
                };
                cfg.EnvironmentVariables["OPENBLAS_NUM_THREADS"]="1";
                cfg.EnvironmentVariables["PATH"]=Environment.SystemDirectory;
                cfg.EnvironmentVariables.Remove("PYTHONPATH");
                cfg.EnvironmentVariables.Remove("PYTHONHOME");
                var steps=new[]{"",Ui.L("Verifying game files…","Spieldateien prüfen …"),
                    Ui.L("Preparing hands…","Hände vorbereiten …"),
                    Ui.L("Preparing symbols…","Symbole vorbereiten …"),
                    Ui.L("Preparing controls…","Bedienflächen vorbereiten …"),
                    Ui.L("Preparing VR options…","VR-Optionen vorbereiten …"),Ui.L("Verifying…","Prüfen …")};
                using(var run=Process.Start(cfg)){
                    try{
                        run.BeginErrorReadLine();run.BeginOutputReadLine();
                        var timer=Stopwatch.StartNew();
                        while(!run.WaitForExit(200)){
                            if(timer.Elapsed.TotalMinutes>10)throw new TimeoutException();
                            int next=Phase(output);
                            if(next>stage){
                                stage=next;
                                if(progress!=null)progress(1+stage*5,steps[stage]);
                            }
                        }
                        stage=Phase(output);
                        if(run.ExitCode!=0||stage!=6)throw new InvalidDataException();
                    }finally{if(!run.HasExited){run.Kill();run.WaitForExit(5000);}}
                }
                var result=new Dictionary<string,byte[]>();
                foreach(string key in Bundle.Derived){
                    var file=Path.Combine(output,Path.GetFileName(key));
                    Guard(file);
                    if(new FileInfo(file).Length>16000000)throw new InvalidDataException();
                    var bytes=File.ReadAllBytes(file);
                    using(var stream=new MemoryStream(bytes)){
                        if(Digest(stream)!=Bundle.Files[key])throw new InvalidDataException();
                    }
                    result.Add(key,bytes);
                }
                cacheSource=Game;prepared=result;
                Note("resources-ok",null);
                return result;
            }catch(Exception err){
                Note("resources-"+stage,err);
                throw new InvalidOperationException(stage==1?
                    Ui.L("The base game resources differ from the tested version. No changes were made.","Die Dateien des Grundspiels weichen von der geprüften Version ab. Es wurde nichts geändert."):
                    Ui.L("Could not prepare local game resources. See setup.log.","Lokale Spielgrafiken konnten nicht vorbereitet werden. Siehe setup.log."),err);
            }finally{
                foreach(var k in Bundle.Derived)owned.Add(Path.Combine(output,Path.GetFileName(k)));
                owned.Add(Path.Combine(output,"phase"));

                foreach(string file in owned)try{File.Delete(file);}catch{}
                foreach(var dir in directories.OrderByDescending(x=>x.Length))ClearEmpty(dir);
                if(Directory.Exists(path))Note("cleanup-pending",null);
            }
        }
    }

    // Only fixed step tokens and numeric HRESULTs. Never include exception text,
    // paths, names from the game, save data or Windows identifiers.
    void Note(string code,Exception ex){
        try {
            var dir=Path.Combine(local,"Logs");
            var file=Path.Combine(dir,"setup.log");
            var oldLog=Path.Combine(dir,"setup.previous.log");
            Guard(file);Guard(oldLog);
            if(File.Exists(Path.Combine(local,"NoLocalLogs")))return;
            Directory.CreateDirectory(dir);
            if(File.Exists(file)&&new FileInfo(file).Length>65536-220){
                if(File.Exists(oldLog))File.Delete(oldLog);
                File.Move(file,oldLog);
            }
            var detail=ex==null?"":" hr="+ex.HResult.ToString("X8");
            string msg=DateTime.UtcNow.ToString("yyyy-MM-ddTHH:mm:ssZ",CultureInfo.InvariantCulture)+
                " setup=0.9.1 lang="+Ui.L("en","de")+" "+code+detail+"\r\n";
            if(code.EndsWith("-start",StringComparison.Ordinal)||code.StartsWith("preflight-",StringComparison.Ordinal)) {
                string xr="unknown",version="unknown";
                try{
                    var json=Environment.GetEnvironmentVariable("XR_RUNTIME_JSON");
                    if(string.IsNullOrWhiteSpace(json))json=Reg(Microsoft.Win32.RegistryHive.LocalMachine,Microsoft.Win32.RegistryView.Registry32,@"SOFTWARE\Khronos\OpenXR\1","ActiveRuntime");
                    xr=File.Exists(json)?"present":"missing";
                    var info=FileVersionInfo.GetVersionInfo(Path.Combine(Bin,verifiedExecutable??"TS3W.exe"));
                    version=info.FileMajorPart+"."+info.FileMinorPart+"."+info.FileBuildPart+"."+info.FilePrivatePart;
                }catch{}
                try{AddSetupEvent(local,"setup=0.9.1 lang="+Ui.L("en","de")+" host windows="+(Environment.Is64BitOperatingSystem?"64":"32")+" xr-x86="+xr+" version="+version);}catch{}
            }
            try{AddSetupEvent(local,"setup=0.9.1 lang="+Ui.L("en","de")+" "+code+detail);}catch{}
            File.AppendAllText(file,msg,Utf8);
        }catch{}
    }
}
}
