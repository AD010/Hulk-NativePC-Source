/* Optional private-corpus regression. No original resources are embedded. */
#include "../src/BridgeMap.h"
#include "../src/BridgePhysicsAdditions.h"
#include "../src/BridgeExtents.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(x) do { if(!(x)){fprintf(stderr,"failed line %d: %s\n",__LINE__,#x);exit(1);} } while(0)
typedef struct { unsigned char *data; size_t size; } Bytes;
static Bytes read_file(const char *path,size_t limit){
 FILE *f=fopen(path,"rb");REQUIRE(f);REQUIRE(!fseek(f,0,SEEK_END));
 long n=ftell(f);REQUIRE(n>0&&(unsigned long)n<=limit);REQUIRE(!fseek(f,0,SEEK_SET));
 Bytes b={(unsigned char*)malloc((size_t)n),(size_t)n};REQUIRE(b.data);
 REQUIRE(fread(b.data,1,b.size,f)==b.size);REQUIRE(!fclose(f));return b;
}
static int check_arc(const Bytes *b,const HbGroup *g){
 if(b->size<32)return 0;
 uint32_t end=HbU32(b->data);
 if(end>=b->size||!HbArcDirectory(g,end,(uint32_t)b->size,b->data+end,b->size-end))return 0;
 uint64_t *ranges=(uint64_t*)malloc(g->count*sizeof(*ranges));REQUIRE(ranges);
 for(uint32_t i=0;i<g->count;++i){
  const unsigned char *p=HbProps(g,i);uint32_t off=HbU32(p),size=HbU32(p+4);
  ranges[i]=((uint64_t)off<<32)|(off+size);
 }
 int ok=HbDistinctExtents(ranges,g->count,end);free(ranges);return ok;
}
static int check_prefix(const Bytes *a,const Bytes *b){
 uint32_t end=HbU32(a->data);
 return end>=4&&end<a->size&&HbU32(b->data)>end&&end<b->size&&HbEqual(a->data+4,b->data+4,end-4);
}
int main(int argc,char **argv){
 if(argc!=10){fprintf(stderr,"usage: %s old-index new-index map old-havoks new-havoks old-mopps new-mopps old-skeletons new-skeletons\n",argv[0]);return 2;}
 Bytes a=read_file(argv[1],8u<<20),b=read_file(argv[2],8u<<20),map=read_file(argv[3],128);
 HbGroup x[26],y[26];REQUIRE(HbIndex(a.data,a.size,x)&&HbIndex(b.data,b.size,y));
 REQUIRE(HbMapMask((const char*)map.data,(unsigned)map.size,4)==HB_PHYSICS);
 REQUIRE(!HbMapMask((const char*)map.data,(unsigned)map.size,3));
 REQUIRE(HbIndexCompatible(x,y,HB_PHYSICS));REQUIRE(!HbIndexCompatible(x,y,HB_HAVOKS));
 unsigned checked=0;
 for(unsigned i=0;i<26;++i){
  unsigned bit=HbGroupMask(x+i);
  if(!(bit&HB_PHYSICS))continue;
  unsigned arg=0,expected=0;
  if(bit==HB_HAVOKS){arg=4;expected=1582;}
  else if(bit==HB_MOPPS){arg=6;expected=1018;}
  else if(bit==HB_SKELETONS){arg=8;expected=93;}
  else continue;
  Bytes old=read_file(argv[arg],512u<<20),next=read_file(argv[arg+1],512u<<20);
  REQUIRE(HbPhysicsAppendOnly(x+i,y+i));REQUIRE(check_arc(&old,x+i));REQUIRE(check_arc(&next,y+i));
  REQUIRE(check_prefix(&old,&next));
  REQUIRE(y[i].count-x[i].count==expected);
  next.data[4]^=1;REQUIRE(!check_prefix(&old,&next));next.data[4]^=1;
  uint32_t end=HbU32(next.data);next.data[end+4]^=1;REQUIRE(!check_arc(&next,y+i));next.data[end+4]^=1;
  /* A shared ID with a modified size must fail the runtime append-only guard. */
  uint32_t key=HbU32(x[i].table),j=0;
  while(j<y[i].count&&HbU32(y[i].table+4*j)!=key)++j;
  REQUIRE(j<y[i].count);unsigned char *prop=(unsigned char*)HbProps(y+i,j);
  prop[4]^=1;REQUIRE(!HbPhysicsAppendOnly(x+i,y+i));prop[4]^=1;
  printf("%s: %u original + %u added; three corruption checks passed\n",x[i].name,x[i].count,y[i].count-x[i].count);
  free(old.data);free(next.data);++checked;
 }
 REQUIRE(checked==3);free(a.data);free(b.data);free(map.data);return 0;
}
