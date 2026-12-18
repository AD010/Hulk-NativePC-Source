#!/usr/bin/env python3
"""Compile the actual patched SDK functions with isolated memory/backend fixtures."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from patch_sdk_6534 import unpatch_eor_dispatch

METADATA_PREFIX = r'''
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <map>
#include <set>
#include <cassert>
#include <iostream>
#include <string>
namespace gpu {enum class ShaderStage{Vertex,Pixel};struct Shader{};}
struct ShaderEntry {gpu::Shader* shader=nullptr;std::vector<uint32_t> elements,outputs;int8_t vpos=-1;};
std::map<uint32_t,uint32_t> words; std::set<uint32_t> pages; unsigned creates=0; bool vertex_created=false; std::vector<uint32_t> last_code;
namespace gpu {
Shader* NewShader(ShaderStage stage,const uint32_t* code,std::size_t count,std::string& hlsl) {
    static Shader shaders[2];
    ++::creates;
    ::vertex_created=stage==ShaderStage::Vertex;
    ::last_code.assign(code,code+count);
    hlsl.clear();
    return &shaders[stage==ShaderStage::Vertex?0:1];
}
}
namespace mem{bool IsCommitted(uint32_t a){return pages.contains(a);}}
uint32_t R32(uint32_t a){assert(pages.contains(a&~0xfffu));auto it=words.find(a);assert(it!=words.end());return it->second;}
std::vector<uint32_t> ReadWords(uint32_t at,uint32_t n){std::vector<uint32_t> v(n);for(uint32_t i=0;i<n;i++)v[i]=R32(at+i*4);return v;}
'''
METADATA_SUFFIX = r'''
constexpr uint32_t c=0x1000,desc=0x40,i=c+desc,code=0x3000;
void fixture(bool v,bool separate){words.clear();pages={0x1000,0x3000};creates=0;words[c]=0x102a1100u|uint32_t(v);words[c+4]=0x100;words[c+8]=48;words[c+0x18]=desc;words[i]=12;words[i+4]=24;words[i+8]=1u<<18;words[i+12]=3u<<8;words[i+0x14]=2u<<5;uint32_t at=i+32;if(v){words[i+0x18]=1;words[i+0x1c]=2;at=i+40;words[at]=10;words[at+4]=11;at+=8;}words[at]=20;words[at+4]=21;uint32_t ca=(separate?code:c+0x100)+12;for(unsigned j=0;j<6;j++)words[ca+j*4]=100+j;}
int main(){unsigned n=0;for(bool v:{false,true})for(bool separate:{false,true}){fixture(v,separate);ShaderEntry e;assert(ReadContainer(c,separate?code:0,v,e));assert(creates==1&&vertex_created==v&&last_code.size()==6&&last_code[0]==100&&last_code.back()==105);assert(e.outputs==std::vector<uint32_t>({20,21}));assert(e.elements.size()==(v?2u:0u));assert(e.vpos==(v?-1:3));++n;}
for(bool v:{false,true}){for(auto [offset,value]:std::vector<std::pair<uint32_t,uint32_t>>{{0,0},{0,0x102a1100u|uint32_t(!v)},{4,0},{4,0xffffffffu},{0x18,0},{0x18,0xfffffffcu},{0x18,0xe8},{desc,0xfffffffcu},{desc+4,0},{desc+4,13},{desc+4,60},{desc+0x14,17u<<5}}){fixture(v,true);words[c+offset]=value;ShaderEntry e;assert(!ReadContainer(c,code,v,e)&&creates==0);++n;}}
for(auto [offset,value]:std::vector<std::pair<uint32_t,uint32_t>>{{0x18,0xffffffffu},{0x1c,65},{0x18,0x100}}){fixture(true,true);words[i+offset]=value;ShaderEntry e;assert(!ReadContainer(c,code,true,e)&&creates==0);++n;}
fixture(false,true);pages.erase(0x3000);ShaderEntry e;assert(!ReadContainer(c,code,false,e)&&creates==0);++n;fixture(false,true);assert(!ReadContainer(c,0xfffffffcu,false,e)&&creates==0);++n;assert(!ReadContainer(0,code,false,e));++n;assert(!HulkShaderRange(0xffffffffu,2));++n;assert(!HulkShaderRange(0x100000000ull,0));++n;assert(!HulkShaderRange(0x1ffcu,8));++n;
std::cout<<n<<" shader metadata cases passed\n";}
'''
DRAW_PREFIX = r'''
#include <cstdint>
#include <cstdlib>
#include <cassert>
#include <iostream>
struct ShaderEntry { int* shader; };
namespace gpu { struct State { int *vs = nullptr, *ps = nullptr; int link=0; }; }
constexpr uint32_t kDevVertexShader=0x3198, kDevPixelShader=0x3194;
uint32_t vs_object,ps_object; int v=1,p=2; ShaderEntry vertex{&v},pixel{&p};
uint32_t R32(uint32_t a){ if(a==kDevVertexShader)return vs_object; if(a==kDevPixelShader)return ps_object; std::abort(); }
ShaderEntry* FindShader(uint32_t object,bool is_vertex){if(!object||object==2)return nullptr;return is_vertex?&vertex:&pixel;}
void LinkPair(ShaderEntry&,const ShaderEntry* ps,int& link){link=ps?2:1;}
'''
DRAW_SUFFIX = r'''
int main(){unsigned cases=0;for(uint32_t i=0;i<3;i++)for(uint32_t j=0;j<3;j++){
vs_object=i;ps_object=j;gpu::State s;ShaderEntry* vs=nullptr;bool ok=ReadShaders(0,s,vs);bool expected=i==1&&j!=2;assert(ok==expected);if(ok){assert(s.vs==&v);assert(s.ps==(j==1?&p:nullptr));assert(s.link==(j==1?2:1));}else{assert(s.vs==nullptr&&s.ps==nullptr&&s.link==0);}++cases;}
std::cout<<cases<<" draw admission cases passed\n";}
'''

CACHE_PREFIX = r'''
#include <cstdint>
#include <cassert>
#include <iostream>
#include <unordered_map>
#include <utility>
namespace gpu {struct Shader{};}
struct ShaderEntry {gpu::Shader* shader=nullptr;uint32_t code=0,serial=0;bool vertex=false;};
constexpr uint32_t kVsCode=0x20,kPsCode=0x18,kVsContainer=0x368,kPsContainer=0x28;
constexpr uint32_t kDevVertexShader=0x3198,kDevPixelShader=0x3194;
std::unordered_map<uint32_t,ShaderEntry> g_shaders;
std::unordered_map<uint32_t,uint32_t> words;
uint32_t g_shader_serial=0,calls=0;
bool readable=true,ready=false,object_mode=true;
gpu::Shader vs,ps;
bool HasShaderObjects(){return object_mode;}
bool HulkShaderRange(uint64_t at,uint64_t size){return readable && at>0 && at+size<=0x100000000ull;}
uint32_t R32(uint32_t at){return words.at(at);}
bool ReadContainer(uint32_t c,uint32_t code,bool vertex,ShaderEntry& e){
    assert(c && code);++calls;if(!ready)return false;e.shader=vertex?&vs:&ps;return true;
}
template<class... T> void LOGR(T&&...){}
'''
CACHE_SUFFIX = r'''
int main(){
    constexpr uint32_t object=0x10000,dev=0x20000;
    for(unsigned i=0;i<1024;++i){
        g_shaders.clear();calls=0;ready=false;readable=true;object_mode=true;
        words={{object+kVsCode,0x40000},{object+kPsCode,0x40000},
               {dev+kDevVertexShader,object},{dev+kDevPixelShader,0}};
        assert(!ShadersKnown(dev));assert(!ObjectShader(object,true));assert(g_shaders.empty()&&calls==1);
        ready=true;auto* v=ObjectShader(object,true);assert(v&&v->shader==&vs&&v->vertex&&calls==2);
        assert(ShadersKnown(dev));assert(ObjectShader(object,true)==v&&calls==2);
        // Same recycled object address and microcode pointer, different stage.
        words[dev+kDevVertexShader]=0;words[dev+kDevPixelShader]=object;
        assert(!ShadersKnown(dev));auto* p=ObjectShader(object,false);
        assert(p&&p->shader==&ps&&!p->vertex&&calls==3&&ShadersKnown(dev));
        object_mode=false;assert(!FindShader(object,true));assert(FindShader(object,false)==p);
        object_mode=true;words[object+kPsCode]=0x50000;ready=false;
        assert(!ObjectShader(object,false)&&g_shaders.empty()&&calls==4);
        ready=true;assert(ObjectShader(object,false)&&calls==5);
        readable=false;assert(!ShadersKnown(dev)&&!ObjectShader(object,false)&&calls==5);
    }
    std::cout<<"1024 retry, stage identity and address reuse sequences passed\n";
}
'''

def section(source, start):
    if source.count(start) != 1:
        raise ValueError("Unexpected SDK shader test anchor: " + start)
    at = source.index(start)
    end = source.index("\n}", at) + 2
    return source[at:end]

def test_constructor_guards(source, compiler, td):
    # Compile actual emitted guards with WriteSymbols' macro contract:
    # an omitted name has no macro, a zero address has SUB/IMP and HAS=0,
    # a named original has SUB/IMP and HAS=1.
    lines = source.splitlines()
    selected = []
    for name in ("D3DDevice_CreateVertexShader", "D3DDevice_CreatePixelShader"):
        marker = f"HLE_AFTER({name})"
        indices = [i for i, line in enumerate(lines) if line.startswith(marker)]
        if len(indices) != 1:
            raise ValueError("Unexpected shader constructor hook: " + name)
        i = indices[0]
        selected.extend(lines[i-1:i+2])
    guards = "\n".join(selected)
    names = ("D3DDevice_CreateVertexShader", "D3DDevice_CreatePixelShader")
    for v in range(3):
        for p in range(3):
            definitions = []
            originals = []
            calls = []
            for mode, name in zip((v,p), names):
                if mode:
                    definitions.extend([f"#define HAS_{name} {int(mode == 2)}",
                                        f"#define SUB_{name} sub_{name}",
                                        f"#define IMP_{name} imp_{name}"])
                if mode == 2:
                    originals.append(f"void imp_{name}() {{}}")
                    calls.append(f"sub_{name}();")
            prefix = r"""
#include <cstdint>
struct Context {uint32_t r[4]{};} ctx;
uint32_t a[1]{};
void CreateShader(uint32_t,uint32_t,bool) {}
#define CAT_(a,b) a##b
#define CAT(a,b) CAT_(a,b)
#define HLE_AFTER(name) void CAT(IMP_,name)(); void CAT(SUB_,name)(); \
    void CAT(body_,name)(); void CAT(SUB_,name)(){CAT(IMP_,name)();CAT(body_,name)();} \
    void CAT(body_,name)()
"""
            cpp = td / "constructors.cpp"
            exe = td / "constructors.exe"
            cpp.write_text(prefix+"\n"+"\n".join(definitions+originals)+"\n"+guards+
                           "\nint main(){"+ "".join(calls)+"}\n", encoding="utf-8")
            print(f"[HULK_SHADER_QA] constructors vertex_mode={v} pixel_mode={p}", flush=True)
            subprocess.run([compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror",
                            str(cpp), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
    print("9 shader constructor symbol/absence link cases passed")

def run_indexed_up(methods, compiler, flags, td):
    (td / "methods.inc").write_text(methods + "\n", encoding="utf-8")
    test = Path(__file__).resolve().parents[1] / "tests" / "indexed_up_sdk_test.cpp"
    exe = td / "indexed_up_sdk_test.exe"
    print("[HULK_SHADER_QA] indexed UP fixture compile/run", flush=True)
    subprocess.run([compiler, *flags, "-I", str(td), str(test), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

def run_bound_index(method, compiler, flags, td):
    (td / "methods.inc").write_text(method + "\n", encoding="utf-8")
    test = Path(__file__).resolve().parents[1] / "tests" / "bound_index_sdk_test.cpp"
    exe = td / "bound_index_sdk_test.exe"
    print("[HULK_SHADER_QA] bound index fixture compile/run", flush=True)
    subprocess.run([compiler, *flags, "-I", str(td), str(test), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("sdk", type=Path, nargs="?")
    ap.add_argument("--indexed-up-source-only", action="store_true")
    ap.add_argument("--compiler", required=True)
    ap.add_argument("--sanitize", action="store_true")
    a = ap.parse_args()
    flags = ["-std=c++20", "-O1", "-UNDEBUG", "-Wall", "-Wextra", "-Werror", "-mno-avx", "-mno-avx2"]
    if a.sanitize:
        flags += ["-g", "-fsanitize=address,undefined"]
    if a.indexed_up_source_only:
        if a.sdk is not None:
            ap.error("source-only mode does not accept an SDK directory")
        from patch_sdk_6534 import DRAW_UP_NEW, BEGIN_UP_NEW, BOUND_INDEX_NEW
        with tempfile.TemporaryDirectory(prefix="hulk-indexed-up-") as td:
            run_indexed_up(DRAW_UP_NEW + "\n" + BEGIN_UP_NEW, a.compiler, flags, Path(td))
            run_bound_index(BOUND_INDEX_NEW, a.compiler, flags, Path(td))
        return
    if a.sdk is None:
        ap.error("SDK directory is required")
    # This fixture validates the original 6534 shader/UP HLE bodies and their
    # memory/range behavior. The EoR host-dispatch wrapper intentionally uses
    # the live PPCContext and installed bridge ABI; it is independently
    # checked by test_patch_sdk_6534_eor_dispatch.py, not by this local mock.
    patched_source = (a.sdk / "runtime/xdk/d3d9.cpp").read_text(encoding="utf-8")
    source = unpatch_eor_dispatch(patched_source)
    metadata = section(source, "bool HulkShaderRange(") + "\n" + section(source, "bool ReadContainer(")
    draw = section(source, "bool ReadShaders(")
    cache = "\n".join(section(source, start) for start in
        ("ShaderEntry* ObjectShader(", "bool ShadersKnown(", "ShaderEntry* FindShader("))
    with tempfile.TemporaryDirectory(prefix="hulk-sdk-shader-") as td:
        td = Path(td)
        print("[HULK_SHADER_QA] constructor guards begin", flush=True)
        test_constructor_guards(source, a.compiler, td)
        print("[HULK_SHADER_QA] constructor guards passed", flush=True)
        for name, code in (("metadata", METADATA_PREFIX + metadata + METADATA_SUFFIX),
                           ("draw", DRAW_PREFIX + draw + DRAW_SUFFIX),
                           ("cache", CACHE_PREFIX + cache + CACHE_SUFFIX)):
            cpp = td / (name + ".cpp")
            exe = td / (name + ".exe")
            cpp.write_text(code, encoding="utf-8")
            print(f"[HULK_SHADER_QA] {name} fixture compile", flush=True)
            subprocess.run([a.compiler, *flags, str(cpp), "-o", str(exe)], check=True)
            print(f"[HULK_SHADER_QA] {name} fixture run", flush=True)
            subprocess.run([str(exe)], check=True)
            print(f"[HULK_SHADER_QA] {name} fixture passed", flush=True)
        # Compile the actual non-indexed UP hooks, and the shared
        # checked geometry arithmetic, from the same production patch.
        methods = "\n".join(section(source, "HLE_FUNC(" + name + ") {")
            for name in ("D3DDevice_BeginVertices", "D3DDevice_DrawVerticesUP"))
        (td / "methods.inc").write_text(methods + "\n", encoding="utf-8")
        tests = Path(__file__).resolve().parents[1] / "tests"
        for name in ("vertex_up_range_test", "vertex_up_sdk_test"):
            exe = td / (name + ".exe")
            print(f"[HULK_SHADER_QA] {name} compile/run", flush=True)
            subprocess.run([a.compiler, *flags, "-I", str(td),
                            str(tests / (name + ".cpp")), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

        indexed = "\n".join(section(source, "HLE_FUNC(" + name + ") {")
            for name in ("D3DDevice_DrawIndexedVerticesUP", "D3DDevice_BeginIndexedVertices"))
        run_indexed_up(indexed, a.compiler, flags, td)
        run_bound_index(section(source, "HLE_FUNC(D3DDevice_DrawIndexedVertices) {"),
                        a.compiler, flags, td)

if __name__ == "__main__":
    main()
