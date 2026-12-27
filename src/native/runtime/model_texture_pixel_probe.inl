// Existing explicit selected-model, one-Present diagnostic only. Borrow genuine
// bound resources; no replacement, upload, dirty write, persistent COM reference
// or readiness/queue mutation. Texture pixels are limited to managed2D mip0,
// Eye0,8MiB/Present and2MiB/texture. Failures remain failures in the witness.
bool model_texture_pixels_diagnostic() {
    static const bool enabled=[] {wchar_t v[4]{};return
        DWORD(0)>0&&v[0]==L'1';}();
    return enabled;
}
void capture_model_vertex_stream(IDirect3DDevice9* device,std::ostream& out,
    const std::filesystem::path& directory,const std::string& stem,
    INT base_vertex,UINT min_vertex,UINT vertex_count) noexcept {
    if(!model_texture_pixels_diagnostic())return;
    IDirect3DVertexBuffer9* buffer=nullptr;
    try {
        UINT offset=0,stride=0,frequency=0;D3DVERTEXBUFFER_DESC desc{};
        const auto result=device->GetStreamSource(1,&buffer,&offset,&stride);
        const auto freq=device->GetStreamSourceFreq(1,&frequency);
        out<<"stream1 result="<<uint32_t(result)<<" buffer="<<buffer<<" offset="<<offset
           <<" stride="<<stride<<" frequency_result="<<uint32_t(freq)<<" frequency="<<frequency;
        if(SUCCEEDED(result)&&buffer) {
            const auto described=buffer->GetDesc(&desc);
            out<<" desc_result="<<uint32_t(described)<<" size="<<desc.Size;
            // Frequency1 is PER VERTEX. Read precisely the same BaseVertex+
            // MinVertex/count range as stream0; first4 bytes of the whole
            // buffer never establish equality for a later indexed batch.
            const int64_t begin=int64_t(offset)+(int64_t(base_vertex)+min_vertex)*stride;
            const uint64_t bytes=uint64_t(vertex_count)*stride;
            if(SUCCEEDED(described)&&SUCCEEDED(freq)&&frequency==1&&stride==4&&
               vertex_count&&vertex_count<=32768&&begin>=0&&uint64_t(begin)+bytes<=desc.Size) {
                std::vector<unsigned char> copied(static_cast<size_t>(bytes));
                void* data=nullptr;const auto locked=buffer->Lock(UINT(begin),UINT(bytes),&data,D3DLOCK_READONLY);
                if(SUCCEEDED(locked)) {
                    if(data)std::memcpy(copied.data(),data,copied.size());
                    const auto unlocked=buffer->Unlock();
                    out<<" lock_result="<<uint32_t(locked)<<" nonnull="<<(data!=nullptr)<<" unlock_result="<<uint32_t(unlocked)
                       <<" read_begin="<<begin<<" base_vertex="<<base_vertex<<" min_vertex="<<min_vertex
                       <<" vertex_count="<<vertex_count<<" read_bytes="<<bytes<<" bytes=";
                    for(unsigned i=0;i<4;++i)out<<(i?",":"")<<unsigned(copied[i]);
                    if(data&&SUCCEEDED(unlocked)) {
                        const auto name=stem+"-stream1.attributes";std::ofstream file(directory/name,std::ios::binary);
                        file.write(reinterpret_cast<const char*>(copied.data()),copied.size());file.close();
                        out<<" file="<<name<<" file_written="<<bool(file);
                    }
                }else out<<" lock_result="<<uint32_t(locked);
            }
        }
        out<<'\n';
    }catch(...) {} // Optional observation cannot block the Original draw.
    if(buffer)buffer->Release();
}
void capture_model_texture_pixels(IDirect3DBaseTexture9* borrowed,unsigned sampler,
    uint64_t present,int eye,const std::filesystem::path& directory,
    const std::string& stem,std::ostream& out) noexcept {
    if(!model_texture_pixels_diagnostic()||eye!=0||!borrowed)return;
    try {
        if(borrowed->GetType()!=D3DRTYPE_TEXTURE)return;
        auto* texture=static_cast<IDirect3DTexture9*>(borrowed);D3DSURFACE_DESC desc{};
        const auto described=texture->GetLevelDesc(0,&desc);
        out<<"texture_pixels sampler="<<sampler<<" desc_result="<<uint32_t(described);
        if(FAILED(described)||desc.Pool!=D3DPOOL_MANAGED||desc.Width==0||desc.Height==0||
           desc.Width>4096||desc.Height>4096){out<<" admitted=0\n";return;}
        uint32_t row_bytes=0,rows=desc.Height;
        switch(desc.Format) {
        case D3DFMT_A8R8G8B8:case D3DFMT_X8R8G8B8:row_bytes=desc.Width*4;break;
        case D3DFMT_L8:case D3DFMT_A8:row_bytes=desc.Width;break;
        case D3DFMT_DXT1:row_bytes=((desc.Width+3)/4)*8;rows=(desc.Height+3)/4;break;
        case D3DFMT_DXT3:case D3DFMT_DXT5:row_bytes=((desc.Width+3)/4)*16;rows=(desc.Height+3)/4;break;
        default:out<<" admitted=0 unsupported_format="<<uint32_t(desc.Format)<<'\n';return;
        }
        const uint64_t bytes=uint64_t(row_bytes)*rows;
        static thread_local uint64_t budget_present=~0ull,used=0;
        if(budget_present!=present){budget_present=present;used=0;}
        if(bytes>2u*1024u*1024u||used+bytes>8u*1024u*1024u){out<<" admitted=0 budget=1\n";return;}
        used+=bytes;std::vector<unsigned char> pixels(static_cast<size_t>(bytes));
        D3DLOCKED_RECT rect{};const auto locked=texture->LockRect(0,&rect,nullptr,D3DLOCK_READONLY);
        if(FAILED(locked)){out<<" admitted=1 lock_result="<<uint32_t(locked)<<'\n';return;}
        const bool layout=rect.pBits&&rect.Pitch>0&&uint32_t(rect.Pitch)>=row_bytes;
        if(layout)for(uint32_t row=0;row<rows;++row)
            std::memcpy(pixels.data()+size_t(row)*row_bytes,
                static_cast<const unsigned char*>(rect.pBits)+size_t(row)*rect.Pitch,row_bytes);
        const auto unlocked=texture->UnlockRect(0);
        out<<" admitted=1 lock_result="<<uint32_t(locked)<<" layout="<<layout<<" pitch="<<rect.Pitch<<" unlock_result="<<uint32_t(unlocked);
        if(!layout||FAILED(unlocked)){out<<'\n';return;}
        const auto name=stem+"-s"+std::to_string(sampler)+".texels";
        std::ofstream file(directory/name,std::ios::binary);
        const uint32_t header[]{0x31584554u,1u,uint32_t(desc.Format),desc.Width,desc.Height,
            rows,row_bytes,uint32_t(locked),uint32_t(unlocked),uint32_t(bytes)};
        file.write(reinterpret_cast<const char*>(header),sizeof(header));
        file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());file.close();
        out<<" file="<<name<<" bytes="<<bytes<<" file_written="<<bool(file)<<'\n';
    }catch(...) {} // Bounded diagnostic failure does not change Original rendering.
}
