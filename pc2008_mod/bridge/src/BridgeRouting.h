#ifndef HULK_BRIDGE_ROUTING_H
#define HULK_BRIDGE_ROUTING_H
/* One generation for the entire session. Only the first read-only index
   open may enter SELECTING. No other ARC/index open may proceed until that
   attempt publishes its result; a failed first open can safely use original. */
enum HbGeneration { HB_UNDECIDED=0, HB_ORIGINAL=1, HB_SIDECAR=2, HB_SELECTING=3 };
enum HbRoute { HB_PASS_ORIGINAL=0, HB_PASS_SIDECAR=1, HB_DENY=2 };
static int HbReadOnly(unsigned long access,unsigned long creation,unsigned long flags){
 /* GENERIC_READ/EXECUTE, READ_CONTROL, SYNCHRONIZE and file read/execute bits.
    Reject MAXIMUM_ALLOWED, generic all, delete and metadata write access. */
 const unsigned long allowed=0xa01200a9ul;
 return creation==3ul && !(access&~allowed) && !(flags&0x04000000ul);
}
static enum HbGeneration HbFirstGeneration(int is_index,int read_only){
 return is_index&&read_only?HB_SELECTING:HB_ORIGINAL;
}
static enum HbGeneration HbFinishIndexGeneration(int opened){
 return opened?HB_SIDECAR:HB_ORIGINAL;
}
static enum HbRoute HbChooseRoute(enum HbGeneration generation,int read_only){
 if(generation==HB_SELECTING||generation==HB_UNDECIDED)return HB_DENY;
 if(generation==HB_ORIGINAL)return HB_PASS_ORIGINAL;
 return read_only?HB_PASS_SIDECAR:HB_DENY;
}
/* The on-demand texture decoder indexes original PC DDS ownership only.
   Once a sidecar with modified TXFL records can be selected, never use that
   original-only map until the session is irrevocably original. */
static int HbOriginalTextureOwners(int texture_sidecar,enum HbGeneration generation){
 return !texture_sidecar||generation==HB_ORIGINAL;
}
static char HbPathChar(char c){
 if(c=='/')return '\\';
 return c>='A'&&c<='Z'?(char)(c+32):c;
}
static int HbSamePath(const char* a,const char* b){
 if(!a||!b)return 0;
 while(*a&&*b){if(HbPathChar(*a)!=HbPathChar(*b))return 0;++a;++b;}
 return !*a&&!*b;
}
#endif
