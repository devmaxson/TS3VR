using System;
using System.IO;
using System.Text;
using System.Diagnostics;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Reflection;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Input;
using System.Threading.Tasks;
using System.Windows.Threading;
using Forms=System.Windows.Forms;
[assembly:AssemblyTitle("The Sims 3 VR – Setup")]
[assembly:AssemblyProduct("TS3VR")]
[assembly:AssemblyVersion("0.9.1.0")]
[assembly:AssemblyFileVersion("0.9.1.0")]
[assembly:AssemblyInformationalVersion("0.9.1")]
namespace TS3VR {
public sealed class Setup : Window {
    readonly Grid screen;
    string folder="",profile="",installedProfile;
    Engine engine;
    const string IssuesUrl="https://github.com/devmaxson/TS3VR/issues";
    bool removing,done,working,usingManualCopy,securityRequested;
    void SetFooterEnabled(bool enabled){
        foreach(var name in new[]{"ReportBug","Support","Notices"})Get<Button>(name).IsEnabled=enabled;
    }
    Button go,cancel,browse,remove,pick;
    T Get<T>(string name) where T:FrameworkElement {return (T)screen.FindName(name);}
    void Label(string k,string value) {Get<TextBlock>(k).Text=value;}
    static object View(string file) {
        using(var s=typeof(Setup).Assembly.GetManifestResourceStream(file))
            using(var t=new StreamReader(s))return XamlReader.Parse(t.ReadToEnd());
    }
    // Only the local, signed-off notice resource is read. No web view or network calls.
    static void ShowNotices(Window owner) {
        string[] entries;
        using(var stream=typeof(Setup).Assembly.GetManifestResourceStream("Notices.txt"))
        using(var reader=new StreamReader(stream))entries=reader.ReadToEnd().Split('\f');
        var select=new ComboBox{FontSize=16,MinHeight=30,Margin=new Thickness(0,0,0,12)};
        var body=new TextBox{IsReadOnly=true,TextWrapping=TextWrapping.Wrap,FontSize=15,
            Background=new SolidColorBrush(Color.FromRgb(245,251,255)),Foreground=new SolidColorBrush(Color.FromRgb(15,48,93)),
            BorderBrush=new SolidColorBrush(Color.FromRgb(105,148,193)),Padding=new Thickness(14,12,12,12),
            VerticalScrollBarVisibility=ScrollBarVisibility.Auto,HorizontalScrollBarVisibility=ScrollBarVisibility.Disabled};
        foreach(string entry in entries)select.Items.Add(entry.Substring(0,entry.IndexOf('\n')));
        select.SelectionChanged+=(s,e)=>{
            if(select.SelectedIndex<0)return;
            string entry=entries[select.SelectedIndex];
            body.Text=entry.Substring(entry.IndexOf('\n')+1).Replace("\n","\r\n");
            body.Select(0,0);body.ScrollToHome();
        };
        select.SelectedIndex=Ui.L("en","de")=="de"?2:0;
        var panel=new DockPanel{Margin=new Thickness(20,18,20,16)};
        var done=new Button{Content=Ui.L("Close","Schließen"),IsCancel=true,MinWidth=110,Height=32,
            HorizontalAlignment=HorizontalAlignment.Right,Margin=new Thickness(0,12,0,0)};
        DockPanel.SetDock(select,Dock.Top);panel.Children.Add(select);
        DockPanel.SetDock(done,Dock.Bottom);panel.Children.Add(done);panel.Children.Add(body);
        var dlg=new Window{Owner=owner,Title=Ui.L("TS3VR – Use, privacy and licenses","TS3VR – Nutzung, Datenschutz und Lizenzen"),
            Width=Math.Min(700,SystemParameters.WorkArea.Width-18),Height=Math.Min(565,SystemParameters.WorkArea.Height-18),
            MinWidth=380,MinHeight=245,WindowStartupLocation=WindowStartupLocation.CenterOwner,
            Background=new SolidColorBrush(Color.FromRgb(207,239,255)),FontFamily=new FontFamily("Trebuchet MS"),
            Content=panel};
        dlg.ShowDialog();
    }
    void DrawHeader(){
        var picture=new System.Windows.Media.Imaging.BitmapImage();
        using(var stream=typeof(Setup).Assembly.GetManifestResourceStream("Coast.jpg")){
            picture.BeginInit();
            picture.CacheOption=System.Windows.Media.Imaging.BitmapCacheOption.OnLoad;
            picture.StreamSource=stream;
            picture.EndInit();picture.Freeze();
        }
        Get<Image>("Landscape").Source=picture;
        Label("Tagline", Ui.L("Unofficial VR mod","Inoffizielle VR-Mod"));
        Label("GameLabel",Ui.L("Game folder","Spielordner"));
        Label("ProfileLabel",Ui.L("Game data","Spielerdaten"));
        foreach(var pair in new[]{new[]{"Folder","GameLabel"},new[]{"Profile","ProfileLabel"}})
            System.Windows.Automation.AutomationProperties.SetName(Get<TextBox>(pair[0]),Get<TextBlock>(pair[1]).Text);
        Get<Button>("Browse").Content=Ui.L("_Browse…","_Durchsuchen …");
        Get<Button>("PickProfile").Content=Ui.L("Change…","Ändern …");
        Get<Button>("Remove").Content=Ui.L("Uninstall","Mod entfernen");
        var layer=Get<Canvas>("Wordmark");
        var face=new Typeface(new FontFamily("Trebuchet MS"),FontStyles.Normal,FontWeights.Bold,FontStretches.Normal);
        double x=0;
        foreach(string part in new[]{Ui.L("The Sims 3","Die Sims 3"),"VR"}){
            var t=new FormattedText(part,System.Globalization.CultureInfo.InvariantCulture,FlowDirection.LeftToRight,face,47,Brushes.White,1);
            var shape=t.BuildGeometry(new Point(x,0));
            x+=t.Width+14;
            var fill=part=="VR"?
                new LinearGradientBrush(Color.FromRgb(239,255,164),Color.FromRgb(156,234,61),90):
                new LinearGradientBrush(Colors.White,Color.FromRgb(221,246,255),90);
            var back=new SolidColorBrush(Color.FromRgb(13,49,111));
            var p=new System.Windows.Shapes.Path{Data=shape,Fill=back,Stroke=back,
                StrokeThickness=3.6,StrokeLineJoin=PenLineJoin.Round,RenderTransform=new TranslateTransform(0,1.8)};
            p.Effect=new System.Windows.Media.Effects.DropShadowEffect{Color=Color.FromRgb(5,35,85),BlurRadius=4,ShadowDepth=2,Opacity=.48};
            layer.Children.Add(p);
            layer.Children.Add(new System.Windows.Shapes.Path{Data=shape,Fill=fill});
        }
    }
    readonly Func<string,string,Engine> open;
    Func<RetrySelection,bool> restart;
    public Setup(bool uninstall):this(uninstall,Engine.Open,Engine.Detect,Engine.ExistingProfile){
        restart=RestartSetup;
    }
    internal Setup(bool uninstall,Func<string,string,Engine> factory,Func<string> detect,Func<string> locateProfile){
        open=factory;
        Title=Ui.L("The Sims 3 VR – Setup","Die Sims 3 VR – Setup");
        screen=(Grid)View("Window.xaml");
        Get<ContentControl>("Gem").Content=View("Crystal.xaml");
        DrawHeader();
        Content=new Viewbox {Child=screen};Fit(450);
        ResizeMode=ResizeMode.CanMinimize;SizeToContent=SizeToContent.WidthAndHeight;
        WindowStartupLocation=WindowStartupLocation.CenterScreen;UseLayoutRounding=true;
        go=Get<Button>("Go");cancel=Get<Button>("Cancel");browse=Get<Button>("Browse");
        remove=Get<Button>("Remove");pick=Get<Button>("PickProfile");
        var terms=Get<Button>("Notices");
        terms.Content=Ui.L("Notices","Hinweise");
        terms.ToolTip=Ui.L("Use, privacy and third-party licenses","Nutzung, Datenschutz und Lizenzen");
        terms.Click+=(s,e)=>{if(!working)try{ShowNotices(this);}catch{MessageBox.Show(this,Ui.L("Could not display the notices.","Hinweise konnten nicht geöffnet werden."),Title);}};
        var support=Get<Button>("Support");
        var reportBug=Get<Button>("ReportBug");
        reportBug.Content=Ui.L("Report a bug","Fehler melden");
        reportBug.ToolTip="GitHub · TS3VR Issues";
        reportBug.Click+=(s,e)=>{
            if(working)return;
            try{Process.Start(new ProcessStartInfo(IssuesUrl){UseShellExecute=true});}
            catch{MessageBox.Show(this,Ui.L("Open this page in your browser.","Öffne diese Seite im Browser.")+"\n"+IssuesUrl,Title);}
        };
        support.Content="Logs";
        support.ToolTip=Ui.L("View the latest and previous game logs","Protokolle der letzten beiden Spielsitzungen ansehen");
        support.Click+=(s,e)=>{if(!working)try{Engine.Support(this);}catch{MessageBox.Show(this,Ui.L("Report unavailable.","Bericht nicht verfügbar."),Title);}};
        removing=uninstall;
        browse.Click+=(s,e)=>Select(false);
        pick.Click+=(s,e)=>Select(true);
        remove.Click+=(s,e)=>{if(installedProfile!=null)profile=installedProfile;removing=true;Get<CheckBox>("RemoveSettings").IsChecked=false;Refresh();};
        cancel.Click+=(s,e)=>{if(removing&&!done&&copy==null){removing=false;Refresh();}else Close();};
        cancel.IsCancel=false;
        PreviewKeyDown+=(s,e)=>{if(e.Key==Key.Escape&&!working){Close();e.Handled=true;}};
        Get<Button>("Copy").Click+=(s,e)=>OpenDestination();
        Get<Button>("Security").Click+=(s,e)=>OpenSecurity();
        Get<Button>("Security").Content=Ui.L("Allow access…","Zugriff zulassen …");
        Get<CheckBox>("RemoveSettings").Content=Ui.L("Also remove my VR settings","Auch meine VR-Einstellungen entfernen");
        Closed+=(s,e)=>{watch.Stop();if(copy!=null)copy.Close();};
        watch.Interval=TimeSpan.FromSeconds(1);
        watch.Tick+=(s,e)=>{
            if(copy==null||done){watch.Stop();return;}
            if(++checks>300){
                watch.Stop();
                Label("GuideHint",removing?
                    Ui.L("Once the listed files are removed, select Try again.","Wenn die genannten Dateien entfernt sind, wähle „Wiederholen“."):
                    Ui.L("Once you have pasted the files, select Try again.","Wenn du die Dateien eingefügt hast, wähle „Wiederholen“."));
                return;
            }
            if(working)return;
            try{if(copy.Ready){watch.Stop();Continue();}}catch(IOException){}catch(UnauthorizedAccessException){}catch{watch.Stop();}
        };
        go.Click+=(s,e)=>Continue();
        Closing+=(s,e)=>{if(working)e.Cancel=true;};
        try{folder=detect();profile=locateProfile();Refresh();}
        catch(Exception ex){Error(ex);}
    }
    void Select(bool docs){
        if(!docs){
            var dlg=new Microsoft.Win32.OpenFileDialog {
                Title=Ui.L("Select the game executable in Game\\Bin","Wähle die Spielanwendung im Ordner Game\\Bin aus"),
                Filter=Ui.L("The Sims 3|TS3W.exe;TS3.exe;Sims3Launcher.exe;Sims3LauncherW.exe","Die Sims 3|TS3W.exe;TS3.exe;Sims3Launcher.exe;Sims3LauncherW.exe"),
                CheckFileExists=true,Multiselect=false};
            if(Directory.Exists(folder))dlg.InitialDirectory=Directory.Exists(Path.Combine(folder,@"Game\Bin"))?Path.Combine(folder,@"Game\Bin"):folder;
            if(dlg.ShowDialog(this)!=true)return;
            folder=Path.GetDirectoryName(Path.GetDirectoryName(Engine.Resolve(dlg.FileName)));
        }else{
            using(var dlg=new Forms.FolderBrowserDialog()){
                dlg.Description=Ui.L("Select the folder in Documents containing Options.ini for The Sims 3.","Wähle unter Dokumente den Sims-Ordner mit der Datei Options.ini.");
                dlg.SelectedPath=Directory.Exists(profile)?profile:Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
                dlg.ShowNewFolderButton=false;
                if(dlg.ShowDialog()!=Forms.DialogResult.OK)return;
                profile=dlg.SelectedPath;
            }
        }
        Refresh();
    }
    void Badge(bool ok){
        var fill=new RadialGradientBrush(ok?Color.FromRgb(59,206,113):Color.FromRgb(239,163,39),
            ok?Color.FromRgb(0,86,67):Color.FromRgb(148,56,17));
        fill.GradientOrigin=new Point(.55,.9);
        fill.RadiusX=.57;fill.RadiusY=.54;
        Get<Border>("Badge").Background=fill;
        Get<TextBlock>("Mark").Visibility=ok?Visibility.Collapsed:Visibility.Visible;
        Get<System.Windows.Shapes.Path>("Tick").Visibility=ok?Visibility.Visible:Visibility.Collapsed;
    }
    static string Explain(Exception e){
        if(e is UnauthorizedAccessException)return Ui.L("Windows denied access. Check the permissions for the game and data folders.","Windows verweigert den Schreibzugriff. Prüfe die Berechtigungen für deinen Spiel- und Dokumente-Ordner.");
        return e.Message;
    }
    void Fit(double height){
        screen.Height=height;
        var view=(Viewbox)Content;
        var area=SystemParameters.WorkArea;
        double scale=Math.Min(1.0,Math.Min((area.Height-54)/height,(area.Width-24)/836));
        view.Width=836*scale;view.Height=height*scale;
    }
    void Info(string text){
        bool visible=!string.IsNullOrEmpty(text);
        Get<Border>("Info").Visibility=visible?Visibility.Visible:Visibility.Collapsed;
        bool preferences=Get<Border>("Preferences").Visibility==Visibility.Visible;
        Fit(450+(visible?80:0)+(preferences?75:0));
        Label("Details",text); Get<TextBlock>("Details").ToolTip=text;
    }
    void Error(Exception err){
        Get<Border>("Preferences").Visibility=Visibility.Collapsed;
        go.IsEnabled=false;Badge(false);
        Label("Title",Ui.L("Installation folders","Installationsordner"));
        Label("Check",Ui.L("Setup cannot continue","Installation nicht möglich"));Label("XR","");
        Info(Explain(err));
    }
    void Refresh(){
        bool installed=false;go.IsEnabled=false;
        var path=Get<TextBox>("Folder");
        path.Text=folder;path.ToolTip=folder;path.CaretIndex=0;
        var data=Get<TextBox>("Profile");
        data.Text=profile.Length==0?Ui.L("Select the game data folder in Documents","Sims-Ordner unter Dokumente auswählen"):profile;
        data.ToolTip=profile;data.CaretIndex=0;
        try{
            engine=open(folder,installedProfile??profile);
            installed=engine.Installed;
            if(installed){
                installedProfile=engine.Profile;
                if(!removing)engine=engine.ForProfile(profile);
            }else installedProfile=null;
            if(!installed)removing=false;
            engine.CheckReady(removing);
            go.IsEnabled=true;Badge(true);
            Label("Check",removing?Ui.L("Saves and other mods will be kept.","Spielstände und andere Mods bleiben erhalten."):engine.Status);
            Label("XR",removing?"":engine.OpenXR);
            var proposed=removing?null:engine.RecommendedDisplay();
            Get<Border>("Preferences").Visibility=removing||proposed!=null?Visibility.Visible:Visibility.Collapsed;
            Get<CheckBox>("RemoveSettings").Visibility=removing?Visibility.Visible:Visibility.Collapsed;
            Get<CheckBox>("AutoDisplay").Visibility=proposed!=null?Visibility.Visible:Visibility.Collapsed;
            if(proposed!=null)Get<CheckBox>("AutoDisplay").Content=Ui.L(
                "Match the game to my screen","Spielauflösung an meinen Bildschirm anpassen")+" ("+proposed.Size+")";
            Label("PreferenceDetail",removing?
                Ui.L("Panel positions, controls and VR graphics settings will be reset if selected.",
                     "Panelpositionen, Steuerung und VR-Grafik werden bei Auswahl zurückgesetzt."):
                Ui.L("Only the game’s screen resolution is adjusted.","Nur die Bildschirmauflösung des Spiels wird angepasst."));
            Info(removing?"":engine.Warning);
        }catch(Exception err){Error(err);}
        browse.IsEnabled=!installed;
        pick.IsEnabled=!removing && (installed || installedProfile==null);
        pick.ToolTip=Ui.L("Choose the data folder for your current game language.",
                          "Wähle den Sims-Ordner der aktuellen Spielsprache.");
        remove.Visibility=installed&&!removing?Visibility.Visible:Visibility.Collapsed;
        Get<TextBlock>("Version").Visibility=remove.Visibility==Visibility.Visible?Visibility.Collapsed:Visibility.Visible;
        if(go.IsEnabled)Label("Title",removing?Ui.L("Uninstall The Sims 3 VR?","Die Sims 3 VR entfernen?"):installed?Ui.L("The Sims 3 VR is installed","Deine VR-Installation"):Ui.L("Ready to install","Bereit zur Installation"));
        go.Content=removing?Ui.L("Uninstall","Mod entfernen"):installed?(engine.Update?Ui.L("Update","Aktualisieren"):Ui.L("Repair","Reparieren")):Ui.L("Install","Installieren");
        cancel.Content=removing?Ui.L("Back","Zurück"):Ui.L("Cancel","Abbrechen");
    }
    readonly System.Windows.Threading.DispatcherTimer watch=new System.Windows.Threading.DispatcherTimer();
    int checks;
    Engine.CopyStep copy;
    void BeginGuide(){
        watch.Stop();
        if(copy!=null){copy.Close();copy=null;}
        copy=engine.Guide(removing);
        Get<Grid>("Regular").Visibility=Visibility.Collapsed;
        Get<Grid>("Guide").Visibility=Visibility.Visible;Fit(removing?545:525);
        go.Content=Ui.L("Try again","Wiederholen");go.IsEnabled=true;cancel.IsEnabled=true;cancel.Content=Ui.L("Cancel","Abbrechen");
        Get<Button>("Copy").IsEnabled=Get<Button>("Security").IsEnabled=true;
        remove.Visibility=Visibility.Collapsed;
        Get<TextBlock>("Version").Visibility=Visibility.Visible;
        bool singleFile=copy.Files.Length==1 && File.Exists(copy.Files[0]);
        Label("GuideTitle",Ui.L("File access blocked","Dateizugriff blockiert"));
        Label("GuideBody",removing?
            Ui.L("Setup could not remove the mod files from your Sims 3 folder.","Das Setup konnte die Moddateien nicht aus deinem Sims-Ordner entfernen."):
            singleFile?Ui.L("Setup could not copy the file to your Sims 3 folder.","Das Setup konnte die Datei nicht in deinen Sims-Ordner kopieren."):
                       Ui.L("Setup could not copy the files to your Sims 3 folder.","Das Setup konnte die Dateien nicht in deinen Sims-Ordner kopieren."));
        Label("SecurityHint",Ui.L("Add TS3VR from Recently blocked apps in Windows Security. Then select Try again.",
                                  "Füge TS3VR in Windows-Sicherheit unter „Zuletzt blockierte Apps“ hinzu. Wähle anschließend „Wiederholen“."));
        Label("ManualLabel",removing?Ui.L("Remove manually","Manuell entfernen"):Ui.L("Install manually","Manuell einfügen"));
        Get<StackPanel>("RemovalFiles").Visibility=removing?Visibility.Visible:Visibility.Collapsed;
        Label("FileName",copy.Name);
        Label("Target",copy.Folder);Get<TextBlock>("Target").ToolTip=copy.Folder;
        var copyButton=Get<Button>("Copy");
        copyButton.ToolTip=copy.Name+"\n"+copy.Folder;
        copyButton.Content=removing?Ui.L("Open folder","Ordner öffnen"):
            singleFile?Ui.L("Copy file & open folder","Datei kopieren & Ordner öffnen"):
                       Ui.L("Copy files & open folder","Dateien kopieren & Ordner öffnen");
        ShowCopyInstructions();
    }
    void ShowCopyInstructions(){
        if(removing){
            Label("GuideHint",Ui.L("Please open the folder and remove the listed files. Setup will continue automatically.",
                                  "Bitte öffne den Ordner und entferne die angegebenen Dateien. Das Setup wird anschließend automatisch fortgesetzt."));
            return;
        }
        bool singleFile=copy.Files.Length==1 && File.Exists(copy.Files[0]);
        string text=singleFile?Ui.L("Please click the button and paste the file into the folder that opens (Ctrl+V)",
                                  "Bitte klicke auf die Schaltfläche und füge die Datei im geöffneten Ordner ein (Strg+V)"):
                              Ui.L("Please click the button and paste the files into the folder that opens (Ctrl+V)",
                                  "Bitte klicke auf die Schaltfläche und füge die Dateien im geöffneten Ordner ein (Strg+V)");
        if(copy.Replacing)text+=Ui.L(" and confirm replacement"," und bestätige das Ersetzen");
        Label("GuideHint",text+". "+Ui.L("Setup will continue automatically.","Die Installation wird anschließend automatisch fortgesetzt."));
    }
    void OpenDestination(){
        try{
            if(copy==null)return;
            securityRequested=false;
            if(!removing){
                var files=new System.Collections.Specialized.StringCollection();
                files.AddRange(copy.Files);
                Clipboard.SetFileDropList(files);
            }
            System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(copy.Folder){UseShellExecute=true,Verb="open"});
            ShowCopyInstructions();
            checks=0;watch.Start();
        }catch(Exception e){MessageBox.Show(this,e.Message,"Explorer");}
    }
    void OpenSecurity(){
        try{
            watch.Stop();
            Clipboard.SetText(typeof(Setup).Assembly.Location);
            securityRequested=true;
            System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo("windowsdefender://allowappthroughfolder/"){UseShellExecute=true});
        }catch(Exception e){MessageBox.Show(this,e.Message,Ui.L("Windows Security","Windows-Sicherheit"));}
    }
    void Continue(){
        if(done){Close();return;}
        if(copy!=null){
            try{
                watch.Stop();
                // If the user has granted folder access, retry even when
                // no manual paste has occurred. Keep the staged files until
                // the transaction succeeds or the window closes.
                bool ready=copy.Ready;
                if((securityRequested||!ready)&&restart!=null&&!engine.ChangingProfile){
                    var selection=new RetrySelection(folder,profile,removing,
                        Get<CheckBox>("RemoveSettings").IsChecked==true,
                        Get<CheckBox>("AutoDisplay").IsChecked==true);
                    if(restart(selection)){Close();return;}
                    MessageBox.Show(this,Ui.L("Setup could not restart. Close and reopen setup, or use the file option.",
                        "Das Setup konnte nicht neu gestartet werden. Öffne es erneut oder nutze die Kopierhilfe."),"TS3VR");
                    return;
                }
                usingManualCopy=ready&&!securityRequested;
            }catch(Exception e){MessageBox.Show(this,e.Message,"TS3VR");return;}
        }
        Start();
    }
    async void Start(){
        if(working||engine==null)return;
        working=true;SetFooterEnabled(false);
        go.IsEnabled=cancel.IsEnabled=browse.IsEnabled=pick.IsEnabled=remove.IsEnabled=false;
        Get<Button>("Copy").IsEnabled=Get<Button>("Security").IsEnabled=false;
        Get<CheckBox>("RemoveSettings").IsEnabled=Get<CheckBox>("AutoDisplay").IsEnabled=false;
        bool reset=removing&&Get<CheckBox>("RemoveSettings").IsChecked==true;
        bool adapt=!removing&&Get<CheckBox>("AutoDisplay").Visibility==Visibility.Visible&&Get<CheckBox>("AutoDisplay").IsChecked==true;
        bool displayDeferred=adapt&&usingManualCopy;
        try{
            string result=await Task.Run(()=>engine.Apply(removing,reset,adapt&&!displayDeferred,(i,state)=>Dispatcher.Invoke(new Action(()=>{
                Label("Check",state);Label("XR",i+" %");
                if(copy!=null)Label("GuideBody",state+" "+i+" %");}))));
            if(copy!=null){watch.Stop();copy.Close();copy=null;}
            Get<Grid>("Guide").Visibility=Visibility.Collapsed;
            Get<Grid>("Regular").Visibility=Visibility.Visible;
            Get<Border>("Preferences").Visibility=Visibility.Collapsed;
            done=true;
            Label("Title",removing?Ui.L("TS3VR removed","TS3VR wurde entfernt"):Ui.L("Installation complete","Installation abgeschlossen"));
            Label("Check",removing?Ui.L("Your saves and other mods were kept.","Spielstände und andere Mods wurden beibehalten."):
                Ui.L("Connect your headset and start The Sims 3 as usual.","Verbinde dein Headset und starte Die Sims 3 wie gewohnt."));
            Label("XR","");Badge(true);
            Info(removing?"":displayDeferred?Engine.DisplayUnavailable():engine.DisplayNotice);
            if(result.Length>0)MessageBox.Show(this,result,Ui.L("Files kept","Erhaltene Dateien"),MessageBoxButton.OK,MessageBoxImage.Information);
            go.Content=Ui.L("Done","Fertig");go.IsEnabled=true;
            cancel.Visibility=remove.Visibility=Visibility.Collapsed;
            Get<TextBlock>("Version").Visibility=Visibility.Visible;
            go.Focus();
        }catch(Exception ex){
            Get<CheckBox>("RemoveSettings").IsEnabled=Get<CheckBox>("AutoDisplay").IsEnabled=true;
            if(ex is Engine.ProfileWriteException){
                try{
                    if(copy==null||copy.Ready)BeginGuide();
                    else{
                        Label("GuideBody",Ui.L("The folder is still protected. Try again when access is available.",
                            "Der Zugriff auf den Sims-Ordner ist weiterhin gesperrt. Versuche es erneut oder nutze die Kopierhilfe."));
                        go.IsEnabled=cancel.IsEnabled=true;Get<Button>("Copy").IsEnabled=Get<Button>("Security").IsEnabled=true;
                    }
                    return;
                }catch(Exception problem){MessageBox.Show(this,problem.Message,Ui.L("TS3VR – Game package","TS3VR – Spielpaket"));}
            }else MessageBox.Show(this,Explain(ex),Ui.L("TS3VR – Setup paused","TS3VR – Vorgang angehalten"),MessageBoxButton.OK,MessageBoxImage.Warning);
            cancel.IsEnabled=remove.IsEnabled=true;
            if(copy==null)Refresh();
            else{go.IsEnabled=true;Get<Button>("Copy").IsEnabled=Get<Button>("Security").IsEnabled=true;}
        }finally{working=false;SetFooterEnabled(true);}
    }
    // CFA grants apply when an app starts. Resume only after the user
    // selects Try again. The selections travel to the new local process;
    // no profile token, paths or preference values are reported in logs.
    internal sealed class RetrySelection {
        internal readonly string Game,Profile;
        internal readonly bool Remove,Reset,Adapt;
        internal RetrySelection(string game,string profile,bool remove,bool reset,bool adapt){
            Game=game;Profile=profile;Remove=remove;Reset=reset;Adapt=adapt;
        }
        static string Encode(string value){return Convert.ToBase64String(Encoding.UTF8.GetBytes(value));}
        static string Decode(string value){return new UTF8Encoding(false,true).GetString(Convert.FromBase64String(value));}
        internal string Arguments {
            get{return "--retry "+Encode(Game)+" "+Encode(Profile)+" "+(Remove?"remove":"install")+
                " "+(Reset?"1":"0")+" "+(Adapt?"1":"0");}
        }
        internal static RetrySelection Parse(string[] args){
            if(args.Length!=6||args[0]!="--retry"||(args[3]!="install"&&args[3]!="remove")||
                (args[4]!="0"&&args[4]!="1")||(args[5]!="0"&&args[5]!="1")||
                args[1].Length>2048||args[2].Length>2048)return null;
            try{
                string game=Decode(args[1]),profile=Decode(args[2]);
                if(String.IsNullOrWhiteSpace(game)||String.IsNullOrWhiteSpace(profile))return null;
                return new RetrySelection(game,profile,args[3]=="remove",args[4]=="1",args[5]=="1");
            }catch(FormatException){return null;}catch(DecoderFallbackException){return null;}
        }
    }
    [DllImport("kernel32.dll",SetLastError=true)]
    [return:MarshalAs(UnmanagedType.Bool)]
    static extern bool GetNamedPipeClientProcessId(Microsoft.Win32.SafeHandles.SafePipeHandle pipe,out uint id);
    [DllImport("kernel32.dll",SetLastError=true)]
    [return:MarshalAs(UnmanagedType.Bool)]
    static extern bool GetNamedPipeServerProcessId(Microsoft.Win32.SafeHandles.SafePipeHandle pipe,out uint id);
    static string RetryPipe(string token){return "TS3VR.Setup.Retry."+token;}
    static bool RestartSetup(RetrySelection selection){
        return SendRetry(typeof(Setup).Assembly.Location,selection);
    }
    // A restart is a continuation of an already authorized UI action.
    // The local pipe verifies the actual peer process in both directions;
    // a bare command line can never authorize unattended installation.
    internal static bool SendRetry(string executable,RetrySelection selection){
        try{
            string token=Guid.NewGuid().ToString("N");
            var security=new PipeSecurity();
            security.AddAccessRule(new PipeAccessRule(WindowsIdentity.GetCurrent().User,
                PipeAccessRights.ReadWrite,AccessControlType.Allow));
            using(var server=new NamedPipeServerStream(RetryPipe(token),PipeDirection.InOut,1,
                PipeTransmissionMode.Byte,PipeOptions.Asynchronous,4096,4096,security)){
                var wait=server.BeginWaitForConnection(null,null);
                using(var child=Process.Start(new ProcessStartInfo(executable,"--retry "+token){
                    UseShellExecute=false,WorkingDirectory=Path.GetDirectoryName(executable)})){
                    if(child==null||!wait.AsyncWaitHandle.WaitOne(4500))return false;
                    server.EndWaitForConnection(wait);
                    uint client;
                    if(!GetNamedPipeClientProcessId(server.SafePipeHandle,out client)||client!=(uint)child.Id)return false;
                    using(var writer=new BinaryWriter(server,Encoding.UTF8,true)){
                        writer.Write(selection.Arguments);writer.Flush();
                    }
                    var ack=new byte[1];
                    var pending=server.BeginRead(ack,0,1,null,null);
                    return pending.AsyncWaitHandle.WaitOne(4500)&&server.EndRead(pending)==1&&ack[0]==1;
                }
            }
        }catch(IOException){return false;}
         catch(UnauthorizedAccessException){return false;}
         catch(InvalidOperationException){return false;}
         catch(System.ComponentModel.Win32Exception){return false;}
    }
    internal static RetrySelection ReceiveRetry(string executable,string token){
        Guid parsed;
        if(!Guid.TryParseExact(token,"N",out parsed))return null;
        try{
            using(var pipe=new NamedPipeClientStream(".",RetryPipe(token),PipeDirection.InOut,PipeOptions.None,
                TokenImpersonationLevel.Identification)){
                pipe.Connect(5000);
                uint server;
                if(!GetNamedPipeServerProcessId(pipe.SafePipeHandle,out server))return null;
                using(var parent=Process.GetProcessById(checked((int)server))){
                    if(!String.Equals(Path.GetFullPath(parent.MainModule.FileName),Path.GetFullPath(executable),
                        StringComparison.OrdinalIgnoreCase))return null;
                }
                RetrySelection selection;
                using(var reader=new BinaryReader(pipe,Encoding.UTF8,true))
                    selection=RetrySelection.Parse(reader.ReadString().Split(' '));
                if(selection==null)return null;
                pipe.WriteByte(1);pipe.Flush();
                return selection;
            }
        }catch(IOException){return null;}
         catch(UnauthorizedAccessException){return null;}
         catch(TimeoutException){return null;}
         catch(ArgumentException){return null;}
         catch(InvalidOperationException){return null;}
         catch(System.ComponentModel.Win32Exception){return null;}
    }
    static Setup Resume(RetrySelection selection){
        var window=new Setup(selection.Remove,Engine.Open,()=>selection.Game,()=>selection.Profile);
        window.restart=RestartSetup;
        window.Get<CheckBox>("RemoveSettings").IsChecked=selection.Reset;
        window.Get<CheckBox>("AutoDisplay").IsChecked=selection.Adapt;
        // Don't turn an obsolete removal request into an installation if
        // another process changed the installation in the meantime.
        if(window.removing==selection.Remove&&window.go.IsEnabled)
            window.Dispatcher.BeginInvoke(DispatcherPriority.Loaded,new Action(()=>window.Start()));
        return window;
    }
    [STAThread] public static int Main(string[] args){
        try{
            RetrySelection retry=null;
            if(args.Length>0&&args[0]=="--retry"){
                if(args.Length!=2||(retry=ReceiveRetry(typeof(Setup).Assembly.Location,args[1]))==null)return 1;
            }
            bool uninstall=args.Length==1&&args[0]=="--remove";
            using(var gate=new System.Threading.Mutex(false,@"Local\TS3VR.Setup.Session")){
                bool acquired=false;
                try{
                    try{acquired=gate.WaitOne(TimeSpan.FromSeconds(6));}
                    catch(System.Threading.AbandonedMutexException){acquired=true;}
                    if(!acquired){
                        MessageBox.Show(Ui.L("TS3VR setup is already open.","Ein anderes TS3VR-Setup ist bereits geöffnet."),"TS3VR");
                        return 1;
                    }
                    if(retry==null&&Engine.LaunchMaintenance(uninstall))return 0;
                    var app=new Application();
                    app.Run(retry==null?new Setup(uninstall):Resume(retry));return 0;
                }finally{if(acquired)gate.ReleaseMutex();}
            }
        }catch(Exception ex){
            MessageBox.Show(Explain(ex),"TS3VR – Setup",MessageBoxButton.OK,MessageBoxImage.Error);
            return 1;
        }
    }
}
}
