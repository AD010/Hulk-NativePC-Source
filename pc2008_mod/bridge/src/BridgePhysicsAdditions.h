#ifndef HULK_BRIDGE_PHYSICS_ADDITIONS_H
#define HULK_BRIDGE_PHYSICS_ADDITIONS_H
#include "BridgeIndex.h"
/* The original PC physics records retain their exact offsets and sizes.
   Extra records may only own bytes after the original indexed data end.
   Complete archive extent and prefix validation are separate checks. */
static int HbPhysicsAppendOnly(const HbGroup *old,const HbGroup *next){
 uint32_t end=4,i=0,j=0;
 if(!old->count||next->count<=old->count)return 0;
 for(i=0;i<old->count;++i){
  const unsigned char *p=HbProps(old,i);
  uint32_t off=HbU32(p),size=HbU32(p+4);
  if(off<4||!size||size>UINT32_MAX-off||HbU32(p+8))return 0;
  if(off+size>end)end=off+size;
 }
 i=0;
 for(j=0;j<next->count;++j){
  uint32_t key=HbU32(next->table+4*j);
  const unsigned char *p=HbProps(next,j);
  if(i<old->count&&key==HbU32(old->table+4*i)){
   if(!HbEqual(p,HbProps(old,i),12))return 0;
   ++i;
  }else{
   uint32_t off=HbU32(p),size=HbU32(p+4);
   if(!key||off<end||!size||size>UINT32_MAX-off||HbU32(p+8))return 0;
  }
 }
 return i==old->count;
}
#endif
