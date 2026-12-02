#include "../src/BridgeRouting.h"
#include <assert.h>
int main(void){
 assert(HbReadOnly(0x80000000ul,3,0x80));
 assert(HbReadOnly(0,3,0));
 assert(HbReadOnly(0x00120089ul,3,0));
 assert(!HbReadOnly(0x40000000ul,3,0));
 assert(!HbReadOnly(0x10000000ul,3,0));
 assert(!HbReadOnly(0x02000000ul,3,0));
 assert(!HbReadOnly(0x10000ul,3,0));
 assert(!HbReadOnly(0x100ul,3,0));
 assert(!HbReadOnly(0x10ul,3,0));
 assert(!HbReadOnly(0x80000000ul,3,0x04000000ul));
 assert(!HbReadOnly(0x80000000ul,2,0));
 assert(HbFirstGeneration(1,1)==HB_SELECTING);
 assert(HbFinishIndexGeneration(0)==HB_ORIGINAL);
 assert(HbFinishIndexGeneration(1)==HB_SIDECAR);
 assert(HbChooseRoute(HB_SELECTING,1)==HB_DENY);
 assert(HbChooseRoute(HB_SELECTING,0)==HB_DENY);
 assert(HbChooseRoute(HB_UNDECIDED,1)==HB_DENY);
 assert(HbChooseRoute(HbFinishIndexGeneration(0),1)==HB_PASS_ORIGINAL);
 assert(HbChooseRoute(HbFinishIndexGeneration(1),1)==HB_PASS_SIDECAR);
 assert(HbChooseRoute(HbFinishIndexGeneration(1),0)==HB_DENY);
 assert(HbFirstGeneration(0,1)==HB_ORIGINAL);
 assert(HbFirstGeneration(1,0)==HB_ORIGINAL);
 assert(HbChooseRoute(HB_ORIGINAL,1)==HB_PASS_ORIGINAL);
 assert(HbChooseRoute(HB_ORIGINAL,0)==HB_PASS_ORIGINAL);
 assert(HbChooseRoute(HB_SIDECAR,1)==HB_PASS_SIDECAR);
 assert(HbChooseRoute(HB_SIDECAR,0)==HB_DENY);
 assert(HbOriginalTextureOwners(0,HB_UNDECIDED));
 assert(HbOriginalTextureOwners(0,HB_SIDECAR));
 assert(HbOriginalTextureOwners(1,HB_ORIGINAL));
 assert(!HbOriginalTextureOwners(1,HB_UNDECIDED));
 assert(!HbOriginalTextureOwners(1,HB_SELECTING));
 assert(!HbOriginalTextureOwners(1,HB_SIDECAR));
 assert(HbSamePath("C:\\Games\\Hulk\\Data\\index.ind","c:/games/hulk/data/INDEX.IND"));
 assert(!HbSamePath("C:\\Games\\Hulk\\Data\\index.ind","C:\\Games\\Hulk2\\Data\\index.ind"));
 assert(!HbSamePath("C:\\Games\\Hulk\\Data\\index.ind","C:\\Games\\Hulk\\backup\\index.ind"));
 assert(!HbSamePath("C:\\Games\\Hulk\\Data\\index.ind","C:\\Games\\Hulk\\Data\\index.ind:stream"));
 return 0;
}
