#pragma once
#include "eor_allocator_pool_core.h"
#include "eor_shared_anim_lifecycle.h"
#include "eor_shared_anim_acquire_test.h"
#include "eor_anim_object_state_test.h"
#include "eor_anim_source_state_test.h"
#include "eor_anim_track_lifecycle_test.h"
#include "eor_anim_track_init_test.h"
#include "eor_anim_track_cleanup_test.h"
#include "eor_anim_weight_control_test.h"
#include "eor_anim_scratch_list_test.h"
#include "eor_anim_weight_update_test.h"
#include "eor_anim_sample_test.h"
#include "eor_anim_vector_interpolation_test.h"
#include "eor_anim_compressed_header_test.h"
#include "eor_anim_key_decode_test.h"
#include "eor_anim_interval_test.h"
#include "eor_anim_decoder_test.h"
#include "eor_anim_track_policy_test.h"
#include "eor_anim_transform_math_test.h"
#include "eor_anim_events_test.h"
#include "eor_anim_motion_finalize_test.h"
#include "eor_anim_trig_test.h"
#include "eor_anim_accumulation_test.h"
#include "eor_anim_track_sampling_test.h"
#include "eor_resource_references_test.h"
#include "eor_anim_active_walk_test.h"
#include "eor_anim_motion_delta_test.h"
#include "eor_anim_null_resource_blend_test.h"
#include "eor_resource_acquire_test.h"
#include "eor_anim_update_edges_test.h"
#include "eor_anim_update_samples_test.h"
#include "eor_anim_unlinked_end_test.h"
#include "eor_anim_linked_end_test.h"
#include "eor_anim_blend_chain_test.h"
#include "eor_anim_track_update_test.h"
#include "eor_anim_memory_release_test.h"
#include "eor_anim_pool_allocate_test.h"
#include "eor_anim_pool_storage_test.h"
#include "eor_anim_pool_trim_test.h"
#include "eor_anim_pool_metadata_test.h"
#include "eor_anim_pool_manager_test.h"
#include "eor_anim_pool_lifecycle_test.h"
#include "eor_anim_pool_imports_test.h"
#include "eor_anim_native_auxiliary_refs_test.h"
#include "eor_anim_heap_dispatch_test.h"
#include "eor_original_menu_shader_fields_test.h"
#include "eor_original_state_shader_arrays_test.h"
#include "eor_original_event_matrix_test.h"
#include "eor_original_event_lookup_test.h"
#include "eor_original_vm_context_test.h"
#include "eor_original_vm_initialize_test.h"
#include "eor_original_vm_association_nodes_test.h"
#include "eor_original_vm_association_mutation_test.h"
#include "eor_original_vm_association_tree_test.h"
#include "eor_original_vm_association_walk_test.h"
#include "eor_original_vm_typed_values_test.h"
#include "eor_original_vm_value_conversion_test.h"
#include "eor_original_vm_string_storage_test.h"
#include "eor_original_vm_value_mutation_test.h"
#include "eor_original_vm_arena_search_test.h"
#include "eor_original_vm_arena_blocks_test.h"
#include "eor_original_vm_managed_heap_test.h"
#include "eor_original_vm_arena_resize_test.h"
#include "eor_original_vm_heap_backend_test.h"
#include "eor_original_vm_page_range_test.h"
#include "eor_original_vm_descriptor_sort_test.h"
#include "eor_original_vm_pool_sweep_test.h"
#include "eor_original_vm_pool_compat_test.h"
#include "eor_original_vm_pool_lifecycle_test.h"
#include "eor_original_vm_pool_shutdown_test.h"
#include "eor_original_vm_heap_region_test.h"
#include "eor_original_vm_value_heap_test.h"
#include "eor_original_vm_serialized_heap_test.h"
#include "eor_original_vm_integer_value_test.h"
#include "eor_original_vm_numeric_reference_test.h"
#include "eor_original_vm_float_ops_test.h"
#include "eor_original_vm_vector_value_test.h"
#include "eor_original_vm_vector_ops_test.h"
#include "eor_original_vm_reference_ops_test.h"
#include "eor_original_vm_reference_conversion_test.h"
#include "eor_original_vm_formatter_contract_test.h"
#include "eor_original_vm_formatter_stream_test.h"
#include "eor_original_vm_integer_formatter_test.h"
#include "eor_original_vm_decimal_format_test.h"
#include "eor_original_vm_extended_decimal_test.h"
#include "eor_original_vm_finite_decimal_test.h"
#include "eor_original_vm_finite_scale_test.h"
#include "eor_original_vm_fixed_formatter_test.h"
#include "eor_original_vm_resource_reference_test.h"
#include "eor_original_vm_resource_descriptor_test.h"
#include "eor_original_vm_resource_path_test.h"
#include "eor_original_vm_resource_expression_test.h"
#include "eor_original_vm_pointer_list_test.h"
#include "eor_original_vm_expression_dispatch_test.h"
#include "eor_original_vm_instance_reference_test.h"
#include "eor_original_vm_instance_queries_test.h"
#include "eor_original_vm_context_arguments_test.h"
#include "eor_original_vm_context_lookup_test.h"
#include "eor_original_vm_context_registration_test.h"
#include "eor_original_vm_context_leaf_builders_test.h"
#include "eor_original_vm_context_combat_builders_test.h"
#include "eor_original_vm_context_state_builders_test.h"
#include "eor_original_vm_context_wall_chatter_test.h"
#include "eor_original_vm_context_target_builders_test.h"
#include "eor_original_vm_context_distance_builders_test.h"
#include "eor_original_vm_context_action_builders_test.h"
#include "eor_original_vm_context_damage_builders_test.h"
#include "eor_original_vm_context_damage_registry_test.h"
#include "eor_original_vm_context_input_builders_test.h"
#include "eor_original_vm_context_sprint_builders_test.h"
#include "eor_original_vm_context_ground_builders_test.h"
#include "eor_original_vm_context_combat_extra_builders_test.h"
#include "eor_original_vm_context_spatial_builders_test.h"
#include "eor_original_flight_state_test.h"
#include "eor_original_vm_context_xray_builders_test.h"
#include "eor_original_vm_script_lookup_test.h"
#include "eor_original_vm_script_manager_test.h"
#include "eor_original_vm_context_police_builders_test.h"
#include "eor_original_vm_context_police_attack_test.h"
#include "eor_original_vm_context_vapor_builders_test.h"
#include "eor_original_vm_context_vapor_teleport_particle_test.h"
#include "eor_original_vapor_gas_test.h"
#include "eor_original_vapor_teleport_test.h"
#include "eor_original_effect_creation_test.h"
#include "eor_original_effect_attachment_test.h"
#include "eor_original_effect_bounds_test.h"
#include "eor_original_effect_resource_loader_test.h"
#include "eor_original_effect_destruction_test.h"
#include "eor_original_deferred_disposal_test.h"
#include "eor_original_async_disposal_worker_test.h"
#include "eor_original_async_disposal_transport_test.h"
#include "eor_original_async_disposal_commands_test.h"
#include "eor_original_async_disposal_lifecycle_test.h"
#include "eor_original_disposal_resource_services_test.h"
#include "eor_original_disposal_startup_test.h"
#include "eor_original_disposal_producers_test.h"
#include "eor_original_disposal_load_producer_test.h"
#include "eor_original_disposal_special_load_test.h"
#include "eor_original_disposal_archive_stream_test.h"
#include "eor_original_disposal_archive_path_test.h"
#include "eor_original_filesystem_registry_test.h"
#include "eor_original_filesystem_name_storage_test.h"
#include "eor_original_filesystem_stream_factory_test.h"
#include "eor_original_filesystem_stream_io_test.h"
#include "eor_original_filesystem_stream_operations_test.h"
#include "eor_original_filesystem_buffered_read_test.h"
#include "eor_original_filesystem_shared_buffer_test.h"
#include "eor_original_filesystem_shutdown_test.h"
#include "eor_original_filesystem_native_binding_test.h"
#include "eor_original_filesystem_recovered_heap_test.h"
#include "eor_original_dataset_lifecycle_test.h"
#include "eor_original_dataset_entries_test.h"
#include "eor_native_special_request_completion_test.h"
#include "eor_native_special_worker_test.h"
#include "eor_original_effect_attachment_destruction_test.h"
#include "eor_original_world_removal_test.h"
#include "eor_original_object_event_teardown_test.h"
#include "eor_original_object_event_registry_test.h"
#include "eor_original_civilian_constructor_test.h"
#include "eor_original_police_swap_test.h"
#include "eor_original_world_registration_test.h"
#include "eor_original_civilian_resource_command_test.h"
#include "eor_original_civilian_resource_loader_test.h"
#include "eor_original_vm_context_police_swap_test.h"
#include "eor_original_vm_context_flight_builders_test.h"
#include "eor_original_vm_context_hulkbuster_flight_test.h"
#include "eor_original_vm_context_enclave_flight_test.h"
#include "eor_original_vm_context_run_builders_test.h"
#include "eor_original_effect_scheduler_test.h"
#include "eor_original_effect_consumer_test.h"
#include "eor_original_effect_start_consumer_test.h"
#include "eor_original_effect_detached_start_test.h"
#include "eor_original_vm_instance_copy_test.h"
#include "eor_original_vm_instance_archive_test.h"
#include "eor_original_owner_registry_test.h"
#include "eor_original_owner_registry_guarded_test.h"
#include "eor_anim_owner_update_test.h"
#include "eor_anim_connected_update_test.h"
#include <array>
#include <cassert>
#include <map>
#include <vector>

inline void TestOriginalOwnership() {
  TestOriginalSharedAnimationAcquire();
  TestOriginalAnimationObjectState();
  TestOriginalAnimationSourceState();
  TestOriginalAnimationTrackLifecycle();
  TestOriginalAnimationTrackInit();
  TestOriginalAnimationTrackCleanup();
  TestOriginalAnimationWeightControl();
  TestOriginalAnimationScratchList();
  TestOriginalAnimationWeightUpdate();
  TestOriginalAnimationSamples();
  TestOriginalAnimationVectorInterpolation();
  TestOriginalAnimationCompressedHeader();
  TestOriginalAnimationKeyDecode();
  TestOriginalAnimationInterval();
  TestOriginalAnimationDecoders();
  TestOriginalAnimationTrackPolicy();
  TestOriginalAnimationTransformMath();
  TestOriginalAnimationEvents();
  TestOriginalAnimationMotionFinalize();
  TestOriginalAnimationTrig();
  TestOriginalAnimationAccumulation();
  TestOriginalAnimationTrackSampling();
  TestOriginalResourceReferences();
  TestOriginalAnimationActiveWalk();
  TestOriginalAnimationMotionDelta();
  TestOriginalNullResourceBlend();
  TestOriginalResourceAcquire();
  TestOriginalAnimationUpdateEdges();
  TestOriginalAnimationUpdateSamples();
  TestOriginalAnimationRangeDispatch();
  TestOriginalAnimationUnlinkedEnd();
  TestOriginalAnimationLinkedEnd();
  TestOriginalAnimationBlendChain();
  TestOriginalAnimationTrackUpdate();
  TestOriginalAnimationMemoryRelease();
  TestOriginalAnimationPoolAllocate();
  TestOriginalAnimationPoolStorage();
  TestOriginalAnimationPoolTrim();
  TestOriginalAnimationPoolMetadata();
  TestOriginalAnimationPoolManager();
  TestOriginalAnimationPoolLifecycle();
  TestOriginalAnimationPoolImports();
  TestNativeAnimationAuxiliaryReferences();
  TestOriginalAnimationHeapDispatch();
  TestOriginalMenuShaderFields();
  TestOriginalStateShaderArrays();
  TestOriginalEventMatrices();
  TestOriginalEventLookupLifetime();
  TestOriginalVmContext();
  TestOriginalVmInitialization();
  TestOriginalVmAssociationNodes();
  TestOriginalVmAssociationMutation();
  TestOriginalVmAssociationTrees();
  TestOriginalVmAssociationWalk();
  TestOriginalVmTypedValues();
  TestOriginalVmValueConversion();
  TestOriginalVmStringStorage();
  TestOriginalVmValueMutation();
  TestOriginalVmArenaSearch();
  TestOriginalVmArenaBlocks();
  TestOriginalVmManagedHeap();
  TestOriginalVmArenaResize();
  TestOriginalVmHeapArenaBackend();
  TestOriginalVmPageRange();
  TestOriginalVmDescriptorSort();
  TestOriginalVmPoolSweep();
  TestOriginalVmPoolCompatibility();
  TestOriginalVmPoolLifecycle();
  TestOriginalVmPoolShutdown();
  TestOriginalVmHeapRegion();
  TestOriginalVmValueHeap();
  TestOriginalVmSerializedHeap();
  TestOriginalVmIntegerValue();
  TestOriginalVmNumericReference();
  TestOriginalVmFloatOps();
  TestOriginalVmVectorValue();
  TestOriginalVmVectorOps();
  TestOriginalVmReferenceOps();
  TestOriginalVmReferenceConversion();
  TestOriginalVmFormatterContract();
  TestOriginalVmFormatterStream();
  TestOriginalVmIntegerFormatter();
  TestOriginalVmDecimalFormat();
  TestOriginalVmExtendedDecimal();
  TestOriginalVmFiniteDecimal();
  TestOriginalVmFiniteScale();
  TestOriginalVmFixedFormatter();
  TestOriginalVmResourceReference();
  TestOriginalVmResourceDescriptor();
  TestOriginalVmResourcePath();
  TestOriginalVmResourceExpression();
  TestOriginalVmPointerList();
  TestOriginalVmExpressionDispatch();
  TestOriginalVmInstanceReference();
  TestOriginalVmInstanceQueries();
  TestOriginalVmContextArguments();
  TestOriginalVmContextLookup();
  TestOriginalVmContextRegistration();
  TestOriginalVmContextLeafBuilders();
  TestOriginalVmContextCombatBuilders();
  TestOriginalVmContextStateBuilders();
  TestOriginalVmContextWallChatter();
  TestOriginalVmContextTargetBuilders();
  TestOriginalVmContextDistanceBuilders();
  TestOriginalVmContextActionBuilders();
  TestOriginalVmContextDamageBuilders();
  TestOriginalVmContextDamageRegistry();
  TestOriginalVmContextInputBuilders();
  TestOriginalVmContextSprintBuilders();
  TestOriginalVmContextGroundBuilders();
  TestOriginalVmContextCombatExtraBuilders();
  TestOriginalVmContextSpatialBuilders();
  TestOriginalFlightState();
  TestOriginalVmContextXrayBuilders();
  TestOriginalVmScriptLookup();
  TestOriginalVmScriptManager();
  TestOriginalVmContextPoliceTurn();
  TestOriginalVmContextPoliceAttack();
  TestOriginalVmContextVaporDizzy();
  TestOriginalVmContextVaporTeleportParticle();
  TestOriginalVaporGas();
  TestOriginalVmContextVaporTeleport();
  TestOriginalEffectCreation();
  TestOriginalEffectCreation<true>();
  TestOriginalEffectAttachment();
  TestOriginalEffectBounds();
  TestOriginalEffectResourceLoader();
  TestOriginalEffectDestruction();
  TestOriginalEffectDestruction<true>();
  TestOriginalEffectDestruction<true,true>();
  TestOriginalEffectDestruction<true,true,true>();
  TestOriginalEffectDestruction<true,true,true,true>();
  TestOriginalDeferredDisposal();
  TestOriginalAsyncDisposalWorker();
  TestOriginalAsyncDisposalTransport();
  TestOriginalAsyncDisposalCommands();
  TestOriginalAsyncDisposalLifecycle();
  TestOriginalDisposalResourceServices();
  TestOriginalDisposalThreadServices();
  TestOriginalDisposalStartup();
  TestOriginalDisposalProducers();
  TestOriginalDisposalLoadProducer();
  TestOriginalDisposalSpecialLoad();
  TestOriginalDisposalArchiveStreams();
  TestOriginalDisposalArchivePaths();
  TestOriginalDisposalFileSystem();
  TestOriginalFileSystemRegistry();
  TestOriginalFileSystemNameStorage();
  TestOriginalFileSystemStreamFactories();
  TestOriginalFileSystemStreamIo();
  TestOriginalFileSystemStreamOperations();
  TestOriginalFileSystemRealTemporaryIo();
  TestOriginalBufferedFileRead();
  TestOriginalSharedFileBuffer();
  TestOriginalFileSystemShutdown();
  TestOriginalNativeFileSystemBinding();
  TestOriginalNativeFileSystemRecoveredHeap();
  TestOriginalDatasetLifecycle();
  TestOriginalDatasetEntryDecoder();
  TestNativeSpecialRequestCompletion();
  TestNativeSpecialGuardedPublication();
  TestNativeSpecialWorker();
  TestOriginalEffectAttachmentDestruction();
  TestOriginalWorldRemoval();
  TestOriginalObjectEventTeardown();
  TestOriginalObjectEventRegistry();
  TestOriginalCivilianConstructor();
  TestOriginalPoliceSwap();
  TestOriginalWorldRegistration();
  TestOriginalCivilianResourceCommand();
  TestOriginalCivilianResourceLoader();
  TestOriginalVmContextPoliceSwap();
  TestOriginalVmContextEnclaveLeaderFlight();
  TestOriginalVmContextHulkBusterFlight();
  TestOriginalVmContextEnclaveFlight();
  TestOriginalVmContextRun();
  TestOriginalEffectScheduler();
  TestOriginalEffectConsumer();
  TestOriginalEffectStartConsumer();
  TestOriginalEffectDetachedStart();
  TestOriginalVmInstanceCopy();
  TestOriginalVmInstanceArchive();
  TestOriginalOwnerRegistry();
  TestOriginalOwnerRegistryGuarded();
  TestOriginalAnimationOwnerUpdate();
  TestOriginalAnimationConnectedUpdate();
  using namespace hulk::eor;
  using namespace shared_anim;
  using Event=std::array<std::uintptr_t,4>;
  struct Ops {
    std::array<FirstPayload,8> first{};
    std::array<SecondPayload,8> second{};
    std::vector<Event> events;
    FirstPayload& First(std::uint32_t h){return first.at(h);}
    SecondPayload& Second(std::uint32_t h){return second.at(h);}
    void Destroy(std::uintptr_t o,unsigned f){events.push_back({1,o,f,0});}
    void ReleasePayload(unsigned h,unsigned s,unsigned b){events.push_back({2,h,s,b});}
    void ReleaseNode(ordered_table::InsertNode& n,unsigned s,unsigned b) noexcept {events.push_back({3,n.value,s,b});}
    void ReleaseAux(std::uintptr_t o){events.push_back({4,o,0,0});}
  } ops;
  ops.events.reserve(32);
  Lifecycle m;
  std::array<ordered_table::InsertNode,8> n{};
  ops.first[1]={11,2};ops.first[2]={22,1};ops.first[3]={0,0};
  m.first.Insert(n[0],10,1);m.first.Insert(n[1],20,2);
  m.first.Insert(n[2],15,0);m.first.Insert(n[3],30,3);
  using R=Lifecycle::ReleaseResult;
  assert(m.Release(9,11,ops)==R::NotFound);
  assert(m.Release(10,11,ops)==R::Retained && ops.first[1].references==1);
  assert(m.Release(10,22,ops)==R::Destroyed); // scans beyond key
  assert((ops.events==std::vector<Event>{{1,22,1,0},{2,2,40,40},{3,2,28,28}}));
  assert(m.Release(30,0,ops)==R::Retained && ops.first[3].references==0xffffffffu);
  m.first.Erase(n[2]); // destructor precondition: non-null payload
  ops.events.clear();ops.second[4]={41,0};ops.second[5]={51,52};
  m.second.Insert(n[4],1,4);m.second.Insert(n[5],2,5);
  m.ClearSecondPayloads(ops);
  assert((ops.events==std::vector<Event>{{4,41,0,0},{4,0,0,0},{2,4,16,16},{4,51,0,0},{4,52,0,0},{2,5,16,16},{3,5,28,28},{3,4,28,28}}));
  assert(!m.second.head && !m.second.root);
  ops.events.clear();m.second.Insert(n[6],7,6);
  m.DestroyTables(ops);
  assert((ops.events==std::vector<Event>{{1,11,1,0},{2,1,40,40},{2,3,40,40},{3,3,28,28},{3,1,28,28},{3,6,28,28}}));
  assert(!m.first.root && !m.second.root && !m.first.head && !m.second.head);
  m.DestroyTables(ops);

  struct Backend {
    std::array<allocator::PoolRecord,16> records{};
    unsigned used=0,fail=0,reclaims=0,destroyed=0;
    std::uint32_t next=0x10000;
    std::map<std::uint32_t,std::uint32_t> words;
    std::vector<std::uint32_t> sizes,freed;
    std::uint32_t Allocate(std::uint32_t size,unsigned align){
      assert(align==16);sizes.push_back(size);if(fail){--fail;return 0;}
      const auto p=next;next+=((size+4095u)/4096u)*4096u;return p;
    }
    std::uint32_t ReadWord(std::uint32_t p){return words.at(p);}
    void WriteWord(std::uint32_t p,std::uint32_t v){words[p]=v;}
    allocator::PoolRecord* NewRecord(){return &records.at(used++);}
    void Free(std::uint32_t p){freed.push_back(p);}
    void DestroyRecord(allocator::PoolRecord*){++destroyed;}
    void TrimRecords(){++reclaims;}
  } b;
  allocator::Router router;
  auto a=router.Acquire(28,28,b);auto c=router.Acquire(28,28,b);
  assert(a==0x10000+4096-146*28 && c==a+28);
  assert(router.cached->pool.live==2 && router.count==1 && b.used==1);
  router.Release(a,28,28,b);assert(router.Acquire(28,12,b)==a); // size-only cache
  auto d=router.Acquire(40,40,b);assert(d==0x11000+4096-102*40);
  assert(router.count==2);router.Release(c,28,28,b);assert(router.cached_size==28);
  assert(router.Acquire(28,28,b)==c);
  auto e=router.Acquire(1,1,b);assert(e==0x12008 && router.cached->pool.stride==4);
  b.fail=1;auto f=router.Acquire(2045,3,b);assert(f==0x13000 && b.reclaims==1);
  router.Release(f,2045,3,b);assert(router.Acquire(2045,3,b)==f);
  b.fail=2;assert(router.Acquire(2048,4,b)==0 && b.reclaims==2);
  const auto count=router.count;router.Release(0,0,0,b);assert(router.count==count);
  assert(b.destroyed==0);
  router.Release(e,1,1,b);
  (void)router.Acquire(28,28,b);router.Reclaim(b);
  assert(!router.Find(1,1) && b.destroyed==2 && router.count==count-2);
  assert((b.freed==std::vector<std::uint32_t>{0x12000}));
  // Verify partial slab survives trim; fully free slab is returned.
  allocator::Pool p;p.stride=2044;
  auto p0=p.Acquire(b),p1=p.Acquire(b),p2=p.Acquire(b);
  assert(p0+2044==p1 && p.live==3);
  p.Release(p0,b);p.Release(p1,b);p.Trim(b);
  assert(p.live==1 && p.pages && p.Acquire(b)==p2+2044);
  p.Release(p2,b);p.Release(p2+2044,b);p.Trim(b);
  assert(!p.pages && !p.free_head && !p.live);
  allocator::Pool big;big.stride=2045;
  auto z=big.Acquire(b);big.Release(z,b);big.Trim(b);
  assert(!big.free_head && !big.live && b.freed.back()==z);
}
