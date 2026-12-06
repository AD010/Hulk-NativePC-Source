#include "Sm3RetailPacketShim.h"
extern "C" unsigned __stdcall CallGeometry2(void*,void*,void*,void*,void*,unsigned,unsigned,unsigned,unsigned);
extern "C" __declspec(naked) void DrawPacketShim2(){ HULKPC_RETAIL_PACKET_SHIM(CallGeometry2) }
