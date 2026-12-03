#include "../src/BridgePhysicsAdditions.h"
#include <assert.h>
#include <string.h>
static void put(unsigned char *p,uint32_t v){
 for(unsigned i=0;i<4;++i)p[i]=(unsigned char)(v>>(i*8));
}
static void entry(unsigned char *p,unsigned count,unsigned i,uint32_t key,uint32_t off,uint32_t size){
 put(p+4*i,key);put(p+4*count+12*i,off);put(p+4*count+12*i+4,size);
}
int main(void){
 unsigned char a[32]={0},b[64]={0},c[64];
 HbGroup old={0,a,0,2},next={0,b,0,4};
 entry(a,2,0,10,4,12);entry(a,2,1,30,16,16);
 entry(b,4,0,5,32,8);entry(b,4,1,10,4,12);
 entry(b,4,2,20,40,4);entry(b,4,3,30,16,16);
 assert(HbPhysicsAppendOnly(&old,&next));memcpy(c,b,sizeof b);
 put(b+16,31);assert(!HbPhysicsAppendOnly(&old,&next));memcpy(b,c,sizeof b);
 put(b+28,5);assert(!HbPhysicsAppendOnly(&old,&next));memcpy(b,c,sizeof b);
 put(b+4,11);assert(!HbPhysicsAppendOnly(&old,&next));memcpy(b,c,sizeof b);
 put(b+24,1);assert(!HbPhysicsAppendOnly(&old,&next));memcpy(b,c,sizeof b);
 put(b+16,UINT32_MAX);assert(!HbPhysicsAppendOnly(&old,&next));memcpy(b,c,sizeof b);
 put(b+20,0);assert(!HbPhysicsAppendOnly(&old,&next));memcpy(b,c,sizeof b);
 put(b,0);assert(!HbPhysicsAppendOnly(&old,&next));memcpy(b,c,sizeof b);
 next.count=2;assert(!HbPhysicsAppendOnly(&old,&next));
 return 0;
}
