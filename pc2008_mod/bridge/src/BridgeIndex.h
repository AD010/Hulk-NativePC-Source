#ifndef HULK_BRIDGE_INDEX_H
#define HULK_BRIDGE_INDEX_H
/* Original PC index is little-endian and has 26 ordered named groups.
   No unaligned native loads: archive tables need not be word-aligned. */
#include <stdint.h>
#include <stddef.h>
#include "BridgeMap.h"

typedef struct { const unsigned char *name,*table; uint32_t name_bytes,count; } HbGroup;
static uint32_t HbU32(const unsigned char *p){
 return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static int HbEqual(const unsigned char *a,const unsigned char *b,size_t n){
 for(size_t i=0;i<n;++i)if(a[i]!=b[i])return 0;
 return 1;
}
static int HbIndex(const unsigned char *p,size_t n,HbGroup g[26]){
 if(!p||n<220||n>8u*1024u*1024u||HbU32(p)!=52||HbU32(p+4)!=216||
    HbU32(p+212)!=n-4||HbU32(p+n-4)!=1000)return 0;
 for(unsigned i=0;i<26;++i){
  uint32_t a=HbU32(p+4+8*i),b=HbU32(p+8+8*i),c=HbU32(p+12+8*i);
  if(a>=b||b>=c||c>n-4||b-a>128||c-b<4)return 0;
  const unsigned char *z=p+a;
  while(z<p+b&&*z)++z;
  if(z==p+b||z==p+a)return 0;
  for(const unsigned char *q=z;q<p+b;++q)if(*q)return 0;
  uint32_t count=HbU32(p+b);
  if((c-b-4)%16||count!=(c-b-4)/16)return 0;
  g[i].name=p+a;g[i].name_bytes=b-a;g[i].table=p+b+4;g[i].count=count;
  for(uint32_t j=1;j<count;++j)if(HbU32(g[i].table+4*j)<=HbU32(g[i].table+4*(j-1)))return 0;
 }
 return 1;
}
static int HbGroupName(const HbGroup *g,const char *s){
 size_t n=0;while(s[n])++n;
 return n<g->name_bytes&&HbEqual(g->name,(const unsigned char*)s,n)&&g->name[n]==0;
}
static unsigned HbGroupMask(const HbGroup *g){
 return HbGroupName(g,"Models")?1u:HbGroupName(g,"ShaderEffects")?2u:HbGroupName(g,"Textures")?4u:
        HbGroupName(g,"Havoks")?8u:HbGroupName(g,"HavokMopps")?16u:HbGroupName(g,"PclEffects")?32u:
        HbGroupName(g,"QuickDatas")?64u:HbGroupName(g,"Skeletons")?128u:HbGroupName(g,"Sounds")?256u:
        HbGroupName(g,"FmodProjects")?512u:HbGroupName(g,"WaveBanks")?1024u:HbGroupName(g,"Datasets")?2048u:
        HbGroupName(g,"Animations")?4096u:HbGroupName(g,"Objects")?HB_OBJECTS:
        HbGroupName(g,"QDMetadatas")?HB_QDMETADATAS:HbGroupName(g,"Fonts")?HB_FONTS:
        HbGroupName(g,"Binaries")?HB_BINARIES:HbGroupName(g,"SurfaceDatas")?HB_SURFACEDATA:
        HbGroupName(g,"ToneMapCurves")?HB_TONEMAP:0u;
}
static const unsigned char *HbProps(const HbGroup *g,uint32_t i){return g->table+4*g->count+12*i;}
static int HbIndexCompatible(const HbGroup old[26],const HbGroup next[26],unsigned mask){
 unsigned seen=0;
 for(unsigned i=0;i<26;++i){
  const HbGroup *a=old+i,*b=next+i;
  if(a->name_bytes!=b->name_bytes||!HbEqual(a->name,b->name,a->name_bytes))return 0;
  unsigned bit=HbGroupMask(a)&mask;
  if(!bit){if(a->count!=b->count||!HbEqual(a->table,b->table,16u*a->count))return 0;continue;}
  if(seen&bit)return 0;
  seen|=bit;
  /* Preserve every original resource ID, including references from unchanged groups. */
  uint32_t j=0;
  for(uint32_t k=0;k<a->count;++k){
   uint32_t id=HbU32(a->table+4*k);
   while(j<b->count&&HbU32(b->table+4*j)<id)++j;
   if(j==b->count||HbU32(b->table+4*j)!=id)return 0;
  }
 }
 return seen==mask;
}
static int HbArcDirectory(const HbGroup *g,uint32_t end,uint32_t file_size,const unsigned char *p,size_t n){
 if(!p||end<4||end>=file_size||n!=file_size-end||n<4||HbU32(p)!=g->count||file_size%32)return 0;
 size_t at=4;uint32_t max_end=4;
 for(uint32_t i=0;i<g->count;++i){
  const unsigned char *prop=HbProps(g,i);
  uint32_t off=HbU32(prop),size=HbU32(prop+4);
  if(off<4||off>end||!size||size>end-off||HbU32(prop+8)||n-at<12)return 0;
  if(HbU32(p+at)!=HbU32(g->table+4*i)||HbU32(p+at+4)!=off||HbU32(p+at+8)!=size)return 0;
  if(off+size>max_end)max_end=off+size;
  at+=12;size_t name_at=at;
  while(at<n&&p[at]&&at-name_at<240)++at;
  if(at==n||at==name_at||p[at]||n-at<9)return 0;
  at+=9;
 }
 if(max_end!=end||n-at>=32)return 0;
 while(at<n)if(p[at++])return 0;
 return 1;
}
#endif
