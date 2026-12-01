#ifndef HULK_BRIDGE_MAP_H
#define HULK_BRIDGE_MAP_H
#define HB_MODELS 1u
#define HB_SHADERS 2u
#define HB_TEXTURES 4u
static const char* const hb_archive_names[3]={"MODELS.ARC","SHADEREF.ARC","TEXTURES.ARC"};
static int HbConsume(const char* data,unsigned size,unsigned* pos,const char* token){
 unsigned i=*pos;
 for(;*token;++token,++i)if(i>=size||data[i]!=*token)return 0;
 *pos=i;return 1;
}
// Single group legacy or explicit multi-archive world transaction. Reject
// duplicates, unknown files, CRLF/trailing data and incomplete lines.
static unsigned HbMapMask(const char* data,unsigned size,int category){
 unsigned pos=0,mask=0;
 if(!data||!size)return 0;
 if(category==3){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-world-v1\nindex.ind\n"))return 0;
 }else if(category==1||category==2){
  if(!HbConsume(data,size,&pos,"HULKBRIDGE-PC-v1\nindex.ind\n"))return 0;
 }else return 0;
 while(pos<size){
  unsigned i;
  for(i=0;i<3;++i){
   unsigned next=pos;
   if(HbConsume(data,size,&next,hb_archive_names[i])&&HbConsume(data,size,&next,"\n")){
    if(mask&(1u<<i))return 0;
    mask|=1u<<i;pos=next;break;
   }
  }
  if(i==3)return 0;
 }
 if(category==1)return mask==HB_SHADERS?mask:0;
 if(category==2)return mask==HB_MODELS?mask:0;
 return mask;
}
#endif
