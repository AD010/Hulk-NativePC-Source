#ifndef HULK_BRIDGE_MAP_H
#define HULK_BRIDGE_MAP_H
#define HB_MODELS 1u
#define HB_SHADERS 2u
#define HB_TEXTURES 4u
#define HB_HAVOKS 8u
#define HB_MOPPS 16u
#define HB_PHYSICS (HB_HAVOKS|HB_MOPPS)
#define HB_PARTICLES 32u
#define HB_PARTICLE_WORLD (HB_TEXTURES|HB_PARTICLES)
#define HB_ARCHIVE_COUNT 6u
static const char* const hb_archive_names[HB_ARCHIVE_COUNT]={"MODELS.ARC","SHADEREF.ARC","TEXTURES.ARC","HAVOKS.ARC","HAVOKMOP.ARC","PCLEFFEC.ARC"};
static int HbConsume(const char* data,unsigned size,unsigned* pos,const char* token){
 unsigned i=*pos;
 for(;*token;++token,++i)if(i>=size||data[i]!=*token)return 0;
 *pos=i;return 1;
}
// Physics is a separate opt-in generation. Legacy/world maps cannot silently
// enable it; a physics candidate must contain BOTH original physics groups.
static unsigned HbMapMask(const char* data,unsigned size,int category){
 unsigned pos=0,mask=0;
 if(!data||!size)return 0;
 if(category==5){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-particles-v1\nindex.ind\n"))return 0;
 }else if(category==4){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-physics-v1\nindex.ind\n"))return 0;
 }else if(category==3){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-world-v1\nindex.ind\n"))return 0;
 }else if(category==1||category==2){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-v1\nindex.ind\n"))return 0;
 }else return 0;
 while(pos<size){
  unsigned i;
  for(i=0;i<HB_ARCHIVE_COUNT;++i){
   unsigned next=pos;
   if(HbConsume(data,size,&next,hb_archive_names[i])&&HbConsume(data,size,&next,"\n")){
    if(mask&(1u<<i))return 0;
    mask|=1u<<i;pos=next;break;
   }
  }
  if(i==HB_ARCHIVE_COUNT)return 0;
 }
 if(category==1)return mask==HB_SHADERS?mask:0;
 if(category==2)return mask==HB_MODELS?mask:0;
 if(category==4)return mask==HB_PHYSICS?mask:0;
 if(category==5)return mask==HB_PARTICLE_WORLD?mask:0;
 return (mask&(HB_PHYSICS|HB_PARTICLES))?0:mask;
}
#endif
