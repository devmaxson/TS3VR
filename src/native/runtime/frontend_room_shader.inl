// Rays, floor coordinates, gem and panel share the permanent LOCAL anchor.
R"HLSL(
sampler2D original:register(s0), crystal:register(s1), motifs:register(s3);
float4 eye:register(c0),orientation:register(c1),fov:register(c2);
float4 panel:register(c3),pointer:register(c4),phase:register(c5),room:register(c6);
float4 rayStart:register(c7),rayDirection:register(c8);
float4 sweep:register(c9),clouds:register(c10);
float4 rollover:register(c14);
float4 themeTop:register(c11),themeHorizon:register(c12),themeFloor:register(c13);
float3 themeTint(float3 originalColor,float4 theme,float amount){
    const float3 luminance=float3(.2126,.7152,.0722);
    float3 delta=theme.rgb-originalColor;
    delta-=dot(delta,luminance);
    // Keep the accepted brightness and geometry while leaving headroom for bloom.
    return originalColor+delta*(theme.a*amount);
}
float4 roomTheme(float height){
    return height>0?lerp(themeHorizon,themeTop,saturate(height*1.65)):
                    lerp(themeHorizon,themeFloor,saturate(-height*1.65));
}
float4 panelLightTheme(float y){
    float band=2*saturate(y/panel.y+.5);
    return lerp(lerp(themeFloor,themeHorizon,saturate(band)),
                themeTop,saturate(band-1));
}
float3 panelLightColor(float3 stock,float4 theme){
    const float3 luminance=float3(.2126,.7152,.0722);
    float brightness=dot(stock,luminance);
    float3 chroma=theme.rgb-dot(theme.rgb,luminance);
    float positive=max(max(chroma.r,chroma.g),chroma.b);
    float negative=-min(min(chroma.r,chroma.g),chroma.b);
    float strength=min(.78,min((1-brightness)/max(.001,positive),
                               brightness/max(.001,negative)));
    return lerp(stock,brightness+strength*chroma,theme.a);
}
float3 rotateEye(float3 v){
    float3 t=2*cross(orientation.xyz,v);
    return v+orientation.w*t+cross(orientation.xyz,t);
}

float roundedRectangle(float2 position,float2 halfSize,float radius){
    float2 q=abs(position)-halfSize+radius;
    return length(max(q,0))+min(max(q.x,q.y),0)-radius;
}

float3 atmosphere(float3 ray){
    float3 n=normalize(ray);
    float3 c=float3(.819,.852,.902);
    float pearl=saturate(dot(n,float3(-.57,.79,-.23))*.75+.27);
    float cool=saturate(dot(n,float3(.73,.03,-.57))*.82+.20);
    float blue=saturate(dot(n,float3(-.76,-.22,-.61))*.72+.24);
    c=lerp(c,float3(.964,.934,.896),pearl*pearl*.78);
    c=lerp(c,float3(.730,.850,.908),cool*.65);
    c=lerp(c,float3(.743,.811,.906),blue*.42);
    // One procedural cloud layer. Wide overlapping lobes move in eye-ray
    // direction, so the sky has no near-field stereo disparity.
    float x=n.x+clouds.x;
    float y=n.y+clouds.y;
    float4 dx=(x-float4(-.72,-.39,.31,.59))*float4(3.55,3.8,3.9,3.6);
    float4 dy=(y-float4(.40,.47,.29,.34))*float4(10,11,11,10);
    float4 lobes=1-smoothstep(.04,1.30,dx*dx+dy*dy);
    float mist=saturate(dot(lobes,float4(.64,.74,.50,.66)));
    float horizon=1-smoothstep(.0,.32,abs(n.y));
    c=lerp(c,float3(.875,.910,.953),horizon*horizon*.31);
    float4 palette=roomTheme(n.y);
    c=themeTint(c,palette,.12+.30*horizon);
    return lerp(c,themeTint(float3(.949,.955,.963),palette,.25),mist*.22);
}

float3 symbolFloor(float3 bg,float3 d){
    [branch] if(d.y>=-.0001)return bg;
    float t=(-1.64-eye.y)/d.y;
    float2 p=eye.xz+clamp(t,0,45)*d.xz;
    float radius=length(p);
    float4 accent=lerp(themeFloor,themeHorizon,smoothstep(2.2,8.5,radius));
    // Both sides of the distance fade resolve to the same atmospheric color.
    float floorWeight=(1-smoothstep(8,24,radius))*step(0,t);
    floorWeight*=1-accent.a*smoothstep(6,24,radius)*.82;
    float3 base=lerp(float3(.835,.876,.925),float3(.918,.912,.907),
                     exp(-dot(p,p)*.07));
    float xLight=smoothstep(.55,3.8,abs(p.x));
    base=lerp(base,lerp(float3(.727,.800,.905),float3(.751,.837,.907),step(0,p.x)),xLight*.52);

    // Five cells on each axis form a 3.20 m square centred on the start origin.
    float2 tile=p/.64+.5;
    float2 id=floor(tile);
    float2 uv=frac(tile);
    float field=step(2.5,max(abs(id.x),abs(id.y)));
    float standEdge=max(abs(p.x),abs(p.y))-1.60;
    base=lerp(base,float3(.949,.933,.919),.17*(1-smoothstep(-.045,.045,standEdge)));
    float opacity=field*(1-smoothstep(3.9,9.3,radius))*room.z;
    opacity*=lerp(.59,1,smoothstep(1.35,3.8,radius));
    float edge=roundedRectangle(uv-.5,.459,.071);
    float aa=clamp(fwidth(edge),.002,.048);
    float inside=1-smoothstep(-aa,aa,edge);
    float rim=inside*smoothstep(-.020-aa,-.020+aa,edge);
    float openSquareDistance=max(abs(p.x),abs(p.y));
    base=themeTint(base,accent,.19*smoothstep(1.6,5.5,openSquareDistance));
    [branch] if(opacity<=0)return lerp(bg,base,floorWeight);
    float3 ink=themeTint(lerp(float3(.337,.496,.657),float3(.350,.531,.674),saturate(.49+p.x*.09)),accent,.37);

    // Repeat the same tile placement behind the start point. Keep the UV
    // orientation in LOCAL space so the illustrations are never mirrored.
    float2 indices=float2(id.x+48,abs(id.y)+48);
    float k=fmod(indices.x*11+indices.y*19+fmod(indices.x*indices.y,7)*3,32);
    float2 atlas=(float2(fmod(k,8),floor(k/8))+uv)/float2(8,4);
    float4 stamp=tex2Dlod(motifs,float4(atlas,0,0));
    float value=dot(stamp.rgb,float3(.25,.55,.20));
    float3 enamel=lerp(ink*.88,float3(.894,.949,.994),value);
    base=lerp(base,ink,opacity*(rim*.43+inside*.043));
    base=lerp(base,enamel,opacity*stamp.a*.81);

    [branch] if(phase.z>0 && max(sweep.y+8.8,max(sweep.z,sweep.w))>0){
        float width=abs(sweep.x-id.x);
        float tailWidth=abs(sweep.x-1-id.x);
        float scan=((1-smoothstep(.20,.79,width))*sweep.z+
            (1-smoothstep(.20,.79,tailWidth))*sweep.w)*phase.z*opacity;
        float trailingTile=1-step(2,fmod(k+abs(id.x)*2+abs(id.y)*3,8));
        float remembered=trailingTile*step(abs(id.x),8.0)*
            smoothstep(-.30,.30,sweep.y-id.x)*phase.z*opacity;
        // The soft pool and the narrower rim use the same ice-blue family
        // as the floor ink and the panel, including after the column passes.
        float pool=1-smoothstep(-.17,.23,edge);
        float light=saturate(scan+.79*remembered);
        float3 litEnamel=themeTint(lerp(float3(.618,.772,.894),float3(.902,.951,.990),value),accent,.64);
        base=lerp(base,themeTint(float3(.566,.755,.919),accent,.76),light*(.34*pool+.12*inside));
        base=lerp(base,themeTint(float3(.656,.823,.968),accent,.65),light*rim*.69);
        base=lerp(base,litEnamel,light*stamp.a*.92);
    }
    return lerp(bg,base,floorWeight);
}

float3 controllerBeam(float3 color,float3 d,float panelDepth){
    if(rayStart.w<=0)return color;
    float3 v=normalize(d), delta=eye.xyz-rayStart.xyz;
    float b=dot(v,rayDirection.xyz);
    float travel=(dot(delta,rayDirection.xyz)-b*dot(delta,v))/max(1-b*b,.0001);
    float along=clamp(travel,0,rayStart.w);
    float3 onBeam=rayStart.xyz+along*rayDirection.xyz-eye.xyz;
    float depth=dot(v,onBeam);
    if(depth<.09 || depth>panelDepth+.014)return color;
    float dist=length(onBeam-depth*v);
    // White panel ray. Integrate over the pixel footprint at screen distance.
    float pixel=max(depth*.0008,.0001);
    float coverage=1-smoothstep(rayDirection.w-pixel,rayDirection.w+pixel,dist);
    float fade=smoothstep(0,.03,along)*(1-smoothstep(.70*rayStart.w,rayStart.w,along));
    return lerp(color,float3(1,1,1),coverage*.5*fade);
}

float4 main(float2 uv:TEXCOORD0):COLOR0{
    float3 d=rotateEye(float3(lerp(fov.x,fov.y,uv.x),lerp(fov.z,fov.w,uv.y),-1));
    float3 c=symbolFloor(atmosphere(d),d);
    float beamLimit=100;
    if(panel.x>0 && d.z<-.00001){
        float t=(panel.z-eye.z)/d.z;
        if(t>0){
            float2 at=eye.xy+t*d.xy-float2(0,phase.y);
            float edge=roundedRectangle(at,panel.xy*.5,phase.x);
            // Saturated spill behind the panel and a short cyan edge
            // keep their colour over the bright room.
            float2 projected=eye.xy+((panel.z-.16-eye.z)/d.z)*d.xy-float2(0,phase.y);
            float2 spill=max(abs(projected)-panel.xy*.51,0);
            float4 panelTheme=panelLightTheme(at.y);
            float backGlow=exp(-dot(spill,spill)*22);
            c=lerp(c,panelLightColor(float3(.475,.717,.929),panelTheme),backGlow*.17*panel.w);
            float outer=max(edge,0);
            float halo=exp(-outer*outer*165);
            c=lerp(c,panelLightColor(float3(.549,.773,.945),panelTheme),halo*.22*panel.w);
            float rim=1-smoothstep(.002,.016,abs(edge));
            c=lerp(c,panelLightColor(float3(.659,.838,.974),panelTheme),rim*.58*panel.w);
            float2 gemAt=eye.xy+((room.w-eye.z)/d.z)*d.xy-float2(0,phase.y+panel.y*.5+.28);
            float glow=exp(-dot(gemAt*float2(6.6,4.8),gemAt*float2(6.6,4.8)));
            c=lerp(c,float3(.47,.86,.69),glow*.365*room.y);
            float4 facet=tex2D(crystal,uv);
            c=c*(1-facet.a*room.y)+facet.rgb*room.y;
            if(edge<.008){
                float aa=clamp(fwidth(edge),.0005,.008);
                float mask=(1-smoothstep(-aa,aa,edge))*panel.w;
                float2 nativeUV=at/panel.xy*float2(1,-1)+.5;
                float3 src=tex2D(original,nativeUV).rgb;
                if(pointer.z>0){
                    if(rollover.z>rollover.x){
                        float2 halfSize=(rollover.zw-rollover.xy)*.5;
                        float2 atCell=abs(nativeUV-rollover.xy-halfSize);
                        float2 rel=atCell/max(halfSize,.00001);
                        float cell=1-smoothstep(.86,1.0,length(rel*rel*rel*rel));
                        src=lerp(src,float3(.50,.83,1),.29*cell);
                    }
                    float radius=length((nativeUV-pointer.xy)/max(pointer.zw,.00001));
                    float3 dotColor=lerp(float3(1,1,1),float3(.733,.796,.835),saturate(radius));
                    src=lerp(src,dotColor,1-smoothstep(.74,1.26,radius));
                }
                c=lerp(c,src,mask);
                beamLimit=length(d)*t;
            }
        }
    }
    return float4(saturate(controllerBeam(c,d,beamLimit)),1);
}
)HLSL"
