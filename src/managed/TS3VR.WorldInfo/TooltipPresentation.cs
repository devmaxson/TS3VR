using System;
using System.Reflection;
using System.Collections.Generic;
using Sims3.SimIFace;
using Sims3.UI;
using Sims3.UI.GameEntry;
namespace TS3VR.WorldInfo {
public sealed partial class Bridge {
    // One UI-thread hit, shared by both eyes. An options entry is an ItemGrid
    // cell, not a Button. Never select a cell just to show a hover.
    public static volatile int FrontendTarget, FrontendObserved, FrontendMin, FrontendMax;
    private static void FrontendRollover(WindowBase hit, Vector2 cursor) {
        int pixel=FrontendTarget;
        FrontendObserved=0;
        if(pixel==0 || !VrEnabled || Math.Abs(cursor.x-((pixel&65535)-1))>1 ||
           Math.Abs(cursor.y-((int)((uint)pixel>>16)-1))>1)return;
        WindowBase owner=null;
        for(int depth=0;hit!=null && depth<12;depth++,hit=hit.Parent) {
            if(hit is SceneMgrWindow)break;
            if(hit is Button || hit is ComboBox) {owner=hit;break;}
            ItemGrid grid=hit as ItemGrid;
            if(grid==null)continue;
            int n=grid.GetItemIndexAtPosition(grid.ScreenToWindow(cursor));
            if(n>=0)foreach(ItemGridCellItem item in grid.Items){if(n--==0){owner=item.mWin;break;}}
            break;
        }
        if(owner==null || !owner.Visible || !owner.Enabled)return;
        Vector2 a=owner.WindowToScreen(new Vector2(0,0));
        Rect rect=owner.Area;
        Vector2 b=owner.WindowToScreen(new Vector2(rect.Width,rect.Height));
        if(a.x<0 || a.y<0 || b.x>65534 || b.y>65534 || b.x-a.x<5 || b.y-a.y<5 ||
           cursor.x<a.x || cursor.x>=b.x || cursor.y<a.y || cursor.y>=b.y)return;
        FrontendMin=(int)a.x|((int)a.y<<16);
        FrontendMax=(int)b.x|((int)b.y<<16);
        FrontendObserved=pixel;
    }
    public static int VrTooltipActive; public static volatile int TooltipPublication;
    public static volatile int VrTooltipControllerProfile=4;
    public static uint VrTooltipRayOwner, TooltipRayOwner;
    public static int VrTooltipMarkerEpoch;
    public static uint TooltipWindow, TooltipControl;
    public static string TooltipOriginal, TooltipDisplay;
    // Completed UI-task observations only; capture diagnostics never invoke
    // Stock hover/layout callbacks on the render thread.
    public static uint TooltipHit,TooltipProvider,TooltipManagerOwner,TooltipManagerWindow;
    public static int TooltipStage,TooltipRequested;
    public static ulong TooltipKey;
    public static volatile int ScrollPublication;
    public static uint ScrollWindow,ScrollUpWindow,ScrollDownWindow;
    public static int ScrollHorizontal,ScrollWheel;
    // Observe the existing typed Stock control under the real UI cursor on
    // Sims' UI task. Native input receives identities only, never wrappers.
    private static void ScrollPresentationTick(WindowBase hit) {
        uint window=0,up=0,down=0;int horizontal=0,wheel=0;
        try {
            Scrollbar bar=null;
            int depth=0;
            for(WindowBase p=hit; p!=null&&depth++<16; p=p.Parent){
                ItemGrid grid=p as ItemGrid;
                if(grid!=null){
                    horizontal=(bool)Value(grid,"mbHorizontalScrolling")?1:0;
                    bool arrows=(bool)Value(grid,"mbUseArrowsForScrolling");
                    bar=Value(grid,horizontal!=0?"mHScrollbar":"mVScrollbar") as Scrollbar;
                    if(arrows){up=Handle(Value(grid,horizontal!=0?"mHScrollLeftButton":"mVScrollUpButton"));
                        down=Handle(Value(grid,horizontal!=0?"mHScrollRightButton":"mVScrollDownButton"));}
                    else if(bar!=null&&bar.Visible){up=down=Handle(bar);wheel=1;}
                    if(up!=0&&down!=0)window=Handle(grid);
                    break;
                }
                if(bar==null)bar=p as Scrollbar;
                // Do not search the main UI tree or unrelated sibling windows.
                if(p is SceneMgrWindow)break;
            }
            if(window==0&&bar!=null&&bar.Visible){
                window=Handle(bar);up=down=window;wheel=1;
                horizontal=bar.Orientation==Scrollbar.ScrollbarOrientation.Horizontal?1:0;
            }
        } catch {window=up=down=0;}
        ++ScrollPublication;
        ScrollWindow=window;ScrollUpWindow=up;ScrollDownWindow=down;
        ScrollHorizontal=horizontal;ScrollWheel=wheel;
        ++ScrollPublication;
    }
    public static volatile int ComboPopupPublication;
    public static uint ComboPopupControl, ComboPopupModal;
    // A native dropdown owns the mouse capture. Its description can still
    // follow the spatial pointer without committing a selection.
    public static volatile int ToneAim;
    private static Text previewText;
    private static string storedTone,displayedTone;
    private static void PreviewTone(int aim) {
        Text hint=null;
        string caption=null;
        ComboBox box=observedCombo;
        if(aim!=0 && box!=null && box.ID==0x04F67D02 && box.IsComboBoxOpen && box.Visible) {
            int count=(int)box.ValueList.Count;
            int row=(int)((long)(aim-1)*count/65535);
            if(count>0 && row>=0 && row<count && (box.VisibleValuesCount==0 || count<=box.VisibleValuesCount)){
                WindowBase owner=box.Parent;
                if(owner!=null)hint=owner.GetChildByID(0x04F67D04,true) as Text;
                if(hint!=null && hint.Visible){
                    Sims3.UI.Hud.ITone tone=box.EntryTags[row] as Sims3.UI.Hud.ITone;
                    caption=tone==null?null:tone.Description();
                }
            }
        }
        if(previewText!=null && (hint!=previewText || String.IsNullOrEmpty(caption))){
            Text old=previewText; previewText=null;
            if(Handle(old)!=0 && old.Caption==displayedTone){
                old.Caption=storedTone;old.AutoSize(true);
            }
        }
        if(hint!=null && !String.IsNullOrEmpty(caption)){
            if(previewText==null){storedTone=hint.Caption;previewText=hint;}
            if(hint.Caption!=caption){displayedTone=caption;hint.Caption=caption;hint.AutoSize(true);}
        }
    }
    private static ComboBox observedCombo;
    private static void PublishComboPopup(ComboBox combo) {
        uint control=0,modal=0;
        try {
            if(combo!=null&&combo.Visible&&combo.IsComboBoxOpen){
                WindowBase current=UIManager.GetModalWindow();
                if(current!=null){control=Handle(combo);modal=Handle(current);}
            }
        }catch {control=modal=0;}
        if(ComboPopupControl==control && ComboPopupModal==modal)return;
        ++ComboPopupPublication;ComboPopupControl=control;ComboPopupModal=modal;++ComboPopupPublication;
    }
    private static void StockComboOpened(WindowBase sender,UIComboBoxOpenedEventArgs args){
        // Observe the real Stock Opened event. No popup construction/action.
        PublishComboPopup(sender as ComboBox);
    }
    private static void ComboPopupPresentationTick(WindowBase hit){
        try {
            // Stock can report the control behind a list while crossing a row.
            // Keep the published owner until this exact popup leaves the modal
            // stack. The original options window is an ancestor, never the list.
            if(ComboPopupModal!=0 && observedCombo!=null && observedCombo.Visible &&
               Handle(observedCombo)==ComboPopupControl &&
               Handle(UIManager.GetModalWindow())==ComboPopupModal) {
                bool dialog=false, ancestor=false;
                int steps=0;
                for(WindowBase p=observedCombo.Parent;p!=null && steps++<12;p=p.Parent){
                    if(Handle(p)==ComboPopupModal)ancestor=true;
                    if(p.ID==0xa83f6206)dialog=true;
                    if(p is SceneMgrWindow)break;
                }
                if(dialog && !ancestor)return;
            }
            ComboBox candidate=null;int depth=0;
            for(WindowBase p=hit;p!=null&&depth++<16;p=p.Parent){
                candidate=p as ComboBox;if(candidate!=null||p is SceneMgrWindow)break;
            }
            if(candidate!=null&&candidate!=observedCombo){
                if(observedCombo!=null)observedCombo.Opened-=StockComboOpened;
                observedCombo=candidate;observedCombo.Opened+=StockComboOpened;
            }
            PublishComboPopup(observedCombo);
        }catch {observedCombo=null;PublishComboPopup(null);}
    }
    private static SimpleTextTooltip adaptedTooltip;
    private static string originalTooltip, displayedTooltip;
    private static readonly FieldInfo currentTooltip=Field(typeof(UIManager),"mCurrentWindowBaseTooltip");
    private static readonly FieldInfo currentTooltipOwner=Field(typeof(UIManager),"mCurrentWindowBaseTooltipWinHandle");
    private static WindowBase timingOwner;
    private static bool timingDefault;
    private static float timingStart,timingTimeout,timingTransition;
    private static WindowBase.CreateTooltipCallback stockCallback;
    private static WindowBase.CreateTooltipCallback installedCallback;
    private static WindowBase callbackWindow;
    private static WindowBase stockTooltipCategory;
    private static uint stockTooltipTop;
    private static WindowBase VisibleStockTooltipWindow() {
        // Tooltip's original constructor attaches its layout to this exact
        // Stock category. TooltipManager.Show/Hide controls the actual window
        // lifetime, including virtual factories that bypass UIManager's cache.
        WindowBase top=UIManager.GetUITopWindow();uint topHandle=Handle(top);
        if(topHandle!=stockTooltipTop||stockTooltipCategory==null){
            stockTooltipTop=topHandle;
            stockTooltipCategory=top==null?null:top.GetChildByID((uint)UICategory.Tooltips,true);
        }
        if(stockTooltipCategory==null)return null;
        WindowBase visible=null;
        for(uint index=0;index<8;++index){
            WindowBase child=stockTooltipCategory.GetChildByIndex(index);if(child==null)break;
            if(!child.Visible)continue;
            if(visible!=null)return null; // no guessed owner when ambiguous
            visible=child;
        }
        return stockTooltipCategory.GetChildByIndex(8)==null?visible:null;
    }
    private static Tooltip customTooltip;
    private static Tooltip observedTooltip;
    private static uint observedOwner;
    private static ulong observedKey;
    private static ulong providerKey,customKey;
    private static object Timing(WindowBase owner,string name){return typeof(WindowBase).GetMethod("get_"+name,BindingFlags.Instance|BindingFlags.NonPublic|BindingFlags.Public).Invoke(owner,null);}
    private static readonly MethodInfo getCallback=typeof(UIManager).GetMethod("GetCreateTooltipCallback",BindingFlags.Static|BindingFlags.NonPublic|BindingFlags.Public);
    private static void RestoreTiming() {
        if(timingOwner!=null)try {
            timingOwner.ToolTipUseDefault=timingDefault;timingOwner.ToolTipStartTime=timingStart;
            timingOwner.ToolTipTimeoutTime=timingTimeout;timingOwner.ToolTipTransitionTime=timingTransition;
        }catch {}
        if(callbackWindow!=null&&stockCallback!=null)try {
            if(Object.Equals(getCallback.Invoke(null,new object[]{callbackWindow}),installedCallback))callbackWindow.CreateTooltipCallbackFunction=stockCallback;
        }catch {}
        timingOwner=null;callbackWindow=null;stockCallback=null;installedCallback=null;customTooltip=null;
    }
    private static WindowBase HoverProvider(WindowBase hit,Vector2 point,out ulong key) {
        key=0;if(VrTooltipActive==0)return null;
        // Match TooltipManager.Simulate: the original hit is passed through
        // the ancestor walk. Its returned Stock ID distinguishes sub-items of
        // one provider (portraits, needs, list rows), not just window handles.
        int i=0;
        for(WindowBase candidate=hit;candidate!=null&&i++<32;candidate=candidate.Parent){
            WindowBase parent=candidate.Parent;
            key=candidate.ShouldShowTooltip((parent??candidate).ScreenToWindow(point),hit);
            if(key!=0)return candidate;
        }return null;
    }
    private static WindowBase TooltipFactory(WindowBase provider,Vector2 screenPoint) {
        ItemGrid itemGrid=provider as ItemGrid;
        if(itemGrid==null||!itemGrid.ForceCellTooltips)return provider;
        Grid grid=Value(itemGrid,"mGrid") as Grid;
        if(grid==null)return provider;
        // Original ItemGrid.CreateTooltip delegates to the current genuine
        // cell, temporarily transferring its Stock CellTag. Observe that cell's
        // existing callback; do not create a tooltip or transfer tags ourselves.
        Vector2 point=(itemGrid.Parent??itemGrid).ScreenToWindow(screenPoint)-itemGrid.Position-grid.Position;
        int column=0,row=0;grid.DoCursorHitTest(point,ref column,ref row);
        return grid.GetCellWindow(column,row)??provider;
    }
    // A trailing keyboard token, not a translated button-name lookup. Only
    // Stock's existing localized display string is used. No glyph cropping.
    private static readonly string[] desktopNavigationKeys={
        "Bild oben","Bild unten","Pos1","Ende","Page Up","Page Down","PageUp","PageDown","Home","End",
        "Insert","Delete","Einfg","Entf","Escape","Esc","Tab","Space","Leertaste"};
    // Keyboard vocabulary only, never translated control names. Matching removes
    // a terminal hint from the actual localized Stock text; bindings are untouched.
    public static string VrTooltipLabel(string value) {
        if(String.IsNullOrEmpty(value))return value;
        string text=value.TrimEnd();int end=text.Length,cut=-1;
        bool enclosed=end>2&&((text[end-1]==')')||(text[end-1]==']'));
        int keyEnd=enclosed?end-1:end;
        for(int start=1;start<keyEnd;++start){
            if(!Char.IsWhiteSpace(text[start-1])&&text[start-1]!='('&&text[start-1]!='[')continue;
            string key=text.Substring(start,keyEnd-start);bool match=false;
            string prefix=text.Substring(0,start).TrimEnd();
            bool explicitHint=enclosed||prefix.EndsWith("-")||prefix.EndsWith("\u2013")||text[start-1]=='\n';
            if(explicitHint&&key.Length==1&&((key[0]>='A'&&key[0]<='Z')||(key[0]>='0'&&key[0]<='9')))match=true;
            if(key.Length>=2&&key.Length<=3&&key[0]=='F'){
                int n=0;bool digits=true;for(int i=1;i<key.Length;++i){digits&=key[i]>='0'&&key[i]<='9';n=n*10+key[i]-'0';}
                match|=digits&&n>=1&&n<=24;
            }
            if(explicitHint)foreach(string name in desktopNavigationKeys)if(String.Equals(key,name,StringComparison.OrdinalIgnoreCase))match=true;
            if(explicitHint&&key.IndexOf('/')>=0){
                // Stock's wall selector publishes alternatives in one suffix,
                // e.g. Home/End. Every member must independently be a key hint.
                bool alternatives=true;
                foreach(string part in key.Split('/')){
                    string probe="x - "+part.Trim();alternatives&=VrTooltipLabel(probe)=="x";
                }
                match|=alternatives;
            }
            if(match){cut=start;if(enclosed&&cut>0&&(text[cut-1]=='('||text[cut-1]=='['))--cut;break;}
        }
        if(cut<0)return value;
        while(cut>0&&Char.IsWhiteSpace(text[cut-1]))--cut;
        if(cut>1&&(text[cut-1]=='-'||text[cut-1]=='\u2013')&&Char.IsWhiteSpace(text[cut-2])){
            --cut;while(cut>0&&Char.IsWhiteSpace(text[cut-1]))--cut;
        }
        return cut>0?text.Substring(0,cut):value;
    }
    private static void RestoreTooltip() {
        if(adaptedTooltip!=null)try {
            if(adaptedTooltip.TooltipText==displayedTooltip)adaptedTooltip.TooltipText=originalTooltip;
        }catch {} // Stock may already have destroyed its transient window.
        adaptedTooltip=null;originalTooltip=null;displayedTooltip=null;
    }
    private static readonly FieldInfo visibleMapTags=Field(typeof(MapTagController),"mVisibleMapTags");
    private static readonly FieldInfo stockMarkerTag = Field(typeof(MapTagWin), "mMapTag");
    private static IMapTag worldMarkerTag;
    private static Tooltip worldMarkerTooltip;
    private static long worldMarkerReadyAt;
    private static bool worldMarkerRequested;
    private static int worldMarkerClickSequence;

    private static void DisposeWorldMarkerTooltip() {
        Tooltip tooltip=worldMarkerTooltip;
        worldMarkerTooltip=null;
        if(tooltip!=null)try { tooltip.Dispose(); } catch {}
    }

    private static void ClearWorldMarkerTooltip() {
        DisposeWorldMarkerTooltip();
        worldMarkerTag=null;
        worldMarkerRequested=false;
    }

    private static Tooltip CreateStockMarkerTooltip(IMapTag tag, Vector2 cursor, ref Vector2 position)
    {
        MapTagWin owner = VisibleStockMarker(tag);
        if (owner != null) return ((ITooltippable)owner).CreateTooltip(cursor, owner, ref position);
        if (stockMarkerTag == null) throw new InvalidOperationException("Stock map-tag field unavailable");
        // The native factory only reads mMapTag. Use the actual unattached
        // layout when the desktop camera has culled this marker. Calling the
        // property setter would run Update and attach it to the desktop world.
        using (Layout layout = UIManager.LoadLayout(ResourceKey.CreateUILayoutKey("MapTag", 0)))
        {
            owner = layout == null ? null : layout.GetWindowByExportID(1) as MapTagWin;
            if (owner == null) throw new InvalidOperationException("Stock map-tag layout unavailable");
            stockMarkerTag.SetValue(owner, tag);
            return ((ITooltippable)owner).CreateTooltip(cursor, owner, ref position);
        }
    }

    private static WindowBase WorldMarkerTooltip(uint ray, Vector2 cursor) {
        Entry[] snapshot=Entries;
        int index=(int)(ray&0xffff);
        bool inTown=EditTownController.Instance!=null;
        if(index>=snapshot.Length||(snapshot[index].InTownEditor!=0)!=inTown||
           VrTooltipMarkerEpoch==0||snapshot[index].Epoch!=VrTooltipMarkerEpoch){
            ClearWorldMarkerTooltip();return null;
        }
        IMapTag tag=snapshot[index].Tag;
        if(!tag.IsActive||(!inTown&&Requested==0&&LiveMarkerVisibility(tag)==0)){
            ClearWorldMarkerTooltip();
            return null;
        }
        long now=DateTime.UtcNow.Ticks;
        if(tag!=worldMarkerTag){
            ClearWorldMarkerTooltip();
            worldMarkerTag=tag;
            worldMarkerReadyAt=now+3500000;
            worldMarkerClickSequence=ClickSequence;
        }
        if(worldMarkerClickSequence!=ClickSequence&&ClickIndex==index&&ClickGeneration==VrTooltipMarkerEpoch){
            DisposeWorldMarkerTooltip();
            worldMarkerRequested=true;
            return null;
        }
        if(!worldMarkerRequested&&now>=worldMarkerReadyAt){
            worldMarkerRequested=true;
            if(inTown&&!CurrentEditorTags().Contains(tag))return null;
            Vector2 position=cursor+new Vector2(12f,12f);
            try { worldMarkerTooltip=CreateStockMarkerTooltip(tag,cursor,ref position); }
            catch (ResetException) { throw; }
            catch (Exception error)
            {
                if (LastMarkerFailure == null) LastMarkerFailure=error.ToString();
                if (tag is IGameEntryMaptag)
                {
                    IGameEntryMaptag original=(IGameEntryMaptag)tag;
                    worldMarkerTooltip=original.IsLocked
                        ? (Tooltip)new SimpleTextTooltip(Responder.Instance.LocalizationModel.LocalizeString(
                            "Ui/Tooltip/Maptag:Locked",new object[0]))
                        : new MapTagGameEntryTooltip(original);
                }
                else if (!inTown && !String.IsNullOrEmpty(snapshot[index].Caption))
                    worldMarkerTooltip=new SimpleTextTooltip(snapshot[index].Caption);
            }
            WindowBase window=worldMarkerTooltip==null?null:worldMarkerTooltip.TooltipWindow;
            if(window!=null&&window.Parent!=null){
                window.Position=window.Parent.ScreenToWindow(position);
                window.Visible=true;
            }
        }
        return worldMarkerTooltip==null?null:worldMarkerTooltip.TooltipWindow;
    }

    // A VR-only control still uses the game's own simple tooltip window,
    // typeface, background and lifetime. Never move or click the stock toggle.
    // WishesTooltip owns four stock Text controls, including two
    // expansion variants. Never alter the model or the desktop strings.
    private static WindowBase adjustedWish;
    private static int adjustedWishProfile=-1;
    private static readonly uint[] wishLabelIds={0x070d7308,0x070d7309,0x070d730c,0x070d730f};
    private static readonly string[] originalWishLabels=new string[4],shownWishLabels=new string[4];
    private static void RestoreWishTooltip()
    {
        if(adjustedWish==null)return;
        for(int i=0;i<wishLabelIds.Length;++i)try {
            var label=adjustedWish.GetChildByID(wishLabelIds[i],true) as Text;
            if(label!=null && shownWishLabels[i]!=null && label.Caption==shownWishLabels[i])
                label.Caption=originalWishLabels[i];
        }catch {}
        adjustedWish=null;adjustedWishProfile=-1;
        Array.Clear(originalWishLabels,0,originalWishLabels.Length);
        Array.Clear(shownWishLabels,0,shownWishLabels.Length);
    }
    private static void AdaptWishTooltip(WindowBase window)
    {
        if (window == null || !VrEnabled || VrTooltipRayOwner < 0x54535390u ||
            VrTooltipRayOwner > 0x54535394u) { RestoreWishTooltip(); return; }
        int profile=VrTooltipControllerProfile;
        if (window == adjustedWish && profile==adjustedWishProfile) return;
        if (window != adjustedWish)RestoreWishTooltip();
        try {
            string accept, cancel;
            StringTable.GetLocalizedString("TS3VR/Options:WishAccept",out accept);
            string cancelKey=profile==0?"WishCancel":profile==1?"WishCancelA":
                profile==2||profile==3?"WishCancelPad":"WishCancelSecondary";
            StringTable.GetLocalizedString("TS3VR/Options:"+cancelKey,out cancel);
            if(String.IsNullOrEmpty(cancel))StringTable.GetLocalizedString("TS3VR/Options:WishCancel",out cancel);
            if (String.IsNullOrEmpty(accept) || String.IsNullOrEmpty(cancel)) return;
            adjustedWish=window;
            for(int i=0;i<wishLabelIds.Length;++i) {
                uint id=wishLabelIds[i];
                Text label=window.GetChildByID(id,true) as Text;
                if(label==null)continue;
                if(shownWishLabels[i]==null||label.Caption!=shownWishLabels[i])
                    originalWishLabels[i]=label.Caption;
                string value=id==0x070d7309 ? cancel : accept;
                if(label.Caption!=value)label.Caption=value;
                shownWishLabels[i]=value;
            }
            adjustedWishProfile=profile;
        } catch { RestoreWishTooltip(); }
    }

    private static SimpleTextTooltip drawerTooltip;
    private static long drawerAt;
    private static uint drawerRay;
    private static void ClearDrawerTooltip() {
        var old=drawerTooltip;
        drawerTooltip=null;drawerAt=0;
        if(old!=null)try {old.Dispose();}catch {}
    }
    private static void TooltipPresentationTick() {
        uint publishWindow=0,publishControl=0,publishRay=0;
        uint hitHandle=0,providerHandle=0,managerOwner=0,managerWindow=0;ulong hoverKey=0;int stage=0,requested=VrTooltipActive;
        string publishOriginal=null,publishDisplay=null;
        try {
            Vector2 cursor=UIManager.GetCursorPosition();
            WindowBase hit=UIManager.GetWindowFromPoint(cursor);
            hitHandle=Handle(hit);stage=1;
            if(FrontendTarget!=0 || FrontendObserved!=0) {
                try { FrontendRollover(hit,cursor); }
                catch(ResetException){throw;}catch(Exception){FrontendObserved=0;}
            }
            ComboPopupPresentationTick(hit);
            if(ToneAim!=0 || previewText!=null){
                try { PreviewTone(ToneAim); }
                catch(ResetException){throw;}catch(Exception){previewText=null;}
            }
            ScrollPresentationTick(hit);
            uint ray=VrTooltipRayOwner;
        if(requested==0||!VrEnabled||ray<0x54535390u||ray>0x54535394u)RestoreWishTooltip();
            bool rejection=ray>=0x5453FE10u && ray<=0x5453FE16u;
        string message=DrawerTip;
        if(rejection) switch(ray-0x5453FE10u) {
            case 1: message=GripTip1;break;
            case 2: message=GripTip2;break;
            case 3: message=GripTip3;break;
            case 4: message=GripTip4;break;
            case 5: message=GripTipPaused;break;
            case 6: message=GripTipWait;break;
            default: message=GripTip0;break;
        }
        if(requested!=0 && (ray==0x54535348u || rejection) && !String.IsNullOrEmpty(message)){
            if(ray!=drawerRay){ClearDrawerTooltip();drawerRay=ray;}
                RestoreTiming();RestoreTooltip();ClearWorldMarkerTooltip();stage=9;
                long drawerNow=DateTime.UtcNow.Ticks;
                if(drawerAt==0)drawerAt=drawerNow+(rejection?0:4300000);
                if(drawerNow>=drawerAt){
                    if(drawerTooltip==null){
                        drawerTooltip=new SimpleTextTooltip(message);
                        WindowBase drawerWindow=drawerTooltip.TooltipWindow;
                        if(drawerWindow!=null && drawerWindow.Parent!=null){
                            drawerWindow.Position=drawerWindow.Parent.ScreenToWindow(new Vector2(240f,220f));
                            drawerWindow.Visible=true;
                        }
                    }
                    WindowBase visibleDrawer=drawerTooltip.TooltipWindow;
                    if(visibleDrawer!=null && visibleDrawer.Visible){
                        publishRay=ray;publishControl=publishWindow=Handle(visibleDrawer);
                        publishOriginal=publishDisplay=message;
                    }
                }
                return;
            }
            ClearDrawerTooltip();
            if(requested!=0&&(ray&0xffff0000u)==0x57490000u){
                RestoreTiming();RestoreTooltip();
                WindowBase marker=WorldMarkerTooltip(ray,cursor);
                stage=8;
                if(marker!=null&&marker.Visible){
                    publishRay=ray;publishControl=publishWindow=Handle(marker);
                    publishOriginal=publishDisplay=worldMarkerTag.HoverText;
                }
                return;
            }
            ClearWorldMarkerTooltip();
            ulong key;WindowBase provider=HoverProvider(hit,cursor,out key);
            providerHandle=Handle(provider);hoverKey=key;stage=2;
            if(provider!=timingOwner||key!=providerKey){
                RestoreTiming();RestoreTooltip();
                providerKey=key;customKey=0;
                if(provider!=null){
                    timingOwner=provider;timingDefault=(bool)Timing(provider,"ToolTipUseDefault");
                    callbackWindow=TooltipFactory(provider,cursor);
                    timingStart=(float)Timing(provider,"ToolTipStartTime");timingTimeout=(float)Timing(provider,"ToolTipTimeoutTime");timingTransition=(float)Timing(provider,"ToolTipTransitionTime");
                    if(timingDefault){
                        Type tm=typeof(UIManager).Assembly.GetType("Sims3.UI.TooltipManager");
                        provider.ToolTipStartTime=(float)Field(tm,"TOOLTIP_DEFAULT_START_TIME").GetValue(null);
                        provider.ToolTipTransitionTime=(float)Field(tm,"TOOLTIP_DEFAULT_TRANSITION_TIME").GetValue(null);
                    }
                    // Stock explicitly defines -1 as 'remain until hover ends'.
                    // No refresh timer, synthetic hover or tooltip state machine.
                    provider.ToolTipTimeoutTime=-1;provider.ToolTipUseDefault=false;
                    stockCallback=getCallback.Invoke(null,new object[]{callbackWindow}) as WindowBase.CreateTooltipCallback;
                    if(stockCallback!=null){
                        WindowBase capturedOwner=provider;WindowBase.CreateTooltipCallback capturedCallback=stockCallback;
                        installedCallback=delegate(Vector2 point,WindowBase callbackOwner,ref Vector2 position){
                            // Stock creates and owns the tooltip. Never route a
                            // delayed old-provider callback through a new one.
                            Tooltip created=capturedCallback(point,callbackOwner,ref position);
                            ulong actualKey;Vector2 at=UIManager.GetCursorPosition();
                            WindowBase actual=HoverProvider(UIManager.GetWindowFromPoint(at),at,out actualKey);
                            if(actual==capturedOwner&&actual==timingOwner&&actualKey==providerKey){
                                customTooltip=created;customKey=actualKey;
                            }return created;
                        };
                        callbackWindow.CreateTooltipCallbackFunction=installedCallback;
                    }
                }
            }
            Tooltip tip=currentTooltip.GetValue(null) as Tooltip;
            uint owner=(uint)currentTooltipOwner.GetValue(null);
            managerOwner=owner;managerWindow=tip!=null?Handle(tip.TooltipWindow):0;stage=3;
            // The original placement tool shows a temporary Tooltip directly,
            // without a hovered Button or UIManager's WindowBase tooltip cache.
            // Admit the sole visible native Tooltip only for the Scene under
            // the verified VR placement action. Keep its original lifetime.
            const uint townToolRay = 0x54535354;
            if(requested!=0&&VrTooltipRayOwner==townToolRay&&EditTownController.Instance!=null&&
               provider==null&&hit!=null&&hit==SceneInputOwner&&tip==null){
                WindowBase actual=VisibleStockTooltipWindow();
                stage=7;
                if(actual!=null){
                    publishRay=townToolRay;publishControl=hitHandle;publishWindow=Handle(actual);
                    for(uint index=0;index<8;++index){
                        Text caption=actual.GetChildByIndex(index) as Text;
                        if(caption!=null&&caption.Visible&&!String.IsNullOrEmpty(caption.Caption)){
                            publishOriginal=publishDisplay=caption.Caption;break;
                        }
                    }
                }
                RestoreTooltip();return;
            }
            if(stockCallback!=null){tip=customKey==key?customTooltip:null;owner=Handle(callbackWindow);}
            else if(provider!=null&&owner==Handle(callbackWindow)&&tip!=null){
                if(tip!=observedTooltip){observedTooltip=tip;observedOwner=owner;observedKey=key;}
                else if(observedOwner!=owner||observedKey!=key)tip=null;
            }
            bool belongs=provider!=null&&callbackWindow!=null&&Handle(callbackWindow)==owner&&key==providerKey;
            // A controller can supply a tooltip for an entire Catalog while
            // the actual Stock hit is one cell. Presentation follows that hit,
            // not the controller's screen-sized outer window. Delegated ItemGrid
            // factories retain their real cell as the anchor.
            WindowBase anchor=callbackWindow!=provider?callbackWindow:hit;
            stage=belongs?4:3;
            if(VrTooltipActive!=0&&provider!=null&&tip==null&&key==providerKey){
                WindowBase actual=VisibleStockTooltipWindow();
                if(actual!=null){AdaptWishTooltip(actual);publishRay=VrTooltipRayOwner;publishControl=Handle(anchor);publishWindow=Handle(actual);stage=6;RestoreTooltip();return;}
            }
            if(VrTooltipActive==0||tip==null||!belongs||tip.TooltipWindow==null||!tip.TooltipWindow.Visible){RestoreTooltip();return;}
            AdaptWishTooltip(tip.TooltipWindow);
            SimpleTextTooltip simple=tip as SimpleTextTooltip;
            stage=5;
            if(adaptedTooltip!=simple)RestoreTooltip();
            if(simple!=null){
                string text=simple.TooltipText;
                if(adaptedTooltip==null||text!=displayedTooltip){
                    originalTooltip=text;displayedTooltip=VrTooltipLabel(text);adaptedTooltip=simple;
                    // Use the real Stock setter: native Text, localization,
                    // wrapping, auto-size, font and chrome remain Stock-owned.
                    // Only this transient display is adapted in VR; the source
                    // control's TooltipText and all command bindings stay intact.
                    if(text!=displayedTooltip)simple.TooltipText=displayedTooltip;
                }
                publishOriginal=originalTooltip;publishDisplay=displayedTooltip;
            }
            publishRay=VrTooltipRayOwner;publishControl=Handle(anchor);publishWindow=Handle(tip.TooltipWindow);
        }catch {publishWindow=publishControl=publishRay=0;publishOriginal=publishDisplay=null;stockTooltipCategory=null;stockTooltipTop=0;ClearDrawerTooltip();ClearWorldMarkerTooltip();RestoreTooltip();RestoreWishTooltip();RestoreTiming();} // optional presentation must fail open
        finally {
            // Reflection/provider callbacks and Stock text layout can span a
            // render frame. Publish only the completed snapshot atomically;
            // a long odd generation otherwise blanks a valid tooltip source.
            ++TooltipPublication;
            TooltipWindow=publishWindow;TooltipControl=publishControl;TooltipRayOwner=publishRay;
            TooltipOriginal=publishOriginal;TooltipDisplay=publishDisplay;
            TooltipHit=hitHandle;TooltipProvider=providerHandle;TooltipKey=hoverKey;
            TooltipManagerOwner=managerOwner;TooltipManagerWindow=managerWindow;
            TooltipStage=stage;TooltipRequested=requested;
            ++TooltipPublication;
        }
    }
}}
