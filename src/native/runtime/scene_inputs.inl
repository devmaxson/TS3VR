// Numeric camera uniforms for a single original MultiPhaseDraw. No model or GPU resource is retained.
namespace scene_inputs {
struct FrameOwner {
    inline static thread_local void* current{};
    void* previous=current;
    explicit FrameOwner(void* owner){current=owner;}
    ~FrameOwner(){current=previous;}
};
struct EyeInputs {
    inline static thread_local EyeInputs* active{};
    EyeInputs* previous=active;
    void* parameters{},*controller{},*camera{},*owner{};
    SimsCameraTransform transform{};
    bool prepared{};
    EyeInputs(void* args) {
        active=nullptr;
        if(!owner_inputs::enabled || owner_inputs::eyeRejects || !stock_eye_render_active || !stock_eye_requested_camera_valid || !stock_eye_actual_render_camera ||
           !args || !FrameOwner::current || !eye_near_fade_controller)return;
        owner=FrameOwner::current;
        controller=eye_near_fade_controller;
        if(*reinterpret_cast<void**>(static_cast<unsigned char*>(owner)+0xc)!=controller ||
           !stock_scene_field_readable(controller,0x30) || !stock_scene_field_readable(args,12))return;
        camera=*reinterpret_cast<void**>(static_cast<unsigned char*>(args)+8);
        if(camera!=stock_eye_actual_render_camera||!read_stock_render_transform(camera,transform) ||
           memcmp(&transform,&stock_eye_requested_transform,sizeof(transform)))return;
        parameters=args;active=this;prepared=true;
    }
    ~EyeInputs(){active=previous;}
    bool matches(void* ctx) const {
        if(!prepared || owner_inputs::eyeRejects || !ctx || owner!=FrameOwner::current || controller!=eye_near_fade_controller ||
           *reinterpret_cast<void**>(static_cast<unsigned char*>(owner)+0xc)!=controller)return false;
        if(ctx!=parameters && !stock_lot_representation_readable(ctx,12))return false;
        if(*reinterpret_cast<void**>(static_cast<unsigned char*>(ctx)+8)!=camera || camera!=stock_eye_actual_render_camera ||
           memcmp(static_cast<unsigned char*>(camera)+0x30,&transform,sizeof(transform)) ||
           memcmp(&transform,&stock_eye_requested_transform,sizeof(transform)))return false;
        return true;
    }
};
}

