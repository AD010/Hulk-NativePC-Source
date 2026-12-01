#include "win32_min.h"
// Original HULK.EXE imports only DirectInput8Create.
// Worker and first input call share one loader initialization. The worker
// still gives the ASI a chance to install before the first input call.
static HMODULE real_dinput8;
static HULK_INIT_ONCE init_once={0};
static HMODULE LoadSystemDInput(void) {
  char p[MAX_PATH];DWORD n=GetSystemDirectoryA(p,MAX_PATH);
  if(!n || n>=MAX_PATH || n+14u>=MAX_PATH)return (HMODULE)0;
  p[n]=0;
  if(p[n-1]!='\\')p[n++]='\\';
  if(!HulkAppend(p,MAX_PATH,n,"dinput8.dll"))return (HMODULE)0;
  return LoadLibraryA(p);
}
static BOOL WINAPI InitializeHulk(HULK_INIT_ONCE* once,LPVOID unused,LPVOID* context) {
  (void)once;(void)unused;(void)context;
  real_dinput8=LoadSystemDInput();
  if(!real_dinput8)return 0;
  char path[MAX_PATH];unsigned end=0;
  if(!HulkEndsAt(path,MAX_PATH,&end))return TRUE;
  // Only one plugin may own the D3D9 hooks; diagnostic probe wins.
  if(HulkAppend(path,MAX_PATH,end,"HulkPCProbe.asi") && LoadLibraryA(path))return TRUE;
  if(HulkAppend(path,MAX_PATH,end,"HulkPC.asi")) {
    HMODULE asi=LoadLibraryA(path);
    if(asi) {
      typedef BOOL (WINAPI* InitFn)(void);
      InitFn init=(InitFn)GetProcAddress(asi,"HulkPCInitialize");
      if(!init)init=(InitFn)GetProcAddress(asi,"_HulkPCInitialize@0");
      if(init) {
        if(!init())OutputDebugStringA("Hulk PC: immediate graphics initialization not confirmed\n");
      }
      return TRUE;
    }
  }
  OutputDebugStringA("Hulk PC dinput8 proxy loaded but no HulkPC.asi found\n");
  return TRUE;
}
static BOOL EnsureInitialized(void) {
  return InitOnceExecuteOnce(&init_once,InitializeHulk,(LPVOID)0,(LPVOID*)0);
}
__declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE instance,DWORD version,
                            const void* iid,void** output,void* outer) {
  // Do not let input initialization race ahead of the ASI loader worker.
  if(!EnsureInitialized())return (HRESULT)0x80004005u;
  typedef HRESULT (WINAPI* Fn)(HINSTANCE,DWORD,const void*,void**,void*);
  Fn forward=(Fn)GetProcAddress(real_dinput8,"DirectInput8Create");
  return forward?forward(instance,version,iid,output,outer):(HRESULT)0x80004005u;
}
static DWORD WINAPI LoadHulkAsi(LPVOID unused) {
  (void)unused;
  EnsureInitialized();
  return 0;
}
BOOL WINAPI DllMain(HMODULE module,DWORD reason,LPVOID reserved) {
  (void)reserved;
  if(reason==DLL_PROCESS_ATTACH) {
    // The production proxy links the static CRT (/MT); keep its thread notifications.
    (void)module;
    HANDLE t=CreateThread((LPVOID)0,0,LoadHulkAsi,(LPVOID)0,0,(DWORD*)0);
    if(t)CloseHandle(t);
  }
  return TRUE;
}
