// Private Vulkan implementation. Original frame lifecycle, predicted poses, input and layers stay in openxr_session.cpp.
vkstudy::Transport vkTransport;
vkstudy::Requirements vkReq;
bool vkAttached=false, vkNegotiated=false, vkCopyFailed=false;
uint64_t vkPairs=0;
bool reportFreshPair=true;
Microsoft::WRL::ComPtr<IDirect3DSurface9> vkResolve;
bool vkSubmit(IDirect3DDevice9* device,IDirect3DSurface9* const* sources,bool stereo,bool quad,const std::vector<uint32_t>& idx,bool world_pair=true){
    if(vkCopyFailed||idx.size()!=2)return false;
    try{
        Microsoft::WRL::ComPtr<IDirect3DSurface9> back;
        IDirect3DSurface9* pair[2]{};
        if(stereo){pair[0]=sources[0];pair[1]=sources[1];}
        else {
            vkstudy::hrcheck(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back),"backbuffer");
            D3DSURFACE_DESC desc{};vkstudy::hrcheck(back->GetDesc(&desc),"backbuffer desc");
            D3DSURFACE_DESC old{};if(vkResolve)vkResolve->GetDesc(&old);
            if(!vkResolve||old.Width!=desc.Width||old.Height!=desc.Height){
                vkResolve.Reset();vkstudy::hrcheck(device->CreateRenderTarget(desc.Width,desc.Height,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&vkResolve,nullptr),"backbuffer resolve");
            }
            vkstudy::hrcheck(device->StretchRect(back.Get(),nullptr,vkResolve.Get(),nullptr,D3DTEXF_NONE),"resolve presentation source");
            float u=0,v=0;
            if(quad&&controller_input_adapter_frontend_pointer(u,v)&&desc.Width>18&&desc.Height>18) {
                const LONG x=std::clamp(LONG(u*desc.Width),8L,LONG(desc.Width)-9);
                const LONG y=std::clamp(LONG(v*desc.Height),8L,LONG(desc.Height)-9);
                const RECT outer{x-7,y-7,x+8,y+8}, inner{x-4,y-4,x+5,y+5};
                device->ColorFill(vkResolve.Get(),&outer,D3DCOLOR_XRGB(22,31,42));
                device->ColorFill(vkResolve.Get(),&inner,D3DCOLOR_XRGB(245,248,255));
            }
            pair[0]=pair[1]=vkResolve.Get();
        }
        vkstudy::Target target[2]{};
        for(unsigned i=0;i<2;i++)target[i]={eyes[i].images.at(idx[i]).image,UINT(eyes[i].width),UINT(eyes[i].height),VK_FORMAT_B8G8R8A8_SRGB};
        vkTransport.copy(pair,target,2);
        if(stereo && world_pair && reportFreshPair) {
            reportFreshPair=false;
            Log::instance().write("vk-lifetime","submitted fresh stereo pair after attachment or drain size="+
                std::to_string(target[0].width)+"x"+std::to_string(target[0].height));
        }
        if(stereo&&world_pair&&++vkPairs==1)Log::instance().write("vk-study","first actual pair queued from two D3D9 eye surfaces");
        return true;
    }catch(const std::exception& e){vkCopyFailed=true;Log::instance().write("vk-study",std::string("transfer failed: ")+e.what());return false;}
}
