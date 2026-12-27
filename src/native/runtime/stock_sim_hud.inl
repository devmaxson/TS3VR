// This is a read-only view of the currently exposed SimDisplay subtree.
// Wish state, moodlet content and the consequences of clicks remain in Sims.
struct StockSimHudPart {
    uint32_t owner=0;
    SimsUiRect rect{};
    SimHandHudBox box{};
    SimsUiRect primary_icon{};
};
struct StockSimHudSource {
    uint32_t owner=0;
    bool toggle_in_task=false;
    bool offer_separated=false,offer_gold=false;
    float mood_marker=.5f;
    // A folded drawer has no measured fill. The shared atlas only accepts
    // normalized values, including while the first SimDisplay is loading.
    float mood=0.f;
    uint32_t mood_color=0;
    std::array<StockSimHudPart,sim_hand_hud_boxes.size()> parts{};
};

using SimHudFind=uint32_t(__cdecl*)(uint32_t,uint32_t,bool);
StockSimHudSource collect_stock_sim_hud(uint32_t main, SimHudFind find,
                                      std::vector<std::pair<uint32_t,unsigned>>& roots,
                                      std::vector<uint32_t>& grids, bool include_moodlets,
                                      bool separate_offer) {
    StockSimHudSource source;
    if(!main)return source;
    const auto get=[&](uint32_t id){return find(main,id,true);};
    const auto meter=get(0x06F5B840);
    SimsUiRect live{};
    if(!meter || !stock_visible_absolute_rect(meter,live))return source;
    source.owner=meter;
    using Parent=uint32_t(__cdecl*)(uint32_t);
    const auto parent_of=reinterpret_cast<Parent>(
        reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr))+0x37A760);
    const auto parent=[&](uint32_t h){return h?parent_of(h):0u;};
    const auto add=[&](unsigned slot,uint32_t h,bool paint=true) {
        SimsUiRect rect{};
        if(!h || !stock_visible_absolute_rect(h,rect) || rect.left<0 || rect.top<0 ||
           rect.right>stock_ui_surface_width || rect.bottom>stock_ui_surface_height)return;
        source.parts[slot]={h,rect,sim_hand_hud_boxes[slot]};
        if(paint)roots.emplace_back(h,0);
    };
    const auto staging=get(0x06F5B804);
    const auto staging_root=parent(staging);
    const auto wishes=parent(staging_root);
    const bool separated=separate_offer && staging && wishes;
    add(0,staging_root,!separated);
    if(auto& offer=source.parts[0];offer.owner && wishes) {
        source.offer_separated=separated;
        if(separated) {
            // The original well is rectified independently in the locally
            // generated atlas. Keep the actual button, icon, glow and flare
            // as Stock draws so their geometry is never sheared with the well.
            SimsUiRect rect{};
            if(staging && stock_visible_absolute_rect(staging,rect)) {
                roots.emplace_back(staging,0);
                const auto icon=find(staging,1u,false);
                if(icon && stock_visible_absolute_rect(icon,rect))offer.primary_icon=rect;
            }
            const auto gold=find(staging_root,0x06F5B875u,false);
            source.offer_gold=gold && stock_visible_absolute_rect(gold,rect);
            for(auto id:{0x06F5B809u,0x06F5B823u}) {
                const auto overlay=find(staging_root,id,false);
                if(overlay && stock_visible_absolute_rect(overlay,rect))roots.emplace_back(overlay,0);
            }
        }
        // The native arrows are siblings. Keep their true hit rectangles
        // separate from the offered wish and from each other.
        add(sim_hand_wish_previous,find(wishes,0x06F5B805u,false));
        add(sim_hand_wish_next,find(wishes,0x06F5B806u,false));
        auto& prev=source.parts[sim_hand_wish_previous];
        auto& next=source.parts[sim_hand_wish_next];
        if(prev.owner && next.owner && prev.rect.left>next.rect.left) {
            std::swap(prev,next);
            prev.box=sim_hand_hud_boxes[sim_hand_wish_previous];
            next.box=sim_hand_hud_boxes[sim_hand_wish_next];
        }
    }
    for(unsigned i=0;i<4;++i) {
        const auto button=get(0x06F5B810+i);
        // Keep the native hit box and all per-wish artwork, but omit the
        // slanted ButtonDrawable. The square well is shared with empty slots.
        add(1+i,parent(button),false);
        if(!button || !source.parts[1+i].owner)continue;
        for(auto id:{1u,3u,4u,5u,6u,7u}) {
            const auto child=find(button,id,false);
            SimsUiRect rect{};
            if(child && stock_visible_absolute_rect(child,rect)) {
                roots.emplace_back(child,0);
                if(id==1)source.parts[1+i].primary_icon=rect;
            }
        }
    }

    const auto lifetime=parent(get(0x06F5B807));
    add(5,lifetime);
    // Stock supplies the masks for a child or pet without a lifetime wish,
    // completed dreams, and newer occult types.
    for(auto id:{0x06F5B824u,0x06F5B875u,0x06F5B876u,0x0BFCDA86u,0x0BFCDA8Au,0x0F9622C0u}) {
        if(id==0x06F5B875u && source.offer_separated)continue;
        const auto h=get(id);
        SimsUiRect r{};
        if(h && stock_visible_absolute_rect(h,r))roots.emplace_back(h,0);
    }

    if(!include_moodlets)return source;
    // The SimDisplay clip window is the authoritative value, including
    // negative moods. Do not infer the mood from the visible moodlets.
    const auto size_control=get(0x06F5B843),fill=get(0x06F5B842);
    if(size_control&&fill&&live.bottom>live.top) {
        const auto base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
        const auto area=reinterpret_cast<void(__cdecl*)(uint32_t,SimsUiRect*)>(base+0x37AE80);
        const auto shade=reinterpret_cast<uint32_t(__cdecl*)(uint32_t,uint32_t)>(base+0x37B3C0);
        SimsUiRect size{};area(size_control,&size);
        const auto level=(size.bottom-size.top)/(live.bottom-live.top);
        if(std::isfinite(level))source.mood=std::clamp(level,0.f,1.f);
        source.mood_color=shade(fill,0xEEC1B004);
        // Keep the readable white reference ticks at the location of Stock's
        // real halfway marker. Validated coordinates use the actual meter.
        SimsUiRect marker{};
        const auto halfway=get(0x06F5B845u);
        if(halfway && stock_visible_absolute_rect(halfway,marker,false)){
            const float ratio=(live.bottom-(marker.top+marker.bottom)*.5f)/(live.bottom-live.top);
            if(std::isfinite(ratio) && ratio>=0.f && ratio<=1.f)source.mood_marker=ratio;
        }
        add(sim_hand_meter_slot,meter,false);
    }
    const auto tracker=get(0x06F5C840);
    const auto toggle=get(0x06F5C842);
    add(sim_hand_task_toggle,toggle);
    if(source.parts[sim_hand_task_toggle].owner) {
        add(sim_hand_task_body,tracker);
        if(auto& task=source.parts[sim_hand_task_body]; task.owner) {
            // The tracker owns the click. Keep the arrow rectangle for a
            // separate foreground pass above the effects rim.
            const auto& arrow=source.parts[sim_hand_task_toggle];
            const auto& bounds=task.rect;
            if(arrow.rect.left>=bounds.left && arrow.rect.top>=bounds.top &&
               arrow.rect.right<=bounds.right && arrow.rect.bottom<=bounds.bottom)source.toggle_in_task=true;
            for(auto id:{0x06F5C841u,0x06F5C843u,0x06F5C844u,0x06F5C845u}) {
                const auto child=get(id);
                SimsUiRect rect{};
                if(child && stock_visible_absolute_rect(child,rect))roots.emplace_back(child,0);
            }
        }
    }

    const auto effects=get(0x06F5B821);
    add(sim_hand_moodlets_slot,effects);
    if(source.parts[sim_hand_moodlets_slot].owner)grids.push_back(effects);
    return source;
}
