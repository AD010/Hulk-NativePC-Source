#include "../src/BridgeMap.h"
#include <assert.h>
#include <string.h>
#define M(s,c) HbMapMask(s,(unsigned)strlen(s),c)
int main(void){
 assert(M("HULKBRIDGE-PC-v1\nindex.ind\nMODELS.ARC\n",2)==HB_MODELS);
 assert(M("HULKBRIDGE-PC-v1\nindex.ind\nSHADEREF.ARC\n",1)==HB_SHADERS);
 assert(M("HULKBRIDGE-PC-world-v1\nindex.ind\nMODELS.ARC\nSHADEREF.ARC\nTEXTURES.ARC\n",3)==7);
 assert(M("HULKBRIDGE-PC-world-v1\nindex.ind\nTEXTURES.ARC\n",3)==HB_TEXTURES);
 assert(!M("HULKBRIDGE-PC-world-v1\nindex.ind\nMODELS.ARC\nMODELS.ARC\n",3));
 assert(!M("HULKBRIDGE-PC-world-v1\nindex.ind\nTEXTURES.ARC\nother.arc\n",3));
 assert(!M("HULKBRIDGE-PC-world-v1\nindex.ind\n",3));
 assert(!M("HULKBRIDGE-PC-world-v1\nindex.ind\nTEXTURES.ARC",3));
 assert(!M("HULKBRIDGE-PC-world-v1\nindex.ind\nTEXTURES.ARC\n",2));
 assert(!M("HULKBRIDGE-PC-v1\nindex.ind\nMODELS.ARC\nSHADEREF.ARC\n",2));
 assert(M("HULKBRIDGE-PC-physics-v1\nindex.ind\nHAVOKS.ARC\nHAVOKMOP.ARC\n",4)==HB_PHYSICS);
 assert(!M("HULKBRIDGE-PC-physics-v1\nindex.ind\nHAVOKS.ARC\nHAVOKMOP.ARC\n",3));
 assert(!M("HULKBRIDGE-PC-physics-v1\nindex.ind\nHAVOKS.ARC\n",4));
 assert(!M("HULKBRIDGE-PC-physics-v1\nindex.ind\nHAVOKS.ARC\nHAVOKMOP.ARC\nMODELS.ARC\n",4));
 assert(!M("HULKBRIDGE-PC-world-v1\nindex.ind\nHAVOKS.ARC\nHAVOKMOP.ARC\n",3));
 assert(!M("HULKBRIDGE-PC-physics-v1\nindex.ind\nHAVOKS.ARC\nHAVOKMOP.ARC\nHAVOKMOP.ARC\n",4));
 assert(M("HULKBRIDGE-PC-particles-v1\nindex.ind\nTEXTURES.ARC\nPCLEFFEC.ARC\n",5)==HB_PARTICLE_WORLD);
 assert(!M("HULKBRIDGE-PC-particles-v1\nindex.ind\nTEXTURES.ARC\n",5));
 assert(!M("HULKBRIDGE-PC-particles-v1\nindex.ind\nPCLEFFEC.ARC\n",5));
 assert(!M("HULKBRIDGE-PC-world-v1\nindex.ind\nTEXTURES.ARC\nPCLEFFEC.ARC\n",3));
 assert(M("HULKBRIDGE-PC-hd-integrated-v1\nindex.ind\nMODELS.ARC\nTEXTURES.ARC\nPCLEFFEC.ARC\nHAVOKS.ARC\nHAVOKMOP.ARC\nSKELETON.ARC\nQUICKDAT.ARC\nSOUNDS.ARC\nFMODPROJ.ARC\nWAVEBANK.ARC\nDATASETS.ARC\n",6)==HB_HD_INTEGRATED);
 assert(!M("HULKBRIDGE-PC-hd-integrated-v1\nindex.ind\nMODELS.ARC\nTEXTURES.ARC\nPCLEFFEC.ARC\nHAVOKS.ARC\nHAVOKMOP.ARC\nSKELETON.ARC\nQUICKDAT.ARC\nSOUNDS.ARC\nFMODPROJ.ARC\nWAVEBANK.ARC\nDATASETS.ARC\n",5));
 assert(!M("HULKBRIDGE-PC-hd-integrated-v1\nindex.ind\nMODELS.ARC\nTEXTURES.ARC\nPCLEFFEC.ARC\nHAVOKS.ARC\nHAVOKMOP.ARC\nSKELETON.ARC\nQUICKDAT.ARC\nSOUNDS.ARC\nFMODPROJ.ARC\nWAVEBANK.ARC\n",6));
 assert(!M("HULKBRIDGE-PC-hd-integrated-v1\nindex.ind\nMODELS.ARC\nTEXTURES.ARC\nPCLEFFEC.ARC\nHAVOKS.ARC\nHAVOKMOP.ARC\nSKELETON.ARC\nQUICKDAT.ARC\nSOUNDS.ARC\nFMODPROJ.ARC\nWAVEBANK.ARC\nDATASETS.ARC\nSHADEREF.ARC\n",6));
 assert(!M("HULKBRIDGE-PC-world-v1\nindex.ind\nQUICKDAT.ARC\n",3));
 return 0;
}
