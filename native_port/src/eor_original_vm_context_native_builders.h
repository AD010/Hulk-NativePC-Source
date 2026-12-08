#pragma once
#include "eor_original_vm_context_leaf_builders.h"
#include "eor_original_vm_context_game_builders.h"
#include "eor_original_vm_context_branch_builders.h"
#include "eor_original_vm_context_range_builders.h"
#include "eor_original_vm_context_melee_builders.h"
#include "eor_original_vm_context_attack_builders.h"
#include "eor_original_vm_context_state_builders.h"
#include "eor_original_vm_context_wall_pickup_builders.h"
#include "eor_original_vm_context_chatter_builders.h"
#include "eor_original_vm_context_target_builders.h"
#include "eor_original_vm_context_distance_builders.h"
#include "eor_original_vm_context_action_builders.h"
#include "eor_original_vm_context_boss_range_builders.h"
#include "eor_original_vm_context_damage_builders.h"
#include "eor_original_vm_context_input_builders.h"
#include "eor_original_vm_context_run_builders.h"
#include "eor_original_vm_context_sprint_builders.h"
#include "eor_original_vm_context_ground_builders.h"
#include "eor_original_vm_context_combat_extra_builders.h"
#include "eor_original_vm_context_spatial_builders.h"
#include "eor_original_vm_context_xray_builders.h"
#include "eor_original_vm_context_police_builders.h"
#include "eor_original_vm_context_police_attack.h"
#include "eor_original_vm_context_police_swap.h"
#include "eor_original_vm_context_vapor_builders.h"
#include "eor_original_vm_context_flight_builders.h"
#include "eor_original_vm_context_enclave_flight.h"

namespace hulk::eor::source_fields {
// Dispatch only authenticated original method identities (record thunk or
// resolved body). Unknown methods and missing capabilities are rejected
// before memory access. Input cast validation can reject after reading.
// Callers must not treat false as successful materialization. Virtual calls in
// GetWeaponType retain the explicit owner/weapon ABI of checkpoint 98.
template<class Ops> bool TryBuildOriginalContextNative(std::uint32_t method,std::uint32_t frame,Ops& ops){
  switch(method){
    case 0x82187260u: case 0x821fc6d8u:
    case 0x8218cad0u: case 0x821fca90u:
    case 0x82158fa0u: case 0x821fce10u:
    case 0x821448f0u: case 0x821fd0e0u:
    case 0x82131810u: case 0x821fdfb8u:
    case 0x82152570u: case 0x8220a720u:
    case 0x82128560u: case 0x8220af60u:
    case 0x82115a00u: case 0x8220b780u:
    case 0x821452f0u: case 0x8220be20u:
    case 0x82147e60u: case 0x8221e200u:
    case 0x8211a850u: case 0x8221f820u:
    case 0x8218ab80u: case 0x8221fb40u:
    case 0x8215c450u: case 0x822203c8u:
    case 0x82129ef0u: case 0x82220e68u:
    case 0x821646d0u: case 0x82220e88u:
    case 0x8214b7e0u: case 0x822218e8u:
      BuildOriginalContextIsTargeting(frame,ops);return true;
    case 0x82143680u: case 0x821fc6f8u:
      BuildOriginalContextGetWeaponType(frame,ops);return true;
    default:
      if(TryBuildOriginalContextTarget(method,frame,ops))return true;
      if(TryBuildOriginalContextDistance(method,frame,ops))return true;
      if(TryBuildOriginalContextAction(method,frame,ops))return true;
      if(TryBuildOriginalContextBossRange(method,frame,ops))return true;
      if(TryBuildOriginalContextDamage(method,frame,ops))return true;
      if(TryBuildOriginalContextInput(method,frame,ops))return true;
      if(TryBuildOriginalContextRun(method,frame,ops))return true;
      if(TryBuildOriginalContextSprint(method,frame,ops))return true;
      if(TryBuildOriginalContextGround(method,frame,ops))return true;
      if(TryBuildOriginalContextCombatExtra(method,frame,ops))return true;
      if(TryBuildOriginalContextSpatial(method,frame,ops))return true;
      if(TryBuildOriginalContextXray(method,frame,ops))return true;
      if(TryBuildOriginalContextPoliceTurn(method,frame,ops))return true;
      if(TryBuildOriginalContextPoliceAttack(method,frame,ops))return true;
      if(TryBuildOriginalContextPoliceSwap(method,frame,ops))return true;
      if(TryBuildOriginalContextVapor(method,frame,ops))return true;
      if(TryBuildOriginalContextFlight<OriginalEffectScratch>(method,frame,ops))return true;
      if(TryBuildOriginalContextEnclaveFlight<OriginalEffectScratch>(method,frame,ops))return true;
      if(TryBuildOriginalContextWallPickup(method,frame,ops))return true;
      if constexpr(requires(std::uint32_t a){ops.ReadHalf(a);ops.CallContextChatterSound(a,a,a,a,a,a,a,a);}){
        if(TryBuildOriginalContextChatter(method,frame,ops))return true;
      }
      if(TryBuildOriginalContextState(method,frame,ops))return true;
      // A backend without these ABI capabilities must not report success
      // or execute an opaque original function as a substitute.
      if constexpr(requires(std::uint32_t a){ops.CallContextMeleeObject(a,a);ops.CallContextMeleeRadiusBits(a,a);}){
        if(TryBuildOriginalContextMelee(method,frame,ops))return true;
      }
      if constexpr(requires(std::uint32_t a,std::uint32_t& out){ops.CallContextAttackWord(a,a);ops.CallContextAttackConstraint(a,a,out,a);}){
        if(TryBuildOriginalContextAttack(method,frame,ops))return true;
      }
      return TryBuildOriginalContextRange(method,frame,ops)||TryBuildOriginalContextBranch(method,frame,ops)||TryBuildOriginalContextLeaf(method,frame,ops);
  }
}
} // namespace hulk::eor::source_fields
