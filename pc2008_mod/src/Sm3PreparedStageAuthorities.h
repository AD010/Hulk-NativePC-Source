#pragma once
#include "Sm3PreparedRelocatedBreakable.h"
#include "Sm3PreparedPhysicsResources.h"
#include "Sm3AliasOwnerCrosswalk.h"
#include "Sm3MeshlessModelAuthority.h"
#include "Sm3PreparedRigOwner.h"
#include "Sm3SkeletonRig.h"

namespace hulkpc::sm3 {
// A serialized model authority backed by a content-authenticated crosswalk.
// Provider must supply the exact native record consumed by the game loader
// for live use. Offline archive bytes establish only archive compatibility.
// Meshless models use the separate, exact collision-model authority; never
// accept a same-ID model merely because it exists.
template<class Provider,class Hash>
bool VerifyPreparedModelRecord(const AliasOwnerCrosswalk& owners,
    const SourceBreakableStage& source,std::span<const GeometryCatalogRecord> meshes,
    Provider&& provider,Hash&& hash,uint32_t& native){
    if(meshes.empty())return VerifyMeshlessModelRecord(source,meshes,provider,hash,native);
    if(!source.model||meshes.size()!=source.geometryCount||
       !NonzeroSourceDigest(source.sourceModel))return false;
    const auto& models=owners.Models();
    const auto m=std::find_if(models.begin(),models.end(),[&](const auto& x){return x.source==source.model;});
    if(m==models.end()||m->sourceDigest!=source.sourceModel||m->count!=meshes.size())return false;
    const auto& rows=owners.Rows();
    auto first=std::lower_bound(rows.begin(),rows.end(),m->native,[](const auto& r,uint32_t id){return r.native<id;});
    if(size_t(rows.end()-first)<meshes.size())return false;
    for(size_t i=0;i<meshes.size();++i){
        const auto& g=meshes[i];const auto& r=first[i];
        if(g.model!=source.model||g.source!=source.sourceModel||r.native!=m->native||r.source!=g.model||
           r.group!=g.group||r.mesh!=g.mesh||r.surface!=g.surface||r.sourceClass!=g.classId||
           r.vertices!=g.vertices||r.indices!=g.indices||r.paletteCount!=g.paletteCount)return false;
    }
    if(size_t(rows.end()-first)>meshes.size()&&first[meshes.size()].native==m->native)return false;
    const auto bytes=provider(m->native);std::array<uint8_t,32> actual{};
    if(bytes.empty()||!hash(bytes,actual)||actual!=m->nativeDigest)return false;
    native=m->native;return true;
}

// Join exact serialized physics AND model authorities with the relocated
// QuickData proof. RigAuthority remains mandatory (including runtime
// lifetime and graph ownership), not inferred from the resource digest.
// No mutation, shader replacement or resource installation.
template<class Read,class Hash,class PhysicsProvider,class ModelProvider,class RigAuthority>
bool ResolveAuthenticatedPreparedStage(Read&& read,uint32_t object,
    const PreparedBreakablePhysicsBank& bank,const SourceBreakableStageCatalog& catalog,
    const GeometryCatalog& geometry,const PreparedPhysicsResourceCatalog& resources,
    const AliasOwnerCrosswalk& owners,Hash&& hash,PhysicsProvider&& physical,ModelProvider&& model,
    RigAuthority&& rig,PreparedRelocatedStage& output,std::span<const GeometryCatalogRecord>& meshes){
    auto physics=[&](uint32_t qd,const PreparedPhysicsRoot& root,std::span<const PreparedPhysicsStage> stages){
        return resources.VerifyReferences(bank,qd,physical,hash)&&rig(qd,root,stages);
    };
    auto modelCheck=[&](uint32_t,uint32_t,const SourceBreakableStage& source,
                        std::span<const GeometryCatalogRecord> rows,uint32_t& native){
        return VerifyPreparedModelRecord(owners,source,rows,model,hash,native);
    };
    return ResolvePreparedRelocatedStage(read,object,bank,catalog,geometry,hash,physics,modelCheck,output,meshes);
}

// Complete serialized route, without authorizing a live Draw or physics mutation.
// The native providers must retain the exact loader-consumed bytes for live use.
// The caller must hold the object, resource and rig lifetimes throughout;
// rig() remains a mandatory external live ownership/lifetime proof.
// A failed skinned-model proof never falls back to the rigid catalog.
template<class Read,class Hash,class PhysicsProvider,class ModelProvider,class AnimationProvider,class RigAuthority>
bool ResolveAuthenticatedPreparedStageWithAnimations(Read&& read,uint32_t object,
    const PreparedBreakablePhysicsBank& bank,const SourceBreakableStageCatalog& catalog,
    const GeometryCatalog& geometry,const PreparedPhysicsResourceCatalog& resources,
    const AliasOwnerCrosswalk& owners,const PreparedRigOwnerCatalog& rigOwners,
    Hash&& hash,PhysicsProvider&& physical,ModelProvider&& model,AnimationProvider&& animations,
    RigAuthority&& rig,PreparedRelocatedStage& output,std::span<const GeometryCatalogRecord>& meshes){
    size_t skeletonBones=0;
    auto physics=[&](uint32_t qd,const PreparedPhysicsRoot& root,std::span<const PreparedPhysicsStage> stages){
        // Decode the same authenticated serialized skeleton the provider returns,
        // before another provider invocation can invalidate its span.
        bool skeletonValid=!root.sourceSkeleton&&!root.targetSkeleton;
        auto checked=[&](PreparedPhysicsKind kind,uint32_t target){
            const auto bytes=physical(kind,target);
            if(kind==PreparedPhysicsKind::Skeleton){
                SkeletonRigState decoded;
                skeletonValid=target==root.targetSkeleton&&
                    resources.VerifyTarget(kind,root.sourceSkeleton,target,bytes,hash)&&
                    DecodeSkeletonRig(bytes,SkeletonEndian::Little,target,decoded);
                if(skeletonValid)skeletonBones=decoded.bones.size();
            }
            return bytes;
        };
        return resources.VerifyReferences(bank,qd,checked,hash)&&skeletonValid&&rig(qd,root,stages);
    };
    auto modelCheck=[&](uint32_t,uint32_t,const SourceBreakableStage& source,
                        std::span<const GeometryCatalogRecord> rows,uint32_t& native){
        const bool skinned=std::any_of(rows.begin(),rows.end(),[](const auto& g){return g.paletteCount!=0;});
        if(!skinned)return VerifyPreparedModelRecord(owners,source,rows,model,hash,native);
        if(!skeletonBones)return false;
        for(const auto& g:rows){
            if(g.paletteCount>g.palette.size())return false;
            for(size_t j=0;j<g.paletteCount;++j)if(g.palette[j]>=skeletonBones)return false;
        }
        return rigOwners.Verify(source,rows,model,hash,native);
    };
    return ResolvePreparedRelocatedStageWithAnimations(read,object,bank,catalog,geometry,hash,
        physics,modelCheck,animations,output,meshes);
}
}
