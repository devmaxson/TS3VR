using System;
using System.Collections.Generic;
using System.Reflection;
using Sims3.SimIFace;
using Sims3.UI;
using Sims3.UI.GameEntry;

[assembly: Tunable]
namespace TS3VR.WorldInfo
{
    // Presentation adapter over the existing live Stock model. No saved data,
    // lots, tags, map-view state or gameplay actions are invented here.
    public sealed partial class Bridge : Task
    {
        [Tunable] private static bool kInstantiator;
        public static int Ready;
        // Only a matching native runtime with a running XR session can
        // acknowledge this handshake. No P/Invoke or disk-based switch.
        public static volatile int VrProtocol;
        private static bool VrEnabled { get { return VrProtocol == 0x56520002; } }
        public static int Heartbeat;
        // Canonical Stock scene wrapper; native input reads its current public
        // forwarding state. No local mode/tool state is maintained here.
        public static SceneMgrWindow SceneInputOwner;
        public static int Requested;
        public static int Failure;
        public static int Generation;
        public static int ClickIndex;
        public static int ClickGeneration;
        public static float ClickX, ClickY;
        public static int ClickSequence;
        public static int ClickAcknowledged;
        public static int ClickResult;
        public static int OptionsCloseSequence, OptionsCloseAcknowledged, OptionsCloseResult;
        // Explicit private-test teardown; never part of an interaction verdict.
#if !TS3VR_PLAYER
        public static int BackgroundQuitSequence, BackgroundQuitAcknowledged, BackgroundQuitResult;
#endif
        public static uint OptionsCloseWindow;
        public static string LastFailure, LastMarkerFailure;
        public static Entry[] Entries = new Entry[0];
        private static bool running;
        private static readonly Dictionary<ThumbnailKey, UIImage> thumbnails = new Dictionary<ThumbnailKey, UIImage>();
        private static readonly Dictionary<ResourceKey, UIImage> images = new Dictionary<ResourceKey, UIImage>();
        private static UIImage LoadIcon(ResourceKey key)
        {
            if (key == ResourceKey.kInvalidResourceKey) return null;
            UIImage image;
            if (!images.TryGetValue(key, out image)) images[key] = image = UIManager.LoadUIImage(key);
            return image;
        }
        // Same selection order as Stock MapTagWin.Update, using its model keys.
        private static UIImage Icon(IMapTagsModel model, IMapTag tag, MapTagController.MapTagData data, out UIImage mask)
        {
            mask = null;
            MapTagType type = tag.TagType;
            UIImage icon = null;
            if (type == MapTagType.Venue || (type == MapTagType.HomeLot &&
                    (model.IsBaseCamp(tag) || model.IsDormitory(tag) || model.IsBaseCampFuture(tag))))
                icon = LoadIcon(model.GetVenueIconKey(tag));
            if (type == MapTagType.RabbitHole) icon = LoadIcon(model.GetRabbitHoleIconKey(tag));
            if (icon != null) return icon;
            if (data.Icon != null) return data.Icon;
            IIconOverrideMapTag custom = tag as IIconOverrideMapTag;
            if (custom != null)
            {
                icon = LoadIcon(custom.IconKey);
                if (icon != null) return icon;
            }
            ThumbnailKey key = Responder.Instance.HudModel.GetThumbnailForGameObject(tag.ObjectGuid, (ThumbnailSize)1, 0);
            if ((int)UIUtils.GetImageTypeFromThumbnailKey(key) == 2) mask = LoadIcon(ResourceKey.CreatePNGKey("hud_icon_maptaghitmask_r2", 0));
            UIImage image;
            if (!thumbnails.TryGetValue(key, out image)) { image = UIUtils.GetUIImageFromThumbnailKey(key); if (image != null) thumbnails[key] = image; }
            return image;
        }
        private static long nextMotion;
        // Keep the fast list bounded on both sides of the bridge. Entries itself
        // stays in Stock order for selection, tooltip and generation checks.
        private const int MotionLimit = 48;
        private static readonly List<Entry> movers = new List<Entry>(MotionLimit);
        private static bool hasLiveMotion;
        private static void ClearMotionEntries()
        {
            movers.Clear();
            hasLiveMotion = false;
            nextMotion = 0;
        }
        private static void SelectMotionEntries(List<Entry> snapshot)
        {
            movers.Clear();
            hasLiveMotion = false;
            // Keep automatic targets, the household and trucks ahead of
            // unrelated traffic even when they occur late in the Stock list.
            for (int priority = 2; priority >= 1; --priority)
            {
                foreach (Entry entry in snapshot)
                {
                    if (entry.Moving != priority) continue;
                    if (movers.Count == MotionLimit) { entry.Moving = 0; continue; }
                    movers.Add(entry);
                    if (entry.LiveVisibility != 0) hasLiveMotion = true;
                }
            }
        }
        private static bool NeedsMotion(Entry entry, bool manual)
        {
            return entry.Moving != 0 && (manual || entry.LiveVisibility != 0);
        }
        private static readonly MethodInfo stockPosition = typeof(MapTagController).GetMethod(
            "GetMaptagPos", BindingFlags.Static | BindingFlags.NonPublic);
        private delegate Vector3 TagPosition(IMapTag tag);
        private static TagPosition BindTagPosition()
        {
            try { return (TagPosition)Delegate.CreateDelegate(typeof(TagPosition),stockPosition); }
            catch(Exception) { return null; }
        }
        private static readonly TagPosition positionOf = BindTagPosition();
        private static Vector3 PositionOf(IMapTag tag)
        {
            return positionOf!=null ? positionOf(tag) : (Vector3)stockPosition.Invoke(null,new object[]{tag});
        }
        private static readonly FieldInfo editorTags = typeof(MapTagController).GetField(
            "mCurrentMapTags", BindingFlags.Instance | BindingFlags.NonPublic);
        private static readonly IMapTag[] noTags = new IMapTag[0];
        private static readonly Dictionary<Type, MethodInfo> editorSelections = new Dictionary<Type, MethodInfo>();
        private static readonly Dictionary<Type, PropertyInfo> editorTargets = new Dictionary<Type, PropertyInfo>();
        private static readonly FieldInfo optionsDialog = typeof(PopupMenu).GetField("sDialog", BindingFlags.Static | BindingFlags.NonPublic);
        private static readonly FieldInfo modalWindow = typeof(ModalDialog).GetField("mModalDialogWindow", BindingFlags.Instance | BindingFlags.NonPublic);
        private static readonly FieldInfo windowHandle = typeof(WindowBase).GetField("mWinHandle", BindingFlags.Instance | BindingFlags.NonPublic);

        private static IList<IMapTag> CurrentEditorTags()
        {
            MapTagController controller = MapTagController.Instance;
            if (controller == null || editorTags == null) return noTags;
            return (IList<IMapTag>)editorTags.GetValue(controller) ?? noTags;
        }

        // Include Stock targets that pass the live FilterCull branch even
        // after their AlwaysShow timer expires. The player supplies the VR view,
        // so the desktop camera's distance/screen-edge tests do not gate them.
        private static int LiveMarkerVisibility(IMapTag tag)
        {
            // Keep the real selected tag (including its container position)
            // available to the distance fade, even between manual map requests.
            if (tag.TagType == MapTagType.SelectedSim) return 3;
            if (tag.AlwaysShow) return 1;
            if (tag.IsSimInContainer) return 0;
            IOpportunityMapTag opportunity = tag as IOpportunityMapTag;
            if (tag.TagType == MapTagType.SimOfInterest ||
                (opportunity != null && opportunity.IsOpportunityTargetSim)) return 2;
            return 0;
        }

        private static MapTagWin VisibleStockMarker(IMapTag tag)
        {
            MapTagController controller = MapTagController.Instance;
            if (controller == null || visibleMapTags == null) return null;
            Dictionary<IMapTag, MapTagWin> windows =
                visibleMapTags.GetValue(controller) as Dictionary<IMapTag, MapTagWin>;
            MapTagWin owner;
            return windows != null && windows.TryGetValue(tag, out owner) &&
                owner != null && owner.MapTag == tag && owner.Visible ? owner : null;
        }

        private static bool InWorldSelection()
        {
            return EditTownController.Instance != null || PlayFlowController.Singleton != null;
        }

        private static bool ClickCurrentTag(IMapTag tag)
        {
            if (!tag.IsActive) return false;
            Type type = tag.GetType();
            string selection = type.FullName == "Sims3.Gameplay.GameEntryLotMaptag" ? "LotSelected" :
                type.FullName == "Sims3.Gameplay.GameEntryRabbitHoleMaptag" ? "RabbitHoleSelected" : null;
            if (selection != null)
            {
                // Stock ClickedOn converts a real MapTagWin event to screen
                // coordinates, then calls these original selection methods.
                // Our spatial marker already has a screen position. The
                // actual tag must still belong to the current editor filter.
                if (!InWorldSelection() || !CurrentEditorTags().Contains(tag)) return false;
                MethodInfo original;
                PropertyInfo target;
                if (!editorSelections.TryGetValue(type, out original))
                {
                    editorSelections[type] = original = type.GetMethod(selection,
                        BindingFlags.Instance | BindingFlags.NonPublic, null, new Type[] { typeof(Vector2) }, null);
                    editorTargets[type] = type.GetProperty("Target", BindingFlags.Instance | BindingFlags.Public);
                }
                target = editorTargets[type];
                if (original == null || target == null || target.GetValue(tag, null) == null) return false;
                original.Invoke(tag, new object[] { new Vector2(ClickX, ClickY) });
                return true;
            }
            if (InWorldSelection()) return false;
            MapTagWin owner = VisibleStockMarker(tag);
            Vector2 point = new Vector2(ClickX, ClickY);
            if (owner != null) point = owner.ScreenToWindow(point);
            UIMouseEventArgs mouse = new UIMouseEventArgs();
            mouse.Init(7, owner, owner, 0x3e8, 0, 0, point.x, point.y, 0, 0, false, null);
            tag.ClickedOn(mouse);
            return true;
        }
        static Bridge()
        {
            World.OnWorldLoadFinishedEventHandler += Loaded;
            World.OnEnterNotInWorldEventHandler += EnterMenu;
            World.OnWorldQuitEventHandler += Quit;
            VrProtocol = 0x56520001;
        }
        private static void Loaded(object sender, EventArgs args)
        {
            if (!VrEnabled) return;
            Ready = 1;
            InstallSaveObserver();++WorldSession;
            using(LoadSaveFileInfo info=LoadSaveManager.GetCurrentSaveGameInfo()) SaveIdentity=info.ID;
            if(!running){running = true; Simulator.AddObject(new Bridge());}
        }
        private static void Quit(object sender, EventArgs args)
        {
            if (!VrEnabled) return;
            // Window handles are no longer safe to access during world teardown.
            sellAction=sellCancel=null;
            sellItem=ObjectGuid.InvalidObjectGuid;
            sellAttempts=0;
            StopSimGripBeforeSave();
            running = false;SaveIdentity=null;SavedIdentity=null;HoverObject=0;HighlightedObject=0;
            ClearWorldMarkerTooltip();
            Requested = 0;
            ClearMotionEntries();
            Entries = new Entry[0];
            ++Generation;
            images.Clear(); thumbnails.Clear();
        }
        public sealed class Entry
        {
            public IMapTag Tag;
            public Vector3 Position;
            public int Moving;
            public volatile int MotionEpoch;
            public UIImage Icon;
            public UIImage Background;
            public UIImage Shell;
            public UIImage Mask;
            public uint Color;
            public string Caption;
            public int Type;
            public int InTownEditor;
            public int AlwaysShow;
            public int LiveVisibility;
            public int Objective;
            public UIImage Burst;
            public UIImage Badge;
            public UIImage BadgeGlow;
            public int BadgeKind;
            public UIImage Festival, Estate, OtherSims, ActivePlumbob;
            public UIImage SecondIcon, ThirdIcon;
            public int EstateLevel = -1;
            public int Epoch;
        }
        // MapTagWin.Update draws these extra flags independently of each other and
        // of the ordinary tag texture. The real-estate model uses the active household.
        private static void ReadMarkerOverlays(Entry entry, IMapTagsModel model, MapTagType type)
        {
            IMapTag tag = entry.Tag;
            if (type == MapTagType.RabbitHole)
            {
                ResourceKey[] keys = model.GetAdditionalRabbitHoleIconKeys(tag);
                if (keys != null && keys.Length == 1) entry.SecondIcon = LoadIcon(keys[0]);
                else if (keys != null && keys.Length == 2)
                {
                    entry.SecondIcon = LoadIcon(keys[0]);
                    entry.ThirdIcon = LoadIcon(keys[1]);
                }
            }

            if (type == MapTagType.Venue && model.IsFestivalLot(tag))
                entry.Festival = LoadIcon(new ResourceKey(0x23f30f54a0398299, 0x2f7d0004, 0));

            IRealEstateModel estate = Responder.Instance.RealEstateModel;
            if (estate != null)
            {
                IPropertyData property = type == MapTagType.Venue ? estate.GetVenuePropertyData(tag.LotId) :
                    type == MapTagType.RabbitHole ? estate.GetRabbitholePropertyData(tag.ObjectGuid) : null;
                if (property != null)
                {
                    int level = (int)property.VenueLevel + 1;
                    if (level < 0 || level > 3) level = 0;
                    entry.Estate = LoadIcon(ResourceKey.CreatePNGKey("hud_i_realestate_level" + level, 0));
                    entry.EstateLevel = level;
                    entry.Color = 0xff159895;
                }
            }

            if (tag.ContainsNonActiveHouseholdSims)
                entry.OtherSims = LoadIcon(ResourceKey.CreatePNGKey("hud_icon_markergreen_r2", 0));
            else if (type == MapTagType.NeighborLot || type == MapTagType.CelebrityLot)
            {
                List<ObjectGuid> simsAtHome = tag.SimsAtHomeOnLot;
                if (simsAtHome != null && simsAtHome.Count > 0)
                    entry.OtherSims = LoadIcon(ResourceKey.CreatePNGKey("hud_icon_markerpurple_r2", 0));
            }

            if ((type == MapTagType.SelectedSim || Requested != 0) && tag.ShouldShowActiveSimPlumbob)
                entry.ActivePlumbob = LoadIcon(new ResourceKey(0x604bb577bb828321, 0x2f7d0004, 0));
        }

        public override void Simulate()
        {
            long next = 0;
            while (running)
            {
                Simulator.Sleep(0); // Stock MapTagVisibilityUpdate uses the paused UI yield.
                if (!running) break; // Quit may have fired while yielding to the UI.
                long now = DateTime.UtcNow.Ticks;
                try
                {
                    ++Heartbeat;
                    try { SceneInputOwner = UIManager.GetSceneWindow(); }
                    catch { SceneInputOwner = null; } // Optional observation fails open.
                    PresentationTick(now);
                    SimGripTick();
#if !TS3VR_PLAYER
                    if (BackgroundQuitSequence != BackgroundQuitAcknowledged)
                    {
                        BackgroundQuitAcknowledged = BackgroundQuitSequence;
                        BackgroundQuitResult = 2;
                        if (Responder.Instance.OptionsModel != null)
                        {
                            BackgroundQuitResult = 1;
                            Responder.Instance.OptionsModel.QuitToWindowsNoCheck();
                        }
                    }
#endif
                    if (OptionsCloseSequence != OptionsCloseAcknowledged)
                    {
                        int sequence = OptionsCloseSequence;
                        OptionsCloseResult = 2; // stale/replaced owner: do not close another dialog
                        object dialog = optionsDialog.GetValue(null);
                        object window = dialog == null ? null : modalWindow.GetValue(dialog);
                        if (window != null && (uint)windowHandle.GetValue(window) == OptionsCloseWindow)
                        {
                            // Public Stock API: same StopModal path as PopupMenu.OnBGMouseDown.
                            PopupMenu.CloseOptions();
                            OptionsCloseResult = 1;
                        }
                        OptionsCloseAcknowledged = sequence;
                    }
                    if (ClickSequence != ClickAcknowledged)
                    {
                        int command = ClickSequence;
                        ClickResult = 2;
                        Entry[] visible = Entries;
                        if (ClickIndex >= 0 && ClickIndex < visible.Length &&
                            ClickGeneration == visible[ClickIndex].Epoch &&
                            (Requested != 0 || (visible[ClickIndex].InTownEditor == 0 &&
                                                visible[ClickIndex].LiveVisibility != 0 &&
                                                Responder.Instance.InLiveMode &&
                                                LiveMarkerVisibility(visible[ClickIndex].Tag) != 0)))
                        {
                            if (ClickCurrentTag(visible[ClickIndex].Tag)) ClickResult = 1;
                        }
                        ClickAcknowledged = command;
                    }
                    // Refresh only known moving tags between metadata publications.
                    // Keep the original map-tag resolver (includes vehicle/Sim offsets).
                    bool manualMotion = Requested != 0;
                    if (now < next && (manualMotion || hasLiveMotion) && now >= nextMotion)
                    {
                        // Do not compound a 40 Hz sample cap with a second renderer timer.
                        nextMotion=now+TimeSpan.TicksPerMillisecond*9;
                        foreach (Entry entry in movers)
                        {
                            try
                            {
                                if (NeedsMotion(entry, manualMotion) && entry.Tag.IsActive)
                                {
                                    Vector3 fresh=PositionOf(entry.Tag);
                                    ++entry.MotionEpoch;
                                    entry.Position=fresh;
                                    ++entry.MotionEpoch;
                                }
                            }
                            catch(ResetException){throw;}
                            catch(Exception){ /* invalidated tag, next Stock refresh replaces it */ }
                        }
                    }
                    if (now < next) continue;
                    next = now + 2500000; // scans bounded at 4Hz; actions delivered on next UI yield
                    // Warm the bounded existing Stock model cache before presentation.
                    if (Responder.Instance.MapTagsModel != null)
                    {
                        List<Entry> snapshot = new List<Entry>();
                        IMapTagsModel model = Responder.Instance.MapTagsModel;
                        bool inTown = InWorldSelection();
                        IList<IMapTag> tags = inTown ? CurrentEditorTags() : model.GetCurrentMapTags();
                        foreach (IMapTag tag in tags)
                        {
                            try
                            {
                                if (tag == null || !tag.IsActive) continue;
                                MapTagType type = tag.TagType;
                                MapTagController.MapTagData data;
                                if (!MapTagController.sSpreadsheetData.TryGetValue(type, out data)) continue;
                                Vector3 position = PositionOf(tag);
                                UIImage mask;
                                UIImage icon = Icon(model, tag, data, out mask);
                                int live = inTown ? 0 : LiveMarkerVisibility(tag);
                                int badgeKind = inTown ? 0 : tag.ShowDiveLotGlow ? 2 : tag.ShowHotSpotGlow ? 1 : 0;
                                Entry entry = new Entry { Tag = tag, Position = position,
                                    Icon = icon, Mask = mask, Caption = tag.HoverText, Type = (int)type,
                                    InTownEditor = inTown ? 1 : 0, AlwaysShow = live == 1 ? 1 : 0, LiveVisibility = live,
                                    Objective = live != 0 || tag is IOpportunityMapTag ||
                                        (tag.FilterType & MapTagFilterType.OpportunitiesAndJobs) != 0 ? 1 : 0,
                                    // Single marker (0x10) and the tuned starburst (0x40).
                                    Background = LoadIcon(new ResourceKey(0x1ab59531b7e747f9, 0x2f7d0004, 0)),
                                    Shell = LoadIcon(new ResourceKey(0x9e7c42779e21c655, 0x2f7d0004, 0)),
                                    Burst = !inTown && data.ShowStarBurstBackground
                                        ? LoadIcon(new ResourceKey(0x0ff13b804f0206c8, 0x2f7d0004, 0)) : null,
                                    // Stock layout uses one glow with distinct hotspot/diving emblems (0x45 / 0x47).
                                    BadgeGlow = badgeKind != 0
                                        ? LoadIcon(new ResourceKey(0x640b2a5031692df8, 0x2f7d0004, 0)) : null,
                                    Badge = badgeKind != 0
                                        ? LoadIcon(new ResourceKey(badgeKind == 2 ? 0xdf57faf41ccd9dbf : 0xbd995e723c5e5389, 0x2f7d0004, 0)) : null,
                                    BadgeKind = badgeKind, Color = tag.ShadeColor.ARGB };
                                if (!inTown && (Requested != 0 || live != 0 || type == MapTagType.SelectedSim))
                                {
                                    try { ReadMarkerOverlays(entry, model, type); }
                                    catch (ResetException) { throw; }
                                    catch (Exception error) { if (LastMarkerFailure == null) LastMarkerFailure = error.ToString(); }
                                }
                                if (!inTown)
                                {
                                    bool truck = tag.GetType().Name.IndexOf("Truck", StringComparison.OrdinalIgnoreCase) >= 0;
                                    if (truck || type == MapTagType.FamilySim || type == MapTagType.SelectedSim ||
                                        type == MapTagType.SimOfInterest)
                                        entry.Moving = 2;
                                    else if (type == MapTagType.NPCSim || type == MapTagType.Car || type == MapTagType.Celebrity)
                                        entry.Moving = live != 0 ? 2 : 1;
                                }
                                snapshot.Add(entry);
                            }
                            catch (ResetException) { throw; }
                            catch (Exception error)
                            {
                                // A closed venue or obsolete target must not discard the other live tags.
                                if (LastMarkerFailure == null) LastMarkerFailure = error.ToString();
                            }
                        }
                        bool changed = snapshot.Count != Entries.Length;
                        if (!changed) for (int i = 0; i < snapshot.Count; ++i)
                            if (snapshot[i].InTownEditor != Entries[i].InTownEditor ||
                                !Object.ReferenceEquals(snapshot[i].Tag, Entries[i].Tag)) { changed = true; break; }
                        int epoch = changed ? Generation + 1 : Generation;
                        foreach (Entry entry in snapshot) entry.Epoch = epoch;
                        SelectMotionEntries(snapshot);
                        Entries = snapshot.ToArray();
                        Generation = epoch;
                    }
                    else if (Entries.Length != 0) { ClearMotionEntries(); Entries = new Entry[0]; }
                }
                catch (ResetException) { throw; }
                catch (Exception error) { Failure++; LastFailure = error.ToString(); ClickResult = 3; ClickAcknowledged = ClickSequence; OptionsCloseResult = 3; OptionsCloseAcknowledged = OptionsCloseSequence; ClearMotionEntries(); Entries = new Entry[0]; }
            }
        }
    }
}
