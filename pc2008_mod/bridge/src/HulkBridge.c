#include "win32_min.h"
#include "BridgeMap.h"
#include "BridgeIndex.h"
#include "BridgePhysicsAdditions.h"
#include "BridgeExtents.h"
#include "BridgeRouting.h"
// Original 2008 PC HULK.EXE, verified PE32 x86 only. Read-only resource
// redirection: original files, Direct3D9 (including DXVK), saves untouched.
// HulkBridge is opt-in through the selected PC INI, never an Xbox ARC loader.
#define HB_OPEN_EXISTING 3u

typedef HANDLE (WINAPI *OpenFn)(LPCSTR,DWORD,DWORD,LPVOID,DWORD,DWORD,HANDLE);
static OpenFn originalCreateFile;
static char game_folder[MAX_PATH];
static char virtual_index[MAX_PATH];
static char virtual_arcs[HB_ARCHIVE_COUNT][MAX_PATH];
static unsigned active_mask;
static char virtual_map[MAX_PATH];
static volatile long intercepted_count;
static volatile long generation;
static volatile long texture_sidecar;
static volatile long particle_ready;
static int pinned_generation;
static int active_category;
void HulkBridgeSetParticleMaterialReady(int ready){InterlockedExchange(&particle_ready,ready?1:0);}
int HulkBridgeParticlesSelected(void){
 return InterlockedCompareExchange(&generation,0,0)==HB_SIDECAR && (active_mask&HB_PARTICLES)!=0;
}
int HulkBridgeOriginalTextureOwners(void){
 const long sidecar=InterlockedCompareExchange(&texture_sidecar,0,0);
 const long selected=InterlockedCompareExchange(&generation,0,0);
 return HbOriginalTextureOwners(sidecar!=0,(enum HbGeneration)selected);
}
static char original_paths[HB_ARCHIVE_COUNT+1][MAX_PATH];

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
/* Match a normalized absolute path, not just an ARC basename. Restrict
   redirect candidates to the original game's Data directory. */
static int ResourcePath(const char* path,char* resolved){
 const char* base=Base(path);
 if(!base)return -1;
 int slot=-1;
 if(HbSamePath(base,"index.ind"))slot=0;
 else for(unsigned i=0;i<HB_ARCHIVE_COUNT;++i){
  if((active_mask&(1u<<i))&&HbSamePath(base,hb_archive_names[i])){
   slot=(int)i+1;break;
  }
 }
 if(slot<0)return -1;
 DWORD len=GetFullPathNameA(path,MAX_PATH,resolved,0);
 return len&&len<MAX_PATH&&HbSamePath(resolved,original_paths[slot])?slot:-1;
}
static HANDLE WINAPI HookCreateFileA(LPCSTR path,DWORD access,DWORD sharing,
 LPVOID attrs,DWORD creation,DWORD flags,HANDLE template_file){
 if(!originalCreateFile){SetLastError(6);return (HANDLE)(-1);}
 char resolved[MAX_PATH];
 const int slot=ResourcePath(path,resolved);
 if(slot<0)return originalCreateFile(path,access,sharing,attrs,creation,flags,template_file);
 const int read_only=HbReadOnly(access,creation,flags);
 const long first=(long)HbFirstGeneration(slot==0,read_only);
 long prior=InterlockedCompareExchange(&generation,first,HB_UNDECIDED);
 // Only the winner may attempt the virtual index before committing the
 // sidecar generation. Other threads must not observe a mixture of files.
 if(prior==HB_UNDECIDED && first==HB_SELECTING){
  HANDLE f=originalCreateFile(virtual_index,access,sharing|(pinned_generation?FILE_SHARE_READ:0u),attrs,creation,flags,template_file);
  const int opened=f!=(HANDLE)(-1);
  DWORD error=GetLastError();
  InterlockedExchange(&generation,(long)HbFinishIndexGeneration(opened));
  if(opened){
   if(InterlockedExchange(&intercepted_count,1)==0)
    OutputDebugStringA("[HulkBridge] session selected virtual PC resource generation\n");
   SetLastError(error);
   return f;
  }
  OutputDebugStringA("[HulkBridge] initial virtual index open failed; using original resources for this session\n");
  return originalCreateFile(resolved,access,sharing,attrs,creation,flags,template_file);
 }
 // Wait only for the first index open, never on subsequent resource I/O.
 while(prior==HB_SELECTING){
  Sleep(1);
  prior=InterlockedCompareExchange(&generation,0,0);
 }
 const enum HbGeneration selected=(enum HbGeneration)(prior?prior:first);
 const enum HbRoute route=HbChooseRoute(selected,read_only);
 if(route==HB_DENY){SetLastError(5);return (HANDLE)(-1);}
 if(route==HB_PASS_ORIGINAL){
  // Use the already resolved absolute path; CWD may change concurrently.
  return originalCreateFile(resolved,access,sharing,attrs,creation,flags,template_file);
 }
 const char* replacement=slot==0?virtual_index:virtual_arcs[slot-1];
 HANDLE file=originalCreateFile(replacement,access,sharing|(pinned_generation?FILE_SHARE_READ:0u),attrs,creation,flags,template_file);
 if(file!=(HANDLE)(-1)&&InterlockedExchange(&intercepted_count,1)==0){
  DWORD error=GetLastError();
  OutputDebugStringA("[HulkBridge] session selected virtual PC resource generation\n");
  SetLastError(error);
 }
 // No fallback after the virtual index was selected, even on open failure.
 return file;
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
 const DWORD limit=HbCategoryArchiveSizeLimit(active_category,HbGroupName(g,"Textures"),
                                                InterlockedCompareExchange(&particle_ready,0,0));
 if(!high&&n>=32&&n<=limit&&ReadFile(f,prefix,4,&got,0)&&got==4){
  DWORD end=HbU32(prefix);
  if(end>=4&&end<n&&n-end<=8u*1024u*1024u&&SetFilePointer(f,(long)end,0,0)==end){
   unsigned char *p=(unsigned char*)HeapAlloc(GetProcessHeap(),0,n-end);
   if(p){
    if(ReadFile(f,p,n-end,&got,0)&&got==n-end&&HbArcDirectory(g,end,n,p,got)){
     // The index and footer may agree yet alias overlapping payloads.
     // The offline writer forbids this; enforce the same rule at runtime.
     uint64_t *ranges=(uint64_t*)HeapAlloc(GetProcessHeap(),0,(size_t)g->count*sizeof(*ranges));
     if(ranges){
      for(uint32_t i=0;i<g->count;++i){
       const unsigned char *prop=HbProps(g,i);
       uint32_t off=HbU32(prop),size=HbU32(prop+4);
       ranges[i]=((uint64_t)off<<32)|(off+size);
      }
      ok=HbDistinctExtents(ranges,g->count,end);
      HeapFree(GetProcessHeap(),0,ranges);
     }
    }
    HeapFree(GetProcessHeap(),0,p);
   }
  }
 }
 CloseHandle(f);return ok;
}
/* Both archives already passed their index/footer checks. Compare all
   original indexed bytes, except the necessarily changed footer pointer. */
static int CheckPhysicsPrefix(const char *source,const char *candidate){
 HANDLE a=CreateFileA(source,0x80000000u,1u,0,HB_OPEN_EXISTING,0,0);
 if(a==(HANDLE)(-1))return 0;
 HANDLE b=CreateFileA(candidate,0x80000000u,1u,0,HB_OPEN_EXISTING,0,0);
 if(b==(HANDLE)(-1)){CloseHandle(a);return 0;}
 // Keep the bounded comparison buffer off the freestanding x86 stack.
 // Allocation failure must reject the package before any hook is installed.
 const DWORD chunk=4096u;
 HANDLE heap=GetProcessHeap();
 unsigned char *p=(unsigned char*)HeapAlloc(heap,0,2u*chunk);
 if(!p){CloseHandle(b);CloseHandle(a);return 0;}
 unsigned char *q=p+chunk; DWORD x=0,y=0,left=0;int ok=0;
 if(ReadFile(a,p,4,&x,0)&&x==4&&ReadFile(b,q,4,&y,0)&&y==4){
  const uint32_t oldEnd=HbU32(p),newEnd=HbU32(q);
  if(oldEnd>=4&&oldEnd<=512u*1024u*1024u&&newEnd>oldEnd){
   left=oldEnd-4;ok=1;
   while(left&&ok){
    const DWORD count=left>chunk?chunk:left;
    ok=ReadFile(a,p,count,&x,0)&&x==count&&
       ReadFile(b,q,count,&y,0)&&y==count&&HbEqual(p,q,count);
    left-=count;
   }
  }
 }
 HeapFree(heap,0,p);
 CloseHandle(b);CloseHandle(a);return ok;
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
   if(bit){
    unsigned slot=0;
    while(slot<HB_ARCHIVE_COUNT && (1u<<slot)!=bit)++slot;
    ok=slot<HB_ARCHIVE_COUNT&&CheckArc(virtual_arcs[slot],b+i);
    if(ok&&(bit&HB_PHYSICS)){
     ok=HbPhysicsAppendOnly(a+i,b+i)&&CheckArc(original_paths[slot+1],a+i)&&
        CheckPhysicsPrefix(original_paths[slot+1],virtual_arcs[slot]);
    }
   }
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
 char buf[512];DWORD got=0,high=0;
 DWORD size=GetFileSize(f,&high);
 BOOL ok=!high && size>0 && size<sizeof(buf) &&
         ReadFile(f,buf,size,&got,0) && got==size;
 CloseHandle(f);
 if(!ok)return 0;
 unsigned mask=HbMapMask(buf,got,category);
 if(!mask)return 0;
 active_category=category;
 if(!CheckPackageIndex(mask)){active_category=0;return 0;}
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
 if(category<1 || category>11)return 0;
 if(HbCategoryNeedsParticleReady(category)&&!InterlockedCompareExchange(&particle_ready,0,0))return 0;
 pinned_generation=category>=5;
 if(!Join(virtual_index,MAX_PATH,path,category>=3 ?
          "HulkBridge\\Data\\index.ind":"HulkBridge\\index.ind"))return 0;
 for(unsigned i=0;i<HB_ARCHIVE_COUNT;++i){
  char relative[80]="HulkBridge\\data\\";
  if(!HulkAppend(relative,sizeof(relative),HulkLen(relative),hb_archive_names[i]) ||
     !Join(virtual_arcs[i],MAX_PATH,path,relative))return 0;
 }
 if(!Join(original_paths[0],MAX_PATH,game_folder,"Data\\index.ind"))return 0;
 for(unsigned i=0;i<HB_ARCHIVE_COUNT;++i){
  char relative[80]="Data\\";
  if(!HulkAppend(relative,sizeof(relative),HulkLen(relative),hb_archive_names[i]) ||
     !Join(original_paths[i+1],MAX_PATH,game_folder,relative))return 0;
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
 // Publish the conservative ownership guard before the IAT hook is visible.
 InterlockedExchange(&texture_sidecar,(active_mask&HB_TEXTURES)?1:0);
 void* observed=(void*)InterlockedCompareExchange((volatile long*)slot,
                         (long)HookCreateFileA,(long)genuine);
 {DWORD ignored=0;VirtualProtect(slot,4,old,&ignored);}
 if(observed!=(void*)genuine){InterlockedExchange(&texture_sidecar,0);return 0;}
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