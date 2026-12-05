#include "eor_vm_integer_ops.h"
#include "eor_vm_scalar_frame.h"
#include "eor_class_registry_test.h"
#include "eor_pointer_list_test.h"
#include "eor_attribute_core_test.h"
#include "eor_original_layouts32.h"
#include "eor_ordered_table_queries_test.h"
#include "eor_ordered_table_insert_test.h"
#include "eor_ownership_test.h"
#include "eor_packed_vector3_test.h"
#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <limits>
using namespace hulk::eor::vm;

int main() {
    TestOriginalClassRegistry();
    TestOriginalPointerList();
    TestOriginalAttributeCore();
    TestOriginalOrderedTableQueries();
    TestOriginalOrderedTableInsert();
    TestOriginalOwnership();
    TestOriginalPackedVector3();
    // Finite normal values and signed zero use the original ordered
    // predicates. Exceptional/subnormal inputs must not be intercepted.
    constexpr std::array<ScalarOp,6> float_ops{ScalarOp::FloatLt,ScalarOp::FloatGt,
        ScalarOp::FloatLe,ScalarOp::FloatGe,ScalarOp::FloatEq,ScalarOp::FloatNe};
    const auto check_float=[&](uint32_t a,uint32_t b) {
        const bool ordinary=OrdinaryFloatBits(a)&&OrdinaryFloatBits(b);
        if(!ordinary) {
            for(auto op:float_ops)assert(!EvaluateScalar(op,a,b));
            return;
        }
        const auto x=std::bit_cast<float>(a),y=std::bit_cast<float>(b);
        const std::array<bool,6> expected{x<y,x>y,x<=y,x>=y,x==y,x!=y};
        for(size_t i=0;i<float_ops.size();++i)
            assert(EvaluateScalar(float_ops[i],a,b)==uint32_t(expected[i]));
    };
    constexpr std::array<uint32_t,16> edge_bits{0u,0x80000000u,0x00800000u,
        0x80800000u,0x7f7fffffu,0xff7fffffu,0x3f800000u,0xbf800000u,
        0x3f800001u,0x7f800000u,0xff800000u,0x7fc00000u,0x7f800001u,
        1u,0x80000001u,0x007fffffu};
    for(auto a:edge_bits)for(auto b:edge_bits)check_float(a,b);
    uint32_t seed=0x16b2c517u;
    const auto random_bits=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;};
    for(unsigned i=0;i<100000u;++i){const auto a=random_bits(),b=random_bits();check_float(a,b);}

    // Exercise the SDK-independent evaluator even without original game data.
    assert(EvaluateScalar(ScalarOp::Sub,1,2)==0xffffffffu);
    assert(EvaluateScalar(ScalarOp::Div,0xfffffff9u,2)==0xfffffffdu);
    assert(EvaluateScalar(ScalarOp::Mod,0xfffffff9u,2)==0xffffffffu);
    assert(!EvaluateScalar(ScalarOp::Div,1,0));
    assert(!EvaluateScalar(ScalarOp::Mod,0x80000000u,0xffffffffu));
    for(uint32_t a=0;a<256;++a)for(uint32_t b=0;b<256;++b) {
        assert(EvaluateScalar(ScalarOp::ByteEq,a,b)==uint32_t(a==b));
        assert(EvaluateScalar(ScalarOp::ByteNe,a,b)==uint32_t(a!=b));
    }
    unsigned reads=0;
    auto unreadable=[&](uint32_t,uint8_t*,size_t){++reads;return false;};
    for(const auto& spec:kScalarMethods) {
        assert(!PlanOriginalScalarFrame(spec.entry,0x825ea15cu,1,2,3,unreadable));
        assert(!PlanOriginalScalarFrame(spec.entry,0x825ea158u,0,2,3,unreadable));
    }
    assert(reads==0);
    for(const auto& spec:kScalarMethods)
        assert(!PlanOriginalScalarFrame(spec.entry,0x825ea158u,1,2,3,unreadable));
    assert(reads==kScalarMethods.size());
    unsigned writes=0;
    auto no_write=[&](uint32_t,uint32_t,uint32_t){++writes;return false;};
    for(const auto& spec:kScalarMethods)
        assert(!TryOriginalScalarFrame(spec.entry,0x825ea158u,1,2,3,unreadable,no_write));
    assert(writes==0);
    auto throwing=[](uint32_t,uint8_t*,size_t)->bool{throw 1;};
    assert(!TryOriginalScalarFrame(kScalarMethods[0].entry,0x825ea158u,1,2,3,throwing,no_write));
    assert(writes==0);
    static_assert(Add(0xffffffffu, 1u) == 0u);
    static_assert(Sub(0u, 1u) == 0xffffffffu);
    static_assert(Neg(0x80000000u) == 0x80000000u);
    static_assert(Mul(0x80000000u, 2u) == 0u);
    static_assert(Less(0x80000000u, 0x7fffffffu));
    constexpr std::array<std::int64_t, 13> values{
        -2147483648ll, -2147483647ll, -65536, -7, -2, -1, 0, 1, 2, 7, 65536,
        2147483646ll, 2147483647ll};
    for (auto x : values) for (auto y : values) {
        const auto a = static_cast<IntegerBits>(x), b = static_cast<IntegerBits>(y);
        assert(Add(a,b) == static_cast<IntegerBits>(x+y));
        assert(Sub(a,b) == static_cast<IntegerBits>(x-y));
        assert(Neg(a) == static_cast<IntegerBits>(-x));
        assert(Mul(a,b) == static_cast<IntegerBits>(x*y));
        assert(Less(a,b) == (x<y));
        assert(Greater(a,b) == (x>y));
        assert(LessEqual(a,b) == (x<=y));
        assert(GreaterEqual(a,b) == (x>=y));
        assert(Equal(a,b) == (x==y));
        assert(NotEqual(a,b) == (x!=y));
        IntegerBits q=0x12345678u, r=0x9abcdef0u;
        const auto status=DivMod(a,b,q,r);
        if (y==0 || (x==-2147483648ll && y==-1)) {
            assert(status == (y==0 ? DivisionStatus::ZeroDivisor : DivisionStatus::SignedOverflow));
            assert(q==0x12345678u && r==0x9abcdef0u);
        } else {
            assert(status==DivisionStatus::Ok);
            assert(q==static_cast<IntegerBits>(x/y));
            assert(r==static_cast<IntegerBits>(x%y));
        }
    }
}
