#pragma once
// MSVC x86 only. The observer uses the native entry stack before the
// original prologue. Preserve all integer registers, EFLAGS, and x87/SSE
// state; replay the entire overwritten prologue and return to native code.
namespace hulkpc::sm3::physicsmain {
#if defined(_MSC_VER) && defined(_M_IX86)
inline const unsigned resume=0x5c3d68u;
static void __stdcall Observe(unsigned stack,unsigned frame,unsigned record) noexcept;
static __declspec(naked) void Shim(){
    __asm {
        pushfd
        cmp dword ptr [esp+4],587d89h
        jne forward_native
        pushad
        mov ebx,esp
        mov eax,[ebx+12]
        add eax,4
        sub esp,528
        and esp,0fffffff0h
        fxsave [esp]
        push dword ptr [ebx+4]
        push dword ptr [ebx+8]
        push eax
        call Observe
        fxrstor [esp]
        mov esp,ebx
        popad
    forward_native:
        popfd
        push ebp
        mov ebp,esp
        sub esp,14h
        push ebx
        jmp dword ptr [resume]
    }
}
#endif
}
