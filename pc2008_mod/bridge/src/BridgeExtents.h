#ifndef HULK_BRIDGE_EXTENTS_H
#define HULK_BRIDGE_EXTENTS_H
#include <stdint.h>
#include <stddef.h>
/* Sort packed offset/end pairs in bounded O(n log n) time. No CRT
   dependency: the legacy bridge can also be linked without a CRT. */
static void HbSiftExtents(uint64_t *ranges,size_t root,size_t count){
 while(root<count/2){
  size_t child=root*2+1;
  if(child+1<count&&ranges[child]<ranges[child+1])++child;
  if(ranges[root]>=ranges[child])break;
  uint64_t tmp=ranges[root];ranges[root]=ranges[child];ranges[child]=tmp;
  root=child;
 }
}
static int HbDistinctExtents(uint64_t *ranges,size_t count,uint32_t directory){
 if(!ranges||!count||directory<4)return 0;
 for(size_t i=count/2;i>0;--i)HbSiftExtents(ranges,i-1,count);
 for(size_t i=count;i>1;--i){
  uint64_t tmp=ranges[0];ranges[0]=ranges[i-1];ranges[i-1]=tmp;
  HbSiftExtents(ranges,0,i-1);
 }
 uint32_t previous=4;
 for(size_t i=0;i<count;++i){
  const uint32_t begin=(uint32_t)(ranges[i]>>32),end=(uint32_t)ranges[i];
  if(begin<previous||end<=begin||end>directory)return 0;
  previous=end;
 }
 return previous==directory;
}
#endif
