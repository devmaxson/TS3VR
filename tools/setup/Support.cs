using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Collections.Generic;
using System.Diagnostics;


using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace TS3VR {
public sealed partial class Engine {
    static readonly Regex allowed=new Regex(
        @"^(?:\+\d{1,12}ms )?(?:"+
        @"TS3VR \d+(?:\.\d+){1,3} win32 startup-v3|"+
        @"game=TS3W?\.exe|win32-[0-9.]{3,24}|mode=(?:windows-d3d9|vr-factory)|"+
        @"present=(?:dxgi\.dll|dinput8\.dll|winmm\.dll|version\.dll|ddraw\.dll|TS3Patch\.asi)|"+
        @"(?:logical-processors|ram-gib|adapter-vendor|adapter-device|eye-width|eye-height|xr-result|xr-begin|xr-system-error|controller-spaces|load-error|dxvk-load-error|startup-product-mask|d3d9-create-device|present-error|hand-material-error|xr-(?:begin|end|wait)-error)=-?\d{1,12}|"+
        @"(?:runtime-v2|first-world-stereo|module-detached|worldinfo-activated|worldinfo-not-ready|no-headset|unknown-executable|vr-off-or-no-config|invalid-profile|runtime-not-loaded-or-incompatible|runtime-manifest-unavailable|runtime-init-busy|runtime-profile-mismatch|vr-init-failed|startup-exception|build-check-failed|unreadable-executable|(?:scripts|gameplay|simcore)-unverified|controller-actions-failed|controller-input-off|vulkan-negotiation-failed|d3d9-attach-failed|dxvk-factory-unavailable|missing-(?:control-atlas|hand-mesh|runtime|dxvk|xr-loader|xr-relay)|xr-(?:graphics-attached|graphics-attach-failed|loader-unavailable|instance-unavailable|vulkan-unavailable|session-created|session-resources-failed))|"+
        @"ui=(?:entry-panels|entry-map|entry-fallback|studio-aim|studio-style|lesson|lesson-exit|lesson-catalog|lesson-motion)|"+
        @"world-pipeline traversal=[01] lod=[01] cutaway=[01] visibility=[01] admission=[01]|"+
        @"scene=(?:hub|loading|playflow|town|lot|sim|pet|world|live|build|buy)|perf scene=(?:hub|loading|playflow|town|lot|sim|pet|world|live|build|buy) n=\d+ ms=\d+ avg_us=\d+ max_us=\d+ gt20=\d+ gt50=\d+ present_errors=\d+|"+
        @"setup=[0-9.]{3,18}|setup=[0-9.]{3,18} lang=(?:en|de) (?:(?:install|update|remove|repair)-(?:start|failed|ok)|preflight-(?:initial|running|paths|build(?:-\d)?|resources|profile|existing-files|proxy|package|cached-setup|mod-packages)|resources-(?:ok|[0-6])|display-(?:adjusted|not-adjusted)|host windows=(?:32|64) xr-x86=(?:present|missing|unknown) version=(?:unknown|[0-9.]{3,30})|cleanup-pending|rollback-(?:ok|incomplete) step=(?:verification|proxy|package|rules|cache|calibration|generated|module))"+@"(?: hr=[0-9A-F]{8})?|\[no-detach-observed\])\z",RegexOptions.CultureInvariant);
    const string Signature="TS3VR Support v1\r\n";
    const int Capacity=256*1024;
    static string ReportFile(string root){return Path.Combine(root,@"Logs\TS3VR-Support.txt");}
    static bool KnownLine(string line) {
        return line=="[previous-session-no-detach-observed]"||line=="[previous-session-detached]"||line=="[continued]"||
            Regex.IsMatch(line,@"^\[game [0-9.]{3,18} win32\]\z")||
            (line.Length<=235 && allowed.IsMatch(line));
    }
    static string ReadReport(string root){
        string path=ReportFile(root);
        Guard(path);
        if(!File.Exists(path))return "";
        using(var file=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite)){
            if(file.Length>Capacity)return null;
            byte[] b=new byte[(int)file.Length];
            if(file.Read(b,0,b.Length)!=b.Length)return null;
            string text=Encoding.ASCII.GetString(b);
            if(!text.StartsWith(Signature,StringComparison.Ordinal)||!text.EndsWith("\r\n",StringComparison.Ordinal))return null;
            foreach(string line in text.Substring(Signature.Length).Split(new[]{"\r\n"},StringSplitOptions.RemoveEmptyEntries))
                if(!KnownLine(line))return null;
            return text;
        }
    }
    // Same location, header and ceiling as the game's independent native writer.
    // Include only fixed steps, environment classes and numeric errors. No exception messages.
    static void AddSetupEvent(string root,string line){
        string path=ReportFile(root);
        Guard(path);
        if(!KnownLine(line))return;
        using(var f=new FileStream(path,FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.Read)){
            if(f.Length>Capacity)return;
            var header=Encoding.ASCII.GetBytes(Signature);
            if(f.Length>0){
                var b=new byte[header.Length];
                if(f.Read(b,0,b.Length)!=b.Length || !b.SequenceEqual(header))return;
            }
            byte[] data=Encoding.ASCII.GetBytes(line+"\r\n");
            if(f.Length+data.Length>Capacity){
                f.Position=f.Length-Capacity/2;
                byte[] recent=new byte[Capacity/2];
                if(f.Read(recent,0,recent.Length)!=recent.Length)return;
                int cut=Array.IndexOf(recent,(byte)10);
                if(cut<0)return;
                f.Position=0;
                f.Write(header,0,header.Length);
                f.Write(recent,cut+1,recent.Length-cut-1);
                f.SetLength(f.Position);
            }
            if(f.Length==0)f.Write(header,0,header.Length);
            f.Position=f.Length;
            f.Write(data,0,data.Length);
        }
    }
    internal static void Support(Window owner){
        ShowReport(owner,Local);
    }
    static void ShowReport(Window owner,string root){
        string report=ReadReport(root);
        bool hasReport=!String.IsNullOrEmpty(report);
        string info=report==null?Ui.L("The report contains unexpected data. Please do not share it.",
            "Der Bericht enthält unerwartete Daten. Bitte gib ihn nicht weiter."):
            hasReport?Ui.L("TS3VR saves this file on your PC. Nothing is sent automatically. Review the report before sharing it with support.",
                "TS3VR speichert diese Datei auf deinem PC. Es wird nichts automatisch gesendet. Prüfe den Bericht, bevor du ihn weitergibst."):
            File.Exists(Path.Combine(root,"NoLocalLogs"))?Ui.L("Local logging was disabled in a previous version.",
                "Die Protokollierung wurde in einer früheren Version deaktiviert."):
            Ui.L("No report yet. TS3VR creates it automatically during installation or when you start the game.",
                "Es liegt noch kein Bericht vor. TS3VR legt ihn bei der Installation oder beim Spielstart automatisch an.");
        var panel=new DockPanel{Margin=new Thickness(20,18,20,16)};
        var dlg=new Window{Owner=owner,Title=Ui.L("TS3VR – Support report","TS3VR – Fehlerbericht"),Width=694,Height=hasReport?475:214,
            MinHeight=200,MinWidth=500,Background=new SolidColorBrush(Color.FromRgb(207,239,255)),
            WindowStartupLocation=WindowStartupLocation.CenterOwner,Content=panel,
            FontFamily=new FontFamily("Trebuchet MS"),FontSize=15,Foreground=new SolidColorBrush(Color.FromRgb(16,54,112))};
        var note=new TextBlock{TextWrapping=TextWrapping.Wrap,Text=info,Margin=new Thickness(0,0,0,12)};
        DockPanel.SetDock(note,Dock.Top);panel.Children.Add(note);
        var buttons=new StackPanel{Orientation=Orientation.Horizontal,HorizontalAlignment=HorizontalAlignment.Right,Margin=new Thickness(0,12,0,0)};
        DockPanel.SetDock(buttons,Dock.Bottom);panel.Children.Add(buttons);
        var close=new Button{Content=Ui.L("Close","Schließen"),IsCancel=true,MinWidth=105,Height=32};
        buttons.Children.Add(close);
        if(hasReport){
            var show=new Button{Content=Ui.L("Show file in folder","Datei im Ordner zeigen"),MinWidth=196,Height=32,IsDefault=true,Margin=new Thickness(10,0,0,0)};
            show.Click+=(s,e)=>{
                try {
                    if(String.IsNullOrEmpty(ReadReport(root)))throw new IOException();
                    string explorer=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"explorer.exe");
                    Process.Start(new ProcessStartInfo(explorer,"/select,\""+ReportFile(root)+"\""){UseShellExecute=false});
                }catch{MessageBox.Show(dlg,Ui.L("Could not open the report folder.","Der Ordner lässt sich nicht öffnen."),dlg.Title);}
            };
            buttons.Children.Add(show);
        }
        var box=new TextBox{Text=report??"",IsReadOnly=true,FontFamily=new FontFamily("Consolas"),FontSize=13,
            Foreground=dlg.Foreground,Background=new SolidColorBrush(Color.FromRgb(245,252,255)),
            Visibility=hasReport?Visibility.Visible:Visibility.Collapsed,
            Padding=new Thickness(9),TextWrapping=TextWrapping.Wrap,VerticalScrollBarVisibility=ScrollBarVisibility.Auto};
        box.Loaded+=(s,e)=>box.ScrollToEnd();
        panel.Children.Add(box);
        dlg.ShowDialog();
    }
}
}
