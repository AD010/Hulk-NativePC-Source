#include "../src/BridgeIndex.h"
#include "../src/BridgeMap.h"
#include <assert.h>
#include <string.h>
static void put(unsigned char *p,uint32_t v){
 for(unsigned i=0;i<4;++i)p[i]=(unsigned char)(v>>(i*8));
}
static size_t fixture(unsigned char *p){
 const char *names[26]={"Objects","QuickDatas","QDMetadatas","PclEffects","Actions","Skeletons",
 "Models","Havoks","HavokMopps","NavMeshes","Animations","Fonts","Shaders","ShaderEffects",
 "Textures","Sounds","PS2Sounds","Samples","AudioStreams","Binaries","TexStreams","SurfaceDatas",
 "ToneMapCurves","Datasets","FmodProjects","WaveBanks"};
 size_t at=216;put(p,52);
 for(unsigned i=0;i<26;++i){
  put(p+4+i*8,(uint32_t)at);size_t n=strlen(names[i])+1;
  memcpy(p+at,names[i],n);at+=(n+3)&~(size_t)3;
  put(p+8+i*8,(uint32_t)at);
  put(p+at,1);put(p+at+4,123);put(p+at+8,4);put(p+at+12,28);at+=20;
 }
 put(p+212,(uint32_t)at);put(p+at,1000);return at+4;
}
static void check_names(const HbGroup *g){
 const size_t lengths[]={0,1,239,240,241};
 for(size_t i=0;i<sizeof(lengths)/sizeof(lengths[0]);++i){
  unsigned char f[288]={0};size_t length=lengths[i];
  put(f,1);put(f+4,123);put(f+8,4);put(f+12,28);
  memset(f+16,'A',length);memset(f+17+length,0x5a,8);
  size_t size=(25+length+31)&~(size_t)31;
  assert(HbArcDirectory(g,32,(uint32_t)(32+size),f,size)==(length>0&&length<=240));
 }
}
int main(void){
 unsigned char p[2048]={0},q[2048]={0},footer[32]={0};HbGroup a[26],b[26];
 size_t n=fixture(p);memcpy(q,p,n);
 assert(HbIndex(p,n,a)&&HbIndex(q,n,b));
 assert(HbIndexCompatible(a,b,1)&&HbIndexCompatible(a,b,7));
 assert(HbIndexCompatible(a,b,8)&&HbIndexCompatible(a,b,24));
 assert(HbIndexCompatible(a,b,32));
 assert(HbIndexCompatible(a,b,64));
 assert(HbIndexCompatible(a,b,4093u));
 assert(HbIndexCompatible(a,b,4096u));
 assert(HbIndexCompatible(a,b,8189u));
 assert(HbIndexCompatible(a,b,HB_FULL_RETAIL));
 assert(HbGroupMask(a+0)==HB_OBJECTS);
 assert(HbGroupMask(a+2)==HB_QDMETADATAS);
 assert(HbGroupMask(a+11)==HB_FONTS);
 assert(HbGroupMask(a+19)==HB_BINARIES);
 assert(HbGroupMask(a+21)==HB_SURFACEDATA);
 assert(HbGroupMask(a+22)==HB_TONEMAP);
 assert(HbIndexCompatible(a,b,HB_OBJECTS));
 assert(HbIndexCompatible(a,b,HB_QDMETADATAS));
 assert(HbIndexCompatible(a,b,HB_FONTS));
 assert(HbIndexCompatible(a,b,HB_BINARIES));
 assert(HbIndexCompatible(a,b,HB_SURFACEDATA));
 assert(HbIndexCompatible(a,b,HB_TONEMAP));
 put(footer,1);put(footer+4,123);put(footer+8,4);put(footer+12,28);footer[16]='x';
 assert(HbArcDirectory(a+6,32,64,footer,32));
 check_names(a+6);
 footer[4]^=1;assert(!HbArcDirectory(a+6,32,64,footer,32));footer[4]^=1;
 assert(!HbArcDirectory(a+6,32,64,footer,31));
 ((unsigned char*)HbProps(b,0))[0]^=1;assert(!HbIndexCompatible(a,b,1));
 memcpy(q,p,n);((unsigned char*)HbProps(b+6,0))[0]^=1;
 assert(HbIndexCompatible(a,b,1)&&!HbArcDirectory(b+6,32,64,footer,32));
 memcpy(q,p,n);((unsigned char*)b[6].table)[0]^=1;assert(!HbIndexCompatible(a,b,1));
 const unsigned extra_groups[]={0,2,11,19,21,22};
 const unsigned extra_masks[]={HB_OBJECTS,HB_QDMETADATAS,HB_FONTS,HB_BINARIES,HB_SURFACEDATA,HB_TONEMAP};
 for(unsigned i=0;i<sizeof(extra_groups)/sizeof(extra_groups[0]);++i){
  memcpy(q,p,n);assert(HbIndex(q,n,b));
  ((unsigned char*)b[extra_groups[i]].table)[0]^=1;
  assert(!HbIndexCompatible(a,b,extra_masks[i]));
 }
 q[0]=0;assert(!HbIndex(q,n,b));
 return 0;
}
