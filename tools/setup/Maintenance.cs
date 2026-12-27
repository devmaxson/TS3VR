using System;
using System.IO;
using System.Linq;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;

namespace TS3VR {
public sealed partial class Engine {
    const string MaintenanceHash = "Installer.sha256";

    // Install and update from the same per-user application path. A user who
    // chooses to trust this app in Windows Security can identify it consistently.
    // The setup never grants itself access or changes security settings.
    internal static string StageMaintenance(string executable,string settings) {
        executable=Full(executable);
        settings=Full(settings);
        var target=Path.Combine(settings,@"Setup\TS3VR-Setup.exe");
        var marker=Path.Combine(Path.GetDirectoryName(target),MaintenanceHash);
        var receipt=Path.Combine(settings,@"Setup\Installation.txt");
        Guard(executable);Guard(target);Guard(marker);Guard(receipt);
        if(Same(executable,target))return target;

        string incoming=Hash(executable);
        string previous=File.Exists(target)?Hash(target):null;
        string recorded=null;
        if(File.Exists(marker)){
            if(new FileInfo(marker).Length>128)return null;
            recorded=File.ReadAllText(marker).Trim();
            if(!Regex.IsMatch(recorded,@"^[A-F0-9]{64}$"))return null;
        }
        // Older versions have a receipt but no separate maintenance identity.
        bool fromReceipt=false;
        if(previous!=null && File.Exists(receipt) && new FileInfo(receipt).Length<=65536){
            var lines=File.ReadAllLines(receipt);
            fromReceipt=lines.Length>=4 && lines[0]==Header &&
                lines.Skip(3).Any(line=>line==Cache+"|"+previous);
        }
        if(previous!=null && previous!=incoming && recorded!=previous && !fromReceipt)return null;
        if(recorded!=null && previous!=null && recorded!=previous && !fromReceipt && previous!=incoming)return null;

        var batch=new WriteBatch();
        try{
            if(previous!=incoming){
                batch.Put(target,previous,null,incoming,executable);
            }
            if(recorded!=incoming){
                var data=Utf8.GetBytes(incoming+"\r\n");
                using(var stream=new MemoryStream(data)){
                    string markerHash=Digest(stream);stream.Position=0;
                    batch.Put(marker,File.Exists(marker)?Hash(marker):null,stream,markerHash);
                }
            }
        }catch{
            batch.Rollback();
            throw;
        }
        batch.Finish();
        return target;
    }
    internal static bool LaunchMaintenance(bool uninstall) {
        var source=typeof(Engine).Assembly.Location;
        try{
            string target;
            using(var gate=new System.Threading.Mutex(false,@"Local\TS3VR.Erstinstallation")){
                bool acquired=false;
                try{
                    try{acquired=gate.WaitOne(0);}
                    catch(System.Threading.AbandonedMutexException){acquired=true;}
                    if(!acquired)return false;
                    target=StageMaintenance(source,Local);
                }finally{if(acquired)gate.ReleaseMutex();}
            }
            if(target==null || Same(target,source))return false;
            using(var process=Process.Start(new ProcessStartInfo(target,uninstall?"--remove":""){UseShellExecute=false,WorkingDirectory=Path.GetDirectoryName(target)}))
                return process!=null;
        }catch(IOException){return false;}
         catch(UnauthorizedAccessException){return false;}
         catch(InvalidOperationException){return false;}
         catch(System.ComponentModel.Win32Exception){return false;}
    }

    // Only the mod's known preferences are reset. The user may have changed
    // them since setup wrote the factory versions.
    void ResetPersonalSettings(WriteBatch batch) {
        var names=new[]{"vr-settings.ini","hand-ui-calibration.local.txt",
            "hand-ui-calibration.local.txt.bak","hand-ui-calibration.local.txt.tmp",
            "hand-ui-calibration.local.txt.panels","hand-ui-calibration.local.txt.panels.bak",
            "hand-ui-calibration.local.txt.panels.tmp"};
        foreach(string name in names)RemovePreference(batch,Path.Combine(local,name));

        var perSave=Path.Combine(local,"save-panels");
        Guard(perSave);
        if(Directory.Exists(perSave)){
            foreach(string path in Directory.EnumerateFiles(perSave)){
                var match=Regex.Match(Path.GetFileName(path),@"^([0-9]{1,20})\.panels(?:\.tmp)?$",
                    RegexOptions.CultureInvariant | RegexOptions.IgnoreCase);
                ulong key;
                if(match.Success&&ulong.TryParse(match.Groups[1].Value,NumberStyles.None,CultureInfo.InvariantCulture,out key))
                    RemovePreference(batch,path);
            }
        }
    }
    static void RemovePreference(WriteBatch batch,string path){
        Guard(path);
        if(Directory.Exists(path))throw new IOException(Ui.L(
            "A folder is using a VR preference file name. Choose to keep the preferences and check that folder.",
            "Ein Ordner belegt den Namen einer VR-Einstellungsdatei. Prüfe den Ordner oder behalte die Einstellungen."));
        if(File.Exists(path))batch.Put(path,Hash(path),null,null);
    }

    // DEVMODEW layout. EnumDisplaySettings reports physical pixels even
    // when the installer window is subject to DPI virtualization.
    [StructLayout(LayoutKind.Explicit,Size=220,CharSet=CharSet.Unicode)]
    struct DisplayMode {
        [FieldOffset(68)] public ushort Size;
        [FieldOffset(72)] public uint Fields;
        [FieldOffset(172)] public uint Width;
        [FieldOffset(176)] public uint Height;
        [FieldOffset(184)] public uint Frequency;
    }
    [DllImport("user32.dll",CharSet=CharSet.Unicode,EntryPoint="EnumDisplaySettingsW")]
    [return:MarshalAs(UnmanagedType.Bool)]
    static extern bool EnumDisplaySettings(string device,int mode,ref DisplayMode display);

    internal sealed class DisplayAdjustment {
        internal readonly byte[] Before,After;
        internal readonly int Width,Height;
        internal DisplayAdjustment(byte[] before,byte[] after,int width,int height){
            Before=before;After=after;Width=width;Height=height;
        }
        internal string Size {get{return Width+" × "+Height;}}
    }
    // Preserve arbitrary bytes and the original line breaks. Only the three
    // ASCII numbers in the unique stock resolution entry may be altered.
    internal static DisplayAdjustment PlanDisplay(byte[] before,int desktopWidth,int desktopHeight,int refresh){
        if(before==null || before.Length==0 || before.Length>1048576 ||
           desktopWidth<1280 || desktopHeight<720 || desktopWidth>7680 || desktopHeight>4320 ||
           desktopWidth*10<desktopHeight*16 || refresh<24 || refresh>500)return null;
        var encoding=Encoding.GetEncoding(28591);
        string text=encoding.GetString(before);
        // UTF-16 and unusual encodings are left to the game's graphics menu.
        if(text.IndexOf('\0')>=0)return null;
        const string pattern=@"(?im)^[ \t]*resolution[ \t]*=[ \t]*(\d{3,5})([ \t]+)(\d{3,5})([ \t]+)(\d{1,3})(?=[ \t]*(?:[;#][^\r\n]*)?\r?$)";
        var matches=Regex.Matches(text,pattern);
        if(matches.Count!=1 || Regex.Matches(text,@"(?im)^[ \t]*resolution[ \t]*=").Count!=1)return null;
        var m=matches[0];
        int w=int.Parse(m.Groups[1].Value),h=int.Parse(m.Groups[3].Value);
        // A chosen widescreen mode may be smaller than the monitor for
        // performance. Keep it. Adapt only a legacy narrow mode to a wide display.
        if(w<640 || h<480 || w*10>=h*16 || desktopWidth<=w || desktopHeight<h)return null;
        string value=desktopWidth.ToString(CultureInfo.InvariantCulture)+m.Groups[2].Value+
            desktopHeight.ToString(CultureInfo.InvariantCulture)+m.Groups[4].Value+
            refresh.ToString(CultureInfo.InvariantCulture);
        int start=m.Groups[1].Index,end=m.Groups[5].Index+m.Groups[5].Length;
        var after=encoding.GetBytes(text.Substring(0,start)+value+text.Substring(end));
        return new DisplayAdjustment(before,after,desktopWidth,desktopHeight);
    }
    internal DisplayAdjustment RecommendedDisplay(){
        try{
            var path=Path.Combine(profile,"Options.ini");
            Guard(path);
            if(!File.Exists(path)||new FileInfo(path).Length>1048576)return null;
            var screen=System.Windows.Forms.Screen.PrimaryScreen;
            if(screen==null)return null;
            var mode=new DisplayMode{Size=220};
            if(!EnumDisplaySettings(screen.DeviceName,-1,ref mode) ||
                (mode.Fields&0x00580000u)!=0x00580000u)return null;
            return PlanDisplay(File.ReadAllBytes(path),(int)mode.Width,(int)mode.Height,(int)mode.Frequency);
        }catch(IOException){return null;}
         catch(UnauthorizedAccessException){return null;}
         catch(InvalidOperationException){return null;}
         catch(System.ComponentModel.Win32Exception){return null;}
         catch(System.Security.SecurityException){return null;}
    }
    // Optional presentation preference, separate from the mod transaction.
    // File.Replace performs the same-volume replacement with an original
    // backup. If a security policy denies the write, the mod stays installed.
    internal string AdjustDisplay(DisplayAdjustment plan){
        if(plan==null)return "";
        var path=Path.Combine(profile,"Options.ini");
        string temp=null,backup=null,expected=null;
        try{
            Idle();
            Guard(path);
            using(var stream=new MemoryStream(plan.Before))expected=Digest(stream);
            if(Hash(path)!=expected)return Ui.L("The game settings changed. The screen resolution was kept.",
                "Die Spieleinstellungen wurden inzwischen geändert. Die Bildschirmauflösung blieb erhalten.");
            string suffix=Guid.NewGuid().ToString("N").Substring(0,12);
            temp=path+".ts3vr-"+suffix+".tmp";backup=path+".ts3vr-"+suffix+".bak";
            Guard(temp);Guard(backup);
            using(var file=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
                file.Write(plan.After,0,plan.After.Length);file.Flush(true);
            }
            if(Hash(path)!=expected)return Ui.L("The game settings changed. The screen resolution was kept.",
                "Die Spieleinstellungen wurden inzwischen geändert. Die Bildschirmauflösung blieb erhalten.");
            File.Replace(temp,path,backup,false);
            string newHash;
            using(var stream=new MemoryStream(plan.After))newHash=Digest(stream);
            if(Hash(path)!=newHash || Hash(backup)!=expected)
                return Ui.L("The game settings could not be verified. The previous file is still in the Sims folder.",
                    "Die Spieleinstellungen konnten nicht überprüft werden. Die vorherige Datei liegt weiterhin im Sims-Ordner.");
            try{File.Delete(backup);}catch(IOException){}catch(UnauthorizedAccessException){}
            return "";
        }catch(IOException){return RecoverDisplay(path,backup,expected);}
         catch(UnauthorizedAccessException){return RecoverDisplay(path,backup,expected);}
         catch(InvalidOperationException){return DisplayUnavailable();}
         catch(System.Security.SecurityException){return DisplayUnavailable();}
        finally{
            try{if(temp!=null&&File.Exists(temp))File.Delete(temp);}catch(IOException){}catch(UnauthorizedAccessException){}
        }
    }
    static string RecoverDisplay(string path,string backup,string expected){
        try{
            if(backup!=null&&File.Exists(backup)&&!File.Exists(path)&&expected!=null&&Hash(backup)==expected)
                File.Move(backup,path);
        }catch(IOException){}catch(UnauthorizedAccessException){}
        return File.Exists(path)?DisplayUnavailable():Ui.L(
            "The original settings could not be restored. Keep the backup file in the Sims folder and contact support.",
            "Die vorherigen Einstellungen konnten nicht wiederhergestellt werden. Lass die Sicherungsdatei im Sims-Ordner und wende dich an den Support.");
    }
    internal static string DisplayUnavailable(){
        return Ui.L("Windows prevented the resolution change. You can adjust it in Options → Graphics in the game.",
            "Die Bildschirmauflösung konnte nicht angepasst werden. Du kannst sie im Spiel unter „Optionen“ → „Grafik“ ändern.");
    }
}
}
