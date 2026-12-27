// Process-private DXVK extension provider. The caller supplies the two strings
// returned by its selected OpenXR system before asking DXVK to create a device.
#include <windows.h>
#include <cstring>
#include <string>
static std::string instanceNames,deviceNames;
static bool ready=false;
static volatile LONG delivered=0;
extern "C" LONG WINAPI StudyDelivered(){return InterlockedCompareExchange(&delivered,0,0);}
extern "C" BOOL WINAPI ConfigureStudyExtensions(const char* instance,const char* device){
    if(ready||!instance||!device)return FALSE;
    instanceNames=instance;deviceNames=device;ready=true;return TRUE;
}
static int copy(const std::string& names,UINT capacity,UINT* size,char* target){
    if(!ready||!size)return -1;
    *size=UINT(names.size()+1);
    if(!capacity)return 0;
    if(!target||capacity<*size)return -1;
    memcpy(target,names.c_str(),*size);return 0;
}
extern "C" int WINAPI InstanceExtensions(UINT cap,UINT* size,char* out){int r=copy(instanceNames,cap,size,out);if(!r&&out)InterlockedOr(&delivered,1);return r;}
extern "C" int WINAPI DeviceExtensions(UINT cap,UINT* size,char* out){int r=copy(deviceNames,cap,size,out);if(!r&&out)InterlockedOr(&delivered,2);return r;}
