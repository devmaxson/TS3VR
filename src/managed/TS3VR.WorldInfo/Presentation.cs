using System;
using System.Collections;
using System.Reflection;
using Sims3.SimIFace;
using Sims3.UI;
using Sims3.UI.Hud;
using Sims3.UI.GameEntry;
namespace TS3VR.WorldInfo {
public sealed partial class Bridge {
    public static volatile uint BlurKeyboardField;
    public static volatile int KeyboardClick;
    // The native renderer requests a refresh only for an existing bubble.
    // The game remains the sole owner of step completion and tutorial exit.
    public static volatile int LessonWake,LessonStep,LessonInput;
    public static string LessonHint, LessonWelcome, LessonSeatStick, LessonOverview, LessonTags;
    public static volatile bool NotificationMapHint;
    // Use the player's own localized reminder text. In several languages
    // "Map View" is inflected or absent from the stadium and sale prompts.
    private static readonly ulong[] mapReminders = new ulong[] {
        0x02078fb75dd56dfeUL, 0x84b15c8c886d363cUL, 0x86a3feee8f263bffUL,
        0xd50963a67be5fd32UL, 0xc2136fcc0728fd61UL, 0xf587d885e959203fUL,
        0xe605564ded11d64eUL, 0x278d8c8b27235febUL, 0xed3fc05ce4470acfUL
    };
    private static string[] reminderParts;
    private static string lastMapMessage;
    private static bool lastMapMatch;
    private static string FixedPart(string text) {
        if(String.IsNullOrEmpty(text))return null;
        string best="";
        int begin=0;
        for(int i=0;i<=text.Length;++i){
            if(i<text.Length && text[i]!='{')continue;
            string part=text.Substring(begin,i-begin).Trim();
            if(part.Length>best.Length)best=part;
            if(i==text.Length)break;
            i=text.IndexOf('}',i);
            if(i<0)break;
            begin=i+1;
        }
        return best.Length>=8?best:null;
    }
    private static bool MentionsMap(string message) {
        if(reminderParts==null){
            string[] parts=new string[mapReminders.Length+3];
            parts[0]=UiLabel("MapViewTerm");
            parts[1]="Map View";
            parts[2]=StringTable.GetLocalizedString(0x2ea01e6e9d4fc716UL);
            for(int i=0;i<mapReminders.Length;++i){
                try { parts[3+i]=FixedPart(StringTable.GetLocalizedString(mapReminders[i])); }
                catch { parts[3+i]=null; }
            }
            reminderParts=parts;
        }
        foreach(string part in reminderParts){
            if(!String.IsNullOrEmpty(part) && message.IndexOf(part,StringComparison.OrdinalIgnoreCase)>=0)return true;
        }
        return false;
    }
    private static bool IsMapReminder(Notification page) {
        try {
            if(!VrEnabled || !(page is StyledNotification))return false;
            Text area=Value(page,"mTextArea") as Text;
            string message=area==null?null:area.Caption;
            if(String.IsNullOrEmpty(message))return false;
            if(message!=lastMapMessage){
                lastMapMatch=MentionsMap(message);
                lastMapMessage=message;
            }
            return lastMapMatch;
        }catch { return false; }
    }
    private static int lastLessonStep;
    private static FieldInfo lessonState,lessonInstance,lessonCamera;
    private static void LessonTick(){
        if(LessonWake==0 && LessonInput==0)return;
        LessonWake=0;
        int motion=LessonInput;LessonInput=0;
        int step=0;
        if(!Sims3.Gameplay.Tutorial.IntroTutorial.IsRunning){LessonStep=0;return;}
        if(lessonState==null){
            lessonState=Field(typeof(Sims3.Gameplay.Tutorial.IntroTutorial),"sCurrentState");
            lessonCamera=Field(typeof(Sims3.Gameplay.Tutorial.IntroTutorial),"sCameraTestTask");
            lessonInstance=Field(typeof(TutorialBubbleDialog),"sInstance");
        }
        object bubble=lessonInstance.GetValue(null);
        if(bubble==null){LessonStep=0;return;}
        string key=null;
        switch((Sims3.Gameplay.Tutorial.TutorialStates)lessonState.GetValue(null)){
        case Sims3.Gameplay.Tutorial.TutorialStates.Intro:step=18;break;
                    case Sims3.Gameplay.Tutorial.TutorialStates.FloorChanged:
                    case Sims3.Gameplay.Tutorial.TutorialStates.WallsChanged:step=19;key="LessonPalm";break;
                    case Sims3.Gameplay.Tutorial.TutorialStates.CameraPanned:step=1;key="LessonPan";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.CameraRotated:step=2;key="LessonTurn";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.SimViewClicked:step=3;key="LessonSim";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.CameraPitched:step=4;key="LessonTilt";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.CameraZoomed:step=5;key="LessonZoom";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.FirstWishPromised:step=6;key="LessonWish";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.MouseOverToDoList:step=7;key="LessonList";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.CouchMoved:step=8;key="LessonMove";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.CouchRotated:step=9;key="LessonRotate";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.ActionCancelled:step=10;key="LessonCancel";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.MouseOverMoodlet:step=11;key="LessonMood";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.MouseOverMoodBar:step=12;key="LessonBar";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.SavedGameOrClosedOptions:step=13;key="LessonOptions";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.CouchPlaced:step=14;key="LessonPlace";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.SatOnCouch:step=15;key="LessonSit";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.UnPaused:step=16;key="LessonPlay";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.CouchSelected:step=17;key="LessonChoose";break;
        case Sims3.Gameplay.Tutorial.TutorialStates.ReturnedToLiveMode:step=21;key="LessonLive";break;
        }
        // Publish VR instructions independently of the animated Stock caption.
        // Never overwrite the desktop text or resize the game's controls.
        if(lastLessonStep!=step || (step!=0 && String.IsNullOrEmpty(LessonHint))){
            LessonHint=step==0||step==18?null:UiLabel(key);
            lastLessonStep=step;
        }
        LessonStep=step;
        if(step==0||step>5)return;
        // One short native camera request for real input in the matching
        // lesson. There is no held key and nothing to release on focus loss.
        if(step==3 || Math.Abs(motion)!=step || lessonCamera.GetValue(null)==null)return;
        float sign=motion>0?1f:-1f;
        if(step==1){
            var target=CameraController.GetTarget();
            target.x+=sign*.85f;
            CameraController.RequestLerpToTarget(target,.10f,false);
            return;
        }
        float zoom=CameraController.GetZoom(),pitch=CameraController.GetPitchDegrees(),yaw=CameraController.GetYawDegrees();
        if(step==2)yaw+=sign*5f;
        if(step==4)pitch+=sign*3f;
        if(step==5){
            float min,max;
            CameraController.GetRegularZoomLimits(out min,out max);
            if(!(max>min))return;
            zoom=Math.Min(max,Math.Max(min,zoom+sign*Math.Min(2f,(max-min)*.075f)));
        }
        CameraController.RequestLerpToZoomAndRotation(zoom,pitch,yaw,.10f);
    }
    public static string GripTip0,GripTip1,GripTip2,GripTip3,GripTip4,GripTipPaused,GripTipWait,DrawerTip;
    private static bool tipsLoaded;
    private static string UiLabel(string key)
    {
        string s;
        StringTable.GetLocalizedString("TS3VR/Options:"+key,out s);
        return s;
    }
    private static void HandUiTick()
    {
        if(KeyboardClick!=0) {
            KeyboardClick=0;
            Audio.StartSound("ui_tertiary_button");
        }
        uint field=BlurKeyboardField;
        if(field!=0)
        {
            BlurKeyboardField=0;
            WindowBase current=UIManager.GetFocus(InputContext.kICKeyboard);
            if(current!=null && windowHandle!=null && (uint)windowHandle.GetValue(current)==field)UIManager.SetFocus(InputContext.kICKeyboard,null);
        }
        if(!tipsLoaded)
        {
            tipsLoaded=true;
            GripTip0=UiLabel("GripUnavailable");
            GripTip1=UiLabel("GripPosture");
            GripTip2=UiLabel("GripPosition");
            GripTip3=UiLabel("GripSocial");
            GripTip4=UiLabel("GripBusy");
            GripTipPaused=UiLabel("GripPaused");
            GripTipWait=UiLabel("GripWait");
            DrawerTip=UiLabel("VisibilityToggle");
                LessonWelcome=UiLabel("LessonWelcome");
                LessonSeatStick=UiLabel("LessonSeatStick");
                LessonOverview=UiLabel("LessonOverview");
                LessonTags=UiLabel("LessonTags");
        }
    }
    public static ulong HoverObject;
    public static ulong HighlightedObject;
    public static ulong LiveDragCandidate;
    // Query only on a change of the actual Stock hover. The scene window
    // remains the sole owner of pickup, lot checks, cancellation and drop.
    private static bool CanStartLiveDrag(ulong id)
    {
        try {
            ILiveDragHelperModel helper = Responder.Instance.LiveDragHelperModel;
            if (helper == null) return false;
            ObjectGuid obj = helper.HandToolGetObjectToAttach(new ObjectGuid(id));
            return obj != ObjectGuid.InvalidObjectGuid &&
                   helper.HandToolCanPickupObject(obj, false) && !helper.IsObjectInInventory(obj);
        } catch (ResetException) { throw; } catch (Exception) { return false; }
    }
    public static int CloseSequence, CloseAcknowledged, CloseResult;
    public static uint CloseWindow;
    public static string SaveIdentity, SavedIdentity;
    public static int SaveSequence, SaveObserverReady, WorldSession;
    public static int HoverSequence, HoverAcknowledged;
    public static int PieSequence, PieAcknowledged, PieRelease, PieResult, PieSpatialValid;
    public static int PieMutationEpoch;
    // Copied Stock page metadata; a reader accepts only matching even epochs.
    public static int NotificationPageEpoch, NotificationPageCount, NotificationPageIndex;
    public static int NotificationPageHeight, NotificationMaxPageHeight, NotificationPageWindow;
    public static int NotificationPageTop, NotificationPageBottom, NotificationMaxPageBottom, NotificationPageError;
    public static float PieX, PieY;
    // The Stock simulation owner publishes only values. Native controller input
    // never invokes HandToolGetObjectHeld or retains the managed preview object.
    public static ObjectGuid PlacementHeld;
    public static readonly float[] HeldDraw = new float[10];
    private static void ReadPreviewRoot(ObjectGuid id){
        HeldDraw[9]=0f;
        if(!id.IsValid || !VrEnabled)return;
        try{
            if(!Sims3.Gameplay.GameStates.IsLiveState)return;
            var item = Sims3.Gameplay.Abstracts.GameObject.GetObject<Sims3.Gameplay.Abstracts.GameObject>(id);
            if(item==null || item is Sims3.Gameplay.Actors.Sim || item.ObjectId!=id)return;
            var frame=item.Transform;
            HeldDraw[0]=frame.pos.x;HeldDraw[1]=frame.pos.y;HeldDraw[2]=frame.pos.z;
            HeldDraw[3]=frame.right.x;HeldDraw[4]=frame.right.y;HeldDraw[5]=frame.right.z;
            HeldDraw[6]=frame.up.x;HeldDraw[7]=frame.up.y;HeldDraw[8]=frame.up.z;
            HeldDraw[9]=1f;
        }catch(ResetException){throw;}catch(Exception){}
    }
    public static volatile int PlacementEpoch;
    public static int PlacementMode, PlacementError;
#if !TS3VR_PLAYER
    public static byte[] DevelopmentSave = new byte[512];
    public static int DevelopmentRequested, DevelopmentResult;
    private static bool developmentStarted;
#endif
    private static FieldInfo Field(Type t,string name){return t.GetField(name,BindingFlags.Instance|BindingFlags.Static|BindingFlags.Public|BindingFlags.NonPublic);}
    private static object Value(object owner,string name){FieldInfo f=Field(owner.GetType(),name);return f==null?null:f.GetValue(owner);}
    private static uint Handle(object owner){return owner==null?0:(uint)windowHandle.GetValue(owner);}
    private static void EnterMenu(object sender,EventArgs args){
        if(!VrEnabled)return;
        Ready=1;
        if(!running){running=true;Simulator.AddObject(new Bridge());}
    }
    private static void InstallSaveObserver(){try {
        FieldInfo field=Field(typeof(LoadSaveManager),"gLoadSaveManager");
        ILoadSaveManager current=(ILoadSaveManager)field.GetValue(null);
        if(current!=null&&!(current is SaveObserver))field.SetValue(null,new SaveObserver(current));
        SaveObserverReady=field.GetValue(null) is SaveObserver?1:0;
    }catch(Exception e){LastFailure=e.ToString();}}
    internal static void Saved(string id){if(String.IsNullOrEmpty(id))return;SavedIdentity=id;SaveIdentity=id;++SaveSequence;}
    private static bool CanUnhighlight(ulong id){
        IInventory inventory=Responder.Instance.HudModel.GetInventoryForObject(new ObjectGuid(id));
        return inventory==null||inventory!=Responder.Instance.HudModel.SecondaryInventory;
    }
    private static bool CloseInventory(uint expected,bool expanded){
        Type type=typeof(PieMenu).Assembly.GetType("Sims3.UI.Hud.InventoryPanel");object panel=Field(type,"sInstance").GetValue(null);if(panel==null)return false;
        WindowBase window=Value(panel,expanded?"mExpandedInventoryWin":"mSecondaryInventoryWin") as WindowBase;
        WindowBase button=Value(panel,expanded?"mExpandedCloseButton":"mSecondaryCloseButton") as WindowBase;
        if(window==null||button==null||!window.Visible||!button.Visible||Handle(window)!=expected)return false;
        // Invoke the handler bound by the real Stock window, with its real Button.
        type.GetMethod(expanded?"OnExpandedCloseButtonClick":"OnSecondaryCloseButtonClick",BindingFlags.Instance|BindingFlags.NonPublic|BindingFlags.Public).Invoke(panel,new object[]{button,null});
        return true;
    }
    private static void PiePointerTick(){
        if(PieSequence==PieAcknowledged)return;
        int sequence=PieSequence;
        try {
            object pie=Field(typeof(PieMenu),"sInstance").GetValue(null);
            if(pie==null||Value(pie,"mTree")==null){PieResult=2;return;}
            WindowBase mask=Value(pie,"mPieMenuHitMask") as WindowBase;
            if(mask==null){PieResult=3;return;}
            Vector2 screen=new Vector2(PieX,PieY);
            if(PieSpatialValid==0){
                // Stock's own radial centre produces -1 and retires the old
                // button focus. Do not turn invalid 3D input into a Parent hit.
                Vector2[] positions=Value(pie,"mPositionStack") as Vector2[];
                int level=(int)Value(pie,"mPositionStackPtr");
                if(positions==null||level<0||level>=positions.Length){PieResult=3;return;}
                screen=positions[level];
            }
            Vector2 local=mask.ScreenToWindow(screen);
            UIMouseEventArgs mouse=new UIMouseEventArgs();
            mouse.Init(6,null,null,0x3e8,0,0,local.x,local.y,0,0,false,null);
            // SetupReturnButton uses Stock's own slot 12. It is a real Button,
            // deliberately absent from GetButtonIndex's radial option set.
            Array buttons=Value(pie,"mItemButtons") as Array;
            WindowBase parent=buttons!=null&&buttons.Length>12?buttons.GetValue(12) as WindowBase:null;
            bool onParent=false;
            if(PieSpatialValid!=0&&parent!=null&&parent.Visible&&(int)Value(pie,"mReturnButtonStackPtr")>=0){
                Vector2 point=parent.ScreenToWindow(screen);Rect area=parent.Area;
                onParent=point.x>=0&&point.y>=0&&point.x<=area.Width&&point.y<=area.Height;
            }
            // Real button focus and the radial hit mask are alternative Stock
            // event targets. Do not clear Parent focus radially every frame
            // just to reacquire it immediately afterwards.
            if(onParent)typeof(PieMenu).GetMethod("OnMenuButtonFocusAcquired",BindingFlags.Instance|BindingFlags.NonPublic|BindingFlags.Public).Invoke(pie,new object[]{parent,null});
            else typeof(PieMenu).GetMethod("OnMouseMove",BindingFlags.Instance|BindingFlags.NonPublic|BindingFlags.Public).Invoke(pie,new object[]{mask,mouse});
            if(PieRelease!=0){
                // Only a real controller release submits this mailbox bit.
                // Stock reads its own current selection and owns all outcomes.
                mouse.Init(7,null,null,0x3e8,0,0,local.x,local.y,0,0,false,null);
                ++PieMutationEpoch;
                try{typeof(PieMenu).GetMethod("OnHitMaskMouseUp",BindingFlags.Instance|BindingFlags.NonPublic|BindingFlags.Public).Invoke(pie,new object[]{mask,mouse});}
                finally{++PieMutationEpoch;}
            }
            PieResult=1;
        }catch(Exception e){PieResult=4;LastFailure=e.ToString();}
        finally{PieAcknowledged=sequence;}
    }
    // In a VR session the original sell panel still owns the button, price,
    // validation and non-sale message. Adapt only its two instruction labels.
    public static volatile int PlacementBackBinding;
    private static ObjectGuid sellItem;
    private static int sellBinding, sellAttempts;
    private static long sellRetry;
    private const long SellRetryInterval = 120 * TimeSpan.TicksPerMillisecond;
    private static Text sellAction, sellCancel;
    private static string sellBefore, cancelBefore, sellShown, cancelShown;
    private static void RestoreSellLabels(){
        Text action=sellAction, cancel=sellCancel;
        sellAction=sellCancel=null;
        if(Handle(action)!=0 && action.Caption==sellShown)action.Caption=sellBefore;
        if(Handle(cancel)!=0 && cancel.Caption==cancelShown)cancel.Caption=cancelBefore;
    }
    private static bool SetSellLabels(Type owner,uint firstId){
        FieldInfo source=Field(owner,"sController");
        WindowBase controller=source==null?null:source.GetValue(null) as WindowBase;
        if(controller==null)return false;
        // Match the sell controller's Init lookup. These controls can already
        // exist before the animated parent reports itself as visible.
        Text action=controller.GetChildByID(firstId+5,true) as Text;
        Text cancel=controller.GetChildByID(firstId+6,true) as Text;
        if(Handle(action)==0 || Handle(cancel)==0)return false;
        string sell=UiLabel("SellHere");
        string back=UiLabel(sellBinding==1?"SellCancelB":sellBinding==2?"SellCancelMenu":"SellCancelBack");
        if(String.IsNullOrEmpty(sell) || String.IsNullOrEmpty(back))return false;
        sellBefore=action.Caption;cancelBefore=cancel.Caption;
        sellShown=sell;cancelShown=back;
        sellAction=action;sellCancel=cancel;
        action.Caption=sell;cancel.Caption=back;
        return true;
    }
    private static void SellLabelTick(long now){
        if(!VrEnabled || !PlacementHeld.IsValid){
            sellItem=ObjectGuid.InvalidObjectGuid;
            if(sellAction!=null || sellCancel!=null)RestoreSellLabels();
            return;
        }
        int binding=PlacementBackBinding;
        if(PlacementHeld!=sellItem || sellBinding!=binding){
            RestoreSellLabels();
            sellItem=PlacementHeld;sellBinding=binding;
            sellAttempts=8;sellRetry=0;
        }
        if(sellAttempts<=0 || sellAction!=null)return;
        // The hand tool can become active before its controls are created.
        // Retry briefly, with no more lookups once the two labels are bound.
        if(now<sellRetry)return;
        sellRetry=now+SellRetryInterval;
        --sellAttempts;
        if(SetSellLabels(typeof(BuyController),0x06e0c470u) ||
           SetSellLabels(typeof(BuildController),0x06e09710u) ||
           SetSellLabels(typeof(BlueprintController),0x06e0c470u))sellAttempts=0;
    }
    private static void PresentationTick(long now){
        ++PlacementEpoch;
        try{
            ObjectGuid held=World.HandToolGetObjectHeld();
            PlacementHeld=held;
            PlacementMode=held.IsValid?(int)World.ObjectGetPlacementMode(held):0;
            PlacementError=0;
            ReadPreviewRoot(held);
        }catch{PlacementHeld=new ObjectGuid(0);PlacementMode=0;PlacementError=1;}
        finally{++PlacementEpoch;}
        try { SellLabelTick(now); } catch(ResetException){throw;} catch(Exception){sellAttempts=0;}
        NotificationPageTick();
        try { LessonTick(); } catch(ResetException){throw;} catch(Exception){LessonStep=0;}
        try { HandUiTick(); } catch(ResetException){throw;} catch(Exception){}
        TooltipPresentationTick();
        PiePointerTick();
        // The ray may cross a carried Sim repeatedly. Clear an existing
        // highlight on acquisition even if the ray target did not change.
        int hoverSequence=HoverSequence;
        if(hoverSequence!=HoverAcknowledged || GripOwns(HighlightedObject)){
            ulong old=HighlightedObject, target=HoverObject;
            LiveDragCandidate=0;
            HighlightedObject=0;
            if(old!=0&&CanUnhighlight(old))World.SetObjectHighlight(new ObjectGuid(old),false);
            if(target!=0 && !GripOwns(target)){
                World.SetObjectHighlight(new ObjectGuid(target),true);
                HighlightedObject=target;
                if (CanStartLiveDrag(target)) LiveDragCandidate=target;
            }
            HoverAcknowledged=hoverSequence;
        }
        if(CloseSequence!=CloseAcknowledged){int seq=CloseSequence;CloseResult=CloseInventory(CloseWindow,false)||CloseInventory(CloseWindow,true)?1:2;CloseAcknowledged=seq;}
#if !TS3VR_PLAYER
        if(DevelopmentRequested!=0&&!developmentStarted&&String.IsNullOrEmpty(SaveIdentity)&&Responder.Instance.MainMenuModel!=null){
            int n=0;while(n<DevelopmentSave.Length&&DevelopmentSave[n]!=0)++n;
            if(n>0){developmentStarted=true;
                string name=System.Text.Encoding.UTF8.GetString(DevelopmentSave,0,n);
                SaveGameMetadata metadata=new SaveGameMetadata();metadata.mSaveFile=name;
                if(GameUtils.IsValidSavegame(name)&&Responder.Instance.MainMenuModel.GetSaveFileDetails(ref metadata)) {
                    // Retire the existing development loader's countdown through
                    // its own cleanup, so it cannot race the configured load.
                    foreach(Assembly a in AppDomain.CurrentDomain.GetAssemblies()) if(a.GetName().Name=="AutomaticLoading") {
                        Type t=a.GetType("QuackGames.AutomaticLoading");if(t!=null){Field(t,"seenWorldLoadCountdown").SetValue(null,true);t.GetMethod("StopDialog",BindingFlags.Static|BindingFlags.NonPublic).Invoke(null,null);}
                    }
                    DevelopmentResult=Responder.Instance.MainMenuModel.LoadAndTransitionToSaveGame(name,metadata)?1:2;
                }
                else DevelopmentResult=3;
            }
        }
#endif
    }
    private static void NotificationPageTick(){
        bool mapHint=false;
        int count=0,index=0,current=0,maximum=0,window=0,top=0,bottom=0,maxBottom=0,error=0;
        try {
            object manager=Field(typeof(NotificationManager),"sNotificationManager").GetValue(null);
            if(manager==null)error=1;
            else if(!(bool)Value(manager,"mOpen"))error=2;
            else {
                IDictionary categories=Value(manager,"mNotifications") as IDictionary;
                object category=Value(manager,"mCurrentCategory");
                IList pages=categories==null?null:categories[category] as IList;
                if(pages==null)error=3;
                else if(pages.Count<1||pages.Count>32)error=4;
                if(pages!=null&&pages.Count>0&&pages.Count<=32){
                    index=(int)Value(manager,"mCurrentNotification");
                    if(index<0||index>=pages.Count)error=5;
                    if(index>=0&&index<pages.Count){
                        count=pages.Count;
                        for(int i=0;i<count;++i){
                            Notification page=pages[i] as Notification;
                            if(page==null)continue;
                            WindowBase pageWindow=Value(page,"mNotificationWindow") as WindowBase;
                            if(pageWindow==null){error=6;continue;}
                            Rect area=pageWindow.Area;
                            int height=(int)Math.Ceiling(area.Height);
                            if(height>0&&height<2048){
                                maximum=Math.Max(maximum,height);
                                maxBottom=Math.Max(maxBottom,(int)Math.Ceiling(area.BottomRight.y));
                                if(i==index){mapHint=IsMapReminder(page);current=height;window=(int)Handle(pageWindow);
                                    top=(int)Math.Floor(area.TopLeft.y);bottom=(int)Math.Ceiling(area.BottomRight.y);}
                            }
                        }
                    }
                }
            }
        }catch { count=0;index=0;current=0;maximum=0;window=0;error=7; }
        ++NotificationPageEpoch;
        NotificationPageCount=count;NotificationPageIndex=index;
        NotificationPageHeight=current;NotificationMaxPageHeight=maximum;NotificationPageWindow=window;
        NotificationPageTop=top;NotificationPageBottom=bottom;NotificationMaxPageBottom=maxBottom;
        NotificationPageError=error;
        NotificationMapHint=mapHint && error==0;
        if(!NotificationMapHint && window==0)lastMapMessage=null;
        ++NotificationPageEpoch;
    }
}}
