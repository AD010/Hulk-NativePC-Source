#include "win32_min.h"
#include "BridgeMap.h"
#include "BridgeIndex.h"
// Original 2008 PC HULK.EXE, verified PE32 x86 only. Read-only resource
// redirection: original files, Direct3D9 (including DXVK), saves untouched.
// HulkBridge is opt-in through HulkBridge.ini and is never an Xbox ARC loader.
#define HB_OPEN_EXISTING 3u
#define HB_FILE_ATTRIBUTE_INVALID 0xffffffffu
#define HB_GENERIC_WRITE 0x40000000u
#define HB_FILE_WRITE_DATA 0x00000002u
#define HB_FILE_APPEND_DATA 0x00000004u
#define HB_MAX_LOG 40u

typedef HANDLE (WINAPI *OpenFn)(LPCSTR,DWORD,DWORD,LPVOID,DWORD,DWORD,HANDLE);
static OpenFn originalCreateFile;
static char game_folder[MAX_PATH];
static char virtual_index[MAX_PATH];
static char virtual_arcs[3][MAX_PATH];
static unsigned active_mask;
static char virtual_map[MAX_PATH];
static volatile long intercepted_count;

static char Lower(char c){ return c>='A'&&c<='Z' ? (char)(c+32) : c; }
static int EqualInsensitive(const char* a,const char* b){
 unsigned i=0;
 while(a[i]&&b[i]&&i<MAX_PATH){if(Lower(a[i])!=Lower(b[i]))return 0;++i;}
 return a[i]==0 && b[i]==0;
}
static int Join(char* out,unsigned cap,const char* root,const char* tail){
 unsigned i=0,j=0;
 while(root[i] && i+1<cap){out[i]=root[i];++i;}
 if(root[i])return 0;
 while(tail[j] && i+1<cap){out[i++]=tail[j++];}
 if(tail[j])return 0;
 out[i]=0;return 1;
}
static const char* Base(const char* p){
 const char* result=p;
 if(!p)return 0;
 for(;*p;++p)if(*p=='/'||*p=='\\')result=p+1;
 return result;
}
static int IsGameResourcePath(const char* path,const char* expected){
 const char* base=Base(path);
 const char* scan=path;
 if(!base||!EqualInsensitive(base,expected))return 0;
 // A game may request data\\MODELS.ARC or ..\\Data\\MODELS.ARC.
 // Refuse a drive path to another game's matching filename.
 for(;*scan;++scan){
  if(*scan==':') {
   // Only the original game's file path is allowed. Caller can provide
   // relative paths; absolute-path guarding is provided by the game root.
   unsigned n=0,i=0;
   if(!game_folder[0])return 0;
   for(;game_folder[n] && path[n] && n<MAX_PATH;++n){
    if(Lower(path[n])!=Lower(game_folder[n]))break;
   }
   if(game_folder[n]!=0)return 0;
   i=n; (void)i;
   return 1;
  }
 }
 return 1;
}
static HANDLE WINAPI HookCreateFileA(LPCSTR path,DWORD access,DWORD sharing,
 LPVOID attrs,DWORD creation,DWORD flags,HANDLE template_file){
 if(!originalCreateFile)return (HANDLE)(-1);
 if(path && creation==HB_OPEN_EXISTING &&
    !(access & (HB_GENERIC_WRITE|HB_FILE_WRITE_DATA|HB_FILE_APPEND_DATA))) {
  const char* replacement=0;
  if(IsGameResourcePath(path,"index.ind"))replacement=virtual_index;
  else for(unsigned i=0;i<3;++i){
   if((active_mask&(1u<<i)) && IsGameResourcePath(path,hb_archive_names[i])){
    replacement=virtual_arcs[i];break;
   }
  }
  if(replacement && replacement[0]) {
   HANDLE h=originalCreateFile(replacement,access,sharing,attrs,creation,flags,template_file);
   if(h!=(HANDLE)(-1)){
    if(InterlockedExchange(&intercepted_count,1)==0)
     OutputDebugStringA("[HulkBridge] original PC resource redirected to verified sidecar\n");
    return h;
   }
   // Once the combined index can be observed, returning an original ARC
   // for a failed replacement would expose incompatible record offsets.
   // Keep the driver's failure/last error; never mix generations.
   return h;
  }
 }
 return originalCreateFile(path,access,sharing,attrs,creation,flags,template_file);
}
/* Read the small index/footer only, not hundreds of megabytes of ARC data. */
static unsigned char *ReadIndex(const char *path,DWORD *bytes){
 HANDLE f=CreateFileA(path,0x80000000u,1u,0,HB_OPEN_EXISTING,0,0);
 if(f==(HANDLE)(-1))return 0;
 DWORD high=0,n=GetFileSize(f,&high),got=0;
 unsigned char *p=0;
 if(!high&&n>=220&&n<=8u*1024u*1024u){
  p=(unsigned char*)HeapAlloc(GetProcessHeap(),0,n);
  if(p&&(!ReadFile(f,p,n,&got,0)||got!=n)){
   HeapFree(GetProcessHeap(),0,p);p=0;
  }
 }
 CloseHandle(f);if(p)*bytes=n;return p;
}
static int CheckArc(const char *path,const HbGroup *g){
 HANDLE f=CreateFileA(path,0x80000000u,1u,0,HB_OPEN_EXISTING,0,0);
 if(f==(HANDLE)(-1))return 0;
 DWORD high=0,n=GetFileSize(f,&high),got=0;
 unsigned char prefix[4];int ok=0;
 if(!high&&n>=32&&n<=512u*1024u*1024u&&ReadFile(f,prefix,4,&got,0)&&got==4){
  DWORD end=HbU32(prefix);
  if(end>=4&&end<n&&n-end<=8u*1024u*1024u&&SetFilePointer(f,(long)end,0,0)==end){
   unsigned char *p=(unsigned char*)HeapAlloc(GetProcessHeap(),0,n-end);
   if(p){
    if(ReadFile(f,p,n-end,&got,0)&&got==n-end)
     ok=HbArcDirectory(g,end,n,p,got);
    HeapFree(GetProcessHeap(),0,p);
   }
  }
 }
 CloseHandle(f);return ok;
}
static int CheckPackageIndex(unsigned mask){
 char source[MAX_PATH];
 if(!Join(source,MAX_PATH,game_folder,"Data\\index.ind"))return 0;
 DWORD oldSize=0,newSize=0;
 unsigned char *old=ReadIndex(source,&oldSize);
 unsigned char *next=ReadIndex(virtual_index,&newSize);
 HbGroup a[26],b[26];int ok=0;
 if(old&&next&&HbIndex(old,oldSize,a)&&HbIndex(next,newSize,b)&&HbIndexCompatible(a,b,mask)){
  ok=1;
  for(unsigned i=0;i<26&&ok;++i){
   unsigned bit=HbGroupMask(b+i)&mask;
   if(bit)ok=CheckArc(virtual_arcs[bit==1?0:bit==2?1:2],b+i);
  }
 }
 if(old)HeapFree(GetProcessHeap(),0,old);
 if(next)HeapFree(GetProcessHeap(),0,next);
 return ok;
}
static int PackageReady(int category){
 // Validate the complete explicit map and every selected file before
 // publishing any hook. Do not enable a partially staged transaction.
 HANDLE f=CreateFileA(virtual_map,0x80000000u,1u,0,HB_OPEN_EXISTING,0,0);
 if(f==(HANDLE)(-1))return 0;
 char buf[128];DWORD got=0,high=0;
 DWORD size=GetFileSize(f,&high);
 BOOL ok=!high && size>0 && size<sizeof(buf) &&
         ReadFile(f,buf,size,&got,0) && got==size;
 CloseHandle(f);
 if(!ok)return 0;
 unsigned mask=HbMapMask(buf,got,category);
 if(!mask || !CheckPackageIndex(mask))return 0;
 active_mask=mask;
 return 1;
}
static int OriginalHulk(void){
 const unsigned char* exe=(const unsigned char*)GetModuleHandleW((const unsigned short*)0);
 if(!exe||exe[0]!='M'||exe[1]!='Z')return 0;
 unsigned pe=*(const unsigned*)(exe+0x3c);
 if(pe!=0x40||exe[pe]!='P'||exe[pe+1]!='E')return 0;
 return *(const unsigned short*)(exe+pe+4)==0x14c &&
        *(const unsigned*)(exe+pe+8)==0x48503ec6u &&
        *(const unsigned*)(exe+pe+24+16)==0x24e129u &&
        *(const unsigned*)(exe+pe+24+56)==0x81b000u;
}
static int InitPaths(void){
 char path[MAX_PATH];unsigned pos=0;
 if(!HulkEndsAt(path,MAX_PATH,&pos))return 0;
 path[pos]=0;
 if(!Join(game_folder,MAX_PATH,path,""))return 0;
 if(!Join(virtual_map,MAX_PATH,path,"HulkBridge\\HulkBridge.map"))return 0;
 char ini[MAX_PATH];
#ifdef HULK_BRIDGE_EMBEDDED
 if(!Join(ini,MAX_PATH,path,"HulkPC.ini"))return 0;
#else
 if(!Join(ini,MAX_PATH,path,"HulkBridge.ini"))return 0;
#endif
 if(GetPrivateProfileIntA("ResourceBridge","EnableResourceBridge",0,ini)!=1)return 0;
 const int category=GetPrivateProfileIntA("ResourceBridge","Category",0,ini);
 if(category<1 || category>3)return 0;
 if(!Join(virtual_index,MAX_PATH,path,category==3 ?
          "HulkBridge\\Data\\index.ind":"HulkBridge\\index.ind"))return 0;
 for(unsigned i=0;i<3;++i){
  char relative[80]="HulkBridge\\data\\";
  if(!HulkAppend(relative,sizeof(relative),HulkLen(relative),hb_archive_names[i]) ||
     !Join(virtual_arcs[i],MAX_PATH,path,relative))return 0;
 }
 return PackageReady(category);
}
int HulkBridgeInitialize(void){
 if(!OriginalHulk())return 0;
 if(!InitPaths()){
  OutputDebugStringA("[HulkBridge] disabled: no PC-compatible opt-in package\n");
  return 0;
 }
 unsigned char* exe=(unsigned char*)GetModuleHandleW((const unsigned short*)0);
 HMODULE kernel=GetModuleHandleA("kernel32.dll");
 if(!exe || !kernel)return 0;
 OpenFn genuine=(OpenFn)GetProcAddress(kernel,"CreateFileA");
 void** slot=(void**)(exe+0x003cc118u);
 // Hook ONLY when the original verified import thunk points at CreateFileA.
 if(!genuine || *slot!=(void*)genuine){
  OutputDebugStringA("[HulkBridge] CreateFileA import ABI drift; refusing hook\n");
  return 0;
 }
 DWORD old=0;
 if(!VirtualProtect(slot,4,PAGE_EXECUTE_READWRITE,&old))return 0;
 // Pin the owning ASI before publishing a process-lifetime IAT hook.
 HMODULE pinned=0;
 if(!GetModuleHandleExA(5u,(LPCSTR)HookCreateFileA,&pinned)){
  DWORD ignored=0;VirtualProtect(slot,4,old,&ignored);return 0;
 }
 originalCreateFile=genuine;
 void* observed=(void*)InterlockedCompareExchange((volatile long*)slot,
                         (long)HookCreateFileA,(long)genuine);
 {DWORD ignored=0;VirtualProtect(slot,4,old,&ignored);}
 if(observed!=(void*)genuine)return 0;
 OutputDebugStringA("[HulkBridge] original 2008 PC CreateFileA virtual ARC/index bridge ACTIVE\n");
 return 1;
}
#ifndef HULK_BRIDGE_EMBEDDED
static DWORD WINAPI Worker(LPVOID unused){
 (void)unused;HulkBridgeInitialize();return 0;
}
BOOL WINAPI DllMain(HMODULE module,DWORD reason,LPVOID unused){
 (void)unused;
 if(reason==DLL_PROCESS_ATTACH){
  DisableThreadLibraryCalls(module);
  HANDLE thread=CreateThread(0,0,Worker,0,0,0);
  if(thread)CloseHandle(thread);
 }
 return TRUE;
}
#endif
