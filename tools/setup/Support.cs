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
        @"(?:logical-processors|ram-gib|adapter-vendor|adapter-device|eye-width|eye-height|xr-result|xr-begin|xr-system-error|xr-attach-stage|controller-spaces|load-error|dxvk-load-error|startup-product-mask|d3d9-create-device|present-error|hand-material-error|xr-(?:begin|end|wait)-error)=-?\d{1,12}|"+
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
    static readonly string[] LogNames={"TS3VR-Latest.log","TS3VR-Previous.log","TS3VR-Support.txt"};
    const string Session="TS3VR Session v1\r\n";
    static string ReadReport(string root){return ReadLog(root,2);}
    static string LogFile(string root,int index){return Path.Combine(root,"Logs",LogNames[index]);}
    static string ReadLog(string root,int index){
        string path=LogFile(root,index);
        Guard(path);
        if(!File.Exists(path))return "";
        using(var file=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite)){
            if(file.Length>Capacity)return null;
            byte[] b=new byte[(int)file.Length];
            if(file.Read(b,0,b.Length)!=b.Length)return null;
            string text=Encoding.ASCII.GetString(b);
            string header=index<2?Session:Signature;
            if(!text.StartsWith(header,StringComparison.Ordinal)||!text.EndsWith("\r\n",StringComparison.Ordinal))return null;
            string[] lines=text.Substring(header.Length).Split(new[]{"\r\n"},StringSplitOptions.RemoveEmptyEntries);
            if(index<2 && (lines.Length==0 || !Regex.IsMatch(lines[0],@"^\[game [0-9.]{3,18} win32\]\z")))return null;
            for(int i=0;i<lines.Length;i++){
                string line=lines[i];
                if(index<2 && i>0){
                    if(line=="[continued]" || (line=="module-detached" && i==lines.Length-1))continue;
                    if(!line.StartsWith("+",StringComparison.Ordinal) || line.Contains(" lang="))return null;
                    if(Regex.IsMatch(line,@"^\+[0-9]{1,12}ms grip one=[01] two=[01] blocked=[01] moved=[01] zoom=[01] pin=[01]\z"))continue;
                }
                if(!KnownLine(line))return null;
            }
            return text;
        }
    }
    // Combined report for setup diagnostics and compatibility with earlier releases.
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
    internal static bool MissingBridge(string report){
        if(String.IsNullOrEmpty(report))return false;
        int pos=report.LastIndexOf("[game ",StringComparison.Ordinal);
        if(pos<0)return false;
        string last=report.Substring(pos);
        return last.Contains("ms worldinfo-not-ready") && !last.Contains("ms worldinfo-activated") &&
            (last.Contains("ms first-world-stereo") || last.Contains("ms scene=playflow") || last.Contains("ms scene=live"));
    }
    static void ShowReport(Window owner,string root){
        var panel=new DockPanel{Margin=new Thickness(20,18,20,16)};
        var dlg=new Window{Owner=owner,Title="TS3VR Logs",Width=694,Height=510,
            MinHeight=330,MinWidth=552,Background=new SolidColorBrush(Color.FromRgb(207,239,255)),
            WindowStartupLocation=WindowStartupLocation.CenterOwner,Content=panel,
            FontFamily=new FontFamily("Trebuchet MS"),FontSize=15,Foreground=new SolidColorBrush(Color.FromRgb(16,54,112))};
        var pick=new ComboBox{Margin=new Thickness(0,0,0,10),MinHeight=28};
        string[] labels={Ui.L("Latest game","Letzte Sitzung"),Ui.L("Previous game","Vorletzte Sitzung"),Ui.L("Setup and history","Setup und Verlauf")};
        var indexes=new List<int>();
        for(int i=0;i<LogNames.Length;i++){
            if(!File.Exists(LogFile(root,i)))continue;
            indexes.Add(i);pick.Items.Add(labels[i]+"    "+LogNames[i]);
        }
        DockPanel.SetDock(pick,Dock.Top);panel.Children.Add(pick);
        var note=new TextBlock{TextWrapping=TextWrapping.Wrap,Margin=new Thickness(0,0,0,12)};
        DockPanel.SetDock(note,Dock.Top);panel.Children.Add(note);
        var buttons=new StackPanel{Orientation=Orientation.Horizontal,HorizontalAlignment=HorizontalAlignment.Right,Margin=new Thickness(0,12,0,0)};
        DockPanel.SetDock(buttons,Dock.Bottom);panel.Children.Add(buttons);
        var close=new Button{Content=Ui.L("Close","Schließen"),IsCancel=true,MinWidth=102,Height=32};
        var show=new Button{Content=Ui.L("Show file in folder","Datei im Ordner zeigen"),MinWidth=186,Height=32,Margin=new Thickness(10,0,0,0)};
        var copy=new Button{Content=Ui.L("Copy file","Datei kopieren"),MinWidth=145,Height=32,Margin=new Thickness(10,0,0,0)};
        buttons.Children.Add(close);buttons.Children.Add(show);buttons.Children.Add(copy);
        var box=new TextBox{IsReadOnly=true,FontFamily=new FontFamily("Consolas"),FontSize=13,
            Foreground=dlg.Foreground,Background=new SolidColorBrush(Color.FromRgb(245,252,255)),
            Padding=new Thickness(9),TextWrapping=TextWrapping.Wrap,VerticalScrollBarVisibility=ScrollBarVisibility.Auto};
        panel.Children.Add(box);
        Action refresh=()=>{
            int index=pick.SelectedIndex<0?-1:indexes[pick.SelectedIndex];
            string report=null;
            try{report=index<0?"":ReadLog(root,index);}catch{}
            bool ok=!String.IsNullOrEmpty(report);
            string info=report==null?Ui.L("This file contains unexpected data or cannot be read. Please don't share it.",
                "Diese Datei enthält unerwartete Daten oder lässt sich nicht lesen. Bitte gib sie nicht weiter."):
                !ok?File.Exists(Path.Combine(root,"NoLocalLogs"))?Ui.L("Local logging was disabled in a previous version.",
                    "Die Protokollierung wurde in einer früheren Version deaktiviert."):
                    Ui.L("No log yet. You can still report a bug. If setup failed, include the error message.",
                         "Es gibt noch kein Protokoll. Du kannst einen Fehler auch ohne Datei melden. Bei Installationsproblemen genügt die Fehlermeldung."):
                index==2?Ui.L("This file includes setup and game history. For setup problems the error message is usually enough. Only share this file privately.",
                    "Diese Datei enthält den Setup- und Spielverlauf. Bei Problemen mit dem Setup genügt meist die Fehlermeldung. Gib diese Datei nur privat weiter."):
                Ui.L("One log is enough. If you restarted the game once after the problem, choose Previous game. Check for personal details before sharing. Nothing is sent automatically.",
                    "Eine Datei genügt. Hast du das Spiel nach dem Problem einmal neu gestartet, wähle „Vorletzte Sitzung“. Prüfe die Datei vor der Weitergabe auf persönliche Daten. Es wird nichts automatisch gesendet.");
            if(MissingBridge(report))
                info+="\n"+Ui.L("The VR controls package did not respond. If you changed the game language, select its data folder in setup and choose Repair or Update.",
                    "Das VR-Paket hat nicht geantwortet. Falls du die Spielsprache geändert hast, wähle im Setup den neuen Sims-Ordner und dann Reparieren oder Aktualisieren.");
            note.Text=info;
            show.IsEnabled=copy.IsEnabled=ok;
            copy.Content=Ui.L("Copy file","Datei kopieren");
            box.Text=report??"";box.ScrollToEnd();
        };
        pick.SelectionChanged+=(sender,e)=>refresh();
        if(indexes.Count==0){
            pick.Visibility=show.Visibility=copy.Visibility=box.Visibility=Visibility.Collapsed;
            dlg.Height=240;dlg.MinHeight=218;refresh();
        }else pick.SelectedIndex=0;
        Func<string> verified=()=>{
            int index=indexes[pick.SelectedIndex];
            string fresh=ReadLog(root,index);
            if(String.IsNullOrEmpty(fresh)||fresh!=box.Text){
                refresh();
                throw new IOException();
            }
            return LogFile(root,index);
        };
        show.Click+=(s,e)=>{
            try{
                string explorer=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"explorer.exe");
                Process.Start(new ProcessStartInfo(explorer,"/select,\""+verified()+"\""){UseShellExecute=false});
            }catch{MessageBox.Show(dlg,Ui.L("Close the game and check the log again.","Schließe das Spiel und prüfe das Protokoll erneut."),dlg.Title);}
        };
        copy.Click+=(s,e)=>{
            try{
                var files=new System.Collections.Specialized.StringCollection();
                files.Add(verified());
                Clipboard.SetFileDropList(files);
                copy.Content=Ui.L("File copied","Datei kopiert");
            }catch{MessageBox.Show(dlg,Ui.L("Close the game and try again, or use Show file in folder.",
                "Schließe das Spiel und versuche es erneut oder wähle „Datei im Ordner zeigen“."),dlg.Title);}
        };
        dlg.ShowDialog();
    }
}
}
