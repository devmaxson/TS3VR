using System;
using System.IO;
using System.Linq;
using System.Diagnostics;
using System.Reflection;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.Win32;

namespace TS3VR {
internal static class Ui {
    // Resolve the display language once, also for the installation worker.
    static readonly bool German = System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName=="de";
    internal static string L(string english,string german) {return German?german:english;}
}
public sealed partial class Engine {
    public const string Id = "TS3VR.OriginalStart";
    const string RegistryFolder = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\";
    const string Proxy = "G/d3d9.dll", Package = "M/Packages/TS3VR_WorldInfo.package", Cfg = "M/Resource.cfg";
    const string Cache = "L/Setup/TS3VR-Setup.exe", Receipt = "L/Setup/Installation.txt";
    const string Header = "TS3VR-SETUP-1";
    readonly string local, profile, reg;
    readonly string source = typeof(Engine).Assembly.Location;
    public string Bin { get; private set; }
    public string Game { get {return Path.GetDirectoryName(Path.GetDirectoryName(Bin));} }
    public string Profile { get {return profile;} }
    public bool Installed {get {return File.Exists(At(Receipt));}}
    public bool Update {get; private set;}
    public string Warning {get; private set;}
    public string OpenXR {get; private set;}
    public string Status {get; private set;}
    readonly Dictionary<string,string> old=new Dictionary<string,string>();
    readonly Dictionary<string,string> current=new Dictionary<string,string>();
    static readonly Encoding Utf8=new UTF8Encoding(false);
    static string Digest(Stream s) {
        using(var h=SHA256.Create()) return BitConverter.ToString(h.ComputeHash(s)).Replace("-","");
    }
    static string Hash(string f) {
        using(var s=File.OpenRead(f))return Digest(s);
    }
    static bool Same(string a,string b){return string.Equals(a,b,StringComparison.OrdinalIgnoreCase);}
    static void Check(bool ok,string msg){if(!ok)throw new InvalidOperationException(msg);}
    static string Full(string path) {
        Check(!string.IsNullOrWhiteSpace(path),Ui.L("Select the base game folder.","Bitte wähle den Ordner des Grundspiels aus."));
        var p=Path.GetFullPath(path.Trim().Trim('"')).TrimEnd('\\','/');
        Check(Regex.IsMatch(p,@"^[A-Za-z]:\\") && p.IndexOf(':',2)<0,Ui.L("Select a local game folder.","Wähle einen lokalen Spielordner aus."));
        return p;
    }
    static void Guard(string file) {
        Check(file.Length<226,Ui.L("This path is too long. Select a shorter one.","Der Pfad ist zu lang. Wähle einen kürzeren Installationspfad."));
        for(var p=file;!string.IsNullOrEmpty(p);p=Path.GetDirectoryName(p)) {
            try {Check((File.GetAttributes(p)&FileAttributes.ReparsePoint)==0,Ui.L("Setup cannot change linked files or folders.\n","Verknüpfte Ordner oder Dateien werden nicht verändert.\n")+p);}
            catch(FileNotFoundException){} catch(DirectoryNotFoundException){}
        }
    }
    static string InstalledAt(string local) {
        var path=Path.Combine(local,"Setup","Installation.txt");
        if(!File.Exists(path))return null;
        Guard(path);
        var lines=File.ReadAllLines(path);
        Check(lines.Length>=4 && lines[0]==Header,Ui.L("The TS3VR installation record is incomplete.","Der TS3VR-Installationsnachweis ist unvollständig."));
        return Full(lines[1]);
    }
    static string Reg(RegistryHive hive,RegistryView view,string key,string name) {
        try{using(var h=RegistryKey.OpenBaseKey(hive,view))
            using(var k=h.OpenSubKey(key))return k==null?null:k.GetValue(name) as string;}catch{return null;}
    }
    static string RegGame(string name) {
        foreach(var view in new[]{RegistryView.Registry32,RegistryView.Registry64})
            foreach(var k in new[]{@"SOFTWARE\Sims\The Sims 3",@"SOFTWARE\Electronic Arts\Sims\The Sims 3",@"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 47890"}){
                string v=Reg(RegistryHive.LocalMachine,view,k,name);
                if(!string.IsNullOrWhiteSpace(v))return v;
            }
        return null;
    }
    static string Docs {
        get {
            var d=Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
            Check(d.Length>0,Ui.L("Your Documents folder is unavailable.","Dein Dokumente-Ordner ist nicht verfügbar."));
            return Path.Combine(d,"Electronic Arts");
        }
    }
    static string Local {
        get {
            var d=Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            Check(d.Length>0,Ui.L("Your local user folder is unavailable.","Dein lokaler Benutzerordner ist nicht verfügbar."));
            return Path.Combine(d,"TS3VR");
        }
    }
    public static string DefaultProfile() {
        return FindProfile(Docs,RegGame("Locale"));
    }
    internal static string FindProfile(string root,string locale) {
        var choices=new[]{"Die Sims 3","The Sims 3","Les Sims 3","Los Sims 3","De Sims 3","Os Sims 3","ザ・シムズ３","심즈 3","模擬市民3"};
        // Unknown localized folder names are accepted manually. Prefer unique
        // Sims 3 profiles that also carry the game's version marker.
        if(Directory.Exists(root))try{
            choices=choices.Concat(Directory.EnumerateDirectories(root)
                .Where(x=>Path.GetFileName(x).Contains("3")&&File.Exists(Path.Combine(x,"Version.tag"))&&File.Exists(Path.Combine(x,"Options.ini")))
                .Select(x=>Path.GetFileName(x))).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
        }catch(IOException){}catch(UnauthorizedAccessException){}
        var found=choices.Select(a=>Path.Combine(root,a)).Where(a=>File.Exists(Path.Combine(a,"Options.ini"))).ToList();
        // A single profile can belong to the previous language. Avoid
        // installing a second time into a folder the game no longer reads.
        var pref=new Dictionary<string,string>{{"en","The Sims 3"},{"de","Die Sims 3"},{"fr","Les Sims 3"},{"es","Los Sims 3"},{"nl","De Sims 3"},{"pt","Os Sims 3"}};
        string lang;
        if(!String.IsNullOrEmpty(locale) && locale.Length>=2 &&
           pref.TryGetValue(locale.Substring(0,2).ToLowerInvariant(),out lang))
            return found.FirstOrDefault(x=>Same(Path.GetFileName(x),lang))??"";
        return found.Count==1?found[0]:"";
    }
    public static string Resolve(string input) {
        string p=Full(input);
        if(File.Exists(p))p=Path.GetDirectoryName(p);
        if(Same(Path.GetFileName(p),"Bin")&&Same(Path.GetFileName(Path.GetDirectoryName(p)),"Game"))return p;
        if(Same(Path.GetFileName(p),"Game"))return Path.Combine(p,"Bin");
        return Path.Combine(p,"Game","Bin");
    }
    public static string Detect() {
        var saved=InstalledAt(Local);
        if(saved!=null)return Path.GetDirectoryName(Path.GetDirectoryName(saved));
        var paths=new List<string>{RegGame("Install Dir"),RegGame("InstallLocation")};
        var steam=Reg(RegistryHive.CurrentUser,RegistryView.Default,@"Software\Valve\Steam","SteamPath");
        if(!string.IsNullOrEmpty(steam)){
            paths.Add(Path.Combine(steam,@"steamapps\common\The Sims 3"));
            try {
                var vdf=File.ReadAllText(Path.Combine(steam,@"steamapps\libraryfolders.vdf"));
                foreach(Match m in Regex.Matches(vdf,"\"path\"\\s*\"([^\"]+)\""))
                    paths.Add(Path.Combine(m.Groups[1].Value.Replace(@"\\",@"\"),@"steamapps\common\The Sims 3"));
            } catch(IOException){} catch(UnauthorizedAccessException){}
        }
        foreach(var drive in DriveInfo.GetDrives().Where(x=>x.DriveType==DriveType.Fixed && x.IsReady))
            foreach(var root in new[]{@"Games",@"Program Files\EA Games",@"Program Files (x86)\Electronic Arts",@"Program Files (x86)\Origin Games",@"Program Files (x86)\Steam\steamapps\common",@"SteamLibrary\steamapps\common"})
                foreach(var name in new[]{"The Sims 3","Die Sims 3"})paths.Add(Path.Combine(drive.Name,root,name));
        string fallback="";
        foreach(var path in paths.Where(p=>!string.IsNullOrWhiteSpace(p)).Distinct(StringComparer.OrdinalIgnoreCase)){
            try{
                var bin=Resolve(path);
                if(!File.Exists(Path.Combine(bin,"TS3W.exe"))&&!File.Exists(Path.Combine(bin,"TS3.exe")))continue;
                var dir=Path.GetDirectoryName(Path.GetDirectoryName(bin));
                if(fallback.Length==0)fallback=dir;
                if(MatchBuild(bin,false)!=null)return dir;
            }catch{}
        }
        return fallback;
    }
    public static string ExistingProfile() {
        if(InstalledAt(Local)==null)return DefaultProfile();
        return File.ReadAllLines(Path.Combine(Local,"Setup","Installation.txt"))[2];
    }
    public static Engine Open(string folder,string docs){
        Check(!string.IsNullOrWhiteSpace(docs),Ui.L("Start The Sims 3 once without the mod, then close it. Select the game data folder in Documents.","Starte Die Sims 3 einmal ohne Mod und schließe das Spiel. Wähle dann den Sims-Ordner unter Dokumente aus."));
        return new Engine(folder,docs,Local,RegistryFolder+Id);
    }
    readonly Engine previous;
    internal bool ChangingProfile { get {return previous!=null;} }
    // Only the explicit data-folder picker can request this operation.
    // Opening setup, an unattended retry and uninstall use the receipt.
    internal Engine ForProfile(string docs) {
        if(Same(Full(docs),profile))return this;
        Check(Installed && !ChangingProfile,Ui.L("Reopen setup.","Öffne das Setup erneut."));
        return new Engine(Bin,docs,local,reg,this);
    }
    internal Engine(string folder,string docs,string settings,string registration)
        :this(folder,docs,settings,registration,null){}
    Engine(string folder,string docs,string settings,string registration,Engine from){
        previous=from;
        Bin=Resolve(folder);profile=Full(docs);local=Full(settings);reg=registration;
        Guard(Bin);Guard(profile);Guard(local);
        current=new Dictionary<string,string>(Bundle.Files);
        current.Add(Cache,Hash(source));
        var saved=InstalledAt(local);
        Check(saved!=null || !ChangingProfile,Ui.L("The installation has changed. Restart setup.","Die Installation hat sich geändert. Öffne das Setup erneut."));
        if(saved!=null){
            var lines=File.ReadAllLines(At(Receipt));
            Check(Same(saved,Bin)&&Same(lines[2],ChangingProfile?previous.profile:profile),Ui.L("TS3VR is installed in another folder. Remove that installation first.","TS3VR ist bereits für einen anderen Ordner eingerichtet. Entferne zuerst diese Installation."));
            foreach(var line in lines.Skip(3)){
                var c=line.Split('|');
                string retired;
                if(c.Length==2&&Bundle.Retired.TryGetValue(c[0],out retired)&&retired==c[1])current.Add(c[0],retired);
                Check(c.Length==2 && current.ContainsKey(c[0]) && Regex.IsMatch(c[1],"^[0-9A-F]{64}$"),Ui.L("The installation record is damaged.","Der Installationsnachweis ist beschädigt."));
                old.Add(c[0],c[1]);
            }
            Check(old.ContainsKey(Proxy)&&old.ContainsKey(Package)&&old.ContainsKey(Cache),Ui.L("The installation record is missing file details.","Die Zuordnung der Moddateien fehlt."));
            // Change() preserves existing preferences and shared rules. Their old
            // factory hashes are valid after an update and must not request another.
            Update=old.Any(p=>p.Key!=Cache && (Bundle.Retired.ContainsKey(p.Key)||
                (!Personal(p.Key) && p.Key!=Cfg && current[p.Key]!=p.Value)));
        }
        var runtime=Environment.GetEnvironmentVariable("XR_RUNTIME_JSON");
        if(string.IsNullOrWhiteSpace(runtime))runtime=Reg(RegistryHive.LocalMachine,RegistryView.Registry32,@"SOFTWARE\Khronos\OpenXR\1","ActiveRuntime");
        OpenXR=File.Exists(runtime)?Ui.L("32-bit OpenXR detected","OpenXR für 32 Bit gefunden"):Ui.L("32-bit OpenXR missing. Monitor mode only.","32-Bit-OpenXR fehlt. Der Monitor bleibt verfügbar.");
    }
    string At(string key) {
        Check(key==Receipt || key==Cache || Bundle.Retired.ContainsKey(key) || Bundle.Files.ContainsKey(key),Ui.L("Unknown component.","Unbekannte Komponente."));
        return Path.Combine(key[0]=='G'?Bin:key[0]=='M'?Path.Combine(profile,"Mods"):local,key.Substring(2).Replace('/','\\'));
    }
    static bool Personal(string k){return k.StartsWith("L/hand-ui-");}
    bool Owns(string k){return (!ChangingProfile||k[0]!='M')&&old.ContainsKey(k)&&File.Exists(At(k))&&Hash(At(k))==old[k];}
    void Idle(){
        foreach(var n in new[]{"TS3","TS3W","Sims3Launcher","Sims3LauncherW"}) {
            bool busy=false;
            bool launcher=n.StartsWith("Sims3Launcher",StringComparison.OrdinalIgnoreCase);
            foreach(var p in Process.GetProcessesByName(n))using(p){
                try{
                    if(p.HasExited)continue;
                    // Player profiles may be shared between installations.
                    // Any running game blocks changes, as does a launcher
                    // whose path is unknown or belongs to the selected game.
                    if(launcher){
                        string exe=p.MainModule.FileName;
                        if(Path.IsPathRooted(exe)&&Same(Path.GetFileNameWithoutExtension(exe),n)){
                            string other=Full(Path.GetDirectoryName(exe));
                            Guard(other);
                            if(!Same(other,Bin))continue;
                        }
                    }
                }catch{}
                busy=true;
            }
            Check(!busy,launcher?
                Ui.L("Exit the Sims launcher, then try again. It may still be open in the notification area next to the clock.",
                     "Beende den Sims-Launcher und versuche es erneut. Vielleicht ist er noch unten rechts neben der Uhr geöffnet."):
                Ui.L("Close The Sims 3, then try again.","Beende Die Sims 3 und versuche es erneut."));
        }
    }
    string verifiedExecutable;
    // Folder discovery and final preflight use exactly the same identity.
    // Always check again at install time, even if discovery found a match.
    internal static string[] MatchBuild(string bin,bool explain) {
        var hashes=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        var packages=new[]{"scripts.package","simcore.package","gameplay.package"};
        bool modified=false;
        foreach(var row in Bundle.Games){
            string path=Path.Combine(bin,row[0]);
            string digest;
            if(!hashes.TryGetValue(path,out digest)){
                Guard(path);
                digest=File.Exists(path)?Hash(path):"";
                hashes.Add(path,digest);
            }
            if(digest!=row[1]){
                // Issue 1. This fingerprint is diagnostic only.
                if(digest=="C532B2DC08AEC21EBC84F4E3712157CDB8E156C04654238F3EE63468AE930CA6")modified=true;
                continue;
            }
            for(int i=0;i<packages.Length;i++){
                string file=Path.Combine(bin,packages[i]);
                Guard(file);
                if(!File.Exists(file) || Hash(file)!=row[i+2]){
                    if(explain)throw new InvalidOperationException(Ui.L(
                        "This file does not match your game version. Verify your game files and try again. ",
                        "Diese Datei passt nicht zu deiner Spielversion. Überprüfe die Spieldateien und versuche es erneut. ")+packages[i]);
                    return null;
                }
            }
            return row;
        }
        if(explain && modified)throw new InvalidOperationException(Ui.L(
            "The Alder Lake patch changed TS3W.exe. Restore the original game file before using TS3VR. TS3VR includes its own startup aid for supported Intel processors.",
            "Der Alder-Lake-Patch hat TS3W.exe verändert. Stelle die Originaldatei wieder her. TS3VR hat eine eigene Starthilfe für unterstützte Intel-Prozessoren."));
        return null;
    }
    public void CheckReady(bool remove){
        try{Validate(remove);}
        catch(Exception err){Note("preflight-"+checkpoint,err);throw;}
    }
    string checkpoint="initial";
    void Validate(bool remove){
        if(ChangingProfile){
            Check(!remove,Ui.L("Reopen setup to uninstall.","Öffne das Setup zum Deinstallieren erneut."));
            Check(previous.old.Count==old.Count && previous.old.All(x=>old.ContainsKey(x.Key) && old[x.Key]==x.Value),
                Ui.L("The installation has changed. Restart setup.","Die Installation hat sich geändert. Öffne das Setup erneut."));
            previous.Validate(true);
        }
        checkpoint="running";
        Warning="";
        Idle();
        Check(!remove||Installed,Ui.L("No TS3VR installation found.","Keine TS3VR-Installation gefunden."));
        checkpoint="paths";
        foreach(var key in current.Keys.Concat(new[]{Receipt}))Guard(At(key));
        using(var k=Registry.CurrentUser.OpenSubKey(reg)){
            if(k!=null)Check(Installed && Same(k.GetValue("InstallLocation") as string,Game),Ui.L("A different TS3VR installation is registered in Windows.","Für TS3VR existiert bereits ein anderer Windows-Eintrag."));
        }
        if(remove){
            foreach(var key in new[]{Proxy,Package})if(File.Exists(At(key)))
                Check(Owns(key),Ui.L("This startup file has changed. Check it before removing the mod.\n","Diese Startdatei wurde nach der Installation geändert. Sie bleibt erhalten. Prüfe sie vor dem Entfernen.\n")+At(key));
            return;
        }
        checkpoint="build";
        var build=MatchBuild(Bin,true);
        Check(build!=null,Ui.L("This copy of The Sims 3 could not be verified. Select the folder of a supported base game.","Diese Ausgabe von Die Sims 3 konnte nicht überprüft werden. Wähle den Ordner einer unterstützten Version des Grundspiels aus."));
        verifiedExecutable=build[0];
        checkpoint="resources";
        Check(Environment.Is64BitOperatingSystem,Ui.L("64-bit Windows is required.","64-Bit-Windows ist erforderlich."));
        foreach(string relative in Bundle.Inputs){
            var input=Path.Combine(Game,relative.Replace('/','\\'));
            Guard(input);
            Check(File.Exists(input),Ui.L("A base game package is missing. Check the game installation.","Eine Grundspieldatei fehlt. Prüfe die Spielinstallation."));
        }
        checkpoint="profile";
        Guard(Path.Combine(profile,"Options.ini"));
        Check(File.Exists(Path.Combine(profile,"Options.ini")),Ui.L("Select the folder in Documents that contains Options.ini for The Sims 3.","Bitte wähle den Sims-3-Ordner mit der Datei Options.ini unter Dokumente aus."));
        checkpoint="existing-files";
        if(!Installed){
            // A protected, user-edited symbol may have been moved out after uninstall.
            // Accept only our known empty directory, never other entries or links.
            var runtime=Path.Combine(Bin,"TS3VR");
            var symbols=Path.Combine(runtime,"ts3vr-symbols");
            Guard(symbols);
            Check(!Directory.Exists(runtime)||Directory.EnumerateFileSystemEntries(runtime).All(
                entry=>Same(entry,symbols)&&Directory.Exists(entry)&&!Directory.EnumerateFileSystemEntries(entry).Any()),
                Ui.L("Game\\Bin\\TS3VR already contains files. Setup will leave them in place.","Der Ordner Game\\Bin\\TS3VR ist schon belegt. Seine Dateien bleiben erhalten."));
        }
        foreach(var k in current.Keys){
            checkpoint=k==Proxy?"proxy":k==Package?"package":k==Cache?"cached-setup":"existing-files";
            var path=At(k);
            Check(!Directory.Exists(path),Ui.L("A folder is using a required file name.\n","Ein Ordner belegt den benötigten Dateinamen.\n")+path);
            if(!File.Exists(path)||Personal(k)||k==Cfg)continue;
            if(k==Package && Hash(path)==current[k]){
                if(ChangingProfile||!old.ContainsKey(k))Warning=Ui.L("The TS3VR package is already in Mods. If you continue, uninstalling TS3VR will also remove that package.","Das passende TS3VR-Paket liegt bereits im Mods-Ordner. Mit der Installation übernimmt das Setup dieses Paket auch für die Deinstallation.");
                continue;
            }
            // The maintenance copy can already contain the new setup while
            // the game and its installation receipt still point to the old mod.
            if(k==Cache && Hash(path)==current[k])continue;
            Check(Owns(k),k==Proxy?Ui.L("A different d3d9.dll is already in Game\\Bin. Setup will not overwrite it.","In Game\\Bin liegt bereits eine andere d3d9.dll. TS3VR überschreibt sie nicht."):Ui.L("This file already exists or has changed.\n","Diese Datei ist bereits vorhanden oder wurde verändert.\n")+path);
        }
        checkpoint="mod-packages";
        var duplicates=new[]{Path.Combine(profile,@"Mods\Overrides\TS3VR_WorldInfo.package"),Path.Combine(profile,@"Mods\Packages\TS3VR\TS3VR_WorldInfo.package")};
        foreach(var file in duplicates)Check(!File.Exists(file),Ui.L("Another TS3VR package was found.\n","Eine weitere TS3VR-Spielanbindung wurde gefunden.\n")+file);
        if(File.Exists(At(Cfg))){
            var ok=File.ReadLines(At(Cfg)).Any(line=>Regex.IsMatch(line.Trim(),@"^PackedFile\s+Packages[\\/]\*\.package(?:\s*(?:#.*)?)?$",RegexOptions.IgnoreCase));
            Check(ok,Ui.L("Mods\\Resource.cfg does not load Packages/*.package. Setup will leave it unchanged.","Die vorhandene Mods\\Resource.cfg lädt Packages/*.package nicht. Sie bleibt unverändert."));
        }else{
            string folder=Path.GetDirectoryName(At(Package));
            Check(!Directory.Exists(folder)||!Directory.EnumerateFileSystemEntries(folder).Any()||(Installed&&!ChangingProfile),Ui.L("Your Mods folder has packages but no loading rules. Check Resource.cfg first.","Im Mods-Ordner fehlen die Laderegeln für vorhandene Pakete. Prüfe zuerst deine Resource.cfg."));
        }
        foreach(string other in new[]{"dxgi.dll","dinput8.dll","winmm.dll","version.dll","ddraw.dll","TS3Patch.asi"})
            if(File.Exists(Path.Combine(Bin,other)))Warning=Ui.L("Check for a possible conflict with ","Weitere Spielmodifikationen erkannt. Prüfe mögliche Konflikte mit ")+other+".";
        if(ChangingProfile)
            Warning=File.Exists(At(Package))
                ?Ui.L("Setup will use the matching package in this folder and remove its old copy. Uninstalling will remove the selected package.",
                      "Das Setup übernimmt das passende Paket in diesem Ordner und entfernt die alte Kopie. Bei der Deinstallation wird das gewählte Paket entfernt.")
                :Ui.L("Setup will move the VR package to this folder. Saves and other mods will stay where they are.",
                      "Das VR-Paket wechselt in diesen Ordner. Spielstände und andere Mods bleiben an ihrem Platz.");
        else if(Installed && String.IsNullOrEmpty(Warning)){
            // Optional discovery must not block a repair of a custom path.
            string active="";
            try{if(Same(Path.GetDirectoryName(profile),Docs))active=DefaultProfile();}
            catch(IOException){}catch(UnauthorizedAccessException){}catch(InvalidOperationException){}
            if(!String.IsNullOrEmpty(active) && !Same(profile,active))
                Warning=Ui.L("Changed the game language? Select the new data folder in Documents before continuing.",
                             "Hast du die Spielsprache geändert? Wähle zuerst den neuen Sims-Ordner unter Dokumente aus.");
        }
        Status=Ui.L("Game version 1.67.2.024037 verified","Version 1.67.2.024037 geprüft");
    }
    static void ClearEmpty(string dir) {
        try{if(Directory.Exists(dir)&&!Directory.EnumerateFileSystemEntries(dir).Any())Directory.Delete(dir,false);}catch{}
    }
    void Register(bool remove){
        if(remove){Registry.CurrentUser.DeleteSubKey(reg,false);return;}
        using(var k=Registry.CurrentUser.CreateSubKey(reg)){
            var exe=At(Cache);
            k.SetValue("DisplayName",Ui.L("The Sims 3 VR (TS3VR)","Die Sims 3 VR (TS3VR)"));
            k.SetValue("DisplayVersion","0.9.1");
            k.SetValue("Publisher","TS3VR");
            k.SetValue("InstallLocation",Game);
            k.SetValue("DisplayIcon","\""+exe+"\",0");
            k.SetValue("UninstallString","\""+exe+"\" --remove");
            k.SetValue("ModifyPath","\""+exe+"\"");
            k.SetValue("NoRepair",1,RegistryValueKind.DWord);
        }
    }
    // Only keys compiled into this setup are ever mapped to a destination.
    sealed class WriteBatch {
        internal readonly List<Action> undo=new List<Action>();
        internal readonly List<string> backups=new List<string>();
        internal readonly List<string> leftovers=new List<string>();
        internal void EnsureFolder(string path){
            if(Directory.Exists(path))return;
            EnsureFolder(Path.GetDirectoryName(path));
            Directory.CreateDirectory(path);
            undo.Add(()=>ClearEmpty(path));
        }
        internal void Put(string path,string expected,Stream content,string hash,string copySource=null) {
            bool writing=content!=null||copySource!=null;
            Guard(path);
            EnsureFolder(Path.GetDirectoryName(path));
            var tmp=path+".stage-"+Guid.NewGuid().ToString("N").Substring(0,12);
            try{
                if(writing){
                    if(copySource!=null){
                        Guard(copySource);
                        // Preserve the executable's Windows file streams,
                        // including the download zone identifier.
                        File.Copy(copySource,tmp,false);
                    }else using(var s=new FileStream(tmp,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
                        content.CopyTo(s);s.Flush(true);
                    }
                    Check(Hash(tmp)==hash,Ui.L("File verification failed.","Die Integritätsprüfung ist fehlgeschlagen."));
                }
                if(expected!=null){
                    Check(File.Exists(path)&&Hash(path)==expected,Ui.L("A file changed during installation.\n","Während der Installation wurde eine Datei verändert.\n")+path);
                    var saved=path+".old-"+Guid.NewGuid().ToString("N").Substring(0,12);
                    File.Move(path,saved);
                    undo.Add(()=>File.Move(saved,path));backups.Add(saved);
                }
                if(writing){
                    File.Move(tmp,path);
                    undo.Add(()=>{if(File.Exists(path)&&Hash(path)==hash)File.Delete(path);});
                    Check(Hash(path)==hash,Ui.L("Could not verify the new file.","Die neue Datei konnte nicht bestätigt werden."));
                }
            }finally{if(File.Exists(tmp))File.Delete(tmp);}
        }
        internal void Rollback(){
            foreach(var a in Enumerable.Reverse(undo))try{a();}catch(Exception e){leftovers.Add(e.Message);}
        }
        internal void Finish(){
            foreach(var f in backups)try{File.Delete(f);}catch{leftovers.Add(f);}
        }
    }
    public sealed class ProfileWriteException:IOException {
        internal ProfileWriteException(Exception inner):base(Ui.L("Setup cannot write to the game data folder in Documents.","Das Setup kann nicht direkt in den Sims-Ordner unter Dokumente schreiben."),inner){}
    }
    public sealed class CopyStep {
        public bool Replacing;
        public string Folder,Name;
        public string[] Files;
        internal string Temp;
        internal readonly Dictionary<string,string> Exported=new Dictionary<string,string>();
        internal readonly Dictionary<string,string> Expected=new Dictionary<string,string>();
        public bool Ready {
            get {
                foreach(var pair in Expected){
                    Guard(pair.Key);
                    if(pair.Value==null){if(File.Exists(pair.Key))return false;}
                    else if(!File.Exists(pair.Key)||Hash(pair.Key)!=pair.Value)return false;
                }
                return true;
            }
        }
        public void Close(){
            foreach(var pair in Exported)try{
                Guard(pair.Key);
                if(File.Exists(pair.Key)&&Hash(pair.Key)==pair.Value)File.Delete(pair.Key);
                ClearEmpty(Path.GetDirectoryName(pair.Key));
            }catch{}
            if(Temp!=null){ClearEmpty(Path.Combine(Temp,"Mods"));ClearEmpty(Temp);}
        }
    }
    // A user copy in Explorer is offered only after a normal write failed and rolled back.
    // Never change access controls or register security exceptions.
    public CopyStep Guide(bool remove) {
        CheckReady(remove);
        var step=new CopyStep();
        string dir=Path.GetDirectoryName(At(Package));
        string mods=Path.GetDirectoryName(dir);
        var keys=new[]{Package,Cfg}.Where(k=>remove?
            Owns(k)&&(k!=Cfg||!SharedRules()): !File.Exists(At(k))||
            (k==Package&&Owns(k)&&current[k]!=old[k])).ToList();
        step.Replacing=!remove&&keys.Contains(Package)&&Owns(Package);
        Check(keys.Count>0,Ui.L("Check the game data folder permissions and restart setup.","Prüfe die Schreibrechte des Sims-Ordners und starte das Setup erneut."));
        step.Folder=keys.Contains(Cfg)||!Directory.Exists(dir)?mods:dir;
        if(!Directory.Exists(step.Folder))step.Folder=profile;
        step.Name=string.Join(Ui.L(" and "," und "),keys.Select(k=>Path.GetFileName(At(k))));
        if(remove && keys.Count==2)step.Name=Ui.L(@"Packages\TS3VR_WorldInfo.package and Resource.cfg",@"Packages\TS3VR_WorldInfo.package und Resource.cfg");
        var files=new List<string>();
        try{
            foreach(string k in keys){
                var path=At(k);
                step.Expected.Add(path,remove?null:current[k]);
                if(remove)continue;
                if(step.Temp==null)step.Temp=Path.Combine(local,"Paket-"+Guid.NewGuid().ToString("N").Substring(0,12));
                string rel=path.Substring(step.Folder.Length+1);
                var output=Path.Combine(step.Temp,rel);
                using(var stream=Content(k)){
                    var batch=new WriteBatch();batch.Put(output,null,stream,current[k]);
                    step.Exported.Add(output,current[k]);
                }
                string item=Path.Combine(step.Temp,rel.Split('\\')[0]);
                if(!files.Contains(item))files.Add(item);
            }
            step.Files=files.ToArray();
            if(!remove)step.Name=string.Join(Ui.L(" and "," und "),files.Select(f=>Path.GetFileName(f)));
            return step;
        }catch{step.Close();throw;}
    }
    // Do not remove the load rules if anyone has added their own content.
    bool SharedRules() {
        var root=Path.GetDirectoryName(At(Cfg));
        foreach(var f in Directory.EnumerateFileSystemEntries(root)){
            if(Same(f,At(Cfg)))continue;
            if(!Same(f,Path.GetDirectoryName(At(Package))))return true;
            if(Directory.EnumerateFileSystemEntries(f).Any(x=>!Same(x,At(Package)))||File.Exists(At(Package))&&!Owns(Package))return true;
        }
        return false;
    }
    public string Apply(bool remove,Action<int,string> progress) {
        return Apply(remove,false,true,progress);
    }
    internal string DisplayNotice {get;private set;}
    public string Apply(bool remove,bool resetPreferences,bool adjustDisplay,Action<int,string> progress) {
        using(var gate=new System.Threading.Mutex(false,@"Local\TS3VR.Erstinstallation")){
            try{Check(gate.WaitOne(0),Ui.L("TS3VR setup is already open.","Ein anderes TS3VR-Setup ist bereits geöffnet."));}
            catch(System.Threading.AbandonedMutexException){}
            var action=remove?"remove":Installed?(Update?"update":"repair"):"install";
            Note(action+"-start",null);
            try{
                DisplayNotice="";
                DisplayAdjustment display=null;
                if(!remove&&adjustDisplay)try{display=RecommendedDisplay();}catch(Exception){}
                var outcome=Change(remove,resetPreferences,progress);
                Note(action+"-ok",null);
                if(display!=null){
                    try{DisplayNotice=AdjustDisplay(display);}catch(Exception){DisplayNotice=DisplayUnavailable();}
                    Note(String.IsNullOrEmpty(DisplayNotice)?"display-adjusted":"display-not-adjusted",null);
                }
                return outcome;
            }
            catch(Exception err){Note(action+"-failed",err);throw;}
            finally{gate.ReleaseMutex();}
        }
    }
    string Change(bool remove,bool resetPreferences,Action<int,string> progress) {
        var e=new Engine(Bin,profile,local,reg,previous);
        Check(e.Installed==(old.Count>0) && old.Count==e.old.Count && old.All(k=>e.old.ContainsKey(k.Key)&&e.old[k.Key]==k.Value),Ui.L("The installation has changed. Restart setup.","Die Installation hat sich inzwischen geändert. Öffne das Setup erneut."));
        CheckReady(remove);
        if(!remove)Prepare(progress);
        var batch=new WriteBatch();
        var report=new List<string>();
        var next=new Dictionary<string,string>();
        var count=0;
        var keepRules=remove && File.Exists(At(Cfg)) && SharedRules();
        var receiptHash=Installed?Hash(At(Receipt)):null;
        var prior=new Dictionary<string,object>();
        bool registered=false,registryTouched=false;
        using(var k=Registry.CurrentUser.OpenSubKey(reg))if(k!=null){
            registered=true;
            foreach(string name in k.GetValueNames())prior.Add(name,k.GetValue(name));
        }
        var tasks=current.Keys.OrderBy(k=>k==Proxy?(remove?-2:1):k==Package?-1:0).ToArray();
        string active=null;
        try{
            foreach(var k in tasks) {
                active=k;
                progress((remove?0:32)+ ++count*(remove?90:58)/tasks.Length,remove?Ui.L("Removing mod files…","Moddateien entfernen …"):k==Package?Ui.L("Installing the game package…","Spielanbindung einrichten …"):k==Proxy?Ui.L("Setting up game startup…","Spielstart einrichten …"):Ui.L("Checking VR components…","VR-Komponenten prüfen …"));
                var path=At(k);
                bool present=File.Exists(path);
                if(remove || Bundle.Retired.ContainsKey(k)) {
                    if(!present||!old.ContainsKey(k)||Personal(k))continue;
                    if(k==Cfg && keepRules)continue;
                    if(k==Cache&&Same(source,path)){
                        // The running maintenance app stays available at its
                        // registered path, even after the mod is removed.
                        continue;
                    }
                    if(!Owns(k)){report.Add(path);continue;}
                    batch.Put(path,old[k],null,null);
                } else {
                    if(present&&(Personal(k)||k==Cfg)){
                        if(Owns(k))next[k]=old[k];
                        continue;
                    }
                    next[k]=current[k];
                    if(present && (Owns(k)&&current[k]==old[k] || k==Cache&&Hash(path)==current[k] ||
                                    k==Package&&Hash(path)==current[k]))continue;
                    Check(!present || Owns(k),Ui.L("Another file is using the installation path.\n","Eine fremde Datei belegt den Installationspfad.\n")+path);
                    if(k==Cache)batch.Put(path,present?old[k]:null,null,current[k],source);
                    else using(var s=Content(k)){
                        Check(s!=null,Ui.L("The installer is incomplete.","Das Setup ist unvollständig."));
                        batch.Put(path,present?old[k]:null,s,current[k]);
                    }
                }
            }
            active=null;
            progress(94,Ui.L("Verifying installation…","Installation abgleichen …"));
            if(remove){
                if(resetPreferences)ResetPersonalSettings(batch);
                batch.Put(At(Receipt),receiptHash,null,null);
            }
            else {
                // Retire only the unchanged files recorded for the old
                // profile, in the same rollback batch as the new receipt.
                if(ChangingProfile){
                    Check(next.ContainsKey(Package) && Hash(At(Package))==current[Package],
                        Ui.L("Could not verify the package.","Das Paket konnte nicht geprüft werden."));
                    if(previous.Owns(Cfg) && !previous.SharedRules())
                        batch.Put(previous.At(Cfg),old[Cfg],null,null);
                    if(previous.Owns(Package))
                        batch.Put(previous.At(Package),old[Package],null,null);
                }
                var lines=new[]{Header,Bin,profile}.Concat(next.Select(x=>x.Key+"|"+x.Value));
                var bytes=Utf8.GetBytes(string.Join("\r\n",lines)+"\r\n");
                using(var stream=new MemoryStream(bytes)){
                    var sha=Digest(stream);stream.Position=0;
                    batch.Put(At(Receipt),receiptHash,stream,sha);
                }
                foreach(var k in next.Keys)Check(Hash(At(k))==next[k],Ui.L("An installed file changed during verification.","Eine installierte Datei wurde während der Prüfung verändert."));
            }
            registryTouched=true;
            Register(remove);
            progress(100,Ui.L("Done","Fertig"));
        }catch(Exception err){
            if(registryTouched)try{
                Registry.CurrentUser.DeleteSubKey(reg,false);
                if(registered)using(var k=Registry.CurrentUser.CreateSubKey(reg))foreach(var v in prior)k.SetValue(v.Key,v.Value);
            }catch(Exception ex){batch.leftovers.Add(ex.Message);}
            batch.Rollback();
            Note("rollback-"+(batch.leftovers.Count>0?"incomplete":"ok")+" step="+
                 (active==null?"verification":active==Proxy?"proxy":active==Package?"package":active==Cfg?"rules":active==Cache?"cache":Personal(active)?"calibration":Derived(active)?"generated":"module"),err);
            if(batch.leftovers.Count>0)throw new IOException(Ui.L("Some changes could not be undone.\n","Die Rücknahme war unvollständig.\n")+string.Join("\n",batch.leftovers),err);
            if((active==Package||active==Cfg)&&(err is IOException||err is UnauthorizedAccessException))throw new ProfileWriteException(err);
            throw;
        }
        batch.Finish();report.AddRange(batch.leftovers);
        if(remove){
            foreach(var sub in new[]{"ts3vr-symbols",""})ClearEmpty(Path.Combine(Bin,"TS3VR",sub));
            ClearEmpty(Path.GetDirectoryName(At(Cache)));
            if(resetPreferences)ClearEmpty(Path.Combine(local,"save-panels"));
            // Save data, other mods and diagnostic records always remain.
            // Preferences are retained unless removal was selected.
        }
        if(report.Count>0)return Ui.L("These files were kept:\n","Diese Dateien bleiben erhalten:\n")+string.Join("\n",report);
        return "";
    }
}
}
