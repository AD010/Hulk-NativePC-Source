#include "win32_min.h"
// Original HULK.EXE imports only DirectInput8Create.
// Worker and first input call share one loader initialization. The worker
// still gives the ASI a chance to install before the first input call.
static HMODULE real_dinput8;
static HULK_INIT_ONCE init_once={0};
// Use UTF-16 paths for the game and Windows directories. Never search the
// current directory for the system DLL or the optional ASI.
static int AppendWide(unsigned short* p,unsigned cap,unsigned pos,const unsigned short* suffix) {
  unsigned i=0;
  if(pos>=cap)return 0;
  while(suffix[i] && pos+i+1<cap){p[pos+i]=suffix[i];++i;}
  if(suffix[i])return 0;
  p[pos+i]=0;return 1;
}
static HMODULE LoadSystemDInput(void) {
  unsigned short p[MAX_PATH];DWORD n=GetSystemDirectoryW(p,MAX_PATH);
  if(!n || n>=MAX_PATH-1)return (HMODULE)0;
  if(p[n-1]!='\\')p[n++]='\\';
  if(!AppendWide(p,MAX_PATH,n,L"dinput8.dll"))return (HMODULE)0;
  return LoadLibraryW(p);
}
static BOOL WINAPI InitializeHulk(HULK_INIT_ONCE* once,LPVOID unused,LPVOID* context) {
  (void)once;(void)unused;(void)context;
  real_dinput8=LoadSystemDInput();
  if(!real_dinput8)return 0;
  unsigned short path[MAX_PATH];DWORD end=GetModuleFileNameW((HMODULE)0,path,MAX_PATH);
  if(!end || end>=MAX_PATH)return TRUE;
  while(end && path[end-1]!='\\' && path[end-1]!='/')--end;
  if(!end)return TRUE;
#ifndef HULKPC_PRODUCTION_LOADER
  // The standalone smoke build deliberately loads the probe first.
  if(AppendWide(path,MAX_PATH,end,L"HulkPCProbe.asi") && LoadLibraryW(path))return TRUE;
#endif
  if(AppendWide(path,MAX_PATH,end,L"HulkPC.asi")) {
    HMODULE asi=LoadLibraryW(path);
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
