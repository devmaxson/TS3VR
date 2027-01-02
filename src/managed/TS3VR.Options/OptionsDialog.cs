using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using Sims3.SimIFace;
using Sims3.UI;

[assembly: Tunable]

namespace TS3VR.Options
{
    internal struct Settings
    {
        public int Mirrored, Scale, Turn, Eye, ActiveEye, Recenter, Smooth, Rate, MarkerPulse, DirectGrabs, PieAnchor, PieSize, PieStick, WristAngle;
    }

    public sealed class Integration : Task
    {
        [Tunable] private static bool kInstantiator;
        private static bool scheduled;
        private const int VrSelection = -2;
        private static readonly FieldInfo popup = typeof(PopupMenu).GetField("sDialog", BindingFlags.Static | BindingFlags.NonPublic);
        private static readonly FieldInfo result = typeof(PopupMenu).GetField("mResult", BindingFlags.Instance | BindingFlags.NonPublic);

        // The native renderer and script share only this mod's named options fields,
        // through the same game-domain adapter used by WorldInfo.
        public static volatile int Request=1, Available, Result, Stage;
        public static int Mirrored, Scale, Turn, Eye, ActiveEye, Recenter, Smooth, Rate, MarkerPulse;
        public static int DefaultMirrored, DefaultScale, DefaultTurn, DefaultEye, DefaultSmooth, DefaultRate, DefaultMarkerPulse;
        public static int DirectGrabs=7, DefaultDirectGrabs=7;
        public static int PieAnchor=1, DefaultPieAnchor=1, PieSize=85, DefaultPieSize=85, PieStick=1, DefaultPieStick=1;
        public static int WristAngle, DefaultWristAngle;
        internal static Settings Read(bool factory)
        {
            Settings v=new Settings();
            v.Mirrored=factory?DefaultMirrored:Mirrored;
            v.Scale=factory?DefaultScale:Scale;
            v.Turn=factory?DefaultTurn:Turn;
            v.Eye=factory?DefaultEye:Eye;
            v.Smooth=factory?DefaultSmooth:Smooth;
            v.Rate=factory?DefaultRate:Rate;
            v.ActiveEye=ActiveEye;
            v.MarkerPulse=factory?DefaultMarkerPulse:MarkerPulse;
            v.DirectGrabs=factory?DefaultDirectGrabs:DirectGrabs;
            v.PieAnchor=factory?DefaultPieAnchor:PieAnchor;
            v.PieStick=factory?DefaultPieStick:PieStick;
            v.PieSize=factory?DefaultPieSize:PieSize;
            v.WristAngle=factory?DefaultWristAngle:WristAngle;
            return v;
        }
        internal static void Submit(Settings v)
        {
            Mirrored=v.Mirrored; Scale=v.Scale; Turn=v.Turn;
            Eye=v.Eye; Smooth=v.Smooth; Rate=v.Rate; Recenter=v.Recenter; MarkerPulse=v.MarkerPulse;
            DirectGrabs=v.DirectGrabs;
            PieStick=v.PieStick; PieAnchor=v.PieAnchor; PieSize=v.PieSize; WristAngle=v.WristAngle;
            Result=0; Request=2;
        }

        static Integration()
        {
            PopupMenu.OnOptionsMenuPreAddCallback += OnOpening;
        }

        internal static string Local(string name)
        {
            string value;
            StringTable.GetLocalizedString("TS3VR/Options:" + name, out value);
            return value;
        }

        private static void OnOpening(int index, ref bool enabled, ref string tooltip)
        {
            if (index!=0 || scheduled || Available==0 || popup == null || result == null) return;
            try
            {
                Stage=1;
                scheduled = true;
                Simulator.AddObject(new Integration());
            }
            catch { scheduled = false; }
        }

        private static void AddRow(PopupMenu menu)
        {
            ItemGrid grid = (ItemGrid)menu.ModalDialogWindow.GetChildByID(0x3960c001,true);
            Window chrome = (Window)menu.ModalDialogWindow.GetChildByID(0x3960c000,true);
            Window row = (Window)UIManager.LoadLayout(ResourceKey.CreateUILayoutKey("PopupMenuItem",0)).GetWindowByExportID(1);
            string caption = Local("Title");
            row.GetChildByID(2,false).Caption = caption;
            Type item = typeof(PopupMenu).GetNestedType("MenuItem", BindingFlags.NonPublic);
            object tag = Activator.CreateInstance(item, new object[]{caption,VrSelection});
            string gameOptions,mainOptions;
            StringTable.GetLocalizedString("Ui/Caption/Options:Options",out gameOptions);
            StringTable.GetLocalizedString("Ui/Caption/MainMenu:Options",out mainOptions);
            RowOrder order=new RowOrder();
            int position=0, insert=-1;
            foreach(ItemGridCellItem entry in grid.Items)
            {
                string text=entry.mWin.GetChildByID(2,false).Caption;
                order.Position[entry.mWin]=position;
                if(text==gameOptions || text==mainOptions) insert=position+1;
                position+=2;
            }
            order.Position[row]=insert<0?position:insert;
            Rect area = grid.Area;
            area.BottomRight = new Vector2(area.BottomRight.x, area.BottomRight.y + 33);
            grid.Area = area;
            grid.VisibleRows++;
            area = chrome.Area;
            area.TopLeft = new Vector2(area.TopLeft.x,area.TopLeft.y-33);
            chrome.Area = area;
            grid.AddItem(new ItemGridCellItem(row,tag));
            if(insert>=0) grid.Sort(false,order,false);
        }

        private sealed class RowOrder : IComparer
        {
            public readonly Dictionary<WindowBase,int> Position=new Dictionary<WindowBase,int>();
            public int Compare(object x,object y)
            {
                return Position[(WindowBase)x].CompareTo(Position[(WindowBase)y]);
            }
        }

        public override void Simulate()
        {
            try
            {
                PopupMenu menu = popup.GetValue(null) as PopupMenu;
                if (menu == null) return;
                AddRow(menu);
                Stage=2;
                while (Object.ReferenceEquals(popup.GetValue(null),menu)) Simulator.Sleep(0);
                if ((int)result.GetValue(menu) != VrSelection) return;
                Stage=3;
                Settings values;
                using (VrDialog dialog = new VrDialog(Read(false),Read(true)))
                {
                    Stage=4;
                    dialog.Show();
                    if (!dialog.Accepted) return;
                    values=dialog.Edited;
                }
                Submit(values);
                for(int ticks=0;Request!=0 && ticks<240;ticks++) Simulator.Sleep(0);
                if (Request!=0 || Result!=1) SimpleMessageDialog.Show(Local("Title"),Local("Error"));
            }
            finally
            {
                scheduled=false;
                Stage=0;
                Simulator.DestroyObject(ObjectId);
            }
        }
    }

    internal sealed class VrDialog : ModalDialog
    {
        private readonly Settings initial, defaults;
        private readonly Button recenter, grabSims, grabLive, grabBuildBuy, pieStick;
        private readonly ComboBox mirror, turn, eye, mode, rate, pieAnchor, pieSize, wristAngle;
        private readonly int[] turns = {30,45,60,90};
        private readonly int[] eyes = {100,85,70};
        private readonly int[] rates = {45,90,135};
        private readonly int[] pieSizes = {75,85,92,100,115};
        private readonly int[] wristAngles = {-20,-15,-10,-5,0,5,10,15,20};
        private bool closing;
        internal bool Accepted;
        internal Settings Edited;
        private WindowBase Child(uint id) { return mModalDialogWindow.GetChildByID(id,true); }
        internal void Show() { StartModal(); }

        internal VrDialog(Settings current, Settings factory) : base("TS3VROptionsDialog",0x1001,true,PauseMode.PauseSimulator,null)
        {
            initial=current;
            defaults=factory;
            OkayID=0xa83f6208;
            CancelID=0xa83f6209;
            mirror=(ComboBox)Child(0x6e760130);
            turn=(ComboBox)Child(0x6e760133);
            recenter=(Button)Child(0x6e760134);
            eye=(ComboBox)Child(0x6e760135);
            mode=(ComboBox)Child(0x6e760136);
            rate=(ComboBox)Child(0x6e760137);
            grabSims=(Button)Child(0x6e760138);
            grabLive=(Button)Child(0x6e760139);
            grabBuildBuy=(Button)Child(0x6e76013a);
            pieStick=(Button)Child(0x6e76013d);
            pieAnchor=(ComboBox)Child(0x6e76013b);
            pieSize=(ComboBox)Child(0x6e76013c);
            wristAngle=(ComboBox)Child(0x6e76013e);
            foreach(int n in wristAngles) wristAngle.ValueList.Add((n>0?"+":"")+n.ToString()+"\u00b0",n);
            pieAnchor.ValueList.Add(Integration.Local("PieHand"),0);
            pieAnchor.ValueList.Add(Integration.Local("PieTarget"),1);
            foreach(int n in pieSizes) pieSize.ValueList.Add(n.ToString()+" %",n);
            mirror.ValueList.Add(Integration.Local("Left"),0);
            mirror.ValueList.Add(Integration.Local("Right"),1);
            mode.ValueList.Add(Integration.Local("Snap"),0);
            mode.ValueList.Add(Integration.Local("Smooth"),1);
            foreach(int n in turns) turn.ValueList.Add(n.ToString()+"°",n);
            foreach(int n in rates) rate.ValueList.Add(n.ToString()+"°/s",n);
            foreach(int n in eyes) eye.ValueList.Add(n.ToString()+" %",n);
            SetValues(current);
            ((Button)Child(0x6e760120)).Click += delegate { SetValues(defaults); };
            mode.SelectionChange += delegate { RefreshLabels(); };
            eye.SelectionChange += delegate { RefreshLabels(); };
            RefreshLabels();
            ((Button)Child(OkayID)).Click += delegate { OnTriggerOk(); };
            ((Button)Child(CancelID)).Click += delegate { OnTriggerCancel(); };
        }

        private void SetValues(Settings v)
        {
            mirror.CurrentSelection=(uint)v.Mirrored;
            mode.CurrentSelection=(uint)v.Smooth;
            turn.CurrentSelection=(uint)Array.IndexOf(turns,v.Turn);
            rate.CurrentSelection=(uint)Array.IndexOf(rates,v.Rate);
            recenter.Selected=false;
            grabSims.Selected=(v.DirectGrabs & 1)!=0;
            grabLive.Selected=(v.DirectGrabs & 2)!=0;
            grabBuildBuy.Selected=(v.DirectGrabs & 4)!=0;
            pieStick.Selected=v.PieStick!=0;
            pieAnchor.CurrentSelection=(uint)v.PieAnchor;
            pieSize.CurrentSelection=(uint)Array.IndexOf(pieSizes,v.PieSize);
            wristAngle.CurrentSelection=(uint)Array.IndexOf(wristAngles,v.WristAngle);
            eye.CurrentSelection=(uint)Array.IndexOf(eyes,v.Eye);
            RefreshLabels();
        }

        private void RefreshLabels()
        {
            bool continuous=mode.CurrentSelection==1;
            turn.Visible=Child(0x6e760153).Visible=!continuous;
            rate.Visible=Child(0x6e760157).Visible=continuous;
            string separator=System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName=="fr"?" : ":": ";
            Child(0x6e760143).Caption=Integration.Local("Active")+separator+initial.ActiveEye.ToString()+" %";
            Child(0x6e760144).Visible=eye.CurrentSelection<eyes.Length && eyes[eye.CurrentSelection]!=initial.ActiveEye;
        }

        public override void OnTriggerOk()
        {
            if (closing || mirror.CurrentSelection>1 || mode.CurrentSelection>1 ||
                turn.CurrentSelection>=turns.Length || rate.CurrentSelection>=rates.Length ||
                eye.CurrentSelection>=eyes.Length || pieAnchor.CurrentSelection>1 ||
                pieSize.CurrentSelection>=pieSizes.Length || wristAngle.CurrentSelection>=wristAngles.Length) return;
            Settings v=initial;
            v.Mirrored=(int)mirror.CurrentSelection;
            v.Smooth=(int)mode.CurrentSelection;
            v.Rate=rates[rate.CurrentSelection];
            v.Turn=turns[turn.CurrentSelection];
            v.Eye=eyes[eye.CurrentSelection];
            v.Recenter=recenter.Selected?1:0;
            v.PieStick=pieStick.Selected?1:0;
            v.PieAnchor=(int)pieAnchor.CurrentSelection;
            v.PieSize=pieSizes[pieSize.CurrentSelection];
            v.WristAngle=wristAngles[wristAngle.CurrentSelection];
            v.DirectGrabs=(grabSims.Selected?1:0) | (grabLive.Selected?2:0) | (grabBuildBuy.Selected?4:0);
            Edited=v;
            Accepted=true;
            closing=true;
            StopModal();
        }

        public override void OnTriggerCancel()
        {
            if (closing) return;
            closing=true;
            StopModal();
        }
    }
}
