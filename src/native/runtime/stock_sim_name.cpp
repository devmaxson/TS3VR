#include "stock_sim_name.h"
#include "log.h"
#include "controller_input_adapter.h"
#include "vr_settings.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <sstream>

namespace ts3vr {
namespace {
// Sims 3 1.67's embedded Mono layout. Field offsets come from live metadata,
// never guessed C# object layouts. Native instructions at EA1350, EA2510 and
// EA2AD0 establish the instance/static access rules used below.
using Address = uintptr_t;
uint32_t word(Address at) { return *reinterpret_cast<const uint32_t*>(at); }
uint64_t wide(Address at) { return *reinterpret_cast<const uint64_t*>(at); }
bool named(Address at, const char* expected) {
    if(at<0x10000)return false;
    for(size_t i=0;i<128;++i) {
        const char ch=*reinterpret_cast<const char*>(at+i);
        if(ch!=expected[i])return false;
        if(!ch)return true;
    }
    return false;
}
Address object_class(Address object) {
    if(object<0x10000)return 0;
    const Address vtable=word(object);
    return vtable>=0x10000 ? word(vtable) : 0;
}
bool class_named(Address klass,const char* ns,const char* name) {
    return klass>=0x10000 && named(word(klass+0x34),name) && named(word(klass+0x38),ns);
}
Address field(Address klass,const char* name,bool is_static=false) {
    for(unsigned depth=0;klass>=0x10000 && depth<16;++depth,klass=word(klass+0x24)) {
        const uint32_t count=word(klass+0x68);
        const Address fields=word(klass+0x88);
        if(count>512 || (count && fields<0x10000))return 0;
        for(uint32_t i=0;i<count;++i) {
            const Address f=fields+i*0x1c;
            if(!named(word(f+0x0c),name))continue;
            const Address type=word(f);
            if(type<0x10000 || ((word(type+4)&0x10)!=0)!=is_static)return 0;
            const uint32_t offset=word(f+8);
            return offset<0x10000 ? f : 0;
        }
    }
    return 0;
}
Address member(Address object,const char* name) {
    const Address f=field(object_class(object),name);
    return f ? object+word(f+8) : 0;
}
Address reference(Address object,const char* name) {
    const Address at=member(object,name);
    return at ? word(at) : 0;
}

Address loaded_sim_display_class(Address base,const char*& status) {
    // Only native metadata lookup is called. No domain/TLS attachment,
    // class initialization, managed invocation or managed-string conversion.
    static Address cached_image=0,cached_class=0;
    Address node=word(base+0xDF422C); // loaded_assemblies GList, E67EF0+0x64
    for(unsigned count=0;node>=0x10000 && count<128;++count) {
        const Address assembly=word(node);
        const Address image=assembly>=0x10000 ? word(assembly+0x44) : 0;
        if(image>=0x10000 && named(word(image+0x18),"UI")) {
            if(image!=cached_image || !cached_class) {
                using ClassFn=Address(__cdecl*)(Address,const char*,const char*);
                cached_class=reinterpret_cast<ClassFn>(base+0xA6FA90)(image,"Sims3.UI.Hud","SimDisplay");
                cached_image=image;
            }
            status="SimDisplay-class-unavailable";
            return class_named(cached_class,"Sims3.UI.Hud","SimDisplay") ? cached_class : 0;
        }
        const Address next=word(node+4);
        if(next==node)break;
        node=next;
    }
    status="UI-assembly-unavailable";
    return 0;
}

Address loaded_ui_class(Address base,const char* name,const char* ns="Sims3.UI",const char* image_name="UI") {
    Address node=word(base+0xDF422C);
    for(unsigned i=0;node>=0x10000&&i<128;++i) {
        const Address assembly=word(node),image=assembly>=0x10000?word(assembly+0x44):0;
        if(image>=0x10000&&named(word(image+0x18),image_name)) {
            using ClassFn=Address(__cdecl*)(Address,const char*,const char*);
            return reinterpret_cast<ClassFn>(base+0xA6FA90)(image,ns,name);
        }
        const auto next=word(node+4);if(next==node)break;node=next;
    }return 0;
}
Address existing_static_instance(Address base,Address klass,const char* name) {
    if(klass<0x10000)return 0;
    const Address host=word(base+0xDEE514),domain=host>=0x10000?word(host+0xACC):0,ri=word(klass+0xB8);
    if(domain<0x10000||ri<0x10000)return 0;
    const auto id=word(domain+0x58);if(id>32||id>*reinterpret_cast<const uint16_t*>(ri))return 0;
    const auto vt=word(ri+4+id*4);if(vt<0x10000||word(vt)!=klass)return 0;
    const auto statics=word(vt+0x0C),f=field(klass,name,true);if(statics<0x10000||!f)return 0;
    const auto instance=word(statics+word(f+8));return object_class(instance)==klass?instance:0;
}
Address existing_static_address(Address base,Address klass,const char* name) {
    if(klass<0x10000)return 0;
    const auto host=word(base+0xDEE514),domain=host>=0x10000?word(host+0xACC):0,ri=word(klass+0xB8);
    if(domain<0x10000||ri<0x10000)return 0;const auto id=word(domain+0x58);
    if(id>32||id>*reinterpret_cast<const uint16_t*>(ri))return 0;
    const auto vt=word(ri+4+id*4);if(vt<0x10000||word(vt)!=klass)return 0;
    const auto statics=word(vt+0x0C),f=field(klass,name,true);return statics>=0x10000&&f?statics+word(f+8):0;
}
bool read_lot_context(StockLotContext& out) {
    const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
    if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return false;
    const auto klass=loaded_ui_class(base,"LotManager","Sims3.Gameplay.Core","Sims3GameplaySystems");
    const auto active_at=existing_static_address(base,klass,"sActiveLot"),focus_at=existing_static_address(base,klass,"sFocusLot");
    if(!active_at||!focus_at)return false;const auto active=word(active_at),focus=word(focus_at);
    const auto id=[](Address lot){const auto at=lot?member(lot,"mLotId"):0;return at?wide(at):0;};
    out.active=id(active);out.focus=id(focus);
    const auto levels=active?member(active,"mDisplayLevelInfo"):0;
    // Stock sequential LotDisplayLevelInfo begins with Current, Min, Max int32.
    if(levels){out.floor=int(word(levels));out.min_floor=int(word(levels+4));out.max_floor=int(word(levels+8));}
    const auto plumbob=existing_static_instance(base,loaded_ui_class(base,"PlumbBob","Sims3.Gameplay.Core","Sims3GameplaySystems"),"sSingleton");
    const auto sim=plumbob?reference(plumbob,"mSelectedActor"):0;
    out.selected_current=id(sim?reference(sim,"mLotCurrent"):0);
    const auto description=sim?reference(sim,"mSimDescription"):0,household=description?reference(description,"mHousehold"):0;
    out.selected_home=id(household?reference(household,"mLotHome"):0);
    return word(active_at)==active&&word(focus_at)==focus&&out.floor>=-10&&out.floor<=100;
}
uint32_t editor_window_handle(Address window) {
    const auto addr=window?member(window,"mWinHandle"):0;
    const auto handle=addr?word(addr):0;
    return (handle&0xff000000u)==0x30000000u?handle:0;
}
size_t read_editor_windows(bool cas, StockEditorPane pane, uint32_t* handles, size_t capacity, uint32_t& family_page) {
    const Address base = reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
    if (memcmp(reinterpret_cast<void*>(base+0xA6FA90), prefix, sizeof(prefix))) return 0;
    size_t count = 0;
    const auto add_handle = [&](uint32_t handle) {
        if (handle && count < capacity && std::find(handles, handles+count, handle) == handles+count)
            handles[count++] = handle;
    };
    const auto add = [&](Address window) { add_handle(editor_window_handle(window)); };

    if (cas) {
        constexpr const char* ns = "Sims3.UI.CAS";
        const auto controller = existing_static_instance(base,loaded_ui_class(base,"CASController",ns),"gSingleton");
        if (!controller) return 0;
        const auto add_page_chain = [&](Address page) {
            for (unsigned depth=0; page && depth<6; ++depth) {
                add(page);
                if (pane==StockEditorPane::Page && class_named(object_class(page),ns,"CAF"))
                    family_page=editor_window_handle(page);
                auto child = reference(page,"mActiveChild");
                if (!child) child = reference(page,"mActiveNode");
                if (child == page) break;
                page = child;
            }
        };
        // A refresh asks for all six panes. Resolve only the Stock roots
        // consumed by this pane, always within the original call.
        if (pane == StockEditorPane::Clipboard) return 0;
        Address page = 0;
        if (pane == StockEditorPane::Page || pane == StockEditorPane::Navigation) {
            const auto node = reference(controller, "mCurrUINode");
            page = node ? node : reference(controller, "mActivateChild");
        }
        if (page && class_named(object_class(page), "Sims3.UI.CAS.CAP", "CAPCCMAdvanced")) {
            const auto root=editor_window_handle(page);
            using ById=uint32_t(__cdecl*)(uint32_t,uint32_t,bool);
            const auto by_id=reinterpret_cast<ById>(base+0x37A7D0);
            // CAPCCMAdvanced::Init links each original hide toggle to its
            // panel. Group the catalog and map on one side and the layer
            // stack on the other, including each original frame and toggle.
            if(root&&pane==StockEditorPane::Page){
                for(const auto id:{0x0BDFA000u,0x0BDFA020u,0x0BDFA200u,0x0BDFA210u})
                    add_handle(by_id(root,id,true));
                if(!count)add_handle(root);
            }else if(root){
                for(const auto id:{0x0BDFA100u,0x0BDFA110u})
                    add_handle(by_id(root,id,true));
            }
            return count;
        }
        const bool uses_puck = pane == StockEditorPane::Tools || pane == StockEditorPane::Locations;
        const auto puck = uses_puck ? existing_static_instance(base,loaded_ui_class(base,"CASPuck",ns),"gSingleton") : 0;
        if (pane == StockEditorPane::Tools) {
            // The Stock Skewer's shell wraps the Flatscreen Puck. Its real
            // child windows own the household controls, portraits and menus.
            using Child = uint32_t(__cdecl*)(uint32_t,uint32_t);
            using Property = uint32_t(__cdecl*)(uint32_t,uint32_t);
            const auto child = reinterpret_cast<Child>(base+0x37A850);
            const auto property = reinterpret_cast<Property>(base+0x37B3C0);
            for(const auto* field : {"mSkewerWindow","mSkewerWindowShort","mSkewerWindowNone"}){
                const auto skewer = editor_window_handle(puck?reference(puck,field):0);
                if(!skewer)continue;
                for(uint32_t index=0;index<64;++index){
                    const auto window=child(skewer,index);
                    if(!window)break;
                    const auto id=property(window,0xEEC1B001);
                    switch(id){
                        case 0x05EEE010: // Off-panel portrait thumbnail buffer
                            continue;
                    }
                    add_handle(window);
                }
            }
            for(const auto* field : {"mAddPopupMenuWindow","mOptionsButtonHolder",
                    "mEditPopupMenuWindow","mContentTypeFilter"})
                add(puck?reference(puck,field):0);
        } else if (pane == StockEditorPane::Locations) {
            // The original Store and Return to CAP Basic share a Puck slot.
            // Retain whichever the stock mode exposes in this auxiliary pane.
            add(puck?reference(puck,"mInGameStoreButton"):0);
            add(puck?reference(puck,"mReturnCAPBasicButton"):0);
        } else if (pane == StockEditorPane::Details || pane == StockEditorPane::Page) {
            const Address sheets[] = {
                existing_static_instance(base,loaded_ui_class(base,"CASCharacterSheet",ns),"gSingleton"),
                existing_static_instance(base,loaded_ui_class(base,"CAPPetSheet","Sims3.UI.CAS.CAP"),"gSingleton"),
                existing_static_instance(base,loaded_ui_class(base,"CAPTackCollarSheet","Sims3.UI.CAS.CAP"),"gSingleton")
            };
            if (pane == StockEditorPane::Details) {
                for (const auto sheet:sheets) add(sheet);
            } else {
                // The sheet selects the native frame and subcategory buttons
                // (CASPhysical), while the active content (CASHair) has its own layout.
                for (const auto sheet:sheets)
                    if (sheet) add_page_chain(reference(sheet,"mActiveChild"));
                if (page && std::find(std::begin(sheets),std::end(sheets),page)==std::end(sheets))
                    add_page_chain(page);
            }
        }
        return count;
    }

    constexpr const char* ns = "Sims3.UI.GameEntry";
    const auto puck = existing_static_instance(base,loaded_ui_class(base,"EditTownPuck",ns),"sInstance");
    if (pane == StockEditorPane::Page) {
        add(existing_static_instance(base,loaded_ui_class(base,"EditTownLibraryPanel",ns),"sInstance"));
        add(existing_static_instance(base,loaded_ui_class(base,"EditTownNeighborhoodPloppablesPanel",ns),"sInstance"));
    } else if (pane == StockEditorPane::Clipboard)
        add(existing_static_instance(base,loaded_ui_class(base,"EditTownClipboard",ns),"sInstance"));
    else if (pane == StockEditorPane::Details)
        add(existing_static_instance(base,loaded_ui_class(base,"EditTownInfoPanel",ns),"sInstance"));
    else if (puck && pane == StockEditorPane::Tools) {
        for (const char* field_name : {"mDefaultButton","mMoveRotateButton","mBuildButton",
            "mBulldozeButton","mChangeSelectedHouseholdButton","mEnterNeighborhoodPloppablesButton",
            "mReturnToLiveButton","mReturnToPlayFlowButton"})
            add(reference(puck,field_name));
    } else if (puck && pane == StockEditorPane::Navigation) {
        add(reference(puck,"mPlacementText"));
        add(reference(puck,"mWizardLocationDialog"));
    } else if (puck && pane == StockEditorPane::Locations) {
        // EditTownPuck::ControlIDs.LocationChooserWindow owns the Stock
        // destination grid when the original game chooses to expose it.
        using Child = uint32_t(__cdecl*)(uint32_t,uint32_t,bool);
        if (const auto parent = editor_window_handle(puck))
            add_handle(reinterpret_cast<Child>(base+0x37A7D0)(parent,0x53AFAD43u,true));
    }
    return count;
}

size_t read_owned_windows(unsigned group,uint32_t* handles,size_t capacity) {
    const Address base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
    if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return 0;
    if(group==28){
        // Only these controllers' own image commands are Catalog chrome.
        // This is an exact Window identity, never a descendant/root grant.
        size_t count=0;
        for(const char* name:{"BuildController","BuyController"}){
            const auto controller=existing_static_instance(base,loaded_ui_class(base,name),"sController");
            const auto at=controller?member(controller,"mWinHandle"):0;const auto h=at?word(at):0;
            if((h&0xff000000u)==0x30000000u&&count<capacity)handles[count++]=h;
        }
        return count;
    }
    if(group==27){
        size_t count=0;
        const auto add=[&](Address controller,const char* name){const auto window=reference(controller,name);
            const auto at=window?member(window,"mWinHandle"):0;const auto h=at?word(at):0;
            if((h&0xff000000u)!=0x30000000u)return;
            bool seen=false;for(size_t i=0;i<count;++i)seen|=handles[i]==h;
            if(!seen&&count<capacity)handles[count++]=h;
        };
        const auto build=existing_static_instance(base,loaded_ui_class(base,"BuildController"),"sController");
        // Build Init binds ModePuck to native ID 06E77680. Its actual owned
        // command is the initial House/category Chrome (not the HUD Puck).
        // Runtime instance 3675 and its current image batch prove this root.
        if(build){add(build,"mCurrentCatalogWindow");add(build,"mModePuckWin");add(build,"mMiddlePuckWin");}
        const auto blueprint=existing_static_instance(base,loaded_ui_class(base,"BlueprintController"),"sController");
        if(blueprint)add(blueprint,"mWindowSortByRoom");
        return count;
    }
    if(group==24||group==26){
        // Genuine Catalog preview scene (24) and its owning UI root (26).
        // Identity is published even while Stock is fading its active commands;
        // current Window visibility is not the lifetime of those commands.
        size_t count=0;
        for(const char* name:{"BuildController","BuyController","BlueprintController"}){
            const auto controller=existing_static_instance(base,loaded_ui_class(base,name),"sController");
            const auto preview=controller?reference(controller,"mCatalogPreviewController"):0;
            const auto window=preview?reference(preview,group==24?"mObjectThumbnailWindow":"mCatalogPreviewWindow"):0;
            const auto at=window?member(window,"mWinHandle"):0;
            const auto h=at?word(at):0;
            if((h&0xff000000u)!=0x30000000u)continue;
            bool seen=false;for(size_t i=0;i<count;++i)seen|=handles[i]==h;
            if(!seen&&count<capacity)handles[count++]=h;
        }return count;
    }
    if(group==21||group==22||group==23||group==25){
        size_t count=0;
        const auto handle=[](Address window){const auto at=window?member(window,"mWinHandle"):0;return at?word(at):0;};
        const auto add=[&](Address window){const auto h=handle(window);if((h&0xff000000u)==0x30000000u&&count<capacity)handles[count++]=h;};
        for(const char* name:{"BuildController","BuyController","BlueprintController"}){
            const auto controller=existing_static_instance(base,loaded_ui_class(base,name),"sController");
            if(!controller)continue;
            if(group==21){if(strcmp(name,"BlueprintController"))continue;add(controller);
                for(const char* f:{"mCatalogGrid","mWindowSortByRoom","mGridSortByRoom","mTabContainer","mTabContainerSortByRoom","mToolsPuckWin","mMiddlePuckWin","mPreviewPanel"})add(reference(controller,f));
                const auto preview=reference(controller,"mCatalogPreviewController");add(preview?reference(preview,"mCatalogPreviewWindow"):0);
            }else for(const char* f:{"mCurrCatalogGrid","mCurrentCatalogGrid","mCatalogGrid","mCurrExpandableCatalogGrid","mExpandableCatalogGrid","mGridSortByRoom","mGridSortByFunction"}){
                Address grid=reference(controller,f);const auto nested=grid?reference(grid,"mItemGrid"):0;if(nested)grid=nested;
                if(group==25){add(grid?reference(grid,"mVScrollbar"):0);add(grid?reference(grid,"mHScrollbar"):0);continue;}
                if(group==23){const auto native_grid=grid?reference(grid,"mGrid"):0;
                    const auto h=handle(native_grid);bool seen=false;for(size_t i=0;i<count;++i)seen|=handles[i]==h;
                    if(!seen)add(native_grid);continue;}
                const auto horizontal=grid?member(grid,"mbHorizontalScrolling"):0;
                const bool h=horizontal&&*reinterpret_cast<const unsigned char*>(horizontal)!=0;
                const auto up=grid?reference(grid,h?"mHScrollLeftButton":"mVScrollUpButton"):0;
                const auto down=grid?reference(grid,h?"mHScrollRightButton":"mVScrollDownButton"):0;
                static unsigned probes=0;
                if(grid&&probes<60){++probes;const auto arrow=member(grid,"mbUseArrowsForScrolling");
                    const auto scrollbar=reference(grid,h?"mHScrollbar":"mVScrollbar");
                    Log::instance().write("stock-grid-route",std::string(name)+'.'+f+" class="+std::to_string(object_class(grid))+" grid="+std::to_string(handle(grid))+" up="+std::to_string(handle(up))+" down="+std::to_string(handle(down))+" scrollbar="+std::to_string(handle(scrollbar))+" horizontal="+std::to_string(h)+" arrows="+std::to_string(arrow?*reinterpret_cast<const unsigned char*>(arrow):255));}
                const auto arrow_at=grid?member(grid,"mbUseArrowsForScrolling"):0;
                const bool arrows=arrow_at&&*reinterpret_cast<const unsigned char*>(arrow_at)!=0;
                const auto bar=grid?reference(grid,h?"mHScrollbar":"mVScrollbar"):0;
                if(handle(grid)&&count+3<=capacity){
                    if(arrows&&handle(up)&&handle(down)){add(grid);add(up);add(down);}
                    else if(!arrows&&handle(bar)){add(grid);add(bar);add(bar);}
                }
            }
            if(group==23||group==25){
                // Catalog preview's preset thumbnails are another genuine
                // Stock ItemGrid, independent of the current Catalog grid.
                const auto preview=reference(controller,"mCatalogPreviewController");
                const auto presets=preview?reference(preview,"mPresetItemGrid"):0;
                if(group==23)add(presets?reference(presets,"mGrid"):0);
                else {add(presets?reference(presets,"mVScrollbar"):0);add(presets?reference(presets,"mHScrollbar"):0);}
            }
        }return count;
    }
    if((group>=14&&group<=20)||group==29||group==30){
        // Bounded identities from the current managed UI owner. Groups 17-20
        // expose the verified active CAS surfaces and their grid/combo controls;
        // this function only publishes handles, never gameplay state.
        size_t count=0;
        const auto add=[&](Address window){const auto at=window?member(window,"mWinHandle"):0;
            if(at&&count<capacity){const auto h=word(at);if((h&0xff000000u)==0x30000000u)handles[count++]=h;}};
        if(group==14||group==17||group==18||group==19||group==20||group==29||group==30){
            const auto controller=existing_static_instance(base,loaded_ui_class(base,"CASCompositorController","Sims3.UI.CAS"),"sController");
            if(group==29||group==30){const auto grid=controller?reference(controller,group==29?"mMaterialsWindowGrid":"mPresetGrid"):0;add(grid?reference(grid,"mGrid"):0);}
            else if(group==18)add(controller?reference(controller,"mPresetWindow"):0);
            else if(group==19)add(controller?reference(controller,"mMaterialsWindowGrid"):0);
            else if(group==20)add(controller?reference(controller,"mMaterialComboBox"):0);
            else for(const char* name:{"mMaterialsBinWindow","mMaterialsSkewerWindow","mPresetWindow","mMaterialsBinBackground",
                "mTabHolder","mMaterialsColorNumberWindow","mBadPresetMask","mMaterialsWindowGrid",
                "mMaterialComboBox","mMaterialsNoContentText","mTab3Button","mTab4Button","mMaterialsColorPicker"})
                if(group==14||strcmp(name,"mPresetWindow")!=0)add(controller?reference(controller,name):0);
        }else if(group==16){
            for(const char* name:{"BuildController","BuyController","BlueprintController"}){
                const auto controller=existing_static_instance(base,loaded_ui_class(base,name),"sController");
                for(const char* field_name:{"mToolsPuckWin","mCurrentToolsWindow","mMiddlePuckWin"})
                    add(controller?reference(controller,field_name):0);
            }
        }else {unsigned mode=0;
            for(const char* name:{"BuildController","BuyController","BlueprintController"}){
                const auto controller=existing_static_instance(base,loaded_ui_class(base,name),"sController");
                unsigned field_index=0;
                for(const char* field_name:{"mCatalogPuckNormalBackgroundWin","mCatalogPuckUndoRedoBackgroundWin",
                    "mToolsPuckNormalBackgroundWin","mToolsPuckUndoRedoBackgroundWin","mToolsPuckCAStyleBackgroundWin"}){
                    const auto window=controller?reference(controller,field_name):0;
                    const auto at=window?member(window,"mWinHandle"):0;
                    const auto handle=at?word(at):0;
                    static uint32_t seen[3][5]{};
                    static const bool diagnostic=[](){wchar_t flag[4]{};return DWORD(0)>0&&flag[0]==L'1';}();
                    if(diagnostic&&handle!=seen[mode][field_index]){seen[mode][field_index]=handle;
                        Log::instance().write("ui-owner-field",std::string(name)+'.'+field_name+"="+std::to_string(handle));}
                    add(window);++field_index;
                }
                ++mode;
            }
        }
        return count;
    }
    if(group==12||group==13){
        // PuckController owns the redundant camera/mode/funds HUD. Its tools
        // and catalog are separate Build/Buy controller fields, not this Puck.
        size_t count=0;
        for(const char* name:{"BuildController","BuyController","BlueprintController"}){
            const auto controller=existing_static_instance(base,loaded_ui_class(base,name),"sController");
            const auto puck=controller?reference(controller,"mPuckController"):0;
            if(!puck)continue;
            const auto add=[&](Address window){const auto at=window?member(window,"mWinHandle"):0;
                if(at&&count<capacity){const auto h=word(at);if((h&0xff000000u)==0x30000000u)handles[count++]=h;}};
            if(group==13){for(const char* field:{"mBuildModePuckBackgroundWindow","mBuyModePuckBackgroundWindow"})add(reference(puck,field));continue;}
            // BuildController.mModePuckWin is the house/category illustration
            // (runtime bounds x=316..983), NOT the left navigation Puck.
            // Only PuckController's actual HUD controls belong in this list.
            for(const char* field:{"mOptionsButton","mWallModeGroup","mWallsTrigger","mLevelUpButton","mLevelDownButton",
                "mSimViewButton","mHouseViewButton","mMapViewButton","mBuildButton","mBuyButton","mLiveButton",
                "mRecordButton","mInGameStoreButton","mLoadAnimWindow","mIGSGlowEffect","mCameraRotateLeftButton",
                "mCameraRotateRightButton","mCameraZoomOutButton","mCameraZoomInButton","mCameraPitchDownButton",
                "mCameraPitchUpButton","mFunds","mModeButtonsWin","mMemoryCaptureButton"})add(reference(puck,field));
            // Init binds the unretained snapshot Button at mControlIDStart+2584.
            const auto root=member(controller,"mWinHandle"),start=member(puck,"mControlIDStart");
            if(root&&start&&count<capacity){using Child=uint32_t(__cdecl*)(uint32_t,uint32_t,bool);
                const auto h=reinterpret_cast<Child>(base+0x37A7D0)(word(root),word(start)+2584,true);
                if((h&0xff000000u)==0x30000000u)handles[count++]=h;}
        }return count;
    }
    if(group==11){
        // Gameplay PieMenu.ShowGreyedOutTooltip owns this exact Tooltip;
        // Tooltip.get_TooltipWindow returns mTooltipWindow. No caption test.
        // This is a Tooltip stored on PieMenu, not a PieMenu singleton.
        // ShowGreyedOutTooltip constructs the exact SimpleTextTooltip class.
        const auto slot=existing_static_address(base,loaded_ui_class(base,"PieMenu","Sims3.Gameplay.UI","Sims3GameplaySystems"),"mGreyedOutTooltip");
        const auto tooltip=slot?word(slot):0;
        if(!class_named(object_class(tooltip),"Sims3.UI","SimpleTextTooltip"))return 0;
        const auto window=tooltip?reference(tooltip,"mTooltipWindow"):0,at=window?member(window,"mWinHandle"):0;
        if(at){const auto h=word(at);if((h&0xff000000u)==0x30000000u){handles[0]=h;return 1;}}return 0;
    }
    if(group==7){
        const auto instance=existing_static_instance(base,loaded_ui_class(base,"PopupMenu"),"sDialog");
        const auto window=instance?reference(instance,"mModalDialogWindow"):0,at=window?member(window,"mWinHandle"):0;
        if(at){const auto h=word(at);if((h&0xff000000u)==0x30000000u){handles[0]=h;return 1;}}return 0;
    }
    if(group==kStockCasOptionsOwnerGroup){
        const auto puck=existing_static_instance(base,loaded_ui_class(base,"CASPuck","Sims3.UI.CAS"),"gSingleton");
        const auto button=editor_window_handle(puck?reference(puck,"mOptionsButton"):0);
        if(!button)return 0;
        handles[0]=button;
        return 1;
    }
    if(group==kStockTownOptionsOwnerGroup){
        const auto puck=existing_static_instance(base,loaded_ui_class(base,"EditTownPuck","Sims3.UI.GameEntry"),"sInstance");
        const auto button=puck?reference(puck,"mGameEntryOptionsButton"):0;
        const auto at=button?member(button,"mWinHandle"):0;
        if(at){const auto h=word(at);if((h&0xff000000u)==0x30000000u){handles[0]=h;return 1;}}
        return 0;
    }
    if(group==6){
        const auto klass=loaded_ui_class(base,"Puck","Sims3.UI.Hud");
        const Address owners[]{existing_static_instance(base,klass,"sInstance"),
            existing_static_instance(base,loaded_ui_class(base,"BuildController"),"sController"),
            existing_static_instance(base,loaded_ui_class(base,"BuyController"),"sController")};
        size_t count=0;for(auto owner:owners){const auto instance=owner?reference(owner,"mPuckController"):0;
            const auto button=instance?reference(instance,"mOptionsButton"):0,at=button?member(button,"mWinHandle"):0;
            if(at&&count<capacity){const auto h=word(at);if((h&0xff000000u)==0x30000000u)handles[count++]=h;}}
        return count;
    }
    if(group==8||group==9){
        const auto instance=existing_static_instance(base,loaded_ui_class(base,group==8?"InventoryPanel":"PieMenu","Sims3.UI.Hud"),"sInstance");
        const auto window=instance?reference(instance,group==8?"mExpandedInventoryWin":"mContainer"):0,at=window?member(window,"mWinHandle"):0;
        if(at){const auto h=word(at);if((h&0xff000000u)==0x30000000u){handles[0]=h;return 1;}}return 0;
    }
    if(group>=3){
        const auto klass=loaded_ui_class(base,group==3?"InventoryPanel":"PieMenu","Sims3.UI.Hud");
        const auto instance=existing_static_instance(base,klass,"sInstance");
        if(group==5){static unsigned logs=0;static Address previous=0;const auto array=instance?reference(instance,"mItemButtons"):0;
            if(logs<12&&(previous!=array||logs==0)){previous=array;++logs;Log::instance().write("pie-native-metadata","class="+std::to_string(klass)+" instance="+std::to_string(instance)+" array="+std::to_string(array)+" word8="+std::to_string(array?word(array+8):0)+" word12="+std::to_string(array?word(array+12):0));}}
        if(!instance)return 0;
        size_t count=0;
        if(group==5||group==10){const auto array=reference(instance,group==5?"mItemButtons":"mItemText");if(array<0x10000)return 0;
            const auto length=word(array+8);if(length>64)return 0;
            for(unsigned i=0;i<length&&count<capacity;++i){const auto window=word(array+0x10+4*i),at=window?member(window,"mWinHandle"):0;
                if(at){const auto h=word(at);if((h&0xff000000u)==0x30000000u)handles[count++]=h;}}
        }else{const auto window=reference(instance,group==3?"mSecondaryInventoryWin":"mObjectPickerPanel"),at=window?member(window,"mWinHandle"):0;
            if(at){const auto h=word(at);if((h&0xff000000u)==0x30000000u)handles[count++]=h;}}
        return existing_static_instance(base,klass,"sInstance")==instance?count:0;
    }
    const char* classes[]{"BuildController","BuyController","NotificationManager"};
    const auto klass=loaded_ui_class(base,classes[group]);
    const auto instance=existing_static_instance(base,klass,group==2?"sNotificationManager":"sController");
    if(!instance)return 0;
    if(group==2){
        // NotificationManager.NotificationHolder is mLayout export 1. The
        // background alone excludes the independently owned foreground cards.
        const auto layout=reference(instance,"mLayout"),at=layout?member(layout,"mLayoutHandle"):0;
        static constexpr unsigned char prefix[]{0x83,0xec,8,0x56,0x57,0xe8};
        if(at&&memcmp(reinterpret_cast<void*>(base+0x37F500),prefix,sizeof(prefix))==0){
            using Export=uint32_t(__cdecl*)(uint32_t,int);
            const auto h=reinterpret_cast<Export>(base+0x37F500)(word(at),1);
            if((h&0xff000000u)==0x30000000u){handles[0]=h;return 1;}
        }
    }
    const char* fields[3][12]{
        {"mCatalogPuckWindow","mCurrentCatalogWindow","mCurrentToolsWindow","mMiddlePuckWin","mToolsPuckWin","mCurrentCatalogTabContainer","mCatalogProductFilter","mCurrExpandableCatalogGrid","mCurrCatalogGrid","mCurrentCatalogGrid",nullptr,nullptr},
        {"mCategorySelectionPanel","mCatalogGrid","mCatalogSubsetSelectionWin","mMiddlePuckWin","mToolsPuckWin","mExpandableCatalogGrid","mCatalogProductFilter",nullptr,nullptr},
        {"mBackgroundBase","mBackground",nullptr,nullptr,nullptr}};
    size_t count=0;
    // Both controllers derive from Sims3.UI.Window. Their own mWinHandle is
    // the category/body owner, not merely the auxiliary tools/catalog fields.
    // In Build's initial state this contains the house/category illustration.
    if(group<2){const auto own=member(instance,"mWinHandle");if(own&&count<capacity){const auto h=word(own);if((h&0xff000000u)==0x30000000u)handles[count++]=h;}}
    for(const char* name:fields[group])if(name&&count<capacity) {
        const auto window=reference(instance,name),at=window?member(window,"mWinHandle"):0;
        if(at){const auto handle=word(at);if((handle&0xff000000u)==0x30000000u)handles[count++]=handle;}
        // ExpandableCatalogGrid is a controller, not WindowBase. Its verified
        // owned window includes the expand/scroll gutter outside mItemGrid.
        if(window&&!at)for(const char* child:{"mCatalogGridWin","mItemGrid","mExpandToggleButton"}){
            const auto nested=reference(window,child),member_at=nested?member(nested,"mWinHandle"):0;
            if(member_at&&count<capacity){const auto h=word(member_at);if((h&0xff000000u)==0x30000000u)handles[count++]=h;}
        }
    }
    if(group<2&&count<capacity){const auto preview=reference(instance,"mCatalogPreviewController");
        const auto window=preview?reference(preview,"mCatalogPreviewWindow"):0,at=window?member(window,"mWinHandle"):0;
        if(at){const auto h=word(at);if((h&0xff000000u)==0x30000000u)handles[count++]=h;}}
    return existing_static_instance(base,klass,group==2?"sNotificationManager":"sController")==instance?count:0;
}

bool read_snapshot(wchar_t* text,size_t capacity,uint64_t& sim_guid,const char*& status) {
    const Address base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    static constexpr unsigned char class_prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
    static constexpr unsigned char static_read[]{0x8b,0x44,0x24,0x04,0x8b,0x40,0x0c,0x03,0x42,0x08};
    status="Mono-fingerprint-mismatch";
    if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),class_prefix,sizeof(class_prefix)) ||
       memcmp(reinterpret_cast<void*>(base+0xAA2557),static_read,sizeof(static_read)))return false;
    const Address klass=loaded_sim_display_class(base,status);
    if(!klass)return false;
    const Address host=word(base+0xDEE514);
    const Address domain=host>=0x10000 ? word(host+0xACC) : 0;
    const Address runtime_info=word(klass+0xB8);
    status="SimDisplay-not-initialized";
    if(domain<0x10000 || runtime_info<0x10000)return false;
    const uint32_t domain_id=word(domain+0x58);
    if(domain_id>32 || domain_id>*reinterpret_cast<const uint16_t*>(runtime_info))return false;
    const Address vtable=word(runtime_info+4+domain_id*4);
    if(vtable<0x10000 || word(vtable)!=klass)return false;
    const Address statics=word(vtable+0x0C);
    const Address instance_field=field(klass,"sInstance",true);
    if(statics<0x10000 || !instance_field)return false;
    const Address instance=word(statics+word(instance_field+8));
    if(object_class(instance)!=klass)return false;
    const Address guid_at=member(instance,"mSimGuid");
    const Address model=reference(instance,"mHudModel");
    status="active-Sim-model-unavailable";
    if(!guid_at || !model)return false;
    const uint64_t selected=wide(guid_at);
    if(!selected || selected==UINT64_MAX)return false;

    // Matches HudModel.FindSimInfo: exact HUD-owned lists, never a world/GC
    // object scan. Both the list version and active GUID must survive the copy.
    for(const char* list_name:{"mSimList","mVisitorList"}) {
        const Address list=reference(model,list_name);
        if(!list)continue;
        const Address items_at=member(list,"_items");
        const Address size_at=member(list,"_size");
        const Address version_at=member(list,"_version");
        status="HUD-list-layout-unavailable";
        if(!items_at || !size_at || !version_at)return false;
        const Address items=word(items_at);
        const uint32_t size=word(size_at),version=word(version_at);
        if(items<0x10000 || size>64 || size>word(items+8))return false;
        for(uint32_t i=0;i<size;++i) {
            const Address info=word(items+0x10+i*4);
            if(!class_named(object_class(info),"Sims3.UI.Hud","SimInfo"))continue;
            const Address info_guid=member(info,"mGuid");
            if(!info_guid || wide(info_guid)!=selected)continue;
            const Address name_at=member(info,"mName");
            const Address name=name_at ? word(name_at) : 0;
            status="active-Sim-name-unavailable";
            if(!class_named(object_class(name),"System","String"))return false;
            const uint32_t length=word(name+4);
            if(!length || length>=capacity)return false;
            memcpy(text,reinterpret_cast<const void*>(name+8),length*sizeof(wchar_t));
            text[length]=0;
            if(wide(guid_at)!=selected || wide(info_guid)!=selected || word(name_at)!=name ||
               word(items_at)!=items || word(size_at)!=size || word(version_at)!=version ||
               word(statics+word(instance_field+8))!=instance || reference(instance,"mHudModel")!=model) {
                text[0]=0;status="HUD-snapshot-changed";return false;
            }
            sim_guid=selected;status="HUD-SimInfo-mName";return true;
        }
    }
    status="active-Sim-not-in-HUD-lists";
    return false;
}
}

namespace {
bool read_mode_diagnostic(char* text,size_t capacity){
    const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));std::ostringstream s;
    const auto dump=[&](const char* label,Address object){s<<label<<'='<<std::hex<<object;
        const auto c=object_class(object);if(c>=0x10000)s<<':'<<reinterpret_cast<const char*>(word(c+0x34));
        if(object)for(const char* n:{"mWinHandle","mPrevStateId","mNextStateId","mReturnState","mStateId","mPendingCall","mbPendingReturn","mbEnabled","mPendingShutdown","mbTransitioningToBuildMode","mbFailedToEnter","mIsInShopMode","mControlIDStart"}){
            const auto a=member(object,n);if(a){const bool boolean=strncmp(n,"mb",2)==0||strcmp(n,"mPendingShutdown")==0||strcmp(n,"mIsInShopMode")==0;s<<' '<<n<<'='<<std::hex<<(boolean?unsigned(*reinterpret_cast<const unsigned char*>(a)):word(a));}}
        s<<'\n';};
    const auto gs=existing_static_instance(base,loaded_ui_class(base,"GameStates","Sims3.Gameplay","Sims3GameplaySystems"),"sSingleton");
    const auto iw=reference(gs,"mInWorldState");dump("game",gs);dump("inworld",iw);
    for(const auto obj:{gs,iw}){const auto sm=reference(obj,"mStateMachine");dump("machine",sm);const auto status=reference(sm,"mStatus");dump("status",status);
        if(status)for(const char* n:{"mCurState","mCurrentState","mPendingState","mNextState"}){const auto v=reference(status,n);if(v)dump(n,v);}}
    for(const char* n:{"BuildController","BuyController"}){const auto c=existing_static_instance(base,loaded_ui_class(base,n),"sController");dump(n,c);dump("puck",reference(c,"mPuckController"));dump("model",reference(c,"mBuyModel"));}
    const auto ui=loaded_ui_class(base,"UIManager");for(const char* n:{"mIsModal","mModalStackPtr","mTaskCount"}){const auto a=existing_static_address(base,ui,n);if(a)s<<n<<'='<<std::hex<<word(a)<<'\n';}
    const auto a=existing_static_address(base,loaded_ui_class(base,"PuckController","Sims3.UI.Hud"),"OnModeChangeCallback");if(a){const auto d=word(a);dump("mode_delegate",d);dump("mode_target",reference(d,"m_target"));dump("mode_target2",reference(d,"target"));}
    const auto bridge=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
    const auto held=existing_static_address(base,bridge,"PlacementHeld"),error=existing_static_address(base,bridge,"PlacementError"),mode=existing_static_address(base,bridge,"PlacementMode"),epoch=existing_static_address(base,bridge,"PlacementEpoch");
    if(held&&error&&mode&&epoch)s<<"placement held="<<std::hex<<wide(held)<<" mode="<<word(mode)<<" error="<<word(error)<<" epoch="<<word(epoch)<<'\n';
    const auto str=s.str();if(str.size()+1>capacity)return false;memcpy(text,str.c_str(),str.size()+1);return true;
}
}
// Inspect only the active *outer* state. mQuitting is raised before a
// cancellable confirmation dialog and is not evidence of an accepted exit.
bool stock_exit_committed() {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto game=existing_static_instance(base,loaded_ui_class(base,"GameStates","Sims3.Gameplay","Sims3GameplaySystems"),"sSingleton");
        const auto status=reference(reference(game,"mStateMachine"),"mStatus");
        const auto current=reference(status,"mCurState"), klass=object_class(current);
        if(!klass)return false;
        const auto name=word(klass+0x34);
        return named(name,"InWorldToQuitState") || named(name,"QuitState");
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}

StockWorldPresentation stock_world_presentation(bool* town_lot,bool* build_buy) {
    if(build_buy)*build_buy=false;
    if(town_lot)*town_lot=false;
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto game=existing_static_instance(base,loaded_ui_class(base,"GameStates","Sims3.Gameplay","Sims3GameplaySystems"),"sSingleton");
        const auto status=reference(reference(game,"mStateMachine"),"mStatus");
        const auto current=reference(status,"mCurState"), klass=object_class(current);
        if(!klass) return StockWorldPresentation::Unknown;
        if(current==reference(game,"mInWorldState")) {
            // New towns enter the Stock household-picker substates before Live.
            // The original map and selection controls belong to that screen.
            const auto inner_status=reference(reference(current,"mStateMachine"),"mStatus");
            const auto child=reference(inner_status,"mCurState");
            const auto child_class=object_class(child);
            if(!child_class) return StockWorldPresentation::Unknown;
            const auto inner_name=word(child_class+0x34);
            // Both native build and buy retain EditTownState (id 14) as
            // their return state, even after switching tools on the lot.
            const bool construction=named(inner_name,"BuildModeState") || named(inner_name,"BuyModeState");
            if(build_buy)*build_buy=construction;
            if(town_lot && construction){
                const auto back=member(child,"mReturnState");
                *town_lot=back && word(back)==14;
            }
            if(named(inner_name,"PlayFlowState")) return StockWorldPresentation::PlayFlow;
            if(named(inner_name,"EditTownState")) return StockWorldPresentation::TownEditor;
            if(named(inner_name,"CASFullModeState")) return StockWorldPresentation::CreateASim;
            return StockWorldPresentation::InWorld;
        }
        const auto name=word(klass+0x34);
        if(named(name,"MainMenuState")||named(name,"LeaveInWorldState")) return StockWorldPresentation::Frontend;
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return StockWorldPresentation::Unknown;
}
StockEntryCameraState stock_entry_camera_state() {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto model=existing_static_instance(base,loaded_ui_class(base,"PlayFlowModel","Sims3.Gameplay","Sims3GameplaySystems"),"sSingleton");
        const auto at=member(model,"mIsInitialized");
        if(at)return {model,*reinterpret_cast<const unsigned char*>(at)!=0};
    } __except(EXCEPTION_EXECUTE_HANDLER){}
    return {};
}
StockEntryHouseholdState stock_entry_household_state() {
    StockEntryHouseholdState out{};
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto hud=existing_static_instance(base,loaded_ui_class(base,"HudController","Sims3.UI.Hud"),"sController");
        if(const auto allowed=member(hud,"mAllowMapViewController")){
            out.hud_known=true;
            out.map_allowed=*reinterpret_cast<const unsigned char*>(allowed)!=0;
        }
        const auto plumbob=existing_static_instance(base,loaded_ui_class(base,"PlumbBob","Sims3.Gameplay.Core","Sims3GameplaySystems"),"sSingleton");
        const auto sim=plumbob?reference(plumbob,"mSelectedActor"):0;
        const auto description=sim?reference(sim,"mSimDescription"):0;
        const auto household=description?reference(description,"mHousehold"):0;
        const auto home=household?reference(household,"mLotHome"):0;
        if(const auto position=member(home,"mPosition")){
            const auto v=reinterpret_cast<const float*>(position);
            std::copy_n(v,3,out.home);
            out.home_known=std::isfinite(out.home[0])&&std::isfinite(out.home[1])&&std::isfinite(out.home[2]);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER){return {};}
    return out;
}
bool stock_mode_diagnostic(char* text,size_t capacity){__try{return read_mode_diagnostic(text,capacity);}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
namespace {
bool read_catalog_preview_diagnostic(char* text,size_t capacity){
    const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    std::ostringstream s;
    for(const char* name:{"BuildController","BuyController"}){
        const auto controller=existing_static_instance(base,loaded_ui_class(base,name),"sController");
        const auto preview=reference(controller,"mCatalogPreviewController");
        if(!preview)continue;
        s<<name<<" preview="<<std::hex<<preview;
        for(const char* n:{"mObjectGuid","mTargetObjectGuid","mPreviewObject"}){
            const auto a=member(preview,n);if(a)s<<' '<<n<<'='<<wide(a);
        }
        for(const char* n:{"mCurrentPresetSelection","mDelayThumbCount","mItemState","mCost"}){
            const auto a=member(preview,n);if(a)s<<' '<<n<<'='<<std::dec<<word(a)<<std::hex;
        }
        for(const char* n:{"mSetupSceneWindowTask","mSetupApplyPresetTask","mSetWorkingObjectTask","mPresetToLoad"})
            s<<' '<<n<<'='<<reference(preview,n);
        for(const char* n:{"mObjectThumbnailWindow","mObjectThumbnailStaticWindow","mObjectThumbnailWindowHider","mCatalogPreviewWindow"}){
            const auto w=reference(preview,n),a=member(w,"mWinHandle");s<<' '<<n<<'='<<(a?word(a):0);
        }
        s<<'\n';
    }
    const auto bridge=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
    const auto held=existing_static_address(base,bridge,"PlacementHeld");
    if(held)s<<"held="<<std::hex<<wide(held);
    const auto str=s.str();if(str.empty()||str.size()+1>capacity)return false;
    memcpy(text,str.c_str(),str.size()+1);return true;
}
}
bool stock_catalog_preview_diagnostic(char* text,size_t capacity){
    __try{return read_catalog_preview_diagnostic(text,capacity);}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool read_placement_preview(StockPlacementPreviewSnapshot& out,bool inventory=false,bool root=false){
    out={};
    const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    const auto bridge=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
    const auto held=existing_static_address(base,bridge,"PlacementHeld");
    const auto error=existing_static_address(base,bridge,"PlacementError");
    const auto mode=existing_static_address(base,bridge,"PlacementMode");
    const auto epoch=existing_static_address(base,bridge,"PlacementEpoch");
    if(!held||!error||!mode||!epoch)return false;
    const auto first=word(epoch);
    if(!first||(first&1))return false;
    MemoryBarrier();
    const auto id=wide(held);
    const auto placement_mode=word(mode),failure=word(error);
    if(root && id){
        const auto field_address=existing_static_address(base,bridge,"HeldDraw");
        const auto arr=field_address?word(field_address):0;
        if(arr>=0x10000 && word(arr+8)==10)
            memcpy(out.anchor,reinterpret_cast<const void*>(arr+0x10),sizeof(out.anchor));
    }
    MemoryBarrier();
    if(word(epoch)!=first||failure||!id)return false;
    if(inventory){
        out.held_object=id;out.mode=placement_mode;out.epoch=first;
        return true;
    }
    const auto states=existing_static_instance(base,loaded_ui_class(base,"GameStates","Sims3.Gameplay","Sims3GameplaySystems"),"sSingleton");
    const auto world=reference(states,"mInWorldState");
    const auto status=reference(reference(world,"mStateMachine"),"mStatus");
    const auto current=reference(status,"mCurState"),klass=object_class(current);
    if(!klass||(!named(word(klass+0x34),"BuildModeState")&&!named(word(klass+0x34),"BuyModeState")))return false;
    out.held_object=id;out.mode=placement_mode;out.epoch=first;
    return true;
}
bool stock_preview_root(StockPlacementPreviewSnapshot& out){
    __try{return read_placement_preview(out,true,true);}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
uint64_t stock_inventory_drop_object(){
    StockPlacementPreviewSnapshot preview{};
    __try{return read_placement_preview(preview,true)?preview.held_object:0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
bool stock_placement_preview_snapshot(StockPlacementPreviewSnapshot& preview){
    preview={};__try{return read_placement_preview(preview);}__except(EXCEPTION_EXECUTE_HANDLER){preview={};return false;}
}
bool stock_scroll_context(StockScrollContext& out){
    out={};__try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto bridge=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto epoch=existing_static_address(base,bridge,"ScrollPublication");
        if(!epoch)return false;const auto before=word(epoch);if(!before||(before&1))return false;
        const auto read=[&](const char* name){const auto at=existing_static_address(base,bridge,name);return at?word(at):0;};
        StockScrollContext value;value.window=read("ScrollWindow");value.up=read("ScrollUpWindow");value.down=read("ScrollDownWindow");
        value.horizontal=read("ScrollHorizontal")!=0;value.wheel=read("ScrollWheel")!=0;
        MemoryBarrier();if(word(epoch)!=before)return false;
        out=value;return value.window&&value.up&&value.down;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool stock_combo_popup_context(StockComboPopupContext& out){
    out={};__try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto bridge=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto epoch=existing_static_address(base,bridge,"ComboPopupPublication");
        if(!epoch)return false;const auto before=word(epoch);if(!before||(before&1))return false;
        const auto c=existing_static_address(base,bridge,"ComboPopupControl"),m=existing_static_address(base,bridge,"ComboPopupModal");
        if(!c||!m)return false;StockComboPopupContext value{word(c),word(m)};
        MemoryBarrier();if(word(epoch)!=before)return false;out=value;
        return value.control&&value.modal;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool stock_cas_session_active(){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto controller=existing_static_instance(base,loaded_ui_class(base,"CASCompositorController","Sims3.UI.CAS"),"sController");
        const auto starting=controller?member(controller,"mDesignModeToolActiveOrStarting"):0;
        const auto active=controller?member(controller,"mDesignModeToolActive"):0;
        return (starting&&*reinterpret_cast<const unsigned char*>(starting))||(active&&*reinterpret_cast<const unsigned char*>(active));
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool read_stock_scene_tool_forwarding(bool& forwarding,uint32_t& window){
    forwarding=false;window=0;
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto at=existing_static_address(base,loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo"),"SceneInputOwner");
        const auto scene=at?word(at):0;
        static Address logged_at=~Address(0),logged_scene=~Address(0);static unsigned logs=0;
        if(logs<12&&(at!=logged_at||scene!=logged_scene)){logged_at=at;logged_scene=scene;++logs;
            const auto c=object_class(scene);std::ostringstream s;s<<"field="<<std::hex<<at<<" scene="<<scene;
            if(c>=0x10000)s<<" class="<<reinterpret_cast<const char*>(word(c+0x34));Log::instance().write("stock-scene-owner",s.str());}
        // SceneInputOwner is published by Stock's typed GetSceneWindow().
        // Gameplay can supply a derived SceneWindow; live field metadata is
        // the authority, rather than the concrete wrapper's class name.
        const auto enabled=member(scene,"mbForwardEventsToUserTools"),handle=member(scene,"mWinHandle");
        if(!enabled||!handle)return false;
        forwarding=*reinterpret_cast<const unsigned char*>(enabled)!=0;window=word(handle);return true;
}
bool stock_scene_tool_forwarding(bool& forwarding,uint32_t& window){
    __try{return read_stock_scene_tool_forwarding(forwarding,window);}__except(EXCEPTION_EXECUTE_HANDLER){forwarding=false;window=0;return false;}
}
bool stock_sim_name_snapshot(wchar_t* text,size_t capacity,uint64_t& sim_guid,const char*& status) {
    sim_guid=0;status="invalid-output";
    if(!text || capacity<2 || capacity>256)return false;
    text[0]=0;
    __try { return read_snapshot(text,capacity,sim_guid,status); }
    __except(EXCEPTION_EXECUTE_HANDLER) {
        text[0]=0;sim_guid=0;status="HUD-memory-unavailable";return false;
    }
}
size_t stock_owned_ui_windows(unsigned group,uint32_t* handles,size_t capacity) {
    if(group>kStockCasOptionsOwnerGroup||!handles||!capacity||capacity>64)return 0;
    __try {return read_owned_windows(group,handles,capacity);}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
// Resolve only owners that the game has already created. No controller
// construction, map filter changes or lot decisions on the render thread.
size_t stock_flow_windows(StockEditorPane pane,uint32_t* handles,size_t capacity,uint32_t* library) {
    if(library)*library=0;
    if(!handles || !capacity || capacity>64)return 0;
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const char* ns="Sims3.UI.GameEntry";
        size_t count=0;
        const auto add=[&](const char* type,const char* key) {
            const auto cls=loaded_ui_class(base,type,ns);
            const auto h=cls?editor_window_handle(existing_static_instance(base,cls,key)):0;
            if(h && count<capacity)handles[count++]=h;
            return h;
        };
        switch(pane) {
            case StockEditorPane::Page:
                add("PlayFlowMenuPanel","gSingleton");add("PlayFlowTutorialMenuPanel","gSingleton");
                {const auto bin=add("PlayFlowBinPanel","gSingleton");if(library)*library=bin;}
                break;
            case StockEditorPane::Details:
                add("PlayFlowInfoPanel","sSingleton");add("PlayFlowUniversityRentPanel","sSingleton");break;
            case StockEditorPane::Locations:break; // Desktop camera puck. VR has its own navigation.
            case StockEditorPane::Navigation:add("PlayFlowInstructions","gSingleton");break;
            case StockEditorPane::Clipboard:add("PlayFlowHouseholdPanel","gSingleton");break;
            default:break;
        }
        return count;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
uint32_t stock_simple_message_owner() {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto dialog=existing_static_instance(base,loaded_ui_class(base,"SimpleMessageDialog"),"sDialog");
        return dialog?editor_window_handle(reference(dialog,"mModalDialogWindow")):0;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
bool stock_entry_labels(uint32_t& title,uint32_t& body){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto cls=loaded_ui_class(base,"PlayFlowInstructions","Sims3.UI.GameEntry");
        const auto p=cls?existing_static_instance(base,cls,"gSingleton"):0;
        if(!p)return false;
        title=editor_window_handle(reference(p,"mInstructionTitle"));
        body=editor_window_handle(reference(p,"mInstructionBody"));
        return title&&body;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
StockLesson stock_lesson(int motion,int& step){
    step=0;
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto cls=loaded_ui_class(base,"TutorialBubbleDialog","Sims3.UI");
        const auto instance=cls?existing_static_instance(base,cls,"sInstance"):0;
        if(!instance)return {};
        const auto bridge=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        if(bridge){
            const auto state=existing_static_address(base,bridge,"LessonStep");
            const auto wake=existing_static_address(base,bridge,"LessonWake");
            if(state&&wake){
                const int current=int(word(state));
                if(current>0&&(current<=19||current==21))step=current;
                if(motion && (motion==step || -motion==step)){
                    const auto input=existing_static_address(base,bridge,"LessonInput");
                    if(input)InterlockedExchange(reinterpret_cast<volatile LONG*>(input),motion);
                }
                InterlockedExchange(reinterpret_cast<volatile LONG*>(wake),1);
            }
        }
        const auto id=member(instance,"mControlId");
        return {editor_window_handle(reference(instance,"mBubbleWindow")),
                editor_window_handle(reference(instance,"mWindow")),
                editor_window_handle(reference(instance,"mTextField")),
                editor_window_handle(reference(instance,"mNextButton")),id?word(id):0,
                // WindowPointer itself spans the layout. The selected child is
                // the one of the four original diagonal arrows actually drawn.
                editor_window_handle(reference(reference(instance,"mWindowPointer"),"mHighlightPointerWindow"))};
    } __except(EXCEPTION_EXECUTE_HANDLER){return {};}
}
uint32_t stock_cas_colour_dialog(){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        static const char* const types[]={"CASMultiColorPickerDialog","CASSingleColorPickerDialog",
            "CAPSmallMultiColorPickerDialog","CAPSmallSingleColorPickerDialog"};
        for(auto name:types){
            const auto ns=strcmp(name,"CAPSmallSingleColorPickerDialog")==0?
                "Sims3.UI.CAS.CAP":"Sims3.UI.CAS";
            const auto cls=loaded_ui_class(base,name,ns);
            const auto dialog=cls?existing_static_instance(base,cls,"sDialog"):0;
            if(dialog) {
                const auto owner=editor_window_handle(reference(dialog,"mModalDialogWindow"));
                if(owner)return owner;
            }
        }
        return 0;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
size_t stock_editor_ui_windows(bool cas, StockEditorPane pane, uint32_t* handles, size_t capacity, uint32_t& family_page) {
    if (!handles || !capacity || capacity>64 || pane>=StockEditorPane::Count) return 0;
    __try { return read_editor_windows(cas,pane,handles,capacity,family_page); }
    __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
uint32_t stock_cas_species() {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto logic=existing_static_instance(base,
            loaded_ui_class(base,"CASLogic","Sims3.Gameplay.CAS","Sims3GameplaySystems"),"sSingleton");
        const auto builder=logic?reference(logic,"mBuilder"):0;
        const auto species=builder?member(builder,"mAgeGenderSpecies"):0;
        // Exact SimBuilder::get_Species storage and mask. Read on the UI
        // owner task. The engine retains the builder and all pet actions.
        return species?word(species)&0xCF00u:0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
bool stock_browser_windows(StockBrowserWindows& windows) {
    windows={};
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto browser=existing_static_instance(base,loaded_ui_class(base,"InGameBrowser"),"mInstance");
        if(!browser)return false;
        // OnTick loads InGameStoreBrowserWin into the dialog's gradient window.
        windows.dialog=editor_window_handle(reference(browser,"mModalDialogWindow"));
        windows.frame=editor_window_handle(reference(browser,"mGradientAreaWindow"));
        windows.content=editor_window_handle(reference(browser,"mInGameBrowserWin"));
        return windows.dialog&&windows.frame&&windows.content;
    } __except(EXCEPTION_EXECUTE_HANDLER) { windows={};return false; }
}

bool stock_town_tool_accepts_map_tags() {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto slot=existing_static_address(base,loaded_ui_class(base,"EditTownTool","Sims3.UI.GameEntry"),"sCurrentTool");
        const auto tool=slot?word(slot):0;
        const auto type=tool?member(tool,"mType"):0;
        if(!type)return false;
        // EditTownTool.Type: Bulldoze, Edit, Place, MoveRotate and Merge
        // all subscribe to original lot markers while forwarding scene input.
        switch(word(type)){
            case 2: case 3: case 4: case 5: case 6: return true;
            default: return false;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool stock_loading_search_status(uint32_t& holder, uint32_t& points) {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"LoadingScreenController");
        const auto load=existing_static_instance(base,klass,"sInstance");
        const auto score=existing_static_address(base,klass,"sTotalPointsEarned");
        if(!load||!score)return false;
        holder=editor_window_handle(reference(load,"mButtonHolder"));
        points=word(score);
        return holder!=0;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
size_t stock_wait_ui_windows(uint32_t* handles, size_t capacity, bool& full_loading) {
    full_loading=false;
    if(!handles||capacity<4)return 0;
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        // CAS uses its own modal loading owner instead of the shared
        // LoadingScreenController. Keep the existing room transition while
        // this exact dialog is visible. Ordinary modals are unaffected.
        for(const auto name:{"LoadScreen","CASExitLoadScreen"}){
            const auto cls=loaded_ui_class(base,name,"Sims3.UI.CAS");
            const auto dialog=cls?existing_static_instance(base,cls,"sDialog"):0;
            const auto surface=dialog?editor_window_handle(reference(dialog,"mModalDialogWindow")):0;
            if(surface){
                handles[0]=surface;
                full_loading=true;
                return 1;
            }
        }
        const auto progress=existing_static_instance(base,loaded_ui_class(base,"ProgressDialog"),"sDialog");
        if(const auto window=editor_window_handle(progress?reference(progress,"mModalDialogWindow"):0)){
            handles[0]=window;
            return 1;
        }
        const auto load=existing_static_instance(base,loaded_ui_class(base,"LoadingScreenController"),"sInstance");
        if(!load)return 0;
        const auto bar=editor_window_handle(reference(load,"mLoadBar"));
        if(!bar)return 0;
        size_t count=0;
        handles[count++]=bar;
        full_loading=true;
        // GameLoadingScreen and TravelLoadingScreen place "Bar Container"
        // immediately after FillBarController, with the same authored Area.
        using Parent=uint32_t(__cdecl*)(uint32_t);
        using Child=uint32_t(__cdecl*)(uint32_t,uint32_t);
        using Property=uint32_t(__cdecl*)(uint32_t,uint32_t);
        using Area=void(__cdecl*)(uint32_t,float*);
        const auto parent=reinterpret_cast<Parent>(base+0x37A760)(bar);
        const auto child=reinterpret_cast<Child>(base+0x37A850);
        const auto property=reinterpret_cast<Property>(base+0x37B3C0);
        const auto area=reinterpret_cast<Area>(base+0x37AE80);
        if(parent)for(unsigned i=0;i<31;++i){
            const auto current=child(parent,i);
            if(!current)break;
            if(current!=bar)continue;
            const auto frame=child(parent,i+1);
            if(frame&&property(frame,0xEEC1B001)==0u){
                float fill_rect[4]{},frame_rect[4]{};
                area(bar,fill_rect);
                area(frame,frame_rect);
                if(std::abs(fill_rect[0]-frame_rect[0])<8.f&&std::abs(fill_rect[1]-frame_rect[1])<8.f&&
                   std::abs(fill_rect[2]-frame_rect[2])<8.f&&std::abs(fill_rect[3]-frame_rect[3])<8.f)
                    handles[count++]=frame;
            }
            break;
        }
        // The passive progress surface uses genuine load tips. The optional
        // hidden-object game's instruction belongs to its separate Stock UI.
        if(const auto text=editor_window_handle(reference(load,"mTipText")))handles[count++]=text;
        return count;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}

uint32_t stock_town_placement_window() {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto dialog=existing_static_instance(base,loaded_ui_class(base,"EditTownPlaceDialog","Sims3.UI.GameEntry"),"mDialog");
        return dialog?editor_window_handle(reference(dialog,"mModalDialogWindow")):0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
bool stock_cas_relationship_windows(uint32_t& family_tree, uint32_t& choice) {
    family_tree=choice=0;
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto screen=existing_static_instance(base,loaded_ui_class(base,"CASFamilyScreen","Sims3.UI.CAS"),"gSingleton");
        if(!screen)return false;
        family_tree=editor_window_handle(reference(screen,"mFamilyTopLevelWin"));
        choice=editor_window_handle(reference(screen,"mAddRelationshipDialogWin"));
        return family_tree!=0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool stock_lot_context_snapshot(StockLotContext& context) {
    context={};__try {return read_lot_context(context);}__except(EXCEPTION_EXECUTE_HANDLER){context={};return false;}
}
uint32_t stock_catalog_expand_window(unsigned g) {
    if(g>1)return 0;
    __try {
        const Address base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
        if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return 0;
        {
            const auto klass=loaded_ui_class(base,g?"BuyController":"BuildController");
            const auto instance=existing_static_instance(base,klass,"sController");
            const auto grid=instance?reference(instance,g?"mExpandableCatalogGrid":"mCurrExpandableCatalogGrid"):0;
            const auto button=grid?reference(grid,"mExpandToggleButton"):0,at=button?member(button,"mWinHandle"):0;
            if(at){const auto h=word(at);if((h&0xff000000u)==0x30000000u)return h;}
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}

uint32_t stock_dark_background_window(){
    __try {
        const Address base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
        if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return 0;
        const auto klass=loaded_ui_class(base,"UIManager");if(klass<0x10000)return 0;
        const auto host=word(base+0xDEE514),domain=host>=0x10000?word(host+0xACC):0,ri=word(klass+0xB8);
        if(domain<0x10000||ri<0x10000)return 0;const auto id=word(domain+0x58);
        if(id>32||id>*reinterpret_cast<const uint16_t*>(ri))return 0;
        const auto vt=word(ri+4+id*4);if(vt<0x10000||word(vt)!=klass)return 0;
        const auto statics=word(vt+0x0c),f=field(klass,"sDarkenBackground",true);if(statics<0x10000||!f)return 0;
        const auto window=word(statics+word(f+8)),at=window?member(window,"mWinHandle"):0;
        const auto h=at?word(at):0;return (h&0xff000000u)==0x30000000u?h:0;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}

// This adapter addresses fields owned exclusively by the optional TS3VR.Options package.
// Resolve them in the current game domain on each request so world changes cannot retain a stale field.
static int service_owned_options() {
    const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    const auto type=loaded_ui_class(base,"Integration","TS3VR.Options","TS3VR.Options");
    if (!type) return -1;
    const auto request=existing_static_address(base,type,"Request");
    const auto stage=existing_static_address(base,type,"Stage");
    if (!request || !stage) return -1;
    const auto op=word(request);
    if (op!=1 && op!=2) return int(word(stage));
    const char* names[]={"Mirrored","Scale","Turn","Eye","ActiveEye","Recenter",
        "DefaultMirrored","DefaultScale","DefaultTurn","DefaultEye","Result","Available",
        "Smooth","Rate","DefaultSmooth","DefaultRate"};
    Address fields[std::size(names)]{};
    for (size_t i=0;i<std::size(names);i++) {
        fields[i]=existing_static_address(base,type,names[i]);
        if (!fields[i]) return -1;
    }
    const auto pulse=existing_static_address(base,type,"MarkerPulse");
    const auto default_pulse=existing_static_address(base,type,"DefaultMarkerPulse");
    const auto grabs=existing_static_address(base,type,"DirectGrabs");
    const auto default_grabs=existing_static_address(base,type,"DefaultDirectGrabs");
    const auto tilt=existing_static_address(base,type,"WristAngle"),default_tilt=existing_static_address(base,type,"DefaultWristAngle");
    const auto anchor=existing_static_address(base,type,"PieAnchor"),size=existing_static_address(base,type,"PieSize");
    const auto stick=existing_static_address(base,type,"PieStick"),default_stick=existing_static_address(base,type,"DefaultPieStick");
    const auto default_anchor=existing_static_address(base,type,"DefaultPieAnchor"),default_size=existing_static_address(base,type,"DefaultPieSize");
    VrOptions selected{},defaults{};
    if (!vr_options_exchange(0,selected)) return -1;
    bool ok=true;
    if (op==2) {
        selected={int(word(fields[0])),int(word(fields[1])),int(word(fields[2])),int(word(fields[3])),0,int(word(fields[5])),int(word(fields[12])),int(word(fields[13])),pulse?int(word(pulse)):selected.marker_pulse,
            grabs?int(word(grabs)):selected.direct_grabs,anchor?int(word(anchor)):selected.pie_anchor,size?int(word(size)):selected.pie_size,stick?int(word(stick)):selected.pie_stick,
            tilt?int(word(tilt)):selected.wrist_angle};
        ok=vr_options_exchange(2,selected);
    }
    if (!vr_options_exchange(0,selected) || !vr_options_exchange(1,defaults)) return -1;
    const int values[]={selected.mirrored,selected.scale,selected.turn,selected.eye,selected.session_eye,0,
        defaults.mirrored,defaults.scale,defaults.turn,defaults.eye,int(ok),1,
        selected.smooth,selected.rate,defaults.smooth,defaults.rate};
    for(size_t i=0;i<std::size(values);i++) InterlockedExchange(reinterpret_cast<volatile LONG*>(fields[i]),values[i]);
    if(pulse)InterlockedExchange(reinterpret_cast<volatile LONG*>(pulse),selected.marker_pulse);
    if(grabs)InterlockedExchange(reinterpret_cast<volatile LONG*>(grabs),selected.direct_grabs);
    if(default_grabs)InterlockedExchange(reinterpret_cast<volatile LONG*>(default_grabs),defaults.direct_grabs);
    if(default_pulse)InterlockedExchange(reinterpret_cast<volatile LONG*>(default_pulse),defaults.marker_pulse);
    if(tilt)InterlockedExchange(reinterpret_cast<volatile LONG*>(tilt),selected.wrist_angle);
    if(default_tilt)InterlockedExchange(reinterpret_cast<volatile LONG*>(default_tilt),defaults.wrist_angle);
    if(stick)InterlockedExchange(reinterpret_cast<volatile LONG*>(stick),selected.pie_stick);
    if(default_stick)InterlockedExchange(reinterpret_cast<volatile LONG*>(default_stick),defaults.pie_stick);
    if(anchor)InterlockedExchange(reinterpret_cast<volatile LONG*>(anchor),selected.pie_anchor);
    if(size)InterlockedExchange(reinterpret_cast<volatile LONG*>(size),selected.pie_size);
    if(default_anchor)InterlockedExchange(reinterpret_cast<volatile LONG*>(default_anchor),defaults.pie_anchor);
    if(default_size)InterlockedExchange(reinterpret_cast<volatile LONG*>(default_size),defaults.pie_size);
    InterlockedExchange(reinterpret_cast<volatile LONG*>(request),0);
    return int(word(stage));
}
static int options_stage() {
    __try {return service_owned_options();} __except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
void stock_options_service() {
    const int stage=options_stage();
    static int prior=-1;
    if(prior!=stage) {
        prior=stage;
        if(stage>=0) Log::instance().write("vr-settings","stock dialog stage="+std::to_string(stage));
    }
}
bool stock_world_info_request(bool active,StockWorldInfoStatus& status,bool update_request){
    __try {
        const Address base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
        if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return false;
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto ready=existing_static_address(base,klass,"Ready"),request=existing_static_address(base,klass,"Requested");
        if(!ready||!request)return false;
        status.ready=word(ready);
        const auto heartbeat=existing_static_address(base,klass,"Heartbeat"),entries=existing_static_address(base,klass,"Entries"),failure=existing_static_address(base,klass,"Failure");
        status.heartbeat=heartbeat?word(heartbeat):0;status.failures=failure?word(failure):0;
        const auto array=entries?word(entries):0;status.count=array>=0x10000?word(array+8):0;
        if(status.count>4096)return false;
        const auto seq=existing_static_address(base,klass,"ClickSequence"),ack=existing_static_address(base,klass,"ClickAcknowledged"),result=existing_static_address(base,klass,"ClickResult");
        status.click_sequence=seq?word(seq):0;status.click_ack=ack?word(ack):0;status.click_result=result?word(result):0;
        if(update_request)InterlockedExchange(reinterpret_cast<volatile LONG*>(request),active?1:0);
        return status.ready==1;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

// Only re-read positions for the latest bounded UI snapshot. Do not retain
// addresses across a Stock GC, tag replacement, save or editor transition.
static bool copy_tag_position(Address entry,Address position,StockWorldInfoMarker& marker){
    const auto motion=marker.moving?member(entry,"MotionEpoch"):0;
    const auto first=motion?word(motion):0;
    if(first&1u)return false;
    MemoryBarrier();
    float v[3];memcpy(v,reinterpret_cast<const void*>(position),sizeof(v));
    MemoryBarrier();
    if((motion && first!=word(motion)) || !std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]))return false;
    marker.x=v[0];marker.y=v[1];marker.z=v[2];return true;
}
StockMotionRead stock_world_motion(StockWorldInfoMarker* markers,size_t count){
    if(!count || count>4096)return StockMotionRead::Unavailable;
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        if(!klass)return StockMotionRead::Unavailable;
        const auto entries=existing_static_address(base,klass,"Entries");
        if(!entries)return StockMotionRead::Unavailable;
        const auto array=word(entries);
        if(array<0x10000)return StockMotionRead::Unavailable;
        const auto length=word(array+8);
        if(length>4096)return StockMotionRead::Unavailable;
        if(!length)return StockMotionRead::ListChanged;
        // The published array owns the epoch. Do not mix entries from two
        // lists or use a cached index once a vehicle or Sim has moved slots.
        const auto first=word(array+16);
        const auto generation=first?member(first,"Epoch"):0;
        if(!generation)return StockMotionRead::Unavailable;
        if(word(generation)!=markers[0].generation)return StockMotionRead::ListChanged;
        unsigned n=0;
        for(size_t i=0;i<count && n<48;++i){
            auto& m=markers[i];
            if(!m.moving||m.index>=length)continue;
            ++n;
            const auto entry=word(array+16+m.index*4);
            if(!entry)continue;
            const auto epoch=member(entry,"Epoch"),position=member(entry,"Position");
            if(!position || !epoch || word(epoch)!=m.generation)continue;
            auto updated=m;
            if(!copy_tag_position(entry,position,updated))continue;
            if(word(entries)!=array)return StockMotionRead::Unavailable;
            m=updated;
        }
        return StockMotionRead::Current;
    }__except(EXCEPTION_EXECUTE_HANDLER){return StockMotionRead::Unavailable;}
}
size_t stock_world_info_markers(StockWorldInfoMarker* markers,size_t capacity,bool town_editor,bool automatic_only){
    if(!markers||!capacity||capacity>4096)return 0;
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
        if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return 0;
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto entries=existing_static_address(base,klass,"Entries"),generation=existing_static_address(base,klass,"Generation");
        if(!entries||!generation)return 0;const auto array=word(entries),epoch=word(generation);
        if(array<0x10000)return 0;const auto count=word(array+8);if(count>capacity||count>4096)return 0;
        size_t written=0;for(uint32_t i=0;i<count;++i){const auto entry=word(array+16+i*4);
            if(!class_named(object_class(entry),"","Entry")&&!class_named(object_class(entry),"TS3VR.WorldInfo","Entry"))return 0;
            // Render only the requested mode's snapshot. A Town transition may
            // precede the next publication from the managed UI task.
            if(i==0){
                const auto mode=member(entry,"InTownEditor"),entry_epoch=member(entry,"Epoch");
                if(mode ? word(mode)!=uint32_t(town_editor) : town_editor)return 0;
                if(entry_epoch&&word(entry_epoch)!=epoch)return 0;
            }
            const auto read_scalar=[entry](const char* name) {
                const auto address=member(entry,name);
                return address?word(address):0u;
            };
            const auto visibility=member(entry,"LiveVisibility");
            const auto live=visibility?word(visibility):read_scalar("AlwaysShow");
            if(automatic_only&&!live)continue;
            const auto position=member(entry,"Position"),image=reference(entry,"Icon"),type=member(entry,"Type");
            const auto handle=image?member(image,"mUIImageHandle"):0;if(!position||!type)continue;
            auto& m=markers[written++];m={i,epoch,handle?word(handle):0,word(type)};
            m.live_visibility=live;m.moving=read_scalar("Moving")!=0;
            m.objective=read_scalar("Objective")!=0;
            m.badge_kind=read_scalar("BadgeKind");
            if(!copy_tag_position(entry,position,m)){--written;continue;}
            const auto bg=reference(entry,"Background"),bh=bg?member(bg,"mUIImageHandle"):0,col=member(entry,"Color");
            m.background=bh?word(bh):0;m.color=col?word(col):0xffffffffu;
            const auto shell=reference(entry,"Shell"),sh=shell?member(shell,"mUIImageHandle"):0;m.shell=sh?word(sh):0;
            const auto read_image=[entry](const char* name) {
                const auto image=reference(entry,name);
                const auto handle=image?member(image,"mUIImageHandle"):0;
                return handle?word(handle):0u;
            };
            m.mask=read_image("Mask");
            m.burst=read_image("Burst");
            m.badge=read_image("Badge");
            m.badge_glow=read_image("BadgeGlow");
            m.festival=read_image("Festival");
            m.estate=read_image("Estate");
            if(m.estate)m.estate_level=int(read_scalar("EstateLevel"));
            m.other_sims=read_image("OtherSims");
            m.active_plumbob=read_image("ActivePlumbob");
            m.second_icon=read_image("SecondIcon");
            m.third_icon=read_image("ThirdIcon");
        }
        return word(entries)==array&&word(generation)==epoch?written:0;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
bool stock_world_info_click(uint32_t index,uint32_t generation,float x,float y,uint32_t* sequence){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
        if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return false;
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto seq=existing_static_address(base,klass,"ClickSequence"),gen=existing_static_address(base,klass,"Generation");
        const auto ix=existing_static_address(base,klass,"ClickIndex"),cg=existing_static_address(base,klass,"ClickGeneration");
        const auto cx=existing_static_address(base,klass,"ClickX"),cy=existing_static_address(base,klass,"ClickY");
        if(!seq||!gen||!ix||!cg||!cx||!cy||word(gen)!=generation)return false;
        *reinterpret_cast<uint32_t*>(ix)=index;*reinterpret_cast<uint32_t*>(cg)=generation;
        *reinterpret_cast<float*>(cx)=x;*reinterpret_cast<float*>(cy)=y;
        const auto queued = InterlockedIncrement(reinterpret_cast<volatile LONG*>(seq));
        if (sequence) *sequence = static_cast<uint32_t>(queued);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

bool stock_notification_map_hint(){
    __try{
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto c=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto field=c?existing_static_address(base,c,"NotificationMapHint"):0;
        return field && *reinterpret_cast<const unsigned char*>(field)==1;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool stock_notification_open(){
    const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    const auto klass=loaded_ui_class(base,"NotificationManager");
    const auto instance=existing_static_instance(base,klass,"sNotificationManager");
    const auto field=instance?member(instance,"mOpen"):0;
    return field&&*reinterpret_cast<const unsigned char*>(field)!=0;
}
uint32_t stock_notification_background_window(){
    const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    const auto klass=loaded_ui_class(base,"NotificationManager");
    const auto instance=existing_static_instance(base,klass,"sNotificationManager");
    const auto window=instance?reference(instance,"mBackground"):0,at=window?member(window,"mWinHandle"):0;
    return at?word(at):0;
}
bool stock_notification_page_snapshot(StockNotificationPageSnapshot& out){
    const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
    const auto epoch=existing_static_address(base,klass,"NotificationPageEpoch");
    if(!epoch)return false;
    const auto count=existing_static_address(base,klass,"NotificationPageCount");
    const auto index=existing_static_address(base,klass,"NotificationPageIndex");
    const auto height=existing_static_address(base,klass,"NotificationPageHeight");
    const auto maximum=existing_static_address(base,klass,"NotificationMaxPageHeight");
    const auto window=existing_static_address(base,klass,"NotificationPageWindow");
    const auto top=existing_static_address(base,klass,"NotificationPageTop");
    const auto bottom=existing_static_address(base,klass,"NotificationPageBottom");
    const auto max_bottom=existing_static_address(base,klass,"NotificationMaxPageBottom");
    const auto error=existing_static_address(base,klass,"NotificationPageError");
    if(!count||!index||!height||!maximum||!window||!top||!bottom||!max_bottom||!error)return false;
    const auto before=word(epoch);if(before&1)return false;
    StockNotificationPageSnapshot value;
    value.count=int(word(count));value.index=int(word(index));
    value.height=int(word(height));value.max_height=int(word(maximum));value.window=word(window);
    value.top=int(word(top));value.bottom=int(word(bottom));value.max_bottom=int(word(max_bottom));value.error=int(word(error));
    const auto after=word(epoch);if(after!=before||(after&1))return false;
    out=value;return true;
}
bool stock_options_close(uint32_t window){
    if((window&0xff000000u)!=0x30000000u)return false;
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
        if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return false;
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto seq=existing_static_address(base,klass,"OptionsCloseSequence"),ack=existing_static_address(base,klass,"OptionsCloseAcknowledged");
        const auto target=existing_static_address(base,klass,"OptionsCloseWindow"),heartbeat=existing_static_address(base,klass,"Heartbeat");
        if(!seq||!ack||!target||!heartbeat||!word(heartbeat)||word(seq)!=word(ack))return false;
        *reinterpret_cast<uint32_t*>(target)=window;
        InterlockedIncrement(reinterpret_cast<volatile LONG*>(seq));return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
namespace {
struct SimGripFields {
    Address epoch = 0, count = 0, ids = 0, centers = 0;
    Address world = 0, sequence = 0, ack = 0, result = 0;
    Address target_world = 0, operation = 0, actor = 0;
    Address x = 0, y = 0, z = 0;
    Address frame = 0, flight_epoch = 0;
    Address pose = 0;
    Address probe_epoch = 0, probe_mask = 0, probe_positions = 0, pinch_ids=0, pinch_centers=0, pinch_mode=0;
    bool valid() const {
        return epoch && count && ids && centers && world && sequence && ack && result &&
               target_world && operation && actor && x && y && z && frame && probe_epoch && probe_mask && probe_positions;
    }
};
thread_local SimGripFields grip_channels[2];
SimGripFields get_sim_grip_fields(unsigned slot=0) {
    if(slot>1)return {};
    auto& cache=grip_channels[slot];
    if(cache.valid())return cache;
    static thread_local uint64_t retry_ticks[2]{};
    auto& retry_at=retry_ticks[slot];
    const auto now=GetTickCount64();
    if(now<retry_at)return {};
    retry_at=now+1000;
    const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
    if(!klass)return {};
    const auto addr=[&](const char* name){return existing_static_address(base,klass,name);};
    SimGripFields f;
    f.epoch = addr("SimGripEpoch");
    f.count = addr("SimGripCount");
    f.ids = addr("SimGripIds");
    f.centers = addr("SimGripCenters");
    f.world = addr("WorldSession");
    f.sequence = addr(slot ? "SimGripSequenceB" : "SimGripSequence");
    f.ack = addr(slot ? "SimGripAcknowledgedB" : "SimGripAcknowledged");
    f.result = addr(slot ? "SimGripResultB" : "SimGripResult");
    f.target_world = addr(slot ? "SimGripWorldB" : "SimGripWorld");
    f.operation = addr(slot ? "SimGripOperationB" : "SimGripOperation");
    f.actor = addr(slot ? "SimGripActorB" : "SimGripActor");
    f.x = addr(slot ? "SimGripXB" : "SimGripX");
    f.y = addr(slot ? "SimGripYB" : "SimGripY");
    f.z = addr(slot ? "SimGripZB" : "SimGripZ");
    f.frame = addr(slot ? "SimGripFrameB" : "SimGripFrame");
    f.flight_epoch = addr(slot ? "SimGripFlightEpochB" : "SimGripFlightEpoch");
    f.pose = addr(slot ? "SimGripPoseB" : "SimGripPose");
    f.probe_epoch = addr("SimGripProbeEpoch");
    f.probe_mask = addr("SimGripProbeMask");
    f.probe_positions = addr("SimGripProbePositions");
    f.pinch_mode=addr("PinchMode");
    f.pinch_ids=addr("PinchIds");
    f.pinch_centers=addr("PinchCenters");
    if(f.valid())cache=f;
    return f;
}
}

bool stock_sim_grip_snapshot(StockSimGripSnapshot& out, unsigned slot){
    __try {
        const auto f=get_sim_grip_fields(slot);
        if(!f.valid())return false;
        const auto epoch=word(f.epoch);
        if(epoch&1)return false;
        const auto ids=word(f.ids),centers=word(f.centers),count=word(f.count);
        if(ids<0x10000 || centers<0x10000 || count>16 || word(ids+8)!=16 || word(centers+8)!=48)
            return false;
        StockSimGripSnapshot snap;
        snap.world=word(f.world);snap.count=count;snap.sequence=word(f.sequence);
        snap.requested_actor=wide(f.actor);
        if(f.pinch_mode)snap.pinch_mode=word(f.pinch_mode);
        if(f.pinch_ids && f.pinch_centers){
            const auto objects=word(f.pinch_ids), points=word(f.pinch_centers);
            if(objects>=0x10000 && points>=0x10000 && word(objects+8)==2 && word(points+8)==6)
                for(unsigned h=0;h<2;++h){
                    auto& obj=snap.movable[h];
                    obj.id=wide(objects+0x10+h*8);
                    float xyz[3];
                    memcpy(xyz,reinterpret_cast<const void*>(points+0x10+h*12),sizeof(xyz));
                    obj.x=xyz[0];obj.y=xyz[1];obj.z=xyz[2];
                }
        }
        snap.acknowledged=word(f.ack);snap.result=static_cast<StockSimGripResult>(word(f.result));
        if(f.pose && snap.acknowledged==snap.sequence &&
           (snap.result==StockSimGripResult::Held || snap.result==StockSimGripResult::Tossing ||
            snap.result==StockSimGripResult::Restored || snap.result==StockSimGripResult::Rejected ||
            snap.result==StockSimGripResult::Waiting)) {
            const auto pose=word(f.pose);
            const auto pose_count=pose>=0x10000 ? word(pose+8) : 0;
            if((pose_count==25 || pose_count==26) && f.flight_epoch) {
                const auto stamp=word(f.flight_epoch);
                if(stamp&1)return false;
                MemoryBarrier();
                memcpy(snap.pose,reinterpret_cast<const void*>(pose+0x10),sizeof(float)*pose_count);
                MemoryBarrier();
                if(stamp!=word(f.flight_epoch) || snap.result!=static_cast<StockSimGripResult>(word(f.result)))
                    return false;
            } else if(pose_count==11 && snap.result==StockSimGripResult::Held) {
                memcpy(snap.pose,reinterpret_cast<const void*>(pose+0x10),11*sizeof(float));
            }
        }
        for(unsigned i=0;i<count;++i){
            auto& actor=snap.actors[i];
            memcpy(&actor.id,reinterpret_cast<const void*>(ids+0x10+i*8),8);
            float xyz[3];
            memcpy(xyz,reinterpret_cast<const void*>(centers+0x10+i*12),12);
            actor.x=xyz[0];actor.y=xyz[1];actor.z=xyz[2];
        }
        if(word(f.epoch)!=epoch || word(f.world)!=snap.world || !snap.world)return false;
        out=snap;return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){if(slot<2)grip_channels[slot]={};return false;}
}

bool stock_sim_grip_request(uint32_t world,uint64_t actor,StockSimGripOperation operation,
                           float x,float y,float z,uint32_t& sequence,const StockSimGripFrame& frame, unsigned slot){
    __try {
        const auto f=get_sim_grip_fields(slot);
        if(!f.valid() || !actor || !world || word(f.world)!=world || word(f.ack)!=word(f.sequence))return false;
        const auto axes=word(f.frame);
        if(axes<0x10000 || word(axes+8)!=6)return false;
        static_assert(sizeof(frame)==sizeof(float)*6);
        memcpy(reinterpret_cast<void*>(axes+0x10),&frame,sizeof(frame));
        *reinterpret_cast<uint32_t*>(f.target_world)=world;
        *reinterpret_cast<uint32_t*>(f.operation)=static_cast<uint32_t>(operation);
        memcpy(reinterpret_cast<void*>(f.actor),&actor,sizeof actor);
        *reinterpret_cast<float*>(f.x)=x;
        *reinterpret_cast<float*>(f.y)=y;
        *reinterpret_cast<float*>(f.z)=z;
        sequence=static_cast<uint32_t>(InterlockedIncrement(reinterpret_cast<volatile LONG*>(f.sequence)));
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){if(slot<2)grip_channels[slot]={};return false;}
}

bool stock_sim_grip_probes(uint32_t world, unsigned mask, const float positions[6]) {
    __try {
        const auto f = get_sim_grip_fields();
        if (!f.valid() || !world || word(f.world) != world) return false;
        const auto data = word(f.probe_positions);
        if (data < 0x10000 || word(data + 8) != 6) return false;
        auto* const epoch = reinterpret_cast<volatile LONG*>(f.probe_epoch);
        const auto writing = (word(f.probe_epoch) & ~1u) + 1u;
        InterlockedExchange(epoch, static_cast<LONG>(writing));
        memcpy(reinterpret_cast<void*>(data + 0x10), positions, 6 * sizeof(float));
        *reinterpret_cast<uint32_t*>(f.probe_mask) = mask;
        InterlockedExchange(epoch, static_cast<LONG>(writing + 1u));
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        grip_channels[0] = {};
        return false;
    }
}

bool stock_background_quit_request(){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto seq=existing_static_address(base,klass,"BackgroundQuitSequence"),ack=existing_static_address(base,klass,"BackgroundQuitAcknowledged");
        const auto heartbeat=existing_static_address(base,klass,"Heartbeat");
        if(!seq||!ack||!heartbeat||!word(heartbeat)||word(seq)!=word(ack))return false;
        InterlockedIncrement(reinterpret_cast<volatile LONG*>(seq));return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

bool stock_pie_lifecycle(bool& live,unsigned& depth){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto instance=existing_static_instance(base,loaded_ui_class(base,"PieMenu","Sims3.UI.Hud"),"sInstance");
        if(!instance)return false;
        const auto tree=member(instance,"mTree"),position=member(instance,"mPositionStackPtr");
        if(!tree||!position)return false;
        // PieMenu.Begin owns mTree; End clears it. Unlike a rendered-window
        // census this observes completed Stock lifecycle without a poll delay.
        live=word(tree)!=0;depth=live?word(position):0;return !live||depth<64;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool stock_pie_center(float& x,float& y){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
        if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return false;
        const auto instance=existing_static_instance(base,loaded_ui_class(base,"PieMenu","Sims3.UI.Hud"),"sInstance");
        const auto array=instance?reference(instance,"mPositionStack"):0,at=instance?member(instance,"mPositionStackPtr"):0;
        if(array<0x10000||!at)return false;
        const auto count=word(array+8),index=word(at);if(count>64||index>=count)return false;
        // SetupPieMenuButtons stores cursor + its actual screen-edge correction
        // in Vector2[index]. This is the Stock radial centre, including submenus.
        const float px=*reinterpret_cast<float*>(array+16+index*8),py=*reinterpret_cast<float*>(array+20+index*8);
        if(!(px>=0&&px<16384&&py>=0&&py<16384)||word(at)!=index)return false;
        x=px;y=py;return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

bool stock_pie_identity(uint64_t& identity){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto instance=existing_static_instance(base,loaded_ui_class(base,"PieMenu","Sims3.UI.Hud"),"sInstance");
        const auto tree=instance?reference(instance,"mTree"):0,current=instance?reference(instance,"mCurrent"):0;
        if(!tree||!current)return false;
        identity=(uint64_t(tree)<<32)|current;return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

bool stock_pie_selection(int& selected){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto instance=existing_static_instance(base,loaded_ui_class(base,"PieMenu","Sims3.UI.Hud"),"sInstance");
        const auto field=instance?member(instance,"mCurrentButtonSelected"):0;
        if(!field)return false;selected=static_cast<int>(word(field));return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}


uint32_t stock_pie_mutation_epoch(){
    __try{
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto epoch=klass?existing_static_address(base,klass,"PieMutationEpoch"):0;
        return epoch?word(epoch):0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
bool stock_pie_pointer(float x,float y,bool release,bool spatial_valid){
    static float pending_x=0,pending_y=0;static bool pending_release=false,pending_valid=false;static uint64_t pending_node=0;
    uint64_t node=0;if(!stock_pie_identity(node)){pending_release=false;return false;}
    if(pending_release&&node!=pending_node)pending_release=false;
    if(release)pending_node=node;
    if(release||!pending_release){pending_x=x;pending_y=y;pending_valid=spatial_valid;}pending_release=pending_release||release;
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");if(!klass)return false;
        const auto seq=existing_static_address(base,klass,"PieSequence"),ack=existing_static_address(base,klass,"PieAcknowledged");
        const auto px=existing_static_address(base,klass,"PieX"),py=existing_static_address(base,klass,"PieY"),pr=existing_static_address(base,klass,"PieRelease");
        const auto valid=existing_static_address(base,klass,"PieSpatialValid");
        if(!seq||!ack||!px||!py||!pr||!valid)return false;
        if(word(seq)==word(ack)){*reinterpret_cast<float*>(px)=pending_x;*reinterpret_cast<float*>(py)=pending_y;*reinterpret_cast<uint32_t*>(pr)=pending_release?1:0;*reinterpret_cast<uint32_t*>(valid)=pending_valid?1:0;pending_release=false;InterlockedIncrement(reinterpret_cast<volatile LONG*>(seq));}
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

bool stock_tooltip_context(bool active,StockTooltipContext& out){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");if(!klass)return false;
        const auto request=existing_static_address(base,klass,"VrTooltipActive");if(!request)return false;
        *reinterpret_cast<uint32_t*>(request)=active?1:0;
        const auto requested_owner=active?controller_input_adapter_tooltip_ray_owner():0;
        const auto ray_request=existing_static_address(base,klass,"VrTooltipRayOwner");
        if(const auto marker_epoch=existing_static_address(base,klass,"VrTooltipMarkerEpoch"))
            *reinterpret_cast<uint32_t*>(marker_epoch)=controller_input_adapter_world_marker_epoch(requested_owner);
        if(const auto profile=existing_static_address(base,klass,"VrTooltipControllerProfile"))
            *reinterpret_cast<uint32_t*>(profile)=active?controller_input_adapter_tooltip_profile():4u;
        if(ray_request)*reinterpret_cast<uint32_t*>(ray_request)=requested_owner;
        const auto publication=existing_static_address(base,klass,"TooltipPublication");
        const auto version=publication?word(publication):0;if(version&1)return false;
        const auto ray_owner=existing_static_address(base,klass,"TooltipRayOwner");out.ray_owner=ray_owner?word(ray_owner):0;
        const auto window=existing_static_address(base,klass,"TooltipWindow"),control=existing_static_address(base,klass,"TooltipControl");
        out.window=window?word(window):0;out.control=control?word(control):0;
        const auto diagnostic=[&](const char* name){const auto at=existing_static_address(base,klass,name);return at?word(at):0;};
        out.hit=diagnostic("TooltipHit");out.provider=diagnostic("TooltipProvider");
        out.manager_owner=diagnostic("TooltipManagerOwner");out.manager_window=diagnostic("TooltipManagerWindow");
        out.stage=int(diagnostic("TooltipStage"));out.requested=int(diagnostic("TooltipRequested"));
        const auto key=existing_static_address(base,klass,"TooltipKey");out.key=key?wide(key):0;
        const char* names[]{"TooltipOriginal","TooltipDisplay"};wchar_t* texts[]{out.original,out.display};
        for(unsigned i=0;i<2;++i){const auto slot=existing_static_address(base,klass,names[i]),s=slot?word(slot):0;
            if(s&&class_named(object_class(s),"System","String")){const auto n=word(s+4);if(n<1024){memcpy(texts[i],reinterpret_cast<void*>(s+8),n*2);texts[i][n]=0;}}}
        if((publication&&word(publication)!=version)||out.ray_owner!=requested_owner){out.window=out.control=out.ray_owner=0;return false;}
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool stock_ui_hint(unsigned kind,wchar_t* out,size_t count){
    const char* names[]={"GripTip0","GripTip1","GripTip2","GripTip3","GripTip4","DrawerTip","LessonHint","LessonWelcome","LessonSeatStick","LessonOverview","LessonTags"};
    if(!out || !count || kind>=std::size(names))return false;
    __try{
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto c=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto field=c?existing_static_address(base,c,names[kind]):0;
        const auto s=field?word(field):0;
        if(!s||!class_named(object_class(s),"System","String"))return false;
        const auto length=word(s+4);
        if(!length||length>=count)return false;
        memcpy(out,reinterpret_cast<void*>(s+8),length*2);out[length]=0;
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// The managed sell window owns its two labels. Only publish the kind
// of back binding, never a button event or an object transaction.
void stock_placement_back_binding(unsigned profile) {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto c=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto field=c?existing_static_address(base,c,"PlacementBackBinding"):0;
        // Right Touch and Index use B, Motion and Vive use the Menu button.
        if(field)InterlockedExchange(reinterpret_cast<volatile LONG*>(field),profile<2?1:profile<4?2:0);
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
void stock_keyboard_click() {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto c=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto request=c?existing_static_address(base,c,"KeyboardClick"):0;
        if(request)InterlockedExchange(reinterpret_cast<volatile LONG*>(request),1);
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
void stock_request_blur(uint32_t field){
    if(!field)return;
    __try{
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto c=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto request=c?existing_static_address(base,c,"BlurKeyboardField"):0;
        if(request)InterlockedExchange(reinterpret_cast<volatile LONG*>(request),field);
    }__except(EXCEPTION_EXECUTE_HANDLER){}
}
bool stock_inventory_dragging(){
    // Read the Stock event state only on a captured inventory press.
    // Missing owner / unreadable field means no cross-surface transfer.
    __try{
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto owner=existing_static_instance(base,
            loaded_ui_class(base,"InventoryPanel","Sims3.UI.Hud"),"sInstance");
        const auto field=owner?member(owner,"mbDragging"):0;
        return field && *reinterpret_cast<const unsigned char*>(field)==1;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
uint32_t stock_inventory_phone(){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto inventory=existing_static_instance(base,
            loaded_ui_class(base,"InventoryPanel","Sims3.UI.Hud"),"sInstance");
        return inventory?editor_window_handle(reference(inventory,"mCellPhoneButton")):0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
bool stock_frontend_rollover(float* rect,float width,float height,float u,float v) {
    // Existing bridge only. Ignore out-of-date, clipped and panel-sized hits.
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        if(!klass || width<=0 || height<=0)return false;
        const auto hs=existing_static_address(base,klass,"FrontendObserved");
        const auto a=existing_static_address(base,klass,"FrontendMin");
        const auto b=existing_static_address(base,klass,"FrontendMax");
        if(!hs||!a||!b)return false;
        const auto p=word(hs),lo=word(a),hi=word(b);
        const float l=(lo&65535)/width,t=(lo>>16)/height,r=(hi&65535)/width,q=(hi>>16)/height;
        if(!p||word(hs)!=p||r>1||q>1||r-l>.55f||q-t>.25f||
           u<l||u>=r||v<t||v>=q)return false;
        rect[0]=l;rect[1]=t;rect[2]=r;rect[3]=q;return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
void stock_queue_preview(uint32_t aim) {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto field=klass?existing_static_address(base,klass,"ToneAim"):0;
        if(field && !(field&3))InterlockedExchange(reinterpret_cast<volatile LONG*>(field),LONG(aim));
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
void stock_frontend_target(uint32_t pixel) {
    // No managed control or pointer escapes the UI task.
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto field=klass?existing_static_address(base,klass,"FrontendTarget"):0;
        if(field && !(field&3))InterlockedExchange(reinterpret_cast<volatile LONG*>(field),LONG(pixel));
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
}
bool activate_vr_adapter() {
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        static constexpr unsigned char prefix[]{0x81,0xec,0x18,0x04,0,0,0x53,0x8b,0x9c};
        if(memcmp(reinterpret_cast<void*>(base+0xA6FA90),prefix,sizeof(prefix)))return false;
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto token=existing_static_address(base,klass,"VrProtocol");
        if(!token || (token&3))return false;
        constexpr LONG waiting=0x56520001, running=0x56520002;
        const auto old=InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(token),running,waiting);
        return old==waiting || old==running;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
uint32_t stock_world_session(){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        const auto session=existing_static_address(base,klass,"WorldSession");
        return session?word(session):0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
bool stock_presentation_tick(uint64_t hover,uint32_t close_window,StockPresentationReceipt& out){
    __try {
        const auto base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        const auto klass=loaded_ui_class(base,"Bridge","TS3VR.WorldInfo","TS3VR.WorldInfo");
        if(!klass)return false;
        const auto target=existing_static_address(base,klass,"HoverObject");if(!target)return false;
        const auto hs=existing_static_address(base,klass,"HoverSequence"),ha=existing_static_address(base,klass,"HoverAcknowledged");
        if(hs&&ha&&word(hs)==word(ha)&&wide(target)!=hover){*reinterpret_cast<uint64_t*>(target)=hover;InterlockedIncrement(reinterpret_cast<volatile LONG*>(hs));}
        const auto highlighted=existing_static_address(base,klass,"HighlightedObject");out.highlighted=highlighted?wide(highlighted):0;
        if (out.highlighted && out.highlighted==hover) {
            const auto candidate=existing_static_address(base,klass,"LiveDragCandidate");
            if(candidate)out.live_drag_candidate=wide(candidate);
        }
        const auto seq=existing_static_address(base,klass,"CloseSequence"),ack=existing_static_address(base,klass,"CloseAcknowledged"),window=existing_static_address(base,klass,"CloseWindow");
        if(close_window&&seq&&ack&&window&&word(seq)==word(ack)){*reinterpret_cast<uint32_t*>(window)=close_window;InterlockedIncrement(reinterpret_cast<volatile LONG*>(seq));}
        const auto cr=existing_static_address(base,klass,"CloseResult");out.close_sequence=ack?word(ack):0;out.close_result=cr?word(cr):0;
        const auto save=existing_static_address(base,klass,"SaveSequence"),observer=existing_static_address(base,klass,"SaveObserverReady");
        const auto session=existing_static_address(base,klass,"WorldSession");out.world_session=session?word(session):0;
        out.save_sequence=save?word(save):0;out.save_observer=observer?word(observer):0;
        const char* fields[]{"SaveIdentity","SavedIdentity"};wchar_t* outputs[]{out.current,out.saved};
        for(unsigned i=0;i<2;++i){const auto address=existing_static_address(base,klass,fields[i]),str=address?word(address):0;
            if(str&&class_named(object_class(str),"System","String")){const auto len=word(str+4);if(len<512){memcpy(outputs[i],reinterpret_cast<void*>(str+8),len*2);outputs[i][len]=0;}}}
        const auto dr=existing_static_address(base,klass,"DevelopmentRequested"),result=existing_static_address(base,klass,"DevelopmentResult");out.development_result=result?word(result):0;
        if(dr&&!word(dr)){wchar_t name[256]{};if(DWORD(0)){
            char utf8[512]{};const int count=WideCharToMultiByte(CP_UTF8,0,name,-1,utf8,512,nullptr,nullptr);
            const auto field=existing_static_address(base,klass,"DevelopmentSave"),array=field?word(field):0;
            if(count>1&&array&&word(array+8)>=unsigned(count)){memcpy(reinterpret_cast<void*>(array+16),utf8,count);InterlockedExchange(reinterpret_cast<volatile LONG*>(dr),1);}
        }}
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
}
