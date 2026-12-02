#include "../src/BridgeExtents.h"
#include <assert.h>
#include <stdlib.h>
#define R(a,b) (((uint64_t)(a)<<32)|(b))
int main(void){
 uint64_t ok[]={R(24,32),R(4,12),R(16,24)};
 assert(HbDistinctExtents(ok,3,32));
 uint64_t overlap[]={R(4,20),R(16,32)};
 assert(!HbDistinctExtents(overlap,2,32));
 uint64_t alias[]={R(4,32),R(4,32)};
 assert(!HbDistinctExtents(alias,2,32));
 uint64_t nested[]={R(4,32),R(8,12)};
 assert(!HbDistinctExtents(nested,2,32));
 uint64_t tail[]={R(4,31)};
 assert(!HbDistinctExtents(tail,1,32));
 uint64_t empty[]={R(4,4)};
 assert(!HbDistinctExtents(empty,1,4));
 uint64_t invalid[]={R(3,32)};
 assert(!HbDistinctExtents(invalid,1,32));
 assert(!HbDistinctExtents(ok,0,32));
 assert(!HbDistinctExtents(NULL,1,32));
 for(size_t n=1;n<1024;++n){
  uint64_t *ranges=malloc(n*sizeof(*ranges)); assert(ranges);
  for(size_t i=0;i<n;++i)ranges[i]=R(4+8*(n-i-1),4+8*(n-i));
  assert(HbDistinctExtents(ranges,n,4+8*n));
  if(n>1){ranges[n-1]=ranges[0];assert(!HbDistinctExtents(ranges,n,4+8*n));}
  free(ranges);
 }
}
