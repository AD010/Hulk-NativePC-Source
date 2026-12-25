#ifndef HULK_BRIDGE_MAP_H
#define HULK_BRIDGE_MAP_H
#define HB_MODELS 1u
#define HB_SHADERS 2u
#define HB_TEXTURES 4u
#define HB_HAVOKS 8u
#define HB_MOPPS 16u
#define HB_PHYSICS (HB_HAVOKS|HB_MOPPS|HB_SKELETONS)
#define HB_PARTICLES 32u
#define HB_PARTICLE_WORLD (HB_TEXTURES|HB_PARTICLES)
#define HB_QUICKDATA 64u
#define HB_SKELETONS 128u
#define HB_SOUNDS 256u
#define HB_FMODPROJECTS 512u
#define HB_WAVEBANKS 1024u
#define HB_DATASETS 2048u
#define HB_HD_INTEGRATED (HB_MODELS|HB_PARTICLE_WORLD|HB_PHYSICS|HB_QUICKDATA|HB_SKELETONS|HB_SOUNDS|HB_FMODPROJECTS|HB_WAVEBANKS|HB_DATASETS)
#define HB_ANIMATIONS 4096u
#define HB_HD_SKY (HB_HD_INTEGRATED|HB_ANIMATIONS)
/* Six more non-empty groups in the original 26-group PC index. */
#define HB_OBJECTS (1u<<13)
#define HB_QDMETADATAS (1u<<14)
#define HB_FONTS (1u<<15)
#define HB_BINARIES (1u<<16)
#define HB_SURFACEDATA (1u<<17)
#define HB_TONEMAP (1u<<18)
#define HB_FULL_RETAIL (HB_HD_SKY|HB_SHADERS|HB_OBJECTS|HB_QDMETADATAS|HB_FONTS|HB_BINARIES|HB_SURFACEDATA|HB_TONEMAP)
#define HB_ARCHIVE_COUNT 19u
/* Category 11 is the complete retail generation. It may start before a
   particle is drawn and admits every authenticated ARC below 2 GiB. */
static int HbCategoryNeedsParticleReady(int category){return category>=5&&category<=10;}
static uint32_t HbCategoryArchiveSizeLimit(int category,int is_texture,int particle_ready){
 if(category==11 || (is_texture&&particle_ready))return 0x7fffffe0u;
 return 512u*1024u*1024u;
}
static const char* const hb_archive_names[HB_ARCHIVE_COUNT]={
 "MODELS.ARC","SHADEREF.ARC","TEXTURES.ARC","HAVOKS.ARC","HAVOKMOP.ARC",
 "PCLEFFEC.ARC","QUICKDAT.ARC","SKELETON.ARC","SOUNDS.ARC","FMODPROJ.ARC",
 "WAVEBANK.ARC","DATASETS.ARC","ANIMATIO.ARC","OBJECTS.ARC","QDMETADA.ARC",
 "FONTS.ARC","BINARIES.ARC","SURFACED.ARC","TONEMAPC.ARC"
};
static int HbConsume(const char* data,unsigned size,unsigned* pos,const char* token){
 unsigned i=*pos;
 for(;*token;++token,++i)if(i>=size||data[i]!=*token)return 0;
 *pos=i;return 1;
}
// Physics is a separate opt-in generation. Legacy/world maps cannot silently
// enable it; a physics candidate must contain all three original physics groups.
static unsigned HbMapMask(const char* data,unsigned size,int category){
 unsigned pos=0,mask=0;
 if(!data||!size)return 0;
 if(category==11){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-retail-v1\nindex.ind\n"))return 0;
 }else if(category==10){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-hd-rigid-v1\nindex.ind\n"))return 0;
 }else if(category==9){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-hd-rgb-v1\nindex.ind\n"))return 0;
 }else if(category==8){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-hd-models-v1\nindex.ind\n"))return 0;
 }else if(category==7){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-hd-sky-v1\nindex.ind\n"))return 0;
 }else if(category==6){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-hd-integrated-v1\nindex.ind\n"))return 0;
 }else if(category==5){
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
 if(category==6)return mask==HB_HD_INTEGRATED?mask:0;
 if(category==7||category==8||category==9||category==10)return mask==HB_HD_SKY?mask:0;
 if(category==11)return mask==HB_FULL_RETAIL?mask:0;
 return (mask&~(HB_MODELS|HB_SHADERS|HB_TEXTURES))?0:mask;
}
#endif
