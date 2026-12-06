#pragma once
// MSVC i686 only. Original entry ESP holds return and one renderer arg.
// Forward the five original context values and four pre-wrapper witnesses.
// The stdcall helper consumes 36 bytes, then RET 4 consumes the native arg.
#define HULKPC_RETAIL_PACKET_SHIM(Helper) \
    __asm push esi \
    __asm push ebx \
    __asm push ebp \
    __asm lea eax,[esp+12] \
    __asm push eax \
    __asm push dword ptr [esi+0ch] \
    __asm push dword ptr [ebp+14h] \
    __asm push edi \
    __asm push dword ptr [esp+32] \
    __asm push ecx \
    __asm call Helper \
    __asm ret 4
