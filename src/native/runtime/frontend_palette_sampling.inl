// One bounded graphics-owner readback uses the same source for both eyes.
class FrontendPaletteSampling {
public:
    FrontendThemeBands update(IDirect3DDevice9* device,IDirect3DSurface9* source,
        std::uint32_t product_mask,bool observe,bool custom_allowed,ULONGLONG now) {
        if(!seeded_||(!product_mask_&&product_mask)) {
            const auto& theme=frontend_theme_for_mask(product_mask);
            product_mask_=product_mask;
            if(!confirmed_) {
                if(!seeded_)fade_.seed(theme.bands);
                else fade_.retarget(theme.bands,now);
            }
            seeded_=true;
            Log::instance().write("frontend-theme",std::string("boot theme=")+theme.code.data()+
                " native product mask="+std::to_string(product_mask));
        }
        if(!observe||disabled_||confirmed_)return fade_.at(now);
        if(pending_) {
            const HRESULT ready=fence_->GetData(nullptr,0,0);
            if(ready==S_FALSE&&now<deadline_)return fade_.at(now);
            pending_=false;
            if(ready!=S_OK||!read(device,custom_allowed,now))disabled_=true;
        }else if(now>=next_) {
            if(!prepare(device)||FAILED(device->StretchRect(source,nullptr,target_.Get(),nullptr,D3DTEXF_LINEAR))||
               FAILED(fence_->Issue(D3DISSUE_END)))disabled_=true;
            else {pending_=true;deadline_=now+1500;next_=now+650;}
        }
        return fade_.at(now);
    }

    void release_device() {
        target_.Reset();staging_.Reset();fence_.Reset();pending_=false;
    }

private:
    bool prepare(IDirect3DDevice9* device) {
        if(fence_)return true;
        constexpr auto w=frontend_palette_width,h=frontend_palette_height;
        return SUCCEEDED(device->CreateRenderTarget(w,h,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target_,nullptr))&&
               SUCCEEDED(device->CreateOffscreenPlainSurface(w,h,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&staging_,nullptr))&&
               SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_EVENT,&fence_));
    }

    bool read(IDirect3DDevice9* device,bool custom_allowed,ULONGLONG now) {
        if(FAILED(device->GetRenderTargetData(target_.Get(),staging_.Get())))return false;
        D3DLOCKED_RECT locked{};
        if(FAILED(staging_->LockRect(&locked,nullptr,D3DLOCK_READONLY)))return false;
        FrontendSignature sample{};
        const auto* pixels=static_cast<const std::uint8_t*>(locked.pBits);
        for(unsigned i=0;i<sample.size();++i) {
            const auto point=frontend_palette_points[i];
            std::memcpy(&sample[i],pixels+point.y*locked.Pitch+point.x*sizeof(sample[i]),sizeof(sample[i]));
        }
        staging_->UnlockRect();

        const auto* profile=match_frontend_loading_profile(sample);
        FrontendThemeBands bands{};
        if(profile)bands=frontend_theme_for_code(profile->name).bands;
        else if(custom_allowed&&frontend_theme_from_art(sample,bands)) {}
        else {seen_={};return true;}
        const std::string_view code=profile?profile->name:"custom art";
        bool agrees=seen_==code;
        if(agrees&&!profile)
            for(unsigned i=0;i<3;++i)
                for(unsigned channel=0;channel<3;++channel)
                    agrees=agrees&&std::abs(previous_[i][channel]-bands[i][channel])<.17f;
        seen_=code;previous_=bands;
        if(agrees) {
            confirmed_=true;
            fade_.retarget(bands,now);
            Log::instance().write("frontend-theme",std::string("confirmed visible theme=")+code.data());
            release_device();
        }
        return true;
    }

    ComPtr<IDirect3DSurface9> target_,staging_;
    ComPtr<IDirect3DQuery9> fence_;
    FrontendThemeFade fade_;
    FrontendThemeBands previous_{};
    std::string_view seen_;
    std::uint32_t product_mask_=0;
    ULONGLONG next_=0,deadline_=0;
    bool seeded_=false,pending_=false,disabled_=false,confirmed_=false;
};
