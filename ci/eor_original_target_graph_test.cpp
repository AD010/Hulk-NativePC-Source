#include "../native_port/src/eor_diligent_scene_targets.h"
#include "../native_port/src/eor_qa_rejected_frame.h"
#include "../native_port/src/eor_original_surface_epochs.h"
#include "../native_port/src/eor_original_pipeline_state_key.h"
#include <sstream>
#include <iostream>
#undef NDEBUG
#include <cassert>
#include <memory>
#include <string_view>
using namespace hulk::eor;
using namespace hulk::eor::xdk;
static_assert(gpu::NativeColorFormatFromXenos(0u)==gpu::NativeColorFormat::Rgba8);
static_assert(gpu::NativeColorFormatFromXenos(1u)==gpu::NativeColorFormat::GammaRgba16Unorm);
static_assert(gpu::NativeColorFormatFromXenos(7u)==gpu::NativeColorFormat::Rgba16Float);
static_assert(gpu::NativeColorFormatFromXenos(2u)==gpu::NativeColorFormat::Unknown);
static_assert(gpu::XenosColorEncodingFromNative(gpu::NativeColorFormat::GammaRgba16Unorm)==1u);
static_assert(gpu::NativeResolvedColorFormat(gpu::NativeColorFormat::GammaRgba16Unorm)==
              gpu::NativeColorFormat::Rgba8);
static_assert(gpu::NativeResolvedColorFormat(gpu::NativeColorFormat::Rgba16Float)==
              gpu::NativeColorFormat::Rgba16Float);
namespace {
OriginalVsMatrices State(uint32_t target,uint32_t width,uint32_t height) {
  OriginalVsMatrices s{};
  s.original_guest_device=1;s.original_rt0_guest_object=target;
  s.original_color_extent=OriginalSurfaceExtent{width,height};
  s.raster=OriginalRasterWindow{0,0,float(width),float(height),0,1,false,{}};
  return s;
}
OriginalXdkFixedGraphicsState Fixed(uint32_t width) {
  OriginalXdkFixedGraphicsState s{};
  s.original_guest_device=1;
  s.original_register_values[0]=width; // 0x2000: pitch, single sample
  s.original_register_values[16+4]=15; // 0x2104: RT0 color mask
  return s;
}
RawCommand Clear(uint32_t target,uint32_t width,uint32_t height) {
  RawCommand c{CommandKind::ClearF,0x82888C40u,0x8263A008u,{1,1,0,0x1000}};
  c.captured_clear=OriginalXdkClearF{};
  c.captured_clear->flags=1;c.captured_clear->has_color=true;
  c.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(State(target,width,height));
  c.captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(Fixed(width));
  return c;
}
Frame Source() {
  FrameCapture f;
  f.RecordCommand(RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,2}});
  f.RecordCommand(Clear(2,320,180));
  f.RecordCommand(RawCommand{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,0,0,3}});
  f.RecordCommand(RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,4}});
  f.RecordCommand(Clear(4,1280,720));
  RawDraw draw{Kind::DrawIndexedVertices,0x8288E318u,0x826676A8u,{1,4,0,0,3}};
  draw.observed_vs_matrices=State(4,1280,720);
  auto constants=std::make_shared<OriginalShaderRegisters>();
  constants->fixed_graphics_state=Fixed(1280);
  draw.observed_shader_constants=constants;
  f.Record(draw);
  f.RecordCommand(RawCommand{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,0,0,5}});
  f.RecordCommand(RawCommand{CommandKind::Present,0x82880778u,0x8263A018u,{1,5}});
  return f.Finish();
}
}
int main() {
  {
    // The PSO consumes the actual native attachment grid on every Draw,
    // not just on a newly compiled variant. Use logical owners independent
    // of the console pitch/tile fields, including a depth-only pass.
    const auto host=native::PlanFrame({{2561,1601},{1280,720},true,true,true,1u});
    uint32_t cases=0;
    for(uint32_t samples:{1u,2u,4u})for(uint32_t count=0;count<=4u;++count)
      for(uint32_t encoding:{0u,1u}) {
        gpu::OriginalNativeTargetGraph g;
        auto live=State(count?4u:0u,1280,720);
        live.original_vs_guest_object=0x100u;
        live.original_color_attachments.emplace();
        if(!count)live.original_color_extent.reset();
        live.original_depth_guest_object=32u;
        live.original_depth_extent=OriginalSurfaceExtent{1280,720};
        live.original_depth_description=OriginalSurfaceObject{32u,{1280,720},samples,0u,encoding};
        g.depths={32u};g.extents[32u]={1280,720};g.sample_counts[32u]=samples;
        if(encoding)g.float24_depth_owners.insert(32u);
        for(uint32_t slot=0;slot<count;++slot) {
          const uint32_t owner=4u+4u*slot;
          // Exercise the three physically distinct original Xenos color
          // layouts across simultaneous attachments, especially format 1:
          // linear RGBA16_UNORM working storage for PWL gamma.
          constexpr uint32_t color_formats[]={0u,1u,7u};
          const uint32_t color=color_formats[slot%3u];
          g.colors.push_back(owner);g.extents[owner]={1280,720};g.sample_counts[owner]=samples;
          g.color_formats[owner]=gpu::NativeColorFormatFromXenos(color);
          (*live.original_color_attachments)[slot]={owner,OriginalSurfaceExtent{1280,720},
              OriginalSurfaceObject{owner,{1280,720},samples,color,0u}};
        }
        assert(gpu::PlanOriginalNativePipelineSamples(g,live,count)==samples);
        assert(gpu::PlanOriginalNativePipelineSamples(g,live,count,&host)==samples);
        auto fixed=Fixed(1280u);
        for(uint32_t code=0;code<4u;++code) {
          fixed.original_register_values[0]=0xfff00000u|(code<<16u); // unrelated placement bits
          const auto proof=OriginalPipelineSamples(fixed,samples);
          assert(bool(proof)==(samples==(1u<<code)));
          if(proof)assert(*proof==samples);
          const auto legacy=OriginalPipelineSamples(fixed);
          assert(bool(legacy)==(code<3u));
          if(legacy)assert(*legacy==(1u<<code));
          ++cases;
        }
        auto bad=live;
        bad.original_depth_description->depth_encoding^=1u;
        assert(!gpu::PlanOriginalNativePipelineSamples(g,bad,count,&host));
        bad=live;
        bad.original_depth_extent->width--;
        assert(!gpu::PlanOriginalNativePipelineSamples(g,bad,count,&host));
        if(count) {
          bad=live;
          (*bad.original_color_attachments)[count-1u].description->color_encoding^=1u;
          assert(!gpu::PlanOriginalNativePipelineSamples(g,bad,count,&host));
          bad=live;
          (*bad.original_color_attachments)[count-1u].description->samples=8u;
          assert(!gpu::PlanOriginalNativePipelineSamples(g,bad,count,&host));
          auto missing=g;
          missing.sample_counts.erase(4u+4u*(count-1u));
          assert(!gpu::PlanOriginalNativePipelineSamples(missing,live,count,&host));
          if(count>1u) {
            auto incompatible=g;
            incompatible.sample_counts[8u]=samples==1u?2u:1u;
            assert(!gpu::PlanOriginalNativePipelineSamples(incompatible,live,count,&host));
          }
        }
      }
    assert(cases==120u);
    // Equal guest extents and sample counts do NOT imply equal host
    // extents at nonuniform output scale. Both simultaneous attachments
    // must belong to the same physical native sample grid.
    gpu::OriginalNativeTargetGraph g;
    g.colors={4u,8u};g.depths={12u};
    for(auto owner:{4u,8u,12u}) {g.extents[owner]={640,360};g.sample_counts[owner]=4u;}
    g.color_formats={{4u,gpu::NativeColorFormat::Rgba8},{8u,gpu::NativeColorFormat::Rgba8}};
    auto live=State(4u,640,360);live.original_depth_guest_object=12u;
    live.original_depth_extent=OriginalSurfaceExtent{640,360};live.original_color_attachments.emplace();
    (*live.original_color_attachments)[0]={4u,live.original_color_extent};
    (*live.original_color_attachments)[1]={8u,live.original_color_extent};
    g.native_sample_grid_owners={4u,12u};
    assert(gpu::PlanOriginalNativePipelineSamples(g,live,2u)==4u);
    assert(!gpu::PlanOriginalNativePipelineSamples(g,live,2u,&host));
    g.native_sample_grid_owners.insert(8u);
    assert(gpu::PlanOriginalNativePipelineSamples(g,live,2u,&host)==4u);
    g.native_sample_grid_owners.erase(12u);
    assert(!gpu::PlanOriginalNativePipelineSamples(g,live,2u,&host));
    std::cout<<"Native PSO attachment grid: 120 source sample comparisons, MRT/DSV and odd host extents PASS\n";
  }
  {
    // Prior private #306 clear at 1280x720, followed by shadow work.
    // #405 identifies an early Resolve of the 640x360 4x wrapper with
    // the same base 0x400. Synthetic chronology, not a claimed #405
    // command dump. Exercise the actual importer in both grid directions.
    constexpr uint32_t dev=0x40002880,old=0x7024fd20,next=0x82e78c74,
        ds=0x82e78c44,shadow=0x7024e490,destination=0xf5a6e000,front=0xe2f3c000;
    const auto command=[&](CommandKind k,uint32_t a=0,uint32_t b=0,uint32_t c=0) {
      RawCommand cmd{};cmd.kind=k;cmd.gpr={dev,a,b,c};return cmd;
    };
    const auto live=[&](uint32_t color,uint32_t w,uint32_t h,uint32_t depth=0u) {
      auto l=State(color,w,h);l.original_guest_device=dev;l.original_depth_guest_object=depth;
      l.original_color_attachments.emplace();
      if(color)(*l.original_color_attachments)[0]={color,l.original_color_extent};
      else l.original_color_extent.reset();
      if(depth)l.original_depth_extent=OriginalSurfaceExtent{w,h};
      return l;
    };
    const auto fixed=[&](uint32_t surface,uint32_t c,uint32_t d=0u) {
      auto f=Fixed(surface);f.original_guest_device=dev;
      f.original_register_values[1]=c;f.original_register_values[2]=d;return f;
    };
    const auto clear=[&](const OriginalVsMatrices& l,const OriginalXdkFixedGraphicsState& f,uint32_t flags) {
      auto c=command(CommandKind::ClearF,flags);c.captured_clear.emplace();
      c.captured_clear->flags=flags;c.captured_clear->has_color=(flags&1u)!=0;
      c.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(l);
      c.captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(f);
      return c;
    };
    const auto resolve=[&](const OriginalVsMatrices& l,const OriginalXdkFixedGraphicsState& f) {
      auto c=command(CommandKind::Resolve,0,0,destination);
      c.captured_resolve_color_owner=l.original_rt0_guest_object;
      c.captured_resolve_targets=std::make_shared<const OriginalVsMatrices>(l);
      c.captured_resolve_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(f);return c;
    };
    const std::map<uint32_t,uint32_t> expected{{next,old}};
    const auto plan=[&](const Frame& f) {
      return gpu::ImportOriginalSampleHandoffs(f,dev,{old,next},{shadow,ds},
          [&](uint32_t id){return id==old||id==next;});
    };
    constexpr gpu::NativeUniformClearColor clear_rgba{.125f,.25f,.75f,.5f};
    for(bool reverse:{false,true})for(unsigned mode=0;mode<42;++mode) {
      Frame f;
      const auto w=reverse?640u:1280u,h=reverse?360u:720u;
      const auto nw=reverse?1280u:640u,nh=reverse?720u:360u;
      const auto a=(reverse?0xa020000u:0x14000000u)|w;
      const auto b=(reverse?0x14000000u:0xa020000u)|nw;
      f.commands={command(CommandKind::SetRenderTarget,0,old),
        clear(live(old,w,h),fixed(a,0x400),1),
        command(CommandKind::SetRenderTarget),
        command(CommandKind::SetDepthStencilSurface,shadow),
        clear(live(0,1024,1024,shadow),fixed(0x10000410,0x400),0x30),
        command(CommandKind::SetRenderTarget,0,next),
        command(CommandKind::SetDepthStencilSurface,ds),
        clear(live(next,nw,nh,ds),fixed(b,0x400),0x30),
        resolve(live(next,nw,nh,ds),fixed(b,0x400)),
        command(CommandKind::Present,front)};
      auto& c=f.commands;
      c[1].captured_clear->color=clear_rgba;
      auto previous=*c[1].captured_clear_fixed;
      auto depth=*c[4].captured_clear_fixed;
      auto target=*c[8].captured_resolve_fixed;
      switch(mode) {
        case 1:c[1].captured_clear->has_rect=true;c[1].captured_clear->rect={0,0,16,16};break;
        case 2:c[1].captured_clear.reset();break;
        case 3:depth.original_register_values[2]=0x400;
          c[4].captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(depth);break;
        case 4:c[4].captured_clear_fixed.reset();break;
        case 5:target.original_register_values[1]=0x401;
          c[8].captured_resolve_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(target);break;
        case 6:target.original_register_values[0]+=80;
          c[8].captured_resolve_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(target);break;
        case 7:c[8].captured_resolve_color_owner=old;break;
        case 8:c[8].gpr[3]=front;break;
        case 9:c[8].gpr[2]=1;break;
        case 10:c[8].gpr[4]=1;break;
        case 11:c.insert(c.begin(),command(CommandKind::SetRenderTarget,0,next));break;
        case 12:c[5]=command(CommandKind::SetRenderTarget);break;
        case 13:c.insert(c.end()-1,command(CommandKind::SetRenderTarget,0,old));break;
        case 14:previous.original_register_values[1]|=7u<<16u;
          c[1].captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(previous);break;
        case 15:c[1].captured_clear->color[0]=std::bit_cast<float>(0x7fc00000u);break;
        case 16:c[1].captured_clear->has_rect=true;
          c[1].captured_clear->rect={0,0,int32_t(w),int32_t(h)};break;
        case 17:c[7].captured_clear_fixed.reset();break;
        case 18:{auto v=*c[7].captured_clear_fixed;v.original_register_values[2]=0x400;
          c[7].captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(v);break;}
        case 19:{auto l=*c[8].captured_resolve_targets;
          (*l.original_color_attachments)[1]={12,l.original_color_extent};
          c[8].captured_resolve_targets=std::make_shared<const OriginalVsMatrices>(l);break;}
        case 20:c[4].gpr[0]=dev+4;break;
        case 21:c[7].captured_clear->flags=1;c[7].captured_clear->has_color=true;break;
        // A captured terminal Resolve seals the current frame. A future
        // bind of the old owner is not a use in the current frame.
        case 22:case 23:case 24:case 25:{
          auto terminal=resolve(live(next,nw,nh,ds),fixed(b,0x400));
          terminal.gpr[3]=front;
          if(mode==25)terminal.captured_resolve_fixed.reset();
          if(mode==23)c.insert(c.end()-1,command(CommandKind::SetRenderTarget,0,old));
          c.insert(c.end()-1,terminal);
          if(mode!=23)c.insert(c.end()-1,command(CommandKind::SetRenderTarget,0,old));
          if(mode==24)c.insert(c.end()-1,clear(live(old,w,h),fixed(a,0x400),1));
          break;}
        // #406: Draws between the new binding and the color Resolve.
        // Synthetic snapshots test initial contents, not mesh/shader ABI.
        case 26:case 27:case 28:case 29:case 30:case 31:case 32:case 33:case 34:
        case 35:case 36:case 37:case 38:case 39:{
          const auto add_draw=[&](unsigned variant) {
            RawDraw draw{Kind::DrawIndexedVertices,0x8288E318u,0x826676A8u,{dev,4,0,0,3}};
            draw.observed_vs_matrices=live(next,nw,nh,ds);
            auto regs=std::make_shared<OriginalShaderRegisters>();
            regs->fixed_graphics_state=fixed(b,0x400);
            auto& state=*regs->fixed_graphics_state;
            state.original_register_values[16+4]=variant==30u?0xffu:0xfu;
            // kRegisterBases[3] = 0x2200; preceding banks: 16,21,5.
            state.original_register_values[16+21+5]=0x700736u;
            assert(state.ReadOriginalXenosRegister(0x2200u)==0x700736u);
            if(variant==27u)state.original_register_values[0]+=80u;
            if(variant==28u)state.original_register_values[2]=0x400u;
            if(variant!=29u)draw.observed_shader_constants=regs;
            auto event=command(CommandKind::DrawIndexedVertices,4u);
            event.draw_ordinal=static_cast<uint32_t>(f.calls.size());
            f.calls.push_back(std::move(draw));
            c.insert(c.end()-2,event);
          };
          add_draw(mode>=31u?26u:mode);
          if(mode==31u)add_draw(27u);
          if(mode==32u)c.insert(c.end()-2,command(CommandKind::SetRenderTarget,0,next));
          if(mode==33u)c.insert(c.end()-2,clear(live(next,nw,nh,ds),fixed(b,0x400),1));
          if(mode>=34u)for(unsigned j=0;j<7u;++j)add_draw(26u);
          if(mode>=35u) {
            // Reconstruct the first 18 command kinds, owner IDs, LR and
            // relevant RB state from #406 frame 1320. The frame suffix,
            // shaders, device identity and reverse direction are synthetic.
            // In particular there is NO intervening shadow Clear in that log.
            c.erase(c.begin()+3,c.begin()+7);
            c.insert(c.begin()+3,{
                command(CommandKind::SetDepthStencilSurface),
                command(CommandKind::SetDepthStencilSurface,ds),
                command(CommandKind::SetRenderTarget),
                command(CommandKind::SetRenderTarget,0,next)});
            c.insert(c.begin(),command(CommandKind::SetRenderTarget));
            constexpr std::array<uint32_t,18> source_lr{
              0x8263B36Cu,0x8263B180u,0x82888DDCu,0x8263B1B8u,
              0x8263BD40u,0x8263BD84u,0x8263BCC4u,0x8263BD14u,0x8263BC2Cu,
              0x826676A8u,0x826676A8u,0x826676A8u,0x826676A8u,
              0x826676A8u,0x826676A8u,0x826676A8u,0x826676A8u,0x8263BF50u};
            assert(c.size()==19u && c[17].kind==CommandKind::Resolve);
            for(size_t pos=0;pos<source_lr.size();++pos)c[pos].lr=source_lr[pos];
            const auto exact_fixed=[&](uint32_t surface,uint32_t depth_control,uint32_t depth_info=0u) {
              auto captured=fixed(surface,0x400u,depth_info);
              captured.original_register_values[16u+4u]=0xfu;
              captured.original_register_values[16u+21u+5u]=depth_control;
              return std::make_shared<const OriginalXdkFixedGraphicsState>(captured);
            };
            c[2].captured_clear_fixed=exact_fixed(a,0x700734u);
            c[8].captured_clear_fixed=exact_fixed(b,0x700736u,mode==36u?0x400u:0u);
            c[17].captured_resolve_fixed=exact_fixed(b,0x700736u);
            if(mode==37u)c.insert(c.end()-2,command(CommandKind::SetRenderTarget,0,old));
            if(mode==38u)f.calls[4].observed_shader_constants.reset();
            if(mode==39u) {
              // Synthetic valid terminal Resolve and next-frame rebind.
              auto tail=resolve(live(next,nw,nh,ds),fixed(b,0x400));
              tail.gpr[3]=front;
              c.insert(c.end()-1,tail);
              c.insert(c.end()-1,command(CommandKind::SetRenderTarget,0,old));
            }
          }
          break;}
        // Out-of-range finite color keeps the generic transfer, while
        // the last complete Clear must supply its own exact new value.
        case 40:c[1].captured_clear->color[0]=2.f;break;
        case 41:{
          auto last=c[1];last.captured_clear->color[0]=.875f;
          c.insert(c.begin()+2,last);break;}
        default:break;
      }
      const auto p=plan(f);
      assert(p.depth.empty());
      if(mode==0u || mode==16u || mode==22u || mode==26u || mode==34u ||
         mode==35u || mode==39u || mode==40u || mode==41u)assert(p.color==expected);
      else assert(p.color.empty());
      if(p.color.empty() || mode==40u)assert(p.uniform_color.empty());
      else {
        auto expected_color=clear_rgba;
        if(mode==41u)expected_color[0]=.875f;
        assert(p.uniform_color.size()==1u && p.uniform_color.at(next)==expected_color);
      }
      if(mode==39u) {
        // Run the complete production planner on #406's logged transition,
        // including eight real-shape Draw snapshots and the terminal Resolve.
        // This verifies that the imported source Clear actually initializes
        // the new native color owner before the replay Resolve gate.
        auto production=f;
        production.sequence=1u;
        for(auto& event:production.commands) {
          if(event.draw_ordinal!=UINT32_MAX) {
            assert(event.draw_ordinal<production.calls.size());
            const auto& draw=production.calls[event.draw_ordinal];
            event.function=draw.function;
            event.lr=draw.lr;
            event.gpr=draw.gpr;
            continue;
          }
          switch(event.kind) {
            case CommandKind::SetRenderTarget:event.function=0x8287F2C0u;break;
            case CommandKind::SetDepthStencilSurface:event.function=0x8287F628u;break;
            case CommandKind::ClearF:event.function=0x82888C40u;break;
            case CommandKind::Resolve:event.function=0x828897F8u;break;
            case CommandKind::Present:event.function=0x82880778u;break;
            default:assert(false);break;
          }
        }
        // The planner requires the actual captured RB_COLOR_CONTROL word;
        // the fixture's depth/blend state is otherwise the exact #406 witness.
        for(auto& draw:production.calls) {
          assert(draw.observed_shader_constants &&
                 draw.observed_shader_constants->fixed_graphics_state);
          auto registers=std::make_shared<OriginalShaderRegisters>(
              *draw.observed_shader_constants);
          registers->fixed_graphics_state->original_register_values[16u+21u+5u+2u]=0u;
          draw.observed_shader_constants=std::move(registers);
        }
        const char* rejection=nullptr;
        gpu::OriginalTargetFailureWitness witness{};
        const auto complete=gpu::PlanOriginalNativeTargets(
            production,nw,nh,&rejection,nullptr,&witness);
        if(!complete)
          std::cerr<<"#406 production target planner rejected: "
                   <<(rejection?rejection:"unknown")<<" phase="<<witness.phase
                   <<" command="<<witness.command<<" rt0=0x"<<std::hex<<witness.rt0
                   <<" depth=0x"<<witness.depth<<std::dec<<"\\n";
        assert(complete);
        const auto& graph=complete->format.original_graph;
        assert(graph.color_sample_relayouts.contains(next));
        assert(graph.color_sample_relayouts.at(next)==old);
        assert(graph.uniform_color_relayouts.contains(next));
        assert(graph.uniform_color_relayouts.at(next)==clear_rgba);
      }
      if(mode==0u) {
        std::map<uint32_t,uint32_t> existing{{99u,old}};
        const auto before=existing;
        std::map<uint32_t,gpu::NativeUniformClearColor> uniform;
        gpu::ImportOriginalClearColorHandoffs(f,dev,{old,next},
            [&](uint32_t id){return id==old||id==next;},existing,&uniform);
        assert(existing==before && uniform.empty());
      }
    }
  }
  {
    // Actual snapshot selection depends on the selected object, not an
    // unused MRT's format or stale blend/write-mask state.
    for(uint32_t slot=0;slot<4u;++slot)for(uint32_t samples:{1u,2u,4u})for(uint32_t encoding:{0u,7u}) {
      auto live=State(4u,1280u,720u);
      auto& a=live.original_color_attachments.emplace()[slot];
      const uint32_t owner=slot?8u:4u;
      a={owner,OriginalSurfaceExtent{1280u,720u},OriginalSurfaceObject{owner,{1280u,720u},samples,encoding,0u}};
      auto fixed=Fixed(1280u);
      fixed.original_register_values[0]=1280u | ((samples==4u?2u:samples==2u?1u:0u)<<16u);
      const uint32_t color_reg=slot?slot+2u:1u;
      fixed.original_register_values[color_reg]=encoding<<16u;
      fixed.original_register_values[16u+4u]=0xffffffffu; // no raster operation
      const auto proof=ReadLogicalColorSnapshot(live,slot,owner);
      assert(proof && proof->samples==samples && proof->encoding==encoding);
      assert(ReadLogicalColorSnapshot(live,slot,owner,&fixed)==proof);
      fixed.original_register_values[color_reg]^=1u<<16u;
      assert(!ReadLogicalColorSnapshot(live,slot,owner,&fixed));
      assert(!ReadLogicalColorSnapshot(live,slot,owner+4u));
      a.description->color_encoding=1u;
      assert(!ReadLogicalColorSnapshot(live,slot,owner));
    }
  }
  {
    // An independently initialized object can identify its own lifetime
    // without a source register shadow. Legacy content handoffs cannot.
    auto live=State(4u,1280u,720u);
    auto& a=live.original_color_attachments.emplace()[0];
    a={4u,live.original_color_extent,OriginalSurfaceObject{4u,{1280u,720u},1u,0u,0u}};
    const target_epochs::Observation observed{&live,nullptr,false};
    bool invalid=false;
    const auto shape=target_epochs::ReadShape(observed,4u,live.original_color_extent,0u,true,invalid);
    assert(shape && !invalid && shape->samples==1u && shape->pitch==0u && shape->base_tile==0u);
    assert(!target_epochs::ReadShape(observed,4u,live.original_color_extent,0u,false,invalid) && !invalid);
    a.description->owner=8u;
    assert(!target_epochs::ReadShape(observed,4u,live.original_color_extent,0u,true,invalid) && invalid);
    a.description->owner=4u;invalid=false;
    a.description->samples=4u;
    const auto fixed=Fixed(1280u);
    const target_epochs::Observation contradictory{&live,&fixed,false};
    assert(!target_epochs::ReadShape(contradictory,4u,live.original_color_extent,0u,true,invalid) && invalid);
  }
  {
    // Source importer must expose owner relationships only. The same
    // extent is never enough to merge unrelated native images.
    auto first=State(4,1280,720),second=State(8,1280,720);
    (*first.original_color_attachments.emplace().begin())={4,first.original_color_extent};
    (*second.original_color_attachments.emplace().begin())={8,second.original_color_extent};
    const auto fixed=Fixed(1280);
    const std::set<uint32_t> owners{4,8};
    gpu::OriginalSharedColorEvidence shared;
    shared.Observe(first,fixed,1,true,false,1);
    shared.Observe(second,fixed,1,true,false,1);
    assert(shared.SharedOwners(owners).empty());
    shared.MarkResolve();
    const std::map<uint32_t,uint32_t> expected{{8,4}};
    assert(shared.SharedOwners(owners)==expected);
    assert(shared.SharedOwners({4,12}).empty());
    auto different=fixed;different.original_register_values[1]=720;
    gpu::OriginalSharedColorEvidence distinct;
    distinct.Observe(first,fixed,1,true,false,1);
    distinct.Observe(second,different,1,true,false,1);
    distinct.MarkResolve();
    assert(distinct.SharedOwners(owners).empty());
    shared.Invalidate();
    assert(shared.SharedOwners(owners).empty());
    // A contradiction is permanent even if later Draws repeat a valid
    // layout. Depth overlap is checked on the actual consumed range.
    first.original_depth_extent=first.original_color_extent;
    second.original_depth_extent=second.original_color_extent;
    auto disjoint=fixed;
    disjoint.original_register_values[2]=1000u;
    gpu::OriginalSharedColorEvidence repeated;
    for(unsigned repeat=0;repeat<4096u;++repeat) {
      repeated.Observe(first,disjoint,1,true,true,1);
      repeated.Observe(second,disjoint,1,true,true,1);
    }
    repeated.MarkResolve();
    assert(repeated.SharedOwners(owners)==expected);
    repeated.Observe(second,fixed,1,true,true,1);
    repeated.Observe(second,disjoint,1,true,true,1);
    assert(repeated.SharedOwners(owners).empty());
    distinct.Observe(second,fixed,1,true,false,1);
    assert(distinct.SharedOwners(owners).empty());
  }
  {
    // RT0-null does not imply PS-null. Preserve the real bound program,
    // but reject sparse upper color attachments and nonzero write masks.
    auto live=State(0u,1280u,720u);
    live.original_color_extent.reset();
    live.original_vs_guest_object=4u;
    live.original_ps_guest_object=8u;
    live.original_depth_guest_object=12u;
    live.original_depth_extent=OriginalSurfaceExtent{1280u,720u};
    live.original_color_attachments.emplace();
    assert(HasOriginalDepthOnlyFramebuffer(live));
    assert(!HasOriginalDepthOnlyAttachments(live));
    assert(OriginalDrawRasterExtent(live)==live.original_depth_extent);
    assert(gpu::OriginalDrawColorAttachmentCount(live,0u)==0u);
    assert(gpu::EffectiveOriginalColorWriteMask(live,0u)==0u);
    // Observed USA shadow Draw 6 uses RB_COLOR_MASK=0x00FFFF00:
    // nonzero nibbles for unbound RT2/RT3 are inert when every color
    // attachment is detached. They must not reject its real DSV-only path.
    constexpr uint32_t kUsaDetachedShadowMask=0x00FFFF00u;
    assert(gpu::EffectiveOriginalColorWriteMask(live,kUsaDetachedShadowMask)==0u);
    assert(gpu::OriginalDrawColorAttachmentCount(live,kUsaDetachedShadowMask)==0u);
    assert(gpu::EffectiveOriginalColorWriteMask(live,0xFFFFFFFFu)==0u);
    assert(gpu::OriginalDrawColorAttachmentCount(live,0xFFFFFFFFu)==0u);
    assert(gpu::OriginalDrawColorAttachmentCount(live,15u)==0u);
    (*live.original_color_attachments)[1].guest_object=16u;
    assert(!HasOriginalDepthOnlyFramebuffer(live));
    assert(!gpu::OriginalDrawColorAttachmentCount(live,0u));
    (*live.original_color_attachments)[1]={};
    live.original_ps_guest_object=0u;
    assert(HasOriginalDepthOnlyAttachments(live));
    live.original_color_attachments.reset();
    assert(!HasOriginalDepthOnlyFramebuffer(live));
  }
  {
    // Same wrapper and extent do not imply the same native allocation:
    // an explicit rebind can change pitch, tile base or format.
    const auto make=[](uint32_t reg_index,uint32_t value,bool rebind) {
      FrameCapture f;
      const auto bind=[](uint32_t owner) {
        return RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,owner}};
      };
      f.RecordCommand(bind(4));
      f.RecordCommand(Clear(4,320,180));
      if(rebind){f.RecordCommand(bind(0));f.RecordCommand(bind(4));}
      auto second=Clear(4,320,180);
      auto fixed=*second.captured_clear_fixed;
      fixed.original_register_values[reg_index]=value;
      second.captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(fixed);
      f.RecordCommand(second);
      f.RecordCommand(RawCommand{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,0,0,12}});
      f.RecordCommand(RawCommand{CommandKind::Present,0x82880778u,0x8263A018u,{1,12}});
      return std::make_shared<const Frame>(f.Finish());
    };
    for(const auto& [index,value]:std::array<std::pair<uint32_t,uint32_t>,3>{{{0u,640u},{1u,1024u},{1u,7u<<16u}}}) {
      auto raw=make(index,value,true);
      auto normalized=NormalizeOriginalSurfaceEpochs(raw);
      assert(normalized && normalized!=raw);
      const auto owner=normalized->commands[4].captured_clear_targets->original_rt0_guest_object;
      assert(owner!=4u && normalized->commands[3].gpr[2]==owner);
      assert(raw->commands[4].captured_clear_targets->original_rt0_guest_object==4u);
      assert(!NormalizeOriginalSurfaceEpochs(make(index,value,false)));
    }
    auto unchanged=make(0u,320u,true);
    assert(NormalizeOriginalSurfaceEpochs(unchanged)==unchanged);
    // Unrelated RB_SURFACE_INFO high bits are not physical layout.
    auto hiz=make(0u,320u|0x05000000u,true);
    assert(NormalizeOriginalSurfaceEpochs(hiz)==hiz);
  }
  {
    // Selector 4 and an upper color Resolve may retain unrelated RT0.
    // Their shared pitch register describes the selected source, not
    // the retained RT0. Also exercise the remapping pass with a genuine
    // subsequent RT0 rebind, and the zero-copy path without that rebind.
    const auto make=[](uint32_t selector,bool rebind) {
      FrameCapture f;
      const auto bind=[&](uint32_t slot,uint32_t owner) {
        f.RecordCommand(RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,
                                  0x8263A000u,{1,slot,owner}});
      };
      const auto depth=[&](uint32_t owner) {
        f.RecordCommand(RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,
                                  0x8263A010u,{1,owner}});
      };
      bind(0u,4u);
      f.RecordCommand(Clear(4u,320u,180u));
      auto live=State(4u,320u,180u);
      if(selector==4u) {
        depth(8u);
        live.original_depth_guest_object=8u;
        live.original_depth_extent=OriginalSurfaceExtent{640u,360u};
      } else if(selector==2u) {
        bind(2u,8u);
        live.original_color_attachments.emplace();
        (*live.original_color_attachments)[0].guest_object=4u;
        (*live.original_color_attachments)[0].extent=live.original_color_extent;
        (*live.original_color_attachments)[2].guest_object=8u;
        (*live.original_color_attachments)[2].extent=OriginalSurfaceExtent{640u,360u};
      }
      RawCommand resolve{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,selector,0,16u}};
      resolve.captured_resolve_targets=std::make_shared<const OriginalVsMatrices>(live);
      resolve.captured_resolve_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(Fixed(640u));
      if(selector<4u)resolve.captured_resolve_color_owner=selector==0u?4u:8u;
      f.RecordCommand(resolve);
      if(selector==4u)depth(0u);
      else if(selector==2u)bind(2u,0u);
      if(rebind)bind(0u,4u);
      auto last=Clear(4u,320u,180u);
      last.captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(
          Fixed(rebind?640u:320u));
      f.RecordCommand(last);
      RawCommand final{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,0,0,12u}};
      final.captured_resolve_targets=last.captured_clear_targets;
      final.captured_resolve_fixed=last.captured_clear_fixed;
      final.captured_resolve_color_owner=4u;
      f.RecordCommand(final);
      f.RecordCommand(RawCommand{CommandKind::Present,0x82880778u,0x8263A018u,{1,12u}});
      return std::make_shared<const Frame>(f.Finish());
    };
    for(uint32_t selector:std::array<uint32_t,2>{2u,4u}) {
      const auto same=make(selector,false);
      assert(NormalizeOriginalSurfaceEpochs(same)==same);
      const auto source=make(selector,true);
      const auto normalized=NormalizeOriginalSurfaceEpochs(source);
      assert(normalized && normalized!=source);
      assert(normalized->commands[3].captured_resolve_targets->original_rt0_guest_object==4u);
      const auto& terminal=normalized->commands[normalized->commands.size()-2u];
      assert(terminal.captured_resolve_color_owner!=4u &&
             terminal.captured_resolve_targets->original_rt0_guest_object==
                 terminal.captured_resolve_color_owner);
      assert(source->commands[source->commands.size()-2u].captured_resolve_color_owner==4u);
    }
    // A Resolve actually selecting RT0 must still reject a layout
    // change without an observed rebind.
    assert(!NormalizeOriginalSurfaceEpochs(make(0u,false)));
  }
  {
    // A stale retained TFETCH descriptor in an unused slot must not
    // reject the actual shader's independently witnessed shadow atlas.
    std::array<uint32_t,4> objects{16,16,32,16};
    std::array<std::array<uint32_t,6>,4> fetches{};
    fetches[0][1]=22u;fetches[0][2]=1023u|(511u<<13);fetches[0][5]=1u<<9;
    fetches[1][1]=6u;fetches[1][2]=255u|(255u<<13);fetches[1][5]=1u<<9;
    fetches[3]=fetches[0];fetches[3][2]=511u|(511u<<13);
    std::optional<OriginalSurfaceExtent> extent;
    bool conflict=false;
    gpu::ObserveOriginalDepthResolveExtent(16u,1u,15u,objects,fetches,extent,conflict);
    assert(!conflict && extent==(OriginalSurfaceExtent{1024,512}));
    gpu::ObserveOriginalDepthResolveExtent(16u,2u,15u,objects,fetches,extent,conflict);
    assert(conflict);
    conflict=false;
    gpu::ObserveOriginalDepthResolveExtent(16u,8u,15u,objects,fetches,extent,conflict);
    assert(conflict);
    conflict=false;
    gpu::ObserveOriginalDepthResolveExtent(16u,1u,14u,objects,fetches,extent,conflict);
    assert(conflict);
  }
  // Live #279 post-process fetch (draw 483, s1): one native RGBA8
  // Resolve, blue-first swizzle, linear filtering. Depth s4 is distinct.
  static_assert(gpu::ClassifyOriginalResolvedView(6u,2624532u,false,false)==
                gpu::OriginalResolvedView::BlueFirst);
  static_assert(gpu::ClassifyOriginalResolvedView(6u,0xd10u,false,false)==
                gpu::OriginalResolvedView::Identity);
  static_assert(gpu::ClassifyOriginalResolvedView(22u,5776u,false,true)==
                gpu::OriginalResolvedView::DepthRR11);
  static_assert(gpu::ClassifyOriginalResolvedView(6u,5776u,false,false)==
                gpu::OriginalResolvedView::Invalid);
  static_assert(gpu::ClassifyOriginalResolvedView(22u,5776u,false,false)==
                gpu::OriginalResolvedView::Invalid);
  static_assert(gpu::ClassifyOriginalResolvedView(29u,0xd11u,true,false)==
                gpu::OriginalResolvedView::Identity);
  {
    // #279: one retail depth wrapper changes 1024x1024 -> 1280x720
    // and RT0 is reused 1280x720 -> 320x180 -> 1280x720.
    FrameCapture f;
    const auto bind_color=[&](uint32_t raw) {
      f.RecordCommand(RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,raw}});
    };
    const auto bind_depth=[&](uint32_t raw) {
      f.RecordCommand(RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,raw}});
    };
    const auto clear=[&](uint32_t color,uint32_t depth,uint32_t w,uint32_t h) {
      auto c=Clear(color,w,h);
      auto live=*c.captured_clear_targets;
      auto fixed=*c.captured_clear_fixed;
      if(!color)live.original_color_extent.reset();
      if(color) {
        auto& slots=live.original_color_attachments.emplace();
        slots[0]={color,OriginalSurfaceExtent{w,h},OriginalSurfaceObject{color,{w,h},1,0,0}};
      }
      if(depth) {
        live.original_depth_guest_object=depth;
        live.original_depth_extent=OriginalSurfaceExtent{w,h};
        live.original_depth_description=OriginalSurfaceObject{depth,{w,h},1,0,0};
      }
      c.gpr[1]=c.captured_clear->flags=(color?1u:0u)|(depth?0x30u:0u);
      c.captured_clear->has_color=color!=0;
      c.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(live);
      c.captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(fixed);
      f.RecordCommand(c);
    };
    const auto resolve=[&](uint32_t dest) {
      f.RecordCommand(RawCommand{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,0,0,dest}});
    };
    bind_color(0);bind_depth(8);clear(0,8,1024,1024);
    bind_depth(0);bind_depth(8);bind_color(4);clear(4,8,1280,720);
    resolve(12);bind_depth(0);bind_color(0);bind_color(4);clear(4,0,320,180);
    resolve(16);bind_color(0);bind_color(4);clear(4,0,1280,720);
    resolve(20);f.RecordCommand(RawCommand{CommandKind::Present,0x82880778u,0x8263A018u,{1,20}});
    auto raw=std::make_shared<const Frame>(f.Finish());
    assert(!gpu::PlanOriginalNativeTargets(*raw,1280,720));
    auto normalized=NormalizeOriginalSurfaceEpochs(raw);
    assert(normalized && normalized!=raw);
    assert(raw->commands[6].captured_clear_targets->original_depth_guest_object==8u);
    const auto main_depth=normalized->commands[6].captured_clear_targets->original_depth_guest_object;
    assert(main_depth!=8u && normalized->commands[4].gpr[1]==main_depth);
    const auto quarter=normalized->commands[11].captured_clear_targets->original_rt0_guest_object;
    const auto final=normalized->commands[15].captured_clear_targets->original_rt0_guest_object;
    assert(quarter!=4u && final!=4u && quarter!=final);
    const auto& main=*normalized->commands[6].captured_clear_targets;
    const auto& small=*normalized->commands[11].captured_clear_targets;
    const auto& last=*normalized->commands[15].captured_clear_targets;
    assert(main.original_depth_description && main.original_depth_description->owner==main_depth);
    assert((*small.original_color_attachments)[0].description->owner==quarter);
    assert((*last.original_color_attachments)[0].description->owner==final);
    assert((*raw->commands[15].captured_clear_targets->original_color_attachments)[0].description->owner==4u);
    auto corrupt=std::make_shared<Frame>(*raw);
    auto corrupt_live=std::make_shared<OriginalVsMatrices>(*corrupt->commands[11].captured_clear_targets);
    (*corrupt_live->original_color_attachments)[0].description->owner=123u;
    corrupt->commands[11].captured_clear_targets=corrupt_live;
    assert(!NormalizeOriginalSurfaceEpochs(corrupt));
    const auto graph=gpu::PlanOriginalNativeTargets(*normalized,1280,720);
    assert(graph && graph->format.original_graph.depths.size()==2u &&
           graph->format.original_graph.colors.size()==3u);
    auto invalid=std::make_shared<Frame>(*raw);
    invalid->commands.erase(invalid->commands.begin()+4);
    assert(!NormalizeOriginalSurfaceEpochs(invalid));
  }
  {
    // #263 real menu frame 264: ClearF(0x30), RB_SURFACE_INFO
    // 0x10000410, null RT0, 1024x1024 D24S8. Keep DSV independent.
    FrameCapture f;
    f.RecordCommand(RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,0}});
    f.RecordCommand(RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,8}});
    auto clear=Clear(0,1024,1024);
    clear.gpr[1]=0x30u;
    clear.captured_clear->flags=0x30u;clear.captured_clear->has_color=false;
    auto live=State(0,1024,1024);
    live.original_color_extent.reset();
    live.original_depth_guest_object=8;
    live.original_depth_extent=OriginalSurfaceExtent{1024,1024};
    clear.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(live);
    auto fixed=Fixed(1024);
    fixed.original_register_values[0]=0x10000410u;
    fixed.original_register_values[16u+4u]=0u;
    clear.captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(fixed);
    f.RecordCommand(clear);
    f.RecordCommand(RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,0}});
    // SetRenderTarget ABI: r3=device, r4=slot, r5=surface.
    // Restore RT0, not the invalid slot 4 with a null surface.
    f.RecordCommand(RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,4}});
    f.RecordCommand(Clear(4,1280,720));
    f.RecordCommand(RawCommand{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,0,0,5}});
    f.RecordCommand(RawCommand{CommandKind::Present,0x82880778u,0x8263A018u,{1,5}});
    auto source=f.Finish();
    {
      // Original selector 4 copies the already initialized shadow depth
      // into a separate sampled image before the main color pass.
      auto shadow=source;
      RawCommand copy{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,4,0,16}};
      copy.captured_resolve_targets=clear.captured_clear_targets;
      copy.captured_resolve_fixed=clear.captured_clear_fixed;
      shadow.commands.insert(shadow.commands.begin()+3,copy);
      const auto plan_shadow=gpu::PlanOriginalNativeTargets(shadow,1280,720);
      assert(plan_shadow);
      const auto& graph=plan_shadow->format.original_graph;
      assert(graph.HasDepthResolve(16u) && graph.HasResolve(16u) &&
             graph.depth_resolves.at(16u)==8u && !graph.color_formats.contains(16u));
      assert(graph.extents.at(16u)==(OriginalSurfaceExtent{1024,1024}));
      // #301 command 335: depth initialized, stencil not initialized.
      // Only the depth plane is observable by the DepthRR11 snapshot.
      auto depth_only=shadow;
      depth_only.commands[2].gpr[1]=0x10u;
      depth_only.commands[2].captured_clear->flags=0x10u;
      assert(gpu::PlanOriginalNativeTargets(depth_only,1280,720));
      auto stencil_only=shadow;
      stencil_only.commands[2].gpr[1]=0x20u;
      stencil_only.commands[2].captured_clear->flags=0x20u;
      assert(!gpu::PlanOriginalNativeTargets(stencil_only,1280,720));
      auto incomplete_depth=depth_only;
      incomplete_depth.commands[2].gpr[2]=0x1000u;
      incomplete_depth.commands[2].captured_clear->has_rect=true;
      incomplete_depth.commands[2].captured_clear->rect={0,0,512,1024};
      assert(!gpu::PlanOriginalNativeTargets(incomplete_depth,1280,720));
      auto missing=shadow;
      missing.commands.erase(missing.commands.begin()+2);
      assert(!gpu::PlanOriginalNativeTargets(missing,1280,720));
      auto invalid=shadow;
      auto wrong=*copy.captured_resolve_fixed;wrong.original_guest_device=2u;
      invalid.commands[3].captured_resolve_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(wrong);
      assert(!gpu::PlanOriginalNativeTargets(invalid,1280,720));
      invalid=shadow;invalid.commands[3].gpr[3]=5u;
      assert(!gpu::PlanOriginalNativeTargets(invalid,1280,720));
      invalid=shadow;invalid.commands[3].gpr[2]=0x1000u;
      assert(!gpu::PlanOriginalNativeTargets(invalid,1280,720));
      // #284 exact selector 4 uses non-null RECT and POINT. Exercise the
      // actual BE capture, not just a constructed host-side region.
      auto explicit_copy=shadow;
      auto& command=explicit_copy.commands[3];
      command.gpr[2]=0x1000u;command.gpr[4]=0x2000u;
      const auto read=[](void*,uint32_t addr,std::byte* bytes,size_t size) noexcept {
        if(addr==0x1000u && size==16u) {
          const std::array<uint32_t,4> words{0,0,1024,1024};
          for(size_t j=0;j<words.size();++j)
            for(size_t k=0;k<4;++k)bytes[j*4+k]=std::byte(words[j]>>(24u-8u*k));
          return true;
        }
        if(addr==0x2000u && size==8u) {
          for(size_t k=0;k<8;++k)bytes[k]=std::byte{0};
          return true;
        }
        return false;
      };
      command.captured_resolve=CaptureOriginalColorResolveRegion(command.gpr,read,nullptr);
      assert(command.captured_resolve && command.captured_resolve->IsFull(1024,1024));
      assert(gpu::PlanOriginalNativeTargets(explicit_copy,1280,720));
      command.captured_resolve->source={0,0,512,512};
      command.captured_resolve->destination={512,512};
      const auto partial=DecodeOriginalDepthResolveRegion(command,1024,1024,1024,1024);
      assert(partial && !partial->IsFull(1024,1024));
      command.captured_resolve->destination={513,512};
      assert(!DecodeOriginalDepthResolveRegion(command,1024,1024,1024,1024));
      command.captured_resolve->destination={1024,512};
      assert(!DecodeOriginalDepthResolveRegion(command,1024,1024,1024,1024));
      command.captured_resolve->destination={512,512};
      assert(!gpu::PlanOriginalNativeTargets(explicit_copy,1280,720)); // no independent destination extent
      gpu::OriginalClearCoverage atlas;
      const OriginalResolveRegion left{{0,0,512,512},{0,0}};
      const OriginalResolveRegion right{{0,0,512,512},{512,0}};
      assert(!gpu::RecordOriginalResolveCoverage(atlas,left,512,512,1024,512));
      assert(gpu::RecordOriginalResolveCoverage(atlas,right,512,512,1024,512));
      invalid=shadow;wrong=*copy.captured_resolve_fixed;
      wrong.original_register_values[0]|=1u<<16u;
      invalid.commands[3].captured_resolve_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(wrong);
      assert(!gpu::PlanOriginalNativeTargets(invalid,1280,720));
    }
    const auto plan=gpu::PlanOriginalNativeTargets(source,1280,720);
    assert(plan);
    const auto& graph=plan->format.original_graph;
    assert(graph.first_color==0 && graph.first_depth==8 && graph.final_color==4);
    assert(graph.HasDepthImage(8) && !graph.HasColor(0));
    assert(graph.extents.at(8)==(OriginalSurfaceExtent{1024,1024}));
    const auto ops=gpu::PlanOriginalNativeClearOperations(graph,source.commands[2],0);
    assert(ops && ops->count==1 && ops->operations[0].owner==8);
    assert(gpu::SameOriginalTargetStorage(graph,graph));
    // #278 command 12 follows the detached DSV ClearF with six indices,
    // a verified vertex shader and no fragment program or color attachment.
    auto with_draw=source;
    auto draw=Source().calls.front();
    draw.gpr[4]=6;
    live.original_color_attachments.emplace();
    live.original_vs_guest_object=16;
    live.original_vertex_declaration_guest_object=20;
    draw.observed_vs_matrices=live;
    draw.observed_live_vertex_shader_header.emplace();
    draw.original_pixel_stage=OriginalPixelStageKind::VertexOnlyDepthStencil;
    fixed.original_register_values[16+21+5]=7341878u;
    auto regs=std::make_shared<OriginalShaderRegisters>();
    regs->fixed_graphics_state=fixed;
    draw.observed_shader_constants=regs;
    with_draw.calls.push_back(draw);
    auto command=Source().commands[5];
    command.gpr=draw.gpr;
    with_draw.commands.insert(with_draw.commands.begin()+3,command);
    assert(gpu::PlanOriginalNativeTargets(with_draw,1280,720));
    assert(gpu::OriginalDrawColorAttachmentCount(live,0)==0u);
    assert(gpu::MatchesVerifiedOriginalXdkDrawTargets(live,plan->format,true,true));
    assert(!gpu::MatchesVerifiedOriginalXdkDrawTargets(live,plan->format,true,false));
    assert(!gpu::MatchesVerifiedOriginalXdkDrawTargets(live,plan->format,false,true));
    const auto reject_draw=[&](auto change) {
      auto bad=with_draw;
      change(bad.calls.front());
      assert(!gpu::PlanOriginalNativeTargets(bad,1280,720));
    };
    reject_draw([](auto& d){d.observed_live_vertex_shader_header.reset();});
    reject_draw([](auto& d){d.observed_vs_matrices->original_ps_guest_object=24;});
    reject_draw([](auto& d){d.observed_vs_matrices->original_color_attachments.reset();});
    reject_draw([](auto& d){(*d.observed_vs_matrices->original_color_attachments)[3].guest_object=28;});
    reject_draw([](auto& d){d.observed_vs_matrices->original_depth_guest_object=32;});
    reject_draw([](auto& d){d.observed_vs_matrices->raster.reset();});
    reject_draw([](auto& d){
      auto r=std::make_shared<OriginalShaderRegisters>(*d.observed_shader_constants);
      r->fixed_graphics_state->original_register_values[16+4]=1;
      d.observed_shader_constants=r;
    });
    auto uninitialized=with_draw;
    uninitialized.commands.erase(uninitialized.commands.begin()+2);
    assert(!gpu::PlanOriginalNativeTargets(uninitialized,1280,720));
    auto invalid=source;
    invalid.commands[4].gpr[1]=4u;invalid.commands[4].gpr[2]=0u;
    assert(!gpu::PlanOriginalNativeTargets(invalid,1280,720));
    invalid=source;
    invalid.commands[2].gpr[1]=invalid.commands[2].captured_clear->flags=0x31u;
    assert(!gpu::PlanOriginalNativeTargets(invalid,1280,720));
    invalid=source;
    auto bad_fixed=*invalid.commands[2].captured_clear_fixed;
    bad_fixed.original_register_values[2]=1u<<16u;
    invalid.commands[2].captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(bad_fixed);
    const auto detached_float24=gpu::PlanOriginalNativeTargets(invalid,1280,720);
    assert(detached_float24 && detached_float24->format.original_graph.float24_depth_owners.contains(8u));
  }
  {
    auto state=Fixed(1280);
    constexpr size_t blend=16u+21u+5u+1u;
    state.original_register_values[blend]=1u|(1u<<16u);
    const auto key=OriginalFixedPipelineStateKey(state,1);
    assert(key);
    auto moved=state;
    moved.original_register_values[0]=1920u|0x14000000u;
    moved.original_register_values[1]=1024u;
    moved.original_register_values[2]=512u;
    assert(OriginalFixedPipelineStateKey(moved,1)==key);
    moved.original_register_values[0]|=1u<<16u;
    assert(OriginalFixedPipelineStateKey(moved,1)!=key);
    moved=state;moved.original_register_values[1]|=7u<<16u;
    assert(OriginalFixedPipelineStateKey(moved,1)!=key);
    moved=state;moved.original_register_values[16u+4u]=7u;
    assert(OriginalFixedPipelineStateKey(moved,1)!=key);
    moved.original_register_values[blend]|=0xffff0000u;
    auto rgb=state;rgb.original_register_values[16u+4u]=7u;
    assert(OriginalFixedPipelineStateKey(moved,1)==OriginalFixedPipelineStateKey(rgb,1));
    moved=state;moved.original_register_values[blend]=6u|(1u<<16u);
    assert(OriginalFixedPipelineStateKey(moved,1)!=key);
    moved=state;moved.original_register_values[16u+5u]=0x3f800000u;
    assert(OriginalFixedPipelineStateKey(moved,1)==key);
    moved=state;moved.original_register_values[16u+4u]=0x10000u;
    assert(!OriginalFixedPipelineStateKey(moved,1));
    assert(!OriginalFixedPipelineStateKey(state,0));
    assert(!OriginalFixedPipelineStateKey(state,5));
    // The detached RT0 path must also support a fixed-state PSO variant.
    // Retain exact depth/stencil and alpha state, ignore absent color.
    auto detached=state;
    detached.original_register_values[16u+4u]=0u;
    constexpr size_t depth_control=16u+21u+5u;
    constexpr size_t color_control=depth_control+2u;
    detached.original_register_values[depth_control]=0x12u;
    detached.original_register_values[color_control]=0u;
    const auto depth_key=OriginalFixedPipelineStateKey(detached,0);
    assert(depth_key && (*depth_key)[17]==0u);
    auto depth_changed=detached;
    depth_changed.original_register_values[1]=0xffffffffu;
    depth_changed.original_register_values[blend]=0xffffffffu;
    assert(OriginalFixedPipelineStateKey(depth_changed,0)==depth_key);
    depth_changed=detached;
    depth_changed.original_register_values[depth_control]=0x22u;
    assert(OriginalFixedPipelineStateKey(depth_changed,0)!=depth_key);
    depth_changed=detached;
    depth_changed.original_register_values[color_control]=8u;
    assert(OriginalFixedPipelineStateKey(depth_changed,0)!=depth_key);
    depth_changed.original_register_values[color_control]=0x10u;
    assert(!OriginalFixedPipelineStateKey(depth_changed,0));
    depth_changed=detached;
    depth_changed.original_register_values[2]|=1u<<16u;
    assert(!OriginalFixedPipelineStateKey(depth_changed,0));
    depth_changed=detached;
    depth_changed.original_register_values[depth_control]=0u;
    assert(!OriginalFixedPipelineStateKey(depth_changed,0));
    depth_changed=detached;
    depth_changed.original_register_values[16u+4u]=1u;
    assert(!OriginalFixedPipelineStateKey(depth_changed,0));
    constexpr size_t raster=16u+21u+5u+5u;
    constexpr size_t bias=16u+21u+5u+12u+21u+38u;
    auto rect=state;
    rect.original_register_values[raster]|=1u<<13u;
    const auto rect_key=OriginalFixedPipelineStateKey(rect,1,true);
    assert(rect_key);
    rect.original_register_values[bias]=std::bit_cast<uint32_t>(16.f);
    assert(OriginalFixedPipelineStateKey(rect,1,true)!=rect_key);
    const auto slope_key=OriginalFixedPipelineStateKey(rect,1,true);
    rect.original_register_values[bias+1u]=std::bit_cast<uint32_t>(-0.001f);
    assert(OriginalFixedPipelineStateKey(rect,1,true)!=slope_key);
    rect.original_register_values[raster]&=~(1u<<13u);
    auto unbiased=state;unbiased.original_register_values[raster]&=~(1u<<13u);
    assert(OriginalFixedPipelineStateKey(rect,1,true)==OriginalFixedPipelineStateKey(unbiased,1,true));
  }
  {
    auto state=Fixed(1280);
    constexpr size_t blend=16u+21u+5u+1u;
    constexpr size_t blend1=16u+21u+5u+9u;
    for(uint32_t i=0;i<4;++i)
      state.original_register_values[16u+5u+i]=std::bit_cast<uint32_t>(0.25f*float(i+1u));
    state.original_register_values[blend]=12u|(14u<<16u);
    auto p=ResolveOriginalBlendConstants(state,1);
    assert(p && p->used && p->values==(std::array<float,4>{.25f,.5f,.75f,1.f}));
    assert(!gpu::OriginalColorReadsPrior(state,0));
    state.original_register_values[blend]=14u|(15u<<16u);
    p=ResolveOriginalBlendConstants(state,1);
    assert(p && p->values==(std::array<float,4>{1.f,1.f,1.f,1.f}));
    state.original_register_values[blend]=12u|(14u<<8u);
    assert(!ResolveOriginalBlendConstants(state,1));
    state.original_register_values[blend]=14u;
    state.original_register_values[16u+4u]=255u;
    state.original_register_values[blend1]=12u;
    assert(!ResolveOriginalBlendConstants(state,2));
    state.original_register_values[16u+4u]=15u;
    assert(ResolveOriginalBlendConstants(state,2));
    state.original_register_values[blend]=14u<<8u;
    assert(gpu::OriginalColorReadsPrior(state,0));
    state.original_register_values[blend]=1u|(1u<<16u);
    state.original_register_values[16u+5u]=0x7fc00000u;
    p=ResolveOriginalBlendConstants(state,1);
    assert(p && !p->used);
    state.original_register_values[blend]=12u;
    assert(!ResolveOriginalBlendConstants(state,1));
  }
  {
    // Real XDK component masks select the constraints on the shared
    // native dynamic blend vector. A red-only alpha factor and a
    // green-only color factor can coexist without changing either MRT.
    auto state=Fixed(1280);
    constexpr size_t blend0=16u+21u+5u+1u;
    constexpr size_t blend1=16u+21u+5u+9u;
    for(uint32_t i=0;i<4;++i)
      state.original_register_values[16u+5u+i]=std::bit_cast<uint32_t>(0.25f*float(i+1u));
    state.original_register_values[blend0]=14u;
    state.original_register_values[blend1]=12u;
    state.original_register_values[16u+4u]=0x21u;
    auto p=ResolveOriginalBlendConstants(state,2);
    assert(p && p->used && p->values==(std::array<float,4>{1.f,.5f,0.f,0.f}));
    state.original_register_values[16u+4u]=0x11u;
    assert(!ResolveOriginalBlendConstants(state,2));
    // Verify every pair of component masks; overlap is incompatible
    // when the color and alpha values differ on that written channel.
    for(uint32_t m0=0;m0<16u;++m0)for(uint32_t m1=0;m1<16u;++m1) {
      state.original_register_values[16u+4u]=m0|(m1<<4u);
      p=ResolveOriginalBlendConstants(state,2);
      if(m0&m1&7u)assert(!p);
      else {
        assert(p && p->used==bool((m0|m1)&7u));
        for(uint32_t channel=0;channel<3u;++channel) {
          const auto bit=1u<<channel;
          assert(p->values[channel]==((m0&bit)?1.f:(m1&bit)?0.25f*float(channel+1u):0.f));
        }
        assert(p->values[3]==0.f);
      }
    }
    state.original_register_values[blend0]=12u;
    state.original_register_values[16u+5u]=0x7fc00000u;
    state.original_register_values[16u+4u]=2u;
    p=ResolveOriginalBlendConstants(state,1);
    assert(p && p->used && p->values==(std::array<float,4>{0.f,.5f,0.f,0.f}));
    state.original_register_values[16u+4u]=1u;
    assert(!ResolveOriginalBlendConstants(state,1));
  }
  {
    // Empty ORIGINAL raster intersection is stable under native scaling.
    // A subpixel region that might grow into a visible fragment is NOT.
    OriginalRasterWindow raster{0,0,1280,720,0,1,true,{10,0,10,720}};
    assert(gpu::OriginalRasterHasNoCoverage(raster,{1280,720}));
    auto mapped=native::MapRasterWindow(raster,{1280,720},{0,0,2560,1600});
    assert(mapped && !mapped->scissor.width);
    raster.scissor={10,0,11,720};
    assert(!gpu::OriginalRasterHasNoCoverage(raster,{1280,720}));
    raster.scissor_enabled=false;raster.x=1280;
    assert(gpu::OriginalRasterHasNoCoverage(raster,{1280,720}));
    raster.x=1279.75f;
    assert(!gpu::OriginalRasterHasNoCoverage(raster,{1280,720}));
  }
  // Regression for the first real rejected cloud #243 frame: full
  // original Clear then Resolve after selecting a different XDK handle.
  {
    FrameCapture capture;
    // Reconstruct packed dimensions from #245's independent viewport and
    // pitch. Exercise the real decoder rather than injecting a correct extent.
    const auto extent=DecodeUsaSurfaceExtent(0x13fc1678u);
    assert(extent && extent->width==1280u && extent->height==720u);
    auto shared_clear=Clear(2,extent->width,extent->height);
    auto shared_state=State(2,extent->width,extent->height);
    shared_state.original_color_attachments.emplace();
    (*shared_state.original_color_attachments)[0]={2u,shared_state.original_color_extent};
    auto shared_fixed=Fixed(1280);
    shared_fixed.original_register_values[0]=0x14000500u; // #245 RB_SURFACE_INFO
    shared_fixed.original_register_values[1]=1024u;
    shared_clear.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(shared_state);
    shared_clear.captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(shared_fixed);
    auto shared_resolve_state=shared_state;
    shared_resolve_state.original_rt0_guest_object=4u;
    (*shared_resolve_state.original_color_attachments)[0].guest_object=4u;
    RawCommand shared_resolve{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,0,0,5}};
    shared_resolve.captured_resolve_color_owner=4u;
    shared_resolve.captured_resolve_targets=std::make_shared<const OriginalVsMatrices>(shared_resolve_state);
    shared_resolve.captured_resolve_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(shared_fixed);
    capture.RecordCommand(RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,2}});
    capture.RecordCommand(shared_clear);
    capture.RecordCommand(RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,4}});
    capture.RecordCommand(shared_resolve);
    capture.RecordCommand(RawCommand{CommandKind::Present,0x82880778u,0x8263A018u,{1,5}});
    auto shared_backing_frame=capture.Finish();
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(shared_backing_frame));
    auto independent=shared_backing_frame;
    auto complete_second_clear=shared_clear;
    complete_second_clear.captured_clear_targets=shared_resolve.captured_resolve_targets;
    independent.commands.insert(independent.commands.begin()+3,complete_second_clear);
    assert(gpu::HasIndependentOriginalSurfaceEpochs(independent));
    const auto independent_plan=gpu::PlanOriginalNativeTargets(independent,1280,720);
    assert(independent_plan &&
           independent_plan->format.original_graph.identical_color_backing.empty() &&
           independent_plan->format.original_graph.ColorBacking(4u)==4u);
    // The same object cannot be a transient RT0/depth selection and the
    // independent final Resolve destination, even if the transient bind
    // is never observed by a Clear or Draw.
    for(bool depth:{false,true}) {
      auto alias=independent;
      const RawCommand transient=depth?
          RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1u,5u}}:
          RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1u,0u,5u}};
      const RawCommand restore=depth?
          RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1u,0u}}:
          alias.commands.front();
      auto next=alias;
      next.commands.insert(next.commands.end()-1,transient);
      assert(gpu::HasIndependentOriginalSurfaceEpochs(next));
      alias.commands.insert(alias.commands.begin(),{transient,restore});
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(alias));
    }
    // Additional logical color slots are not EDRAM reads when no Draw,
    // Clear or Resolve consumes them. Require exact selection chronology.
    for(uint32_t slot=1;slot<=3;++slot) {
      auto masked=independent;
      constexpr uint32_t upper_id=0x100u;
      masked.commands.insert(masked.commands.begin()+1,
          RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1u,slot,upper_id}});
      for(auto& event:masked.commands) {
        if(event.captured_clear_targets) {
          auto state=std::make_shared<OriginalVsMatrices>(*event.captured_clear_targets);
          (*state->original_color_attachments)[slot].guest_object=upper_id;
          event.captured_clear_targets=state;
        }
        if(event.captured_resolve_targets) {
          auto state=std::make_shared<OriginalVsMatrices>(*event.captured_resolve_targets);
          (*state->original_color_attachments)[slot].guest_object=upper_id;
          event.captured_resolve_targets=state;
        }
      }
      assert(gpu::HasIndependentOriginalSurfaceEpochs(masked));
      const auto masked_plan=gpu::PlanOriginalNativeTargets(masked,1280,720);
      assert(masked_plan && masked_plan->format.original_graph.HasUnusedUpperColor(slot,upper_id));
      assert(masked_plan->format.original_graph.identical_color_backing.empty());
      assert(!masked_plan->format.original_graph.HasColor(upper_id));
      auto open_masked=masked;open_masked.commands.resize(open_masked.commands.size()-2u);
      assert(gpu::HasIndependentOriginalOpenSurfaceEpochs(open_masked,1u,0u));
      auto wrong=masked;wrong.commands[1].gpr[2]=upper_id+1u;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(wrong));
      auto written=masked;written.commands[2].captured_clear->flags|=1u<<slot;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(written));
      auto copied=masked;copied.commands[copied.commands.size()-2u].gpr[1]=slot;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(copied));
      auto initialized=masked;
      // The shared-backing fixture uses synthetic RT0 id 2. A real
      // MRT ClearF requires every consumed wrapper, including RT0,
      // to be DWORD-aligned. Keep the strict production ownership gate.
      for(auto& event:initialized.commands) {
        if(event.kind==CommandKind::SetRenderTarget && !event.gpr[1] && event.gpr[2]==2u)
          event.gpr[2]=8u;
        const auto align_rt0=[](const std::shared_ptr<const OriginalVsMatrices>& state) {
          if(!state || state->original_rt0_guest_object!=2u)return state;
          auto aligned=std::make_shared<OriginalVsMatrices>(*state);
          aligned->original_rt0_guest_object=8u;
          (*aligned->original_color_attachments)[0].guest_object=8u;
          return std::shared_ptr<const OriginalVsMatrices>(aligned);
        };
        event.captured_clear_targets=align_rt0(event.captured_clear_targets);
        event.captured_resolve_targets=align_rt0(event.captured_resolve_targets);
        if(!event.gpr[1] && event.kind==CommandKind::Resolve && event.captured_resolve_color_owner==2u)
          event.captured_resolve_color_owner=8u;
        if(event.captured_clear_targets) {
          auto state=std::make_shared<OriginalVsMatrices>(*event.captured_clear_targets);
          (*state->original_color_attachments)[slot].extent=state->original_color_extent;
          event.captured_clear_targets=state;
          event.captured_clear->flags|=1u<<slot;
          event.gpr[1]=event.captured_clear->flags;
        }
        if(event.captured_resolve_targets) {
          auto state=std::make_shared<OriginalVsMatrices>(*event.captured_resolve_targets);
          (*state->original_color_attachments)[slot].extent=state->original_color_extent;
          event.captured_resolve_targets=state;
        }
      }
      auto upper_copy=initialized.commands[initialized.commands.size()-2u];
      upper_copy.gpr[1]=slot;upper_copy.gpr[3]=0x200u;
      upper_copy.captured_resolve_color_owner=upper_id;
      initialized.commands.insert(initialized.commands.end()-2,upper_copy);
      assert(gpu::HasIndependentOriginalSurfaceEpochs(initialized));
      // All three upper slots must be independently allocated from the
      // captured image object when the obsolete tile pitch is absent.
      auto logical_upper=initialized;
      auto& logical_copy=logical_upper.commands[logical_upper.commands.size()-3u];
      auto logical_state=std::make_shared<OriginalVsMatrices>(*logical_copy.captured_resolve_targets);
      auto& logical_slot=(*logical_state->original_color_attachments)[slot];
      logical_slot.description=OriginalSurfaceObject{upper_id,*logical_slot.extent,1u,0u,0u};
      logical_copy.captured_resolve_targets=logical_state;
      auto logical_fixed=std::make_shared<OriginalXdkFixedGraphicsState>(*logical_copy.captured_resolve_fixed);
      logical_fixed->original_register_values[0]&=~0x3fffu;
      logical_copy.captured_resolve_fixed=logical_fixed;
      const char* logical_rejection=nullptr;
      const auto logical_plan=gpu::PlanOriginalNativeTargets(logical_upper,1280,720,&logical_rejection);
      if(!logical_plan)std::cerr<<"upper slot "<<slot<<" logical Resolve rejected: "
          <<(logical_rejection?logical_rejection:"unclassified")<<'\n';
      assert(logical_plan && logical_plan->format.original_graph.HasResolve(0x200u) &&
             logical_plan->format.original_graph.ColorBacking(upper_id)==upper_id);
      // The independent copy no longer needs any register shadow.
      auto shadowless=logical_upper;
      shadowless.commands[shadowless.commands.size()-3u].captured_resolve_fixed.reset();
      const auto no_shadow=gpu::PlanOriginalNativeTargets(shadowless,1280,720);
      assert(no_shadow && no_shadow->format.original_graph==logical_plan->format.original_graph);
      // Independently owned MRT Clear and Resolve can run without a
      // register snapshot. The original object describes each image.
      auto native_clears=shadowless;
      for(auto& event:native_clears.commands)if(event.captured_clear_targets) {
        auto live=std::make_shared<OriginalVsMatrices>(*event.captured_clear_targets);
        for(auto& attachment:*live->original_color_attachments)if(attachment.guest_object && attachment.extent)
          attachment.description=OriginalSurfaceObject{attachment.guest_object,*attachment.extent,1u,0u,0u};
        event.captured_clear_targets=live;
        event.captured_clear_fixed.reset();
        assert(ReadLogicalClearImages(*live,event.captured_clear->flags));
      }
      assert(ValidateOriginalCommandTimeline(native_clears));
      const auto clear_plan=gpu::PlanOriginalNativeTargets(native_clears,1280,720);
      assert(clear_plan && clear_plan->format.original_graph==logical_plan->format.original_graph);
      auto bad_clear=native_clears;
      for(auto& event:bad_clear.commands)if(event.captured_clear_targets) {
        auto live=std::make_shared<OriginalVsMatrices>(*event.captured_clear_targets);
        (*live->original_color_attachments)[slot].description->samples=4u;
        event.captured_clear_targets=live;
        assert(!ReadLogicalClearImages(*live,event.captured_clear->flags));
      }
      assert(!gpu::PlanOriginalNativeTargets(bad_clear,1280,720));
      auto invalid_shadowless=shadowless;
      auto invalid_object=std::make_shared<OriginalVsMatrices>(*logical_copy.captured_resolve_targets);
      invalid_shadowless.commands[invalid_shadowless.commands.size()-3u].captured_resolve_targets=invalid_object;
      (*invalid_object->original_color_attachments)[slot].description->color_encoding=7u;
      assert(!gpu::PlanOriginalNativeTargets(invalid_shadowless,1280,720));
      (*invalid_object->original_color_attachments)[slot].description.reset();
      assert(!gpu::PlanOriginalNativeTargets(invalid_shadowless,1280,720));
      auto mismatch=logical_upper;
      auto wrong_shape=std::make_shared<OriginalVsMatrices>(*logical_copy.captured_resolve_targets);
      (*wrong_shape->original_color_attachments)[slot].description->samples=4u;
      mismatch.commands[mismatch.commands.size()-3u].captured_resolve_targets=wrong_shape;
      assert(!gpu::PlanOriginalNativeTargets(mismatch,1280,720));
      (*wrong_shape->original_color_attachments)[slot].description.reset();
      assert(!gpu::PlanOriginalNativeTargets(mismatch,1280,720));
      auto missing=initialized;
      auto& last_clear=missing.commands[missing.commands.size()-4u];
      last_clear.captured_clear->flags&=~(1u<<slot);
      last_clear.gpr[1]=last_clear.captured_clear->flags;
      // The original earlier clear remains valid for this still-bound
      // upper image; an explicit rebind must retire that coverage.
      missing.commands.insert(missing.commands.end()-4,
          RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1u,slot,upper_id}});
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(missing));
    }
    // Multiple original partial Clears may initialize an independent
    // image. One missing column still needs the original-content path.
    auto split_clear=independent;
    split_clear.commands[3].gpr[2]=0x1000u;
    split_clear.commands[3].captured_clear->has_rect=true;
    split_clear.commands[3].captured_clear->rect={0,0,640,720};
    auto right_clear=split_clear.commands[3];
    right_clear.captured_clear->rect={640,0,1280,720};
    split_clear.commands.insert(split_clear.commands.begin()+4,right_clear);
    assert(gpu::HasIndependentOriginalSurfaceEpochs(split_clear));
    const auto split_plan=gpu::PlanOriginalNativeTargets(split_clear,1280,720);
    assert(split_plan && split_plan->format.original_graph==independent_plan->format.original_graph);
    auto split_open=split_clear;
    split_open.commands.resize(split_open.commands.size()-2u);
    assert(gpu::HasIndependentOriginalOpenSurfaceEpochs(split_open,1u,0u));
    const auto split_prefix=gpu::PlanOriginalNativeTargetPrefix(
        split_open,1u,0u,{1280,720},{2560,1600});
    assert(split_prefix && split_prefix->graph.identical_color_backing.empty());
    // Submit the first authentic partial Clear before the second one
    // arrives. No Draw or Resolve can read the uninitialized half.
    auto first_half=split_open;
    first_half.commands.resize(4u);
    assert(ValidateOriginalOpenCommandTimeline(first_half));
    assert(gpu::HasIndependentOriginalOpenSurfaceEpochs(first_half,1u,0u));
    const auto first_half_plan=gpu::PlanOriginalNativeTargetPrefix(
        first_half,1u,0u,{1280,720},{2560,1600});
    assert(first_half_plan && first_half_plan->graph.identical_color_backing.empty());
    assert(!first_half_plan->graph.final_color && !first_half_plan->graph.front_buffer);
    assert(gpu::CanExtendOriginalOpenTargetStorage(*first_half_plan,*split_prefix));
    // Even with an authenticated front, the unfinished color image
    // cannot be resolved for presentation.
    auto premature_resolve=first_half;
    premature_resolve.commands.push_back(split_clear.commands[split_clear.commands.size()-2u]);
    assert(!gpu::HasIndependentOriginalOpenSurfaceEpochs(premature_resolve,1u,5u));
    assert(!gpu::PlanOriginalNativeTargetPrefix(premature_resolve,1u,5u,
        {1280,720},{2560,1600}));
    auto missing_column=split_clear;
    missing_column.commands[4].captured_clear->rect={641,0,1280,720};
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(missing_column));
    auto wrong_extent=split_clear;
    auto changed_targets=std::make_shared<OriginalVsMatrices>(*wrong_extent.commands[4].captured_clear_targets);
    changed_targets->original_color_extent=OriginalSurfaceExtent{1281,720};
    (*changed_targets->original_color_attachments)[0].extent=changed_targets->original_color_extent;
    wrong_extent.commands[4].captured_clear_targets=changed_targets;
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(wrong_extent));
    // The console pitch does not define the native allocation when
    // the complete independent lifetime and logical object agree.
    auto logical_pitch=independent;
    const auto logical_color=[](RawCommand& cmd,bool mismatch=false) {
      const auto old=cmd.captured_clear_targets?cmd.captured_clear_targets:cmd.captured_resolve_targets;
      auto live=std::make_shared<OriginalVsMatrices>(*old);
      auto& a=(*live->original_color_attachments)[0];
      a.description=OriginalSurfaceObject{a.guest_object,*a.extent,1u,mismatch?7u:0u,0u};
      if(cmd.captured_clear_targets) {
        auto fixed=std::make_shared<OriginalXdkFixedGraphicsState>(*cmd.captured_clear_fixed);
        fixed->original_register_values[0]&=~0x3fffu;
        cmd.captured_clear_targets=live;cmd.captured_clear_fixed=fixed;
      } else {
        auto fixed=std::make_shared<OriginalXdkFixedGraphicsState>(*cmd.captured_resolve_fixed);
        fixed->original_register_values[0]&=~0x3fffu;
        cmd.captured_resolve_targets=live;cmd.captured_resolve_fixed=fixed;
      }
    };
    for(auto& cmd:logical_pitch.commands)
      if(cmd.captured_clear_targets || cmd.captured_resolve_targets)logical_color(cmd);
    const auto native_pitch=gpu::PlanOriginalNativeTargets(logical_pitch,1280,720);
    assert(native_pitch && native_pitch->format.original_graph==independent_plan->format.original_graph);
    auto shadowless_color=logical_pitch;
    shadowless_color.commands[shadowless_color.commands.size()-2u].captured_resolve_fixed.reset();
    const auto logical_final=gpu::PlanOriginalNativeTargets(shadowless_color,1280,720);
    assert(logical_final && logical_final->format.original_graph==native_pitch->format.original_graph);
    auto absent_color=shadowless_color;
    auto absent_object=std::make_shared<OriginalVsMatrices>(*absent_color.commands[absent_color.commands.size()-2u].captured_resolve_targets);
    (*absent_object->original_color_attachments)[0].description.reset();
    absent_color.commands[absent_color.commands.size()-2u].captured_resolve_targets=absent_object;
    assert(!gpu::PlanOriginalNativeTargets(absent_color,1280,720));
    auto legacy_pitch=logical_pitch;
    legacy_pitch.commands.erase(legacy_pitch.commands.begin()+3);
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(legacy_pitch));
    assert(!gpu::PlanOriginalNativeTargets(legacy_pitch,1280,720));
    auto wrong_pitch=logical_pitch;
    logical_color(wrong_pitch.commands[1],true);
    assert(!gpu::PlanOriginalNativeTargets(wrong_pitch,1280,720));
    auto missing_desc=logical_pitch;
    auto missing=std::make_shared<OriginalVsMatrices>(*missing_desc.commands[1].captured_clear_targets);
    (*missing->original_color_attachments)[0].description.reset();
    missing_desc.commands[1].captured_clear_targets=missing;
    assert(!gpu::PlanOriginalNativeTargets(missing_desc,1280,720));
    // The actual independently cleared cloud fixture also proves its
    // open graph BEFORE the terminal Resolve/Present. The screen size
    // and front owner are supplied explicitly from this test fixture.
    auto open=independent;
    open.commands.resize(open.commands.size()-2);
    assert(ValidateOriginalOpenCommandTimeline(open));
    assert(!ValidateOriginalCommandTimeline(open));
    const auto prefix=gpu::PlanOriginalNativeTargetPrefix(
        open,1u,5u,{1280,720},{2560,1600});
    assert(prefix && prefix->sequence==open.sequence &&
           prefix->commands==open.commands.size() && prefix->draws==0);
    assert(prefix->graph.HasColor(2u) && prefix->graph.HasColor(4u) &&
           prefix->graph.identical_color_backing.empty() &&
           !prefix->graph.final_color && !prefix->graph.front_buffer);
    auto first=open;
    first.commands.resize(2u);
    const auto initial=gpu::PlanOriginalNativeTargetPrefix(first,1u,5u,{1280,720},{2560,1600});
    assert(initial && initial->graph.HasColor(2u) && !initial->graph.HasColor(4u));
    assert(gpu::CanExtendOriginalOpenTargetStorage(*initial,*prefix));
    // An authentic shadow pass precedes the first color allocation.
    // Allocate only the DSV and its depth snapshot, never a dummy RTV.
    auto shadow_clear=Clear(0u,1024u,1024u);
    auto shadow_state=*shadow_clear.captured_clear_targets;
    shadow_state.original_color_extent.reset();
    shadow_state.original_color_attachments.emplace();
    shadow_state.original_depth_guest_object=8u;
    shadow_state.original_depth_extent=OriginalSurfaceExtent{1024u,1024u};
    shadow_clear.gpr[1]=shadow_clear.captured_clear->flags=0x30u;
    shadow_clear.captured_clear->has_color=false;
    shadow_clear.captured_clear->depth=1.0f;
    shadow_clear.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(shadow_state);
    RawCommand shadow_resolve{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1u,4u,0u,12u}};
    shadow_resolve.captured_resolve_targets=shadow_clear.captured_clear_targets;
    shadow_resolve.captured_resolve_fixed=shadow_clear.captured_clear_fixed;
    shadow_resolve.captured_resolve_destination=OriginalResolveDestination{12u,1024u,1024u,22u};
    auto shadow_full=independent;
    shadow_full.commands.insert(shadow_full.commands.begin(),{
        RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1u,0u,0u}},
        RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1u,8u}},
        shadow_clear,shadow_resolve,
        RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1u,0u}}});
    // The depth atlas is larger than its partially cleared source.
    // The captured destination descriptor, not EDRAM placement or a
    // source-sized guess, permits copying the initialized source region.
    {
      auto atlas=shadow_full;
      atlas.commands[2].captured_clear->has_rect=true;
      atlas.commands[2].captured_clear->rect={0,0,512,1024};
      auto& resolve=atlas.commands[3];
      resolve.gpr[2]=0x82001000u;resolve.gpr[4]=0x82001010u;
      resolve.captured_resolve=OriginalResolveRegion{{0,0,512,1024},{1024,0}};
      resolve.captured_resolve_destination=OriginalResolveDestination{12u,2048u,1024u,22u};
      assert(gpu::HasIndependentOriginalSurfaceEpochs(atlas));
      auto invalid=atlas;
      invalid.commands[3].captured_resolve_destination.reset();
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(invalid));
      invalid=atlas;invalid.commands[3].captured_resolve_destination->object=13u;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(invalid));
      invalid=atlas;invalid.commands[3].captured_resolve_destination->format=6u;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(invalid));
      invalid=atlas;invalid.commands[3].captured_resolve_destination->width=1535u;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(invalid));
      invalid=atlas;invalid.commands[3].captured_resolve->source[2]=520;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(invalid));
      invalid=atlas;invalid.commands[3].captured_resolve->destination[0]=1025;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(invalid));
    }
    auto shadow_prefix=shadow_full;shadow_prefix.commands.resize(4u);
    const auto depth_only=gpu::PlanOriginalNativeTargetPrefix(
        shadow_prefix,1u,5u,{1280,720},{2560,1600});
    assert(depth_only && depth_only->graph.active() && depth_only->graph.colors.empty() &&
           depth_only->graph.HasDepthImage(8u) && depth_only->graph.HasDepthResolve(12u) &&
           !depth_only->graph.final_color);
    // A depth-only independent prefix and its Resolve use the native
    // object geometry, not the console pitch; the legacy call remains strict.
    auto shadow_logical=shadow_prefix;
    for(auto& cmd:shadow_logical.commands)if(cmd.captured_clear_targets || cmd.captured_resolve_targets) {
      const auto old=cmd.captured_clear_targets?cmd.captured_clear_targets:cmd.captured_resolve_targets;
      auto live=std::make_shared<OriginalVsMatrices>(*old);
      live->original_depth_description=OriginalSurfaceObject{8u,{1024u,1024u},1u,0u,0u};
      if(cmd.captured_clear_targets) {
        auto fixed=std::make_shared<OriginalXdkFixedGraphicsState>(*cmd.captured_clear_fixed);
        fixed->original_register_values[0]&=~0x3fffu;
        cmd.captured_clear_targets=live;cmd.captured_clear_fixed=fixed;
      } else {
        auto fixed=std::make_shared<OriginalXdkFixedGraphicsState>(*cmd.captured_resolve_fixed);
        fixed->original_register_values[0]&=~0x3fffu;
        cmd.captured_resolve_targets=live;cmd.captured_resolve_fixed=fixed;
      }
    }
    const auto native_depth=gpu::PlanOriginalNativeTargetPrefix(shadow_logical,1u,5u,{1280,720},{2560,1600});
    assert(native_depth && native_depth->graph==depth_only->graph);
    assert(!gpu::OriginalDepthResolveSource(shadow_logical.commands[3]));
    assert(gpu::OriginalDepthResolveSource(shadow_logical.commands[3],true)==8u);
    // The actual backend consumes this flag on preflight and submission.
    // Do not reintroduce the console pitch after a successful native plan.
    const auto native_format=gpu::OriginalOpenSceneFormat(*native_depth);
    assert(native_format.original_independent_surface_epochs);
    assert(gpu::OriginalGraphDepthResolveSource(native_format.original_graph,
        shadow_logical.commands[3],native_format.original_independent_surface_epochs)==8u);
    assert(!gpu::OriginalGraphDepthResolveSource(native_format.original_graph,
        shadow_logical.commands[3],false));
    // A native depth snapshot has no fixed-function draw state. Remove
    // the console shadow only at Resolve, preserving the real clear and
    // original object/destination identities. Both planner and executor
    // must use the same authenticated independent shape.
    auto shadow_no_registers=shadow_logical;
    auto& logical_resolve=shadow_no_registers.commands[3];
    logical_resolve.captured_resolve_fixed.reset();
    const auto logical_plan=gpu::PlanOriginalNativeTargetPrefix(
        shadow_no_registers,1u,5u,{1280,720},{2560,1600});
    assert(logical_plan && logical_plan->graph==native_depth->graph);
    assert(gpu::OriginalGraphDepthResolveSource(logical_plan->graph,logical_resolve,true)==8u);
    assert(!gpu::OriginalDepthResolveSource(logical_resolve,false));
    auto depth_clear_no_registers=shadow_no_registers;
    depth_clear_no_registers.commands[2].captured_clear_fixed.reset();
    const auto depth_clear_plan=gpu::PlanOriginalNativeTargetPrefix(
        depth_clear_no_registers,1u,5u,{1280,720},{2560,1600});
    assert(depth_clear_plan && depth_clear_plan->graph==native_depth->graph);
    auto missing_depth_clear=depth_clear_no_registers;
    auto missing_depth=std::make_shared<OriginalVsMatrices>(*missing_depth_clear.commands[2].captured_clear_targets);
    missing_depth->original_depth_description.reset();
    missing_depth_clear.commands[2].captured_clear_targets=missing_depth;
    assert(!gpu::PlanOriginalNativeTargetPrefix(missing_depth_clear,1u,5u,{1280,720},{2560,1600}));
    auto logical_bad=logical_resolve;
    auto wrong_desc=std::make_shared<OriginalVsMatrices>(*logical_resolve.captured_resolve_targets);
    logical_bad.captured_resolve_targets=wrong_desc;
    wrong_desc->original_depth_description.reset();
    assert(!gpu::OriginalDepthResolveSource(logical_bad,true));
    wrong_desc->original_depth_description=OriginalSurfaceObject{8u,{1024u,1024u},4u,0u,0u};
    assert(!gpu::OriginalDepthResolveSource(logical_bad,true));
    wrong_desc->original_depth_description=OriginalSurfaceObject{9u,{1024u,1024u},1u,0u,0u};
    assert(!gpu::OriginalDepthResolveSource(logical_bad,true));
    wrong_desc->original_depth_description=OriginalSurfaceObject{8u,{1024u,1024u},1u,0u,1u};
    assert(!gpu::OriginalGraphDepthResolveSource(logical_plan->graph,logical_bad,true));
    logical_bad.captured_resolve_fixed=shadow_logical.commands[3].captured_resolve_fixed;
    assert(!gpu::OriginalDepthResolveSource(logical_bad,true)); // conflicting encoding
    auto incompatible=shadow_no_registers;
    incompatible.commands[3].captured_resolve_destination->format=23u;
    assert(!gpu::PlanOriginalNativeTargetPrefix(incompatible,1u,5u,{1280,720},{2560,1600}));
    auto bad_graph=native_format.original_graph;
    bad_graph.depth_resolves.clear();
    assert(!gpu::OriginalGraphDepthResolveSource(bad_graph,shadow_logical.commands[3],true));
    bad_graph=native_format.original_graph;bad_graph.sample_counts[8u]=4u;
    assert(!gpu::OriginalGraphDepthResolveSource(bad_graph,shadow_logical.commands[3],true));
    bad_graph=native_format.original_graph;bad_graph.extents[8u]={512u,1024u};
    assert(!gpu::OriginalGraphDepthResolveSource(bad_graph,shadow_logical.commands[3],true));
    bad_graph=native_format.original_graph;bad_graph.float24_depth_owners.insert(8u);
    assert(!gpu::OriginalGraphDepthResolveSource(bad_graph,shadow_logical.commands[3],true));
    const auto no_front=gpu::PlanOriginalNativeTargetPrefix(
        shadow_prefix,1u,0u,{1280,720},{2560,1600});
    assert(no_front && !no_front->front && gpu::IsFrontAgnosticOpenDepthPlan(*no_front) &&
           no_front->graph==depth_only->graph);
    const auto color_no_front=gpu::PlanOriginalNativeTargetPrefix(
        open,1u,0u,{1280,720},{2560,1600});
    const auto initial_no_front=gpu::PlanOriginalNativeTargetPrefix(
        first,1u,0u,{1280,720},{2560,1600});
    assert(color_no_front && initial_no_front &&
           gpu::IsFrontAgnosticOpenPlan(*color_no_front) &&
           color_no_front->graph==prefix->graph);
    assert(gpu::CanExtendOriginalOpenTargetStorage(*initial_no_front,*color_no_front));
    assert(gpu::CanExtendOriginalOpenTargetStorage(*color_no_front,*prefix));
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*prefix,*color_no_front));
    assert(gpu::CanSealOriginalOpenTargetStorage(*color_no_front,independent_plan->format.original_graph));
    auto wrong_color_front=*prefix;wrong_color_front.front=2u;
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*initial_no_front,wrong_color_front));
    auto wrong_close=independent_plan->format.original_graph;
    wrong_close.front_buffer=4u;
    assert(!gpu::CanSealOriginalOpenTargetStorage(*color_no_front,wrong_close));
    auto undecided_color_resolve=independent;undecided_color_resolve.commands.pop_back();
    assert(!gpu::HasIndependentOriginalOpenSurfaceEpochs(undecided_color_resolve,1u,0u));
    assert(!gpu::PlanOriginalNativeTargetPrefix(undecided_color_resolve,1u,0u,{1280,720},{2560,1600}));
    // Target selection alone is legal after terminal copy and cannot
    // authorize a nonterminal image. Actual later Clear can.
    auto intermediate=independent;
    auto earlier=shared_resolve;earlier.gpr[3]=16u;
    intermediate.commands.insert(intermediate.commands.end()-2,earlier);
    auto ambiguous=intermediate;
    ambiguous.commands.resize(ambiguous.commands.size()-2);
    assert(!gpu::HasIndependentOriginalOpenSurfaceEpochs(ambiguous,1u,0u));
    ambiguous.commands.push_back({CommandKind::SetRenderTarget,0x8287F2C0u,
        0x8263A000u,{1u,0u,4u}});
    assert(!gpu::HasIndependentOriginalOpenSurfaceEpochs(ambiguous,1u,0u));
    intermediate.commands.insert(intermediate.commands.end()-2,complete_second_clear);
    assert(gpu::HasIndependentOriginalSurfaceEpochs(intermediate));
    auto nonterminal=intermediate;
    nonterminal.commands.resize(nonterminal.commands.size()-2);
    assert(gpu::HasIndependentOriginalOpenSurfaceEpochs(nonterminal,1u,0u));
    const auto intermediate_open=gpu::PlanOriginalNativeTargetPrefix(
        nonterminal,1u,0u,{1280,720},{2560,1600});
    const auto intermediate_closed=gpu::PlanOriginalNativeTargets(
        intermediate,1280,720,nullptr,nullptr,nullptr,{2560,1600});
    assert(intermediate_open && intermediate_closed &&
           gpu::IsFrontAgnosticOpenPlan(*intermediate_open) &&
           intermediate_open->graph.HasResolve(16u) &&
           !intermediate_open->graph.HasDepthResolve(16u));
    assert(gpu::CanExtendOriginalOpenTargetStorage(*color_no_front,*intermediate_open));
    assert(gpu::CanSealOriginalOpenTargetStorage(*intermediate_open,
        intermediate_closed->format.original_graph));
    auto aliased_front=intermediate_closed->format.original_graph;aliased_front.front_buffer=16u;
    assert(!gpu::CanSealOriginalOpenTargetStorage(*intermediate_open,aliased_front));
    // Source-proven screen dimensions are captured at Clear/Resolve;
    // no terminal commands or manually supplied logical size are needed.
    auto early_screen=shadow_prefix;
    // The legacy graph fixture uses synthetic device 1. The real screen
    // reader correctly requires aligned PPC object addresses, so remap
    // ALL command and immutable device snapshots in this separate copy.
    constexpr uint32_t engine_device=0x40002880u;
    for(auto& cmd:early_screen.commands) {
      cmd.gpr[0]=engine_device;
      if(cmd.kind==CommandKind::ClearF || cmd.kind==CommandKind::Resolve)
        cmd.captured_engine_screen=OriginalEngineScreen{0x10000u,engine_device,1280u,720u};
      const auto rebind=[](auto& original) {
        if(!original)return;
        auto copy=*original;
        copy.original_guest_device=engine_device;
        using T=std::remove_const_t<typename std::remove_reference_t<decltype(original)>::element_type>;
        original=std::make_shared<const T>(std::move(copy));
      };
      rebind(cmd.captured_clear_targets);rebind(cmd.captured_clear_fixed);
      rebind(cmd.captured_resolve_targets);rebind(cmd.captured_resolve_fixed);
    }
    const auto captured_screen_plan=gpu::PlanCapturedOriginalNativeTargetPrefix(
        early_screen,0u,{2560,1600});
    assert(captured_screen_plan && captured_screen_plan->graph==no_front->graph &&
           captured_screen_plan->logical_screen.width==1280u);
    early_screen.commands[3].captured_engine_screen->width=640u;
    assert(!gpu::PlanCapturedOriginalNativeTargetPrefix(early_screen,0u,{2560,1600}));
    early_screen.commands[3].captured_engine_screen.reset();
    assert(!gpu::PlanCapturedOriginalNativeTargetPrefix(early_screen,0u,{2560,1600}));
    auto shadow_geometry=native::FrameGeometry{};
    shadow_geometry.world={2560,1600};shadow_geometry.original_guest={1280,720};
    assert(gpu::OriginalTargetGraphFitsBudget(depth_only->graph,shadow_geometry,
        gpu::kMaxOriginalSceneImageBytes,true));
    assert(!gpu::OriginalTargetGraphFitsBudget(depth_only->graph,shadow_geometry));
    auto shadow_open=shadow_full;shadow_open.commands.resize(shadow_open.commands.size()-2);
    const auto color_later=gpu::PlanOriginalNativeTargetPrefix(
        shadow_open,1u,5u,{1280,720},{2560,1600});
    assert(color_later && gpu::CanExtendOriginalOpenTargetStorage(*depth_only,*color_later));
    assert(gpu::CanExtendOriginalOpenTargetStorage(*no_front,*color_later));
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*color_later,*no_front));
    auto bad_front=*color_later;bad_front.front=12u;
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*no_front,bad_front));
    bad_front=*color_later;bad_front.front=8u;
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*no_front,bad_front));
    // The new front-agnostic rule permits independently initialized
    // color storage as well as the earlier detached depth-only prefix.
    const auto shadow_color_no_front=gpu::PlanOriginalNativeTargetPrefix(
        shadow_open,1u,0u,{1280,720},{2560,1600});
    assert(shadow_color_no_front && shadow_color_no_front->graph==color_later->graph);
    assert(gpu::CanExtendOriginalOpenTargetStorage(*no_front,*shadow_color_no_front));
    assert(gpu::CanExtendOriginalOpenTargetStorage(*shadow_color_no_front,*color_later));
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*color_later,*shadow_color_no_front));
    auto shadow_closed=gpu::PlanOriginalNativeTargets(shadow_full,1280,720);
    assert(shadow_closed && gpu::CanSealOriginalOpenTargetStorage(*color_later,
        shadow_closed->format.original_graph));
    shadow_prefix.commands[3].captured_resolve_destination.reset();
    assert(!gpu::PlanOriginalNativeTargetPrefix(shadow_prefix,1u,5u,{1280,720},{2560,1600}));

    // A closing source Resolve can choose an existing final image but
    // cannot change allocations already used by preceding segments.
    assert(gpu::CanSealOriginalOpenTargetStorage(*prefix,independent_plan->format.original_graph));
    auto terminal_metadata=independent_plan->format.original_graph;
    terminal_metadata.extents[5u]={640u,360u};
    assert(!gpu::CanSealOriginalOpenTargetStorage(*prefix,terminal_metadata));
    terminal_metadata=independent_plan->format.original_graph;
    terminal_metadata.sample_counts[5u]=4u;
    assert(!gpu::CanSealOriginalOpenTargetStorage(*prefix,terminal_metadata));
    terminal_metadata=independent_plan->format.original_graph;
    terminal_metadata.color_formats[5u]=gpu::NativeColorFormat::Rgba16Float;
    assert(!gpu::CanSealOriginalOpenTargetStorage(*prefix,terminal_metadata));
    auto bad_seal=independent_plan->format.original_graph;
    bad_seal.front_buffer=6u;
    assert(!gpu::CanSealOriginalOpenTargetStorage(*prefix,bad_seal));
    bad_seal=independent_plan->format.original_graph;
    bad_seal.extents[2u]={640u,360u};
    assert(!gpu::CanSealOriginalOpenTargetStorage(*prefix,bad_seal));
    bad_seal=independent_plan->format.original_graph;
    bad_seal.identical_color_backing.emplace(4u,2u);
    assert(!gpu::CanSealOriginalOpenTargetStorage(*prefix,bad_seal));
    assert(!gpu::CanSealOriginalOpenTargetStorage(*initial,independent_plan->format.original_graph));

    assert(!gpu::CanExtendOriginalOpenTargetStorage(*prefix,*initial));
    auto changed=*prefix;
    changed.graph.extents[2u]={640u,360u};
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*initial,changed));
    changed=*prefix;changed.graph.sample_counts[2u]=2u;
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*initial,changed));
    changed=*prefix;changed.graph.identical_color_backing.emplace(4u,2u);
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*initial,changed));
    changed=*prefix;++changed.sequence;
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*initial,changed));
    changed=*prefix;changed.physical={1920,1080};
    assert(!gpu::CanExtendOriginalOpenTargetStorage(*initial,changed));
    native::FrameGeometry open_geometry{};
    open_geometry.world={2560,1600};open_geometry.original_guest={1280,720};
    // Exercise the exact schedule now consumed by EorNativeFrameExecutor.
    open_geometry.backbuffer=open_geometry.world;
    open_geometry.composite={0,0,2560,1600};
    open_geometry.samples=1u;
    open_geometry.direct_engine_path_ready=true;
    open_geometry.widescreen_camera=true;
    const auto schedule=gpu::PlanOriginalSegmentedReplay(
        independent,open_geometry,independent_plan->format);
    assert(schedule && schedule->initial.commands==2u &&
           schedule->extended.commands==open.commands.size() &&
           schedule->initial.graph==initial->graph &&
           schedule->extended.graph==prefix->graph);
    auto unverified_screen=independent_plan->format;
    unverified_screen.original_screen.final_resolve_to_front_buffer_verified=false;
    assert(!gpu::PlanOriginalSegmentedReplay(independent,open_geometry,unverified_screen));
    unverified_screen=independent_plan->format;
    unverified_screen.original_screen.guest_front_buffer=6u;
    assert(!gpu::PlanOriginalSegmentedReplay(independent,open_geometry,unverified_screen));
    assert(!gpu::PlanOriginalSegmentedReplay(open,open_geometry,independent_plan->format));
    constexpr uint64_t open_bytes=uint64_t(2560)*1600*4u*2u;
    assert(gpu::OriginalTargetGraphFitsBudget(prefix->graph,open_geometry,open_bytes,true));
    assert(!gpu::OriginalTargetGraphFitsBudget(prefix->graph,open_geometry,open_bytes-1u,true));
    assert(!gpu::OriginalTargetGraphFitsBudget(prefix->graph,open_geometry,open_bytes));
    assert(!gpu::PlanOriginalNativeTargetPrefix(open,2u,5u,{1280,720},{2560,1600}));
    assert(!gpu::PlanOriginalNativeTargetPrefix(open,1u,4u,{1280,720},{2560,1600}));
    assert(!gpu::PlanOriginalNativeTargetPrefix(open,1u,5u,{0,720},{2560,1600}));
    assert(!gpu::PlanOriginalNativeTargetPrefix(independent,1u,5u,{1280,720},{2560,1600}));
    auto terminal_open=independent;
    terminal_open.commands.pop_back();
    assert(ValidateOriginalOpenCommandTimeline(terminal_open));
    assert(!gpu::PlanOriginalNativeTargetPrefix(terminal_open,1u,5u,{1280,720},{2560,1600}));
    auto incomplete=open;
    incomplete.commands[3].gpr[2]=0x1000u;
    incomplete.commands[3].captured_clear->has_rect=true;
    incomplete.commands[3].captured_clear->rect={0,0,640,360};
    const auto write_only=gpu::PlanOriginalNativeTargetPrefix(incomplete,1u,5u,{1280,720},{2560,1600});
    assert(write_only && write_only->graph.identical_color_backing.empty() &&
           !write_only->graph.final_color && !write_only->graph.front_buffer);
    // A partial open allocation is not a closed-frame content proof.
    auto premature=incomplete;
    premature.commands.insert(premature.commands.end(),independent.commands.end()-2,
                               independent.commands.end());
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(premature));
    auto lost=open;
    lost.dropped_commands=1;
    assert(!ValidateOriginalOpenCommandTimeline(lost));
    assert(!gpu::PlanOriginalNativeTargetPrefix(lost,1u,5u,{1280,720},{2560,1600}));
    auto malformed=open;
    malformed.commands[3].captured_clear.reset();
    assert(!ValidateOriginalOpenCommandTimeline(malformed));
    auto partial_second_clear=independent;
    partial_second_clear.commands[3].captured_clear->has_rect=true;
    partial_second_clear.commands[3].captured_clear->rect={0,0,640,360};
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(partial_second_clear));
    const auto shared_backing_plan=gpu::PlanOriginalNativeTargets(shared_backing_frame,1280,720);
    assert(shared_backing_plan);
    assert(shared_backing_plan->format.original_graph.ColorBacking(4u)==2u);
    assert(shared_backing_plan->format.original_graph.final_color==4u);
    // The cloud witness uses different handles for one physical surface.
    // Rotating the final handle must not force all native GPU resources
    // to be recreated when the canonical single-sample backing is unchanged.
    const auto& original_graph=shared_backing_plan->format.original_graph;
    auto rotated_final=original_graph;
    rotated_final.final_color=2u;
    assert(gpu::SameOriginalTargetStorage(original_graph,rotated_final));
    assert(gpu::SameOriginalTargetStorage(rotated_final,original_graph));
    auto distinct=original_graph;
    distinct.identical_color_backing.clear();
    auto distinct_final=distinct;
    distinct_final.final_color=2u;
    // Independent textures retain their allocations, but Prepare must
    // switch the 1x resolved SRV to the new actual final owner.
    assert(gpu::SameOriginalTargetStorage(distinct,distinct_final));
    assert(gpu::SameOriginalTargetStorage(distinct_final,distinct));
    auto different_format=distinct_final;
    different_format.color_formats.at(2u)=gpu::NativeColorFormat::Rgba16Float;
    assert(!gpu::SameOriginalTargetStorage(distinct,different_format));
    auto different_extent=distinct_final;
    different_extent.extents.at(2u).width=640u;
    assert(!gpu::SameOriginalTargetStorage(distinct,different_extent));
    rotated_final.sample_counts.at(2u)=2u;
    assert(!gpu::SameOriginalTargetStorage(original_graph,rotated_final));
    {
      auto mixed=shared_backing_frame;
      auto small=Clear(10,320,180);
      mixed.commands.insert(mixed.commands.begin(),{
          RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,10}},
          small});
      auto depth_clear=shared_clear;
      auto depth_state=shared_state;
      depth_state.original_depth_guest_object=8;
      depth_state.original_depth_extent=OriginalSurfaceExtent{1280,720};
      depth_clear.gpr[1]=depth_clear.captured_clear->flags=0x30u;
      depth_clear.captured_clear->has_color=false;
      depth_clear.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(depth_state);
      mixed.commands.insert(mixed.commands.end()-3,{
          RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,8}},
          depth_clear,
          RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,0}}});
      const auto mixed_plan=gpu::PlanOriginalNativeTargets(mixed,1280,720);
      assert(mixed_plan && mixed_plan->format.original_graph.ColorBacking(4u)==2u);
      {
        auto read_before_terminal=mixed;
        auto read=shared_resolve;
        read.lr=0x8263BC84u;
        read.gpr[3]=12u;
        read.captured_resolve_color_owner=2u;
        read.captured_resolve_targets=shared_clear.captured_clear_targets;
        read_before_terminal.commands[read_before_terminal.commands.size()-2u].lr=0x8263B344u;
        read_before_terminal.commands.insert(read_before_terminal.commands.begin()+4,read);
        const auto handoff=gpu::OriginalTerminalColorHandoff(read_before_terminal);
        assert(handoff && handoff->first==4u && handoff->second==2u);
        const auto plan_with_read=gpu::PlanOriginalNativeTargets(read_before_terminal,1280,720);
        assert(plan_with_read && plan_with_read->format.original_graph.ColorBacking(4u)==2u);
        for(size_t arg:{1u,2u,4u,5u,6u,7u}) {
          auto bad=read_before_terminal;
          bad.commands[4].gpr[arg]=1u;
          assert(!gpu::OriginalTerminalColorHandoff(bad));
        }
        auto bad=read_before_terminal;
        bad.commands[4].lr=0x8263A014u;
        assert(!gpu::OriginalTerminalColorHandoff(bad));
        bad=read_before_terminal;
        bad.commands[4].captured_resolve_color_owner=4u;
        assert(!gpu::OriginalTerminalColorHandoff(bad));
        bad=read_before_terminal;
        bad.commands[4].captured_resolve_fixed.reset();
        assert(!gpu::OriginalTerminalColorHandoff(bad));
      }
      auto conflict=shared_fixed;conflict.original_register_values[2]=1024u;
      mixed.commands[5].captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(conflict);
      // Index 5 is the inserted depth Clear, not a color write.
      assert(!gpu::PlanOriginalNativeTargets(mixed,1280,720));
    }
    auto different_base=shared_fixed;different_base.original_register_values[1]=1025u;
    shared_backing_frame.commands[3].captured_resolve_fixed=
        std::make_shared<const OriginalXdkFixedGraphicsState>(different_base);
    assert(!gpu::PlanOriginalNativeTargets(shared_backing_frame,1280,720));
    shared_backing_frame.commands[3].captured_resolve_targets.reset();
    shared_backing_frame.commands[3].captured_resolve_fixed.reset();
    assert(!gpu::PlanOriginalNativeTargets(shared_backing_frame,1280,720));
  }
  // #287 command 136: two different 1024x1024 DSVs write adjacent
  // regions of a single 2048x1024 sampled shadow atlas. The second
  // source is not an alias of the first; both must be initialized.
  {
    auto frame=Source();
    std::vector<RawCommand> shadow;
    shadow.push_back({CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,0}});
    for(uint32_t i=0;i<2;++i) {
      const uint32_t owner=8u+i;
      shadow.push_back({CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,owner}});
      auto clear=Clear(0,1024,1024);
      auto live=*clear.captured_clear_targets;
      live.original_color_extent.reset();
      live.original_depth_guest_object=owner;
      live.original_depth_extent=OriginalSurfaceExtent{1024,1024};
      clear.gpr[1]=clear.captured_clear->flags=0x30u;
      clear.captured_clear->has_color=false;
      clear.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(live);
      shadow.push_back(clear);
      RawCommand copy{CommandKind::Resolve,0x828897F8u,0x8263A014u,{1,4,0x1000,16,0x2000}};
      copy.captured_resolve_targets=clear.captured_clear_targets;
      copy.captured_resolve_fixed=clear.captured_clear_fixed;
      copy.captured_resolve_raster=live.raster;
      copy.captured_resolve=OriginalResolveRegion{{0,0,1024,1024},{int32_t(i*1024),0}};
      shadow.push_back(copy);
    }
    shadow.push_back({CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,0}});
    frame.commands.insert(frame.commands.begin(),shadow.begin(),shadow.end());
    auto& draw=frame.calls[0];
    draw.observed_vs_matrices->original_texture_guest_objects[0]=16u;
    draw.observed_live_pixel_shader_header.emplace();
    draw.observed_live_pixel_shader_header->pixel_sampling.emplace();
    draw.observed_live_pixel_shader_header->pixel_sampling->sampled_slots=1u;
    auto regs=std::make_shared<OriginalShaderRegisters>(*draw.observed_shader_constants);
    regs->valid_pixel_fetch=1u;
    regs->pixel_fetch[0][1]=22u;
    regs->pixel_fetch[0][2]=2047u|(1023u<<13);
    regs->pixel_fetch[0][3]=0x1690u;
    regs->pixel_fetch[0][5]=1u<<9;
    draw.observed_shader_constants=regs;
    const auto atlas=gpu::PlanOriginalNativeTargets(frame,1280,720);
    assert(atlas);
    const auto& graph=atlas->format.original_graph;
    assert(graph.HasDepthResolveSource(16,8) && graph.HasDepthResolveSource(16,9));
    assert(!graph.HasDepthResolveSource(16,10));
    // A second source is part of the physical compatibility proof, not
    // merely a transient draw binding. Do not reuse storage without it.
    auto single_source=graph;
    single_source.additional_depth_resolve_sources.clear();
    assert(!gpu::SameOriginalTargetStorage(graph,single_source));
    assert(!gpu::SameOriginalTargetStorage(single_source,graph));
    assert(graph.extents.at(16)==(OriginalSurfaceExtent{2048,1024}));
    // Resolve itself now supplies the original r6 allocation dimensions.
    // Keep the later real shader's descriptor as an independent check.
    auto captured=frame;
    captured.commands[3].captured_resolve_destination=OriginalResolveDestination{16u,2048u,1024u,22u};
    captured.commands[6].captured_resolve_destination=OriginalResolveDestination{16u,2048u,1024u,22u};
    const auto direct=gpu::PlanOriginalNativeTargets(captured,1280,720);
    assert(direct && direct->format.original_graph==graph);
    auto wrong_destination=captured;
    wrong_destination.commands[3].captured_resolve_destination->object=17u;
    assert(!gpu::PlanOriginalNativeTargets(wrong_destination,1280,720));
    wrong_destination=captured;
    wrong_destination.commands[3].captured_resolve_destination->format=23u;
    assert(!gpu::PlanOriginalNativeTargets(wrong_destination,1280,720));
    wrong_destination=captured;
    wrong_destination.commands[6].captured_resolve_destination->height=2048u;
    assert(!gpu::PlanOriginalNativeTargets(wrong_destination,1280,720));
    // No future Draw is needed to size the atlas, if its object is known.
    // Clear-only source still needs its independently initialized terminal color.
    auto clear_only=captured;
    const auto draw_command=std::find_if(clear_only.commands.begin(),clear_only.commands.end(),
        [](const RawCommand& c){return c.draw_ordinal==0u;});
    assert(draw_command!=clear_only.commands.end());
    clear_only.commands.erase(draw_command);
    clear_only.calls.clear();
    const auto no_future=gpu::PlanOriginalNativeTargets(clear_only,1280,720);
    assert(no_future && no_future->format.original_graph.extents.at(16u)==
           (OriginalSurfaceExtent{2048u,1024u}));
    clear_only.commands[3].captured_resolve_destination.reset();
    clear_only.commands[6].captured_resolve_destination.reset();
    assert(!gpu::PlanOriginalNativeTargets(clear_only,1280,720));
    auto later=frame;
    const auto first_draw=std::find_if(later.commands.begin(),later.commands.end(),
        [](const RawCommand& cmd){return cmd.draw_ordinal==0u;});
    assert(first_draw!=later.commands.end());
    auto next_command=*first_draw;
    next_command.draw_ordinal=1;
    later.commands.insert(first_draw+1,next_command);
    later.calls.push_back(frame.calls.front());
    assert(gpu::PlanOriginalNativeTargets(later,1280,720));
    auto changed_fetch=std::make_shared<OriginalShaderRegisters>(*regs);
    changed_fetch->pixel_fetch[0][2]=1023u|(1023u<<13);
    later.calls.back().observed_shader_constants=changed_fetch;
    gpu::OriginalTargetFailureWitness atlas_failure;
    const char* atlas_reason=nullptr;
    assert(!gpu::PlanOriginalNativeTargets(later,1280,720,&atlas_reason,nullptr,&atlas_failure));
    assert(atlas_failure.command==3u && atlas_reason &&
           std::string_view(atlas_reason)=="original depth Resolve destination fetch format or extent changed");
    auto missing=frame;
    missing.commands.erase(missing.commands.begin()+5); // second depth Clear
    assert(!gpu::PlanOriginalNativeTargets(missing,1280,720));
    auto overlap=frame;
    overlap.commands[6].captured_resolve->destination={0,0};
    assert(!gpu::PlanOriginalNativeTargets(overlap,1280,720));
  }
  // Actual #287/#306 topology: three complete source depth tiles,
  // one deliberately defined native padding quadrant. Do not admit
  // missing or duplicate source writes or another shader's partial image.
  {
    auto cascade_frame=Source();
    std::vector<RawCommand> cascade_commands;
    cascade_commands.push_back({CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,0}});
    for(uint32_t tile=0;tile<4u;++tile) {
      const bool scene_depth=tile==3u;
      const uint32_t owner=8u+tile;
      const uint32_t w=scene_depth?1280u:1024u,h=scene_depth?720u:1024u;
      cascade_commands.push_back({CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,owner}});
      auto cascade_clear=Clear(0,w,h);
      auto live=*cascade_clear.captured_clear_targets;
      live.original_color_extent.reset();
      live.original_depth_guest_object=owner;
      live.original_depth_extent=OriginalSurfaceExtent{w,h};
      cascade_clear.gpr[1]=cascade_clear.captured_clear->flags=0x30u;
      cascade_clear.gpr[3]=0;
      cascade_clear.captured_clear->has_color=false;
      cascade_clear.captured_clear->depth=1.0f;
      cascade_clear.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(live);
      cascade_commands.push_back(cascade_clear);
      RawCommand copy{CommandKind::Resolve,0x828897F8u,
          scene_depth?0x8263bc84u:0x8263ba08u,{1,4,0,scene_depth?17u:16u,0}};
      copy.captured_resolve_targets=cascade_clear.captured_clear_targets;
      copy.captured_resolve_fixed=cascade_clear.captured_clear_fixed;
      copy.captured_resolve_raster=live.raster;
      if(!scene_depth) {
        copy.gpr[2]=0x1000u;copy.gpr[4]=0x2000u;
        copy.captured_resolve=OriginalResolveRegion{{0,0,1024,1024},
            {int32_t((tile%2u)*1024u),int32_t((tile/2u)*1024u)}};
      }
      cascade_commands.push_back(copy);
    }
    cascade_commands.push_back({CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,0}});
    cascade_frame.commands.insert(cascade_frame.commands.begin(),cascade_commands.begin(),cascade_commands.end());
    auto& consumer=cascade_frame.calls[0];
    consumer.observed_vs_matrices->original_texture_guest_objects[0]=17u;
    consumer.observed_vs_matrices->original_texture_guest_objects[1]=16u;
    consumer.observed_live_eor_effect_pass=aot::OriginalEffectPass{0xd6f16287u,0u};
    consumer.observed_live_pixel_shader_header.emplace();
    consumer.observed_live_pixel_shader_header->pixel_sampling.emplace();
    consumer.observed_live_pixel_shader_header->pixel_sampling->sampled_slots=3u;
    auto cascade_regs=std::make_shared<OriginalShaderRegisters>(*consumer.observed_shader_constants);
    cascade_regs->valid_pixel_fetch=3u;
    for(uint32_t slot=0;slot<2u;++slot) {
      auto& fetch=cascade_regs->pixel_fetch[slot];
      fetch[1]=22u;fetch[3]=0x1690u;fetch[5]=1u<<9;
      fetch[2]=slot?2047u|(2047u<<13):1279u|(719u<<13);
    }
    consumer.observed_shader_constants=cascade_regs;
    const auto cascade_plan=gpu::PlanOriginalNativeTargets(cascade_frame,1280,720);
    assert(cascade_plan && cascade_plan->format.original_graph.three_cascade_atlas_padding==
        std::set<uint32_t>{16u});
    auto wrong_pass=cascade_frame;
    wrong_pass.calls[0].observed_live_eor_effect_pass->pass_index=1u;
    assert(!gpu::PlanOriginalNativeTargets(wrong_pass,1280,720));
    auto wrong_caller=cascade_frame;
    wrong_caller.commands[3].lr=0x8263A014u;
    assert(!gpu::PlanOriginalNativeTargets(wrong_caller,1280,720));
    auto duplicated_tile=cascade_frame;
    duplicated_tile.commands[9].captured_resolve->destination={0,0};
    assert(!gpu::PlanOriginalNativeTargets(duplicated_tile,1280,720));
    auto wrong_clear_value=cascade_frame;
    wrong_clear_value.commands[2].captured_clear->depth=0.5f;
    assert(!gpu::PlanOriginalNativeTargets(wrong_clear_value,1280,720));
  }
  auto frame=Source();
  assert(ValidateOriginalCommandTimeline(frame));
  auto plan=gpu::PlanOriginalNativeTargets(frame,1280,720);
  assert(plan);
  // Initialized native RT contents survive a subsequent successful frame
  // only when the complete immutable target-image generation is reused.
  // Depth/stencil-only clears are never promoted to color initialization.
  {
    const auto physical_plan=gpu::PlanOriginalNativeTargets(frame,1280,720,
        nullptr,nullptr,nullptr,{1280,720});
    assert(physical_plan);
    gpu::PresentedOriginalTargetContentStore history_store;
    assert(!history_store.RecordAfterPresent(false,physical_plan->format,
        {1280,720},{1280,720},physical_plan->samples));
    assert(!history_store.Get()); // no failed submission may publish contents
    assert(history_store.RecordAfterPresent(true,physical_plan->format,
        {1280,720},{1280,720},physical_plan->samples));
    const auto* history=history_store.Get();
    assert(history && history->valid);
    assert(history->content.initialized_color.contains(4u));
    assert(history->content.completed_resolves.contains(3u));
    auto next=frame;
    ++next.sequence;
    // Source command 4 is the full RT4 color clear. Leave its Draw and
    // terminal Resolve intact to exercise persistent render-target contents.
    next.commands.erase(next.commands.begin()+4);
    const char* content_rejection=nullptr;
    assert(!gpu::PlanOriginalNativeTargets(next,0,0,&content_rejection,nullptr,
        nullptr,{1280,720}));
    assert(content_rejection &&
        (std::string_view(content_rejection)=="Resolve requires initialized color target" ||
         std::string_view(content_rejection)=="Draw blends with uninitialized RT0"));
    const auto inherited=gpu::PlanOriginalNativeTargets(next,0,0,&content_rejection,
        nullptr,nullptr,{1280,720},history);
    if(!inherited || !inherited->format.inherited_target_content)
      std::cerr<<"Content inheritance rejected: "<<(content_rejection?content_rejection:"no reason")<<'\n';
    assert(inherited && inherited->format.inherited_target_content);
    assert(inherited->format.target_content.initialized_color.contains(4u));
    assert(inherited->format.target_content.completed_resolves.contains(3u));
    // A resolution transition changes the physical image generation. Old
    // initialization evidence cannot authorize pixels in the resized image.
    const auto resized=gpu::PlanOriginalNativeTargets(next,0,0,&content_rejection,
        nullptr,nullptr,{2560,1440},history);
    assert(!resized);
    auto invalid_format=physical_plan->format;
    invalid_format.original_screen.final_resolve_to_front_buffer_verified=false;
    assert(!history_store.RecordAfterPresent(true,invalid_format,
        {1280,720},{1280,720},physical_plan->samples));
    assert(!history_store.Get()); // failed proof invalidates prior generation
  }
  // Re-resolve a region into an already initialized intermediate.
  // A full-cover scissor does not alter the source's pixel lattice.
  auto partial_resolve=frame;
  auto region=frame.commands[2];
  region.gpr[2]=0x1000;region.gpr[4]=0x2000;
  region.captured_resolve=OriginalResolveRegion{{8,8,32,32},{8,8}};
  region.captured_resolve_color_owner=2;
  region.captured_resolve_raster=OriginalRasterWindow{0,0,320,180,0,1,true,{0,0,320,180}};
  partial_resolve.commands.insert(partial_resolve.commands.begin()+3,region);
  assert(gpu::PlanOriginalNativeTargets(partial_resolve,1280,720));
  partial_resolve.commands[3].captured_resolve_raster->scissor={0,0,319,180};
  assert(!gpu::PlanOriginalNativeTargets(partial_resolve,1280,720));
  partial_resolve.commands[3].captured_resolve_raster->scissor={-8,-8,328,184};
  assert(gpu::PlanOriginalNativeTargets(partial_resolve,1280,720));
  partial_resolve.commands[3].captured_resolve_color_owner=4;
  assert(!gpu::PlanOriginalNativeTargets(partial_resolve,1280,720));
  // Multiple aligned partial copies can initialize a complete SRV.
  auto tiled=frame;
  tiled.commands[1]=Clear(2,320,184);
  auto left=region;left.captured_resolve=OriginalResolveRegion{{0,0,160,184},{0,0}};
  left.captured_resolve_raster=OriginalRasterWindow{0,0,320,184,0,1,false,{}};
  auto right=left;right.captured_resolve=OriginalResolveRegion{{160,0,320,184},{160,0}};
  tiled.commands[2]=left;
  tiled.commands.insert(tiled.commands.begin()+3,right);
  auto& tiled_draw=tiled.calls[0];
  tiled_draw.observed_vs_matrices->original_texture_guest_objects[0]=3u;
  tiled_draw.observed_live_pixel_shader_header.emplace();
  tiled_draw.observed_live_pixel_shader_header->pixel_sampling.emplace();
  tiled_draw.observed_live_pixel_shader_header->pixel_sampling->sampled_slots=1u;
  auto tiled_regs=std::make_shared<OriginalShaderRegisters>(*tiled_draw.observed_shader_constants);
  tiled_regs->valid_pixel_fetch=1u;
  tiled_regs->pixel_fetch[0][2]=319u|(183u<<13);
  tiled_regs->pixel_fetch[0][5]=1u<<9;
  tiled_draw.observed_shader_constants=tiled_regs;
  assert(gpu::PlanOriginalNativeTargets(tiled,1280,720));
  auto incomplete_copy=tiled;incomplete_copy.commands.erase(incomplete_copy.commands.begin()+3);
  assert(!gpu::PlanOriginalNativeTargets(incomplete_copy,1280,720));
  auto overlapping=tiled;overlapping.commands[3].captured_resolve->destination={0,0};
  assert(!gpu::PlanOriginalNativeTargets(overlapping,1280,720));
  incomplete_copy.calls[0].observed_live_pixel_shader_header.reset();
  assert(gpu::PlanOriginalNativeTargets(incomplete_copy,1280,720));
  // A distinct, source-captured color texture may be wider than its
  // source RT. Two exact copies initialize its complete sampling extent.
  auto wide_resolve=tiled;
  for(size_t k=2u;k<=3u;++k) {
    auto& copy=wide_resolve.commands[k];
    copy.captured_resolve=OriginalResolveRegion{{0,0,320,184},{int32_t((k-2u)*320u),0}};
    copy.captured_resolve_destination=OriginalResolveDestination{3u,640u,184u,6u};
  }
  auto wide_regs=std::make_shared<OriginalShaderRegisters>(*tiled_regs);
  wide_regs->pixel_fetch[0][2]=639u|(183u<<13);
  wide_resolve.calls[0].observed_shader_constants=wide_regs;
  const auto wide_plan=gpu::PlanOriginalNativeTargets(wide_resolve,1280,720);
  assert(wide_plan && (wide_plan->format.original_graph.extents.at(3u)==OriginalSurfaceExtent{640u,184u}));
  auto wide_missing=wide_resolve;
  wide_missing.commands.erase(wide_missing.commands.begin()+3);
  assert(!gpu::PlanOriginalNativeTargets(wide_missing,1280,720));
  auto wide_wrong_format=wide_resolve;
  wide_wrong_format.commands[2].captured_resolve_destination->format=29u;
  assert(!gpu::PlanOriginalNativeTargets(wide_wrong_format,1280,720));
  auto wide_wrong_owner=wide_resolve;
  wide_wrong_owner.commands[2].captured_resolve_destination->object=4u;
  assert(!gpu::PlanOriginalNativeTargets(wide_wrong_owner,1280,720));
  auto wide_no_witness=wide_resolve;
  wide_no_witness.commands[2].captured_resolve_destination.reset();
  assert(!gpu::PlanOriginalNativeTargets(wide_no_witness,1280,720));
  // Two real partial clears establish only their union. A partial
  // Resolve from a different source may update an already complete SRV.
  gpu::OriginalClearCoverage coverage;
  assert(!coverage.Add({8,8,20,32},320,180));
  assert(!coverage.Add({20,8,32,32},320,180));
  assert(coverage.Covers({8,8,32,32},320,180));
  assert(!coverage.Covers({8,8,33,32},320,180));
  assert(!coverage.Covers({8,8,32,32},640,180));
  auto region_only=frame;
  auto bind=frame.commands[0];bind.gpr[2]=6u;
  auto small_clear=Clear(6,320,180);
  small_clear.gpr[2]=0x1000u;
  small_clear.captured_clear->has_rect=true;
  small_clear.captured_clear->rect={8,8,32,32};
  auto partial_copy=region;partial_copy.captured_resolve_color_owner=6u;
  region_only.commands.insert(region_only.commands.begin()+3,{bind,small_clear,partial_copy});
  assert(gpu::PlanOriginalNativeTargets(region_only,1280,720));
  // A regional native multisample Resolve must not read outside its
  // source RECT. The already complete destination remains sampleable.
  // Repeat for 2x and 4x, then disprove source coverage by one texel.
  for(const uint32_t sample_code:{1u,2u}) {
    auto msaa_region=region_only;
    auto msaa_fixed=Fixed(320);
    msaa_fixed.original_register_values[0]|=sample_code<<16u;
    msaa_region.commands[4].captured_clear_fixed=
        std::make_shared<const OriginalXdkFixedGraphicsState>(msaa_fixed);
    const auto msaa_plan=gpu::PlanOriginalNativeTargets(msaa_region,1280,720);
    assert(msaa_plan && msaa_plan->format.original_graph.Samples(6u,0u)==(1u<<sample_code));
    assert(msaa_plan->format.original_graph.partial_msaa_sources.contains(6u));
    msaa_region.commands[4].captured_clear->rect[2]=31;
    assert(!gpu::PlanOriginalNativeTargets(msaa_region,1280,720));
  }
  region_only.commands[4].captured_clear->rect[2]=31;
  assert(!gpu::PlanOriginalNativeTargets(region_only,1280,720));
  region_only.commands[4].captured_clear->rect[2]=32;
  // A dependent original offscreen Draw confined to that initialized
  // scissor can blend before the partial copy. Expanding its viewport
  // into an uncovered column must reject the whole frame.
  auto offscreen_draw=region_only.calls[0];
  offscreen_draw.observed_vs_matrices=State(6,320,180);
  offscreen_draw.observed_vs_matrices->raster->scissor_enabled=true;
  offscreen_draw.observed_vs_matrices->raster->scissor={8,8,32,32};
  auto offscreen_regs=std::make_shared<OriginalShaderRegisters>();
  offscreen_regs->fixed_graphics_state=Fixed(320);
  offscreen_regs->fixed_graphics_state->original_register_values[43]=0x00010106u;
  offscreen_draw.observed_shader_constants=offscreen_regs;
  region_only.calls.insert(region_only.calls.begin(),offscreen_draw);
  for(auto& cmd:region_only.commands)if(cmd.draw_ordinal!=UINT32_MAX)++cmd.draw_ordinal;
  region_only.commands.insert(region_only.commands.begin()+5,
      RawCommand{CommandKind::DrawIndexedVertices,offscreen_draw.function,
                 offscreen_draw.lr,offscreen_draw.gpr,0});
  assert(gpu::PlanOriginalNativeTargets(region_only,1280,720));
  // Complete the binding witnesses for this existing regional blend/Resolve
  // fixture. No EDRAM import is needed for the initialized rectangle.
  auto regional_native=region_only;
  for(auto& d:regional_native.calls) {
    auto& live=*d.observed_vs_matrices;
    live.original_color_attachments.emplace();
    (*live.original_color_attachments)[0]={live.original_rt0_guest_object,live.original_color_extent};
  }
  uint32_t regional_active=0;
  for(auto& c:regional_native.commands) {
    if(c.kind==CommandKind::SetRenderTarget && !c.gpr[1])regional_active=c.gpr[2];
    if(c.kind==CommandKind::ClearF) {
      auto live=std::make_shared<OriginalVsMatrices>(*c.captured_clear_targets);
      live->original_color_attachments.emplace();
      (*live->original_color_attachments)[0]={live->original_rt0_guest_object,live->original_color_extent};
      c.captured_clear_targets=live;
    }
    if(c.kind==CommandKind::Resolve) {
      const auto size=regional_active==4u?OriginalSurfaceExtent{1280u,720u}:OriginalSurfaceExtent{320u,180u};
      auto live=std::make_shared<OriginalVsMatrices>(State(regional_active,size.width,size.height));
      live->original_color_attachments.emplace();
      (*live->original_color_attachments)[0]={regional_active,live->original_color_extent};
      c.captured_resolve_color_owner=regional_active;
      c.captured_resolve_targets=live;
      c.captured_resolve_fixed=std::make_shared<OriginalXdkFixedGraphicsState>(Fixed(size.width));
    }
  }
  const auto regional_plan=gpu::PlanOriginalNativeTargets(regional_native,1280,720);
  assert(regional_plan);
  assert(gpu::HasIndependentOriginalSurfaceEpochs(regional_native));
  assert(regional_plan->format.original_independent_surface_epochs);
  assert(regional_plan->format.original_graph.identical_color_backing.empty());
  for(const auto physical:{native::Size{1280,720},native::Size{2560,1440},native::Size{2560,1600}}) {
    const auto plan_at_size=gpu::PlanOriginalNativeTargets(regional_native,1280,720,nullptr,nullptr,nullptr,physical);
    assert(plan_at_size && plan_at_size->format.original_independent_surface_epochs);
  }
  // The authenticated logical surface description is enough even when
  // the legacy tile pitch is absent. Check the actual graph, not only
  // the boolean importer proof. Removing the description must reject it.
  auto regional_pitch=regional_native;
  const auto describe=[](OriginalVsMatrices& live) {
    auto& a=(*live.original_color_attachments)[0];
    a.description=OriginalSurfaceObject{a.guest_object,*a.extent,1u,0u,0u};
  };
  describe(*regional_pitch.calls[0].observed_vs_matrices);
  auto pitch_regs=std::make_shared<OriginalShaderRegisters>(*regional_pitch.calls[0].observed_shader_constants);
  pitch_regs->fixed_graphics_state->original_register_values[0]&=~0x3fffu;
  regional_pitch.calls[0].observed_shader_constants=pitch_regs;
  const auto pitch_plan=gpu::PlanOriginalNativeTargets(regional_pitch,1280,720,nullptr,nullptr,nullptr,{2560,1600});
  assert(pitch_plan && pitch_plan->format.original_independent_surface_epochs);
  (*regional_pitch.calls[0].observed_vs_matrices->original_color_attachments)[0].description.reset();
  assert(!gpu::PlanOriginalNativeTargets(regional_pitch,1280,720,nullptr,nullptr,nullptr,{2560,1600}));
  // A thin fractional viewport is NOT empty merely because no original
  // pixel centre lies inside it. It could be visible at 2560x1600.
  auto fractional=OriginalRasterWindow{31.9f,8,0.01f,4,0,1,false,{}};
  using Region=gpu::OriginalClearCoverage::Rect;
  assert((gpu::OriginalIndependentRasterReadRegion(fractional,{320,180})==Region{31,8,32,12}));
  fractional.x=320.f;
  assert((gpu::OriginalIndependentRasterReadRegion(fractional,{320,180})==Region{}));
  fractional.x=std::numeric_limits<float>::quiet_NaN();
  assert(!gpu::OriginalIndependentRasterReadRegion(fractional,{320,180}));

  regional_native.calls[0].observed_vs_matrices->raster->scissor[2]=33;
  assert(!gpu::HasIndependentOriginalSurfaceEpochs(regional_native));
  assert(!gpu::PlanOriginalNativeTargets(regional_native,1280,720));
  region_only.calls[0].observed_vs_matrices->raster->scissor[2]=33;
  assert(!gpu::PlanOriginalNativeTargets(region_only,1280,720));
  // Screen-space regional dependencies must use the physical pixel grid
  // and admit a frame only if both the full and fitted HUD raster are
  // covered. A later full Clear is still required for the final Resolve.
  {
    auto screen_region_frame=frame;
    auto& screen_region_clear=screen_region_frame.commands[4];
    screen_region_clear.gpr[2]=0x1000u;
    screen_region_clear.captured_clear->has_rect=true;
    screen_region_clear.captured_clear->rect={64,32,320,96};
    auto& screen_region_draw=screen_region_frame.calls[0];
    screen_region_draw.observed_vs_matrices->raster->scissor_enabled=true;
    screen_region_draw.observed_vs_matrices->raster->scissor={64,32,320,96};
    auto screen_region_regs=std::make_shared<OriginalShaderRegisters>(*screen_region_draw.observed_shader_constants);
    screen_region_regs->fixed_graphics_state->original_register_values[43]=0x00010106u;
    screen_region_draw.observed_shader_constants=screen_region_regs;
    screen_region_frame.commands.insert(screen_region_frame.commands.end()-2,Clear(4,1280,720));
    assert(!gpu::PlanOriginalNativeTargets(screen_region_frame,1280,720));
    assert(gpu::PlanOriginalNativeTargets(screen_region_frame,1280,720,nullptr,nullptr,nullptr,{1280,720}));
    assert(gpu::PlanOriginalNativeTargets(screen_region_frame,1280,720,nullptr,nullptr,nullptr,{2560,1440}));
    assert(!gpu::PlanOriginalNativeTargets(screen_region_frame,1280,720,nullptr,nullptr,nullptr,{2560,1600}));
    screen_region_frame.commands[4].captured_clear->rect={64,0,320,140};
    assert(gpu::PlanOriginalNativeTargets(screen_region_frame,1280,720,nullptr,nullptr,nullptr,{2560,1600}));
    screen_region_frame.commands.erase(screen_region_frame.commands.end()-3);
    assert(!gpu::PlanOriginalNativeTargets(screen_region_frame,1280,720,nullptr,nullptr,nullptr,{2560,1600}));
  }
  const auto auto_plan=gpu::PlanOriginalNativeTargets(frame);
  assert(auto_plan && auto_plan->format.original_graph==plan->format.original_graph);
  // A retained viewport can extend beyond the current RT. Its transform
  // is not the physical allocation size; only its scissor is intersected.
  // RT1..3 component masks do not bind or write additional surfaces.
  // Native PSO creation checks the exact fragment outputs separately.
  auto retained_mask=frame;
  auto mask_registers=std::make_shared<OriginalShaderRegisters>(*retained_mask.calls[0].observed_shader_constants);
  mask_registers->fixed_graphics_state->original_register_values[16+4]=0xffffu;
  retained_mask.calls[0].observed_shader_constants=mask_registers;
  assert(gpu::PlanOriginalNativeTargets(retained_mask,1280,720));
  mask_registers->fixed_graphics_state->original_register_values[16+4]=0x1000fu;
  assert(!gpu::PlanOriginalNativeTargets(retained_mask,1280,720));
  // An actual complete attachment snapshot proves that stale upper
  // channel bits address no image. Without it the same bits must survive
  // until the independent fragment-program check.
  auto complete=State(4,1280,720);
  assert(gpu::EffectiveOriginalColorWriteMask(complete,0xffffu)==0xffffu);
  complete.original_color_attachments.emplace();
  (*complete.original_color_attachments)[0]={4u,complete.original_color_extent};
  assert(gpu::EffectiveOriginalColorWriteMask(complete,0xffffu)==15u);
  assert(gpu::OriginalDrawColorAttachmentCount(complete,0xffffu)==1u);
  (*complete.original_color_attachments)[1]={8u,complete.original_color_extent};
  assert(gpu::EffectiveOriginalColorWriteMask(complete,0xffffu)==255u);
  assert(gpu::OriginalDrawColorAttachmentCount(complete,0xffffu)==2u);
  assert(gpu::OriginalDrawColorAttachmentCount(complete,0xff0fu)==1u);
  (*complete.original_color_attachments)[3]={12u,complete.original_color_extent};
  assert(gpu::EffectiveOriginalColorWriteMask(complete,0xffffu)==0xf0ffu);
  assert(!gpu::OriginalDrawColorAttachmentCount(complete,0xffffu));
  assert(gpu::OriginalDrawColorAttachmentCount(complete,0x00ffu)==2u);
  (*complete.original_color_attachments)[3].extent=OriginalSurfaceExtent{320,180};
  assert(gpu::OriginalDrawColorAttachmentCount(complete,0x00ffu)==2u);
  assert(!gpu::OriginalDrawColorAttachmentCount(complete,0xf0ffu));
  (*complete.original_color_attachments)[1].guest_object=9u;
  assert(!gpu::OriginalDrawColorAttachmentCount(complete,0x00ffu));
  (*complete.original_color_attachments)[1].guest_object=8u;
  (*complete.original_color_attachments)[3]={0u,complete.original_color_extent};
  assert(!gpu::EffectiveOriginalColorWriteMask(complete,15u));
  (*complete.original_color_attachments)[3]={};
  (*complete.original_color_attachments)[0].guest_object=99;
  assert(!gpu::EffectiveOriginalColorWriteMask(complete,15u));
  (*complete.original_color_attachments)[0].guest_object=4;
  assert(gpu::EffectiveOriginalColorWriteMask(complete,0x10000u)==0u);
  auto retained_raster=frame;
  retained_raster.calls[0].observed_vs_matrices->raster=
      OriginalRasterWindow{-16,-8,1600,900,0,1,false,{}};
  assert(gpu::PlanOriginalNativeTargets(retained_raster,1280,720));
  assert(!gpu::PlanOriginalNativeTargets(frame,1280,0));
  auto alternate=frame;
  alternate.commands[4]=Clear(4,1024,768);
  alternate.calls[0].observed_vs_matrices=State(4,1024,768);
  auto alternate_constants=std::make_shared<OriginalShaderRegisters>();
  alternate_constants->fixed_graphics_state=Fixed(1024);
  alternate.calls[0].observed_shader_constants=alternate_constants;
  const auto alternate_plan=gpu::PlanOriginalNativeTargets(alternate);
  assert(alternate_plan && !gpu::PlanOriginalNativeTargets(alternate,1280,720));
  const auto& alternate_graph=alternate_plan->format.original_graph;
  const auto source_extent=alternate_graph.SourceExtent(alternate_graph.final_color,{});
  assert(source_extent.width==1024 && source_extent.height==768);
  native::FrameSetup physical{};
  physical.backbuffer={2560,1600};physical.original_guest=source_extent;
  physical.engine_draw_hook_verified=true;physical.offline_shader_cache_verified=true;
  physical.projection_hook_verified=true;physical.samples=alternate_plan->samples;
  const auto physical_plan=native::PlanFrame(physical);
  const auto final_extent=alternate_graph.HostExtent(alternate_graph.final_color,physical_plan);
  assert(final_extent.width==2560 && final_extent.height==1600);
  // Same graph allocator and draw preflight must agree on the exact
  // offscreen size, including a half-screen 4x sample relayout.
  {
    gpu::OriginalNativeTargetGraph grid{};
    grid.extents={{1u,{1280,720}},{2u,{640,360}},{3u,{640,360}},{4u,{320,180}}};
    grid.sample_counts={{1u,1u},{2u,4u},{3u,4u},{4u,1u}};
    grid.color_sample_relayouts.emplace(2u,1u);
    // A Resolve of the 4x half-screen surface has one sample, but must
    // retain the same physical width/height as the actual source image.
    grid.colors={1u,2u,3u,4u};
    grid.resolves={5u,6u,7u};
    grid.extents.emplace(5u,xdk::OriginalSurfaceExtent{640,360});
    grid.extents.emplace(6u,xdk::OriginalSurfaceExtent{640,360});
    grid.extents.emplace(7u,xdk::OriginalSurfaceExtent{640,360});
    grid.sample_counts.emplace(5u,1u);
    grid.sample_counts.emplace(6u,1u);
    grid.sample_counts.emplace(7u,1u);
    grid.color_resolve_sources={{5u,{2u}},{6u,{3u}},{7u,{2u,3u}}};
    assert(grid.HasColorResolveSource(5u,2u));
    assert(!grid.HasColorResolveSource(5u,3u));
    assert(grid.HasColorResolveSource(7u,2u) && grid.HasColorResolveSource(7u,3u));
    assert(!grid.HasColorResolveSource(7u,0u) && !grid.HasColorResolveSource(7u,99u));
    assert(!grid.HasColorResolveSource(99u,2u) && !grid.HasColorResolveSource(2u,2u));
    auto invalid_owner=grid;
    invalid_owner.depth_resolves.emplace(5u,8u);
    assert(!invalid_owner.HasColorResolveSource(5u,2u));
    invalid_owner=grid;invalid_owner.color_resolve_sources[5u].clear();
    assert(!invalid_owner.HasColorResolveSource(5u,2u));
    grid.final_color=1u;grid.front_buffer=8u;
    assert(grid.HasFinalColorResolveSource(8u,1u));
    assert(!grid.HasFinalColorResolveSource(8u,2u) && !grid.HasFinalColorResolveSource(5u,1u));
    assert(!grid.HasFinalColorResolveSource(0u,1u) && !grid.HasColorResolveSource(8u,1u));
    native::FrameGeometry native_frame{};
    native_frame.original_guest={1280,720};
    native_frame.world={2560,1600};
    const auto scaled=grid.HostExtent(2u,native_frame);
    const auto independent=grid.HostExtent(3u,native_frame);
    const auto quarter=grid.HostExtent(4u,native_frame);
    assert(scaled.width==1280 && scaled.height==800);
    assert(independent.width==640 && independent.height==360);
    assert(quarter.width==320 && quarter.height==180);
    const auto resolved=grid.HostExtent(5u,native_frame);
    assert(resolved.width==1280 && resolved.height==800);
    const auto unchanged=grid.HostExtent(6u,native_frame);
    assert(unchanged.width==640 && unchanged.height==360);
    const auto incompatible=grid.HostExtent(7u,native_frame);
    assert(!incompatible.width && !incompatible.height);
    auto original_size=native_frame;
    original_size.world={1280,720};
    const auto compatible=grid.HostExtent(7u,original_size);
    assert(compatible.width==640 && compatible.height==360);
    gpu::OriginalClearCoverage clear;
    assert(!clear.Add({0,0,320,180},640,360));
    assert(clear.CoversMapped({0,0,640,400},640,360,scaled.width,scaled.height));
    assert(!clear.CoversMapped({0,0,641,400},640,360,scaled.width,scaled.height));
    native_frame.world={2561,1600};
    const auto padded=grid.HostExtent(2u,native_frame);
    assert(padded.width==1281 && padded.height==800);
    assert(grid.HostExtent(3u,native_frame).width==640);
    assert(grid.HostExtent(5u,native_frame).width==1281);
    assert(grid.HostExtent(6u,native_frame).width==640);
    // A different half-size DSV and MRT image can share the original
    // framebuffer. Merely matching 640x360/4x does not prove this:
    // the source-observed pair closure must establish ownership.
    native_frame.world={2560,1600};
    grid.depths={8u,9u};
    grid.extents.emplace(8u,xdk::OriginalSurfaceExtent{640,360});
    grid.extents.emplace(9u,xdk::OriginalSurfaceExtent{640,360});
    grid.sample_counts.emplace(8u,4u);
    grid.sample_counts.emplace(9u,4u);
    assert(grid.HasCompatibleDepthImage(2u,8u));
    assert(!grid.HasCompatibleNativeDepthImage(2u,8u,native_frame));
    grid.native_sample_grid_owners.insert(2u);
    gpu::PropagateNativeSampleGridOwners(grid.native_sample_grid_owners,
        {{2u,8u},{3u,8u}});
    assert(grid.HasCompatibleNativeDepthImage(2u,8u,native_frame));
    assert(grid.HasCompatibleNativeDepthImage(3u,8u,native_frame));
    assert(!grid.HasCompatibleNativeDepthImage(2u,9u,native_frame));
    assert(grid.HostExtent(9u,native_frame).width==640);
    const auto joined_resolve=grid.HostExtent(7u,native_frame);
    assert(joined_resolve.width==1280 && joined_resolve.height==800);
    native_frame.world={2561,1601};
    assert(grid.HasCompatibleNativeDepthImage(2u,8u,native_frame));
    assert(grid.HasCompatibleNativeDepthImage(3u,8u,native_frame));
    assert(!grid.HasCompatibleNativeDepthImage(2u,9u,native_frame));
    assert(!grid.RelayoutParticipant(3u) && grid.SharesNativeSampleGrid(3u));
    const auto joined_odd=grid.HostExtent(7u,native_frame);
    assert(joined_odd.width==1281 && joined_odd.height==801);
  }
  // Explicit disabling of unused higher color slots cannot change RT0,
  // its initialization, or its subsequent Resolve.
  auto unbind=frame;
  unbind.commands.insert(unbind.commands.begin()+1,
      RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,1,0}});
  unbind.commands.insert(unbind.commands.begin()+5,
      RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,3,0}});
  unbind.commands.insert(unbind.commands.end()-2,
      RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,2,0}});
  assert(ValidateOriginalCommandTimeline(unbind));
  const auto unbind_plan=gpu::PlanOriginalNativeTargets(unbind,1280,720);
  assert(unbind_plan && unbind_plan->format.original_graph==plan->format.original_graph);
  // A bound additional target with actual writes, or an invalid slot,
  // still needs explicit native support. The binding alone is not a write.
  auto mrt=unbind;mrt.commands[1].gpr[2]=6;
  auto mrt_regs=std::make_shared<OriginalShaderRegisters>(*mrt.calls[0].observed_shader_constants);
  mrt_regs->fixed_graphics_state->original_register_values[16+4]=0xffu;
  mrt.calls[0].observed_shader_constants=mrt_regs;
  assert(!gpu::PlanOriginalNativeTargets(mrt,1280,720));
  mrt=unbind;mrt.commands[1].gpr[1]=4;
  assert(!gpu::PlanOriginalNativeTargets(mrt,1280,720));
  // A temporary additional-slot selection that is replaced before any
  // Draw, Clear or Resolve must not invalidate the real RT0 chronology.
  auto logical_upper=frame;
  const RawCommand upper1{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,1,71}};
  const RawCommand upper3{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,3,73}};
  auto off1=upper1;off1.gpr[2]=0;
  auto off3=upper3;off3.gpr[2]=0;
  logical_upper.commands.insert(logical_upper.commands.begin()+1,{upper1,upper3,off1,off3});
  const auto upper_plan=gpu::PlanOriginalNativeTargets(logical_upper,1280,720);
  assert(upper_plan);
  const auto& upper_graph=upper_plan->format.original_graph;
  assert(upper_graph.HasUnusedUpperColor(1,71) && upper_graph.HasUnusedUpperColor(3,73));
  assert(!upper_graph.HasUnusedUpperColor(3,71) && !upper_graph.HasColor(71));
  assert(!upper_graph.extents.contains(71) && !upper_graph.color_formats.contains(73));
  assert(gpu::SameOriginalTargetStorage(plan->format.original_graph,upper_graph));
  // RT1 may stay selected through RT0-only Clear, Draw and Resolve.
  // Do not allocate guessed storage or drop any actual color writes.
  for(const size_t ordinal:{1u,2u,5u,6u}) {
    auto no_upper_write=frame;
    no_upper_write.commands.insert(no_upper_write.commands.begin()+ordinal,upper1);
    no_upper_write.commands.insert(no_upper_write.commands.end()-1,off1);
    const auto admitted=gpu::PlanOriginalNativeTargets(no_upper_write,1280,720);
    assert(admitted && admitted->format.original_graph.HasUnusedUpperColor(1,71));
    assert(gpu::SameOriginalTargetStorage(plan->format.original_graph,admitted->format.original_graph));
  }
  // Exhaust all 65,536 hardware color masks against all eight possible
  // combinations of bound upper slots. The reference expands each slot
  // into its four original channel bits.
  for(uint32_t bound=0;bound<=14u;bound+=2u) {
    uint32_t blocked=0;
    for(uint32_t slot=1;slot<=3;++slot)
      if(bound&(1u<<slot))blocked|=15u<<(4u*slot);
    for(uint32_t mask=0;mask<=0xffffu;++mask)
      assert(gpu::OriginalUpperColorWritesDisabled(bound,mask)==((mask&blocked)==0u));
  }
  for(uint32_t slot=1;slot<=3;++slot) {
    auto writing=frame;
    auto selection=upper1;selection.gpr[1]=slot;
    writing.commands.insert(writing.commands.begin()+5,selection);
    auto regs=std::make_shared<OriginalShaderRegisters>(*writing.calls[0].observed_shader_constants);
    regs->fixed_graphics_state->original_register_values[16+4]=15u|(1u<<(slot*4u));
    writing.calls[0].observed_shader_constants=regs;
    assert(!gpu::PlanOriginalNativeTargets(writing,1280,720));
    // A later rebind cannot authorize a previously rejected write.
    auto disabled=selection;disabled.gpr[2]=0;
    writing.commands.insert(writing.commands.begin()+7,disabled);
    assert(!gpu::PlanOriginalNativeTargets(writing,1280,720));
  }
  // Actual original MRT: RT1 was independently initialized as RT0
  // before its real upper-slot bind. The live Draw proves all identities.
  auto physical_mrt=frame;
  const RawCommand init_upper{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,0x100}};
  const RawCommand bind_upper{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,1,0x100}};
  physical_mrt.commands.insert(physical_mrt.commands.begin()+3,
      {init_upper,Clear(0x100,1280,720)});
  physical_mrt.commands.insert(physical_mrt.commands.begin()+7,bind_upper);
  auto& live=*physical_mrt.calls[0].observed_vs_matrices;
  live.original_color_attachments.emplace();
  (*live.original_color_attachments)[0]={4u,live.original_color_extent};
  (*live.original_color_attachments)[1]={0x100u,live.original_color_extent};
  auto physical_regs=std::make_shared<OriginalShaderRegisters>(*physical_mrt.calls[0].observed_shader_constants);
  physical_regs->fixed_graphics_state->original_register_values[16+4]=0xffu;
  physical_mrt.calls[0].observed_shader_constants=physical_regs;
  const auto physical_targets=gpu::PlanOriginalNativeTargets(physical_mrt,1280,720);
  assert(physical_targets);
  const auto actual_mrt=gpu::PlanOriginalNativeMrtAttachments(physical_targets->format.original_graph,live,2);
  assert(actual_mrt && actual_mrt->owners[1]==0x100u);
  auto masked_tail=live;
  (*masked_tail.original_color_attachments)[3]={0x300u,OriginalSurfaceExtent{320,180}};
  assert(gpu::OriginalDrawColorAttachmentCount(masked_tail,0xffu)==2u);
  const auto tail_plan=gpu::PlanOriginalNativeMrtAttachments(physical_targets->format.original_graph,masked_tail,2u);
  assert(tail_plan && tail_plan->owners==actual_mrt->owners);
  assert(!gpu::PlanOriginalNativeMrtAttachments(physical_targets->format.original_graph,masked_tail,4u));
  auto direct_mrt=frame;
  direct_mrt.commands.insert(direct_mrt.commands.begin()+4,bind_upper);
  auto clear_mrt=std::make_shared<OriginalVsMatrices>(live);
  direct_mrt.commands[5].captured_clear_targets=clear_mrt;
  direct_mrt.commands[5].captured_clear->flags=3u;
  direct_mrt.commands[5].gpr[1]=3u;
  direct_mrt.calls[0].observed_vs_matrices=live;
  direct_mrt.calls[0].observed_shader_constants=physical_regs;
  const auto direct_plan=gpu::PlanOriginalNativeTargets(direct_mrt,1280,720);
  assert(direct_plan && direct_plan->format.original_graph.HasColor(0x100u));
  auto resolve_upper=frame.commands[6];
  resolve_upper.gpr[1]=1u;resolve_upper.gpr[3]=0x200u;
  resolve_upper.captured_resolve_color_owner=0x100u;
  direct_mrt.commands.insert(direct_mrt.commands.end()-2,resolve_upper);
  const auto resolved_upper=gpu::PlanOriginalNativeTargets(direct_mrt,1280,720);
  assert(resolved_upper && resolved_upper->format.original_graph.HasResolve(0x200u));
  auto& upper_copy=direct_mrt.commands[direct_mrt.commands.size()-3];
  upper_copy.captured_resolve_targets=std::make_shared<const OriginalVsMatrices>(live);
  upper_copy.captured_resolve_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(
      *physical_regs->fixed_graphics_state);
  assert(gpu::PlanOriginalNativeTargets(direct_mrt,1280,720));
  auto wrong_upper_resolve=direct_mrt;
  auto wrong_layout=*upper_copy.captured_resolve_targets;
  (*wrong_layout.original_color_attachments)[1].extent=OriginalSurfaceExtent{320,180};
  wrong_upper_resolve.commands[wrong_upper_resolve.commands.size()-3].captured_resolve_targets=
      std::make_shared<const OriginalVsMatrices>(wrong_layout);
  assert(!gpu::PlanOriginalNativeTargets(wrong_upper_resolve,1280,720));
  wrong_upper_resolve=direct_mrt;
  auto wrong_fixed=*upper_copy.captured_resolve_fixed;
  wrong_fixed.original_guest_device=2;
  wrong_upper_resolve.commands[wrong_upper_resolve.commands.size()-3].captured_resolve_fixed=
      std::make_shared<const OriginalXdkFixedGraphicsState>(wrong_fixed);
  assert(!gpu::PlanOriginalNativeTargets(wrong_upper_resolve,1280,720));
  upper_copy.captured_resolve_color_owner=4u;
  assert(!gpu::PlanOriginalNativeTargets(direct_mrt,1280,720));
  // ClearF independently addresses a sparse upper slot; its image is
  // real even though no simultaneous Draw writes that slot.
  auto sparse_clear=frame;
  RawCommand bind_three=bind_upper;bind_three.gpr[1]=3u;bind_three.gpr[2]=0x300u;
  sparse_clear.commands.insert(sparse_clear.commands.begin()+4,bind_three);
  auto sparse_state=State(4,1280,720);
  sparse_state.original_color_attachments.emplace();
  (*sparse_state.original_color_attachments)[0]={4u,sparse_state.original_color_extent};
  (*sparse_state.original_color_attachments)[3]={0x300u,sparse_state.original_color_extent};
  sparse_clear.commands[5].captured_clear_targets=std::make_shared<OriginalVsMatrices>(sparse_state);
  sparse_clear.commands[5].captured_clear->flags=9u;
  sparse_clear.commands[5].gpr[1]=9u;
  sparse_clear.calls[0].observed_vs_matrices=sparse_state;
  auto resolve_three=resolve_upper;resolve_three.gpr[1]=3u;resolve_three.gpr[3]=0x400u;
  resolve_three.captured_resolve_color_owner=0x300u;
  sparse_clear.commands.insert(sparse_clear.commands.end()-2,resolve_three);
  const auto sparse_plan=gpu::PlanOriginalNativeTargets(sparse_clear,1280,720);
  assert(sparse_plan && sparse_plan->format.original_graph.HasColor(0x300u));
  assert(sparse_plan->format.original_graph.HasResolve(0x400u));
  const auto clear_three=gpu::PlanOriginalNativeClearOperations(sparse_plan->format.original_graph,
      sparse_clear.commands[5],4u);
  assert(clear_three && clear_three->count==2u && clear_three->operations[1].owner==0x300u);
  auto wrong_sparse=sparse_state;
  (*wrong_sparse.original_color_attachments)[3].extent=OriginalSurfaceExtent{320,180};
  assert(!gpu::VerifiedOriginalClearColorSlots(wrong_sparse,9u));
  (*wrong_sparse.original_color_attachments)[3]={4u,sparse_state.original_color_extent};
  assert(!gpu::VerifiedOriginalClearColorSlots(wrong_sparse,9u));
  assert(!gpu::VerifiedOriginalClearColorSlots(sparse_state,5u)); // absent RT2
  auto mismatched_mrt=physical_mrt;
  (*mismatched_mrt.calls[0].observed_vs_matrices->original_color_attachments)[1].guest_object=0x200u;
  assert(!gpu::PlanOriginalNativeTargets(mismatched_mrt,1280,720));
  auto uninitialized_mrt=physical_mrt;
  uninitialized_mrt.commands.erase(uninitialized_mrt.commands.begin()+3,uninitialized_mrt.commands.begin()+5);
  // Opaque RT1 writes need no previous contents, but do NOT prove
  // full attachment initialization for a later blend or Resolve.
  assert(gpu::PlanOriginalNativeTargets(uninitialized_mrt,1280,720));
  auto dependent_mrt=uninitialized_mrt;
  auto upper_blend=std::make_shared<OriginalShaderRegisters>(*physical_regs);
  constexpr size_t rb_blendcontrol1=16u+21u+5u+9u; // 0x2209
  upper_blend->fixed_graphics_state->original_register_values[rb_blendcontrol1]=0x00010106u;
  dependent_mrt.calls[0].observed_shader_constants=upper_blend;
  assert(gpu::OriginalColorReadsPrior(*upper_blend->fixed_graphics_state,1u));
  const char* upper_reason=nullptr;
  assert(!gpu::PlanOriginalNativeTargets(dependent_mrt,1280,720,&upper_reason));
  assert(upper_reason && std::string_view(upper_reason)=="Draw blends with uninitialized upper color attachment");
  uninitialized_mrt.commands.insert(uninitialized_mrt.commands.end()-2,resolve_upper);
  assert(!gpu::PlanOriginalNativeTargets(uninitialized_mrt,1280,720));
  assert(!gpu::OriginalUpperColorWritesDisabled(1u,0u));
  assert(!gpu::OriginalUpperColorWritesDisabled(2u,0x10000u));
  auto upper_clear=frame;
  upper_clear.commands.insert(upper_clear.commands.begin()+1,upper1);
  upper_clear.commands[2].gpr[1]=3u;
  upper_clear.commands[2].captured_clear->flags=3u;
  assert(!gpu::PlanOriginalNativeTargets(upper_clear,1280,720));
  auto upper_resolve=frame;
  upper_resolve.commands.insert(upper_resolve.commands.begin()+2,upper1);
  upper_resolve.commands[3].gpr[1]=1u;
  assert(!gpu::PlanOriginalNativeTargets(upper_resolve,1280,720));
  // Inherited RT0 is not invalidated by disabling a higher slot.
  auto inherited=unbind;inherited.commands.erase(inherited.commands.begin());
  assert(gpu::PlanOriginalNativeTargets(inherited,1280,720));
  // A temporary RT0 selection between actual passes has no allocation
  // owner until consumed. It must not reject an otherwise complete frame.
  auto transient_color=frame;
  const RawCommand temporary_rt{CommandKind::SetRenderTarget,0x8287F2C0u,
      0x8263A000u,{1,0,42}};
  transient_color.commands.insert(transient_color.commands.begin()+3,temporary_rt);
  const auto transient_color_plan=gpu::PlanOriginalNativeTargets(transient_color,1280,720);
  assert(transient_color_plan);
  const auto& transient_color_graph=transient_color_plan->format.original_graph;
  assert(transient_color_graph.HasUnusedColor(42) && !transient_color_graph.HasColor(42));
  assert(!transient_color_graph.extents.contains(42) &&
         !transient_color_graph.sample_counts.contains(42));
  assert(gpu::SameOriginalTargetStorage(plan->format.original_graph,transient_color_graph));
  // A null RT0 selects no physical surface, even between two real passes.
  auto detached=transient_color;
  detached.commands[3].gpr[2]=0;
  const auto detached_plan=gpu::PlanOriginalNativeTargets(detached,1280,720);
  assert(detached_plan && detached_plan->format.original_graph==plan->format.original_graph);
  assert(detached_plan->format.original_graph.HasUnusedColor(0));
  assert(!detached_plan->format.original_graph.HasColor(0));
  assert(!detached_plan->format.original_graph.unused_color_bindings.contains(0));
  RawCommand detach=temporary_rt;detach.gpr[2]=0;
  for(const size_t ordinal:{2u,4u,5u}) {
    auto consumed_detach=frame;
    consumed_detach.commands.insert(consumed_detach.commands.begin()+ordinal,detach);
    assert(!gpu::PlanOriginalNativeTargets(consumed_detach,1280,720));
  }
  // A sampled texture must not alias a logical RT0, including a selection
  // made later in the same source epoch.
  auto sampled_color=frame;
  auto& sample_draw_alias=sampled_color.calls[0];
  sample_draw_alias.observed_vs_matrices->original_texture_guest_objects[0]=42;
  sample_draw_alias.observed_live_pixel_shader_header.emplace();
  sample_draw_alias.observed_live_pixel_shader_header->pixel_sampling.emplace();
  sample_draw_alias.observed_live_pixel_shader_header->pixel_sampling->sampled_slots=1;
  assert(gpu::PlanOriginalNativeTargets(sampled_color,1280,720));
  sampled_color.commands.insert(sampled_color.commands.begin()+6,
      {temporary_rt,frame.commands[3]});
  assert(!gpu::PlanOriginalNativeTargets(sampled_color,1280,720));
  // A masked upper RT is still a render-surface owner. Its identical
  // object must not be sampled as an unrelated archive texture.
  auto upper_sample=frame;
  auto& upper_draw=upper_sample.calls[0];
  upper_draw.observed_live_pixel_shader_header.emplace();
  upper_draw.observed_live_pixel_shader_header->pixel_sampling.emplace();
  upper_draw.observed_live_pixel_shader_header->pixel_sampling->sampled_slots=1;
  upper_draw.observed_vs_matrices->original_texture_guest_objects[0]=0x100u;
  assert(gpu::PlanOriginalNativeTargets(upper_sample,1280,720));
  auto select_masked=bind_upper;
  upper_sample.commands.insert(upper_sample.commands.begin()+6,select_masked);
  assert(!gpu::PlanOriginalNativeTargets(upper_sample,1280,720));
  upper_sample.commands.erase(upper_sample.commands.begin()+6);
  upper_draw.observed_vs_matrices->original_color_attachments.emplace();
  auto& upper_colors=*upper_draw.observed_vs_matrices->original_color_attachments;
  upper_colors[0]={4u,upper_draw.observed_vs_matrices->original_color_extent};
  upper_colors[1]={0x100u,upper_draw.observed_vs_matrices->original_color_extent};
  assert(!gpu::PlanOriginalNativeTargets(upper_sample,1280,720));
  upper_draw.observed_vs_matrices->original_texture_guest_objects[0]=0x200u;
  assert(gpu::PlanOriginalNativeTargets(upper_sample,1280,720));
  // A next-frame bind after the terminal Resolve does not affect the
  // current frame's source texture owner.
  auto next_upper=frame;
  next_upper.calls[0].observed_live_pixel_shader_header=upper_draw.observed_live_pixel_shader_header;
  next_upper.calls[0].observed_vs_matrices->original_texture_guest_objects[0]=0x100u;
  next_upper.commands.insert(next_upper.commands.end()-1,select_masked);
  assert(gpu::PlanOriginalNativeTargets(next_upper,1280,720));
  auto invalid_unused=transient_color_graph;
  invalid_unused.unused_color_bindings.insert(2);
  native::FrameSetup unused_setup{};
  unused_setup.backbuffer={1280,720};unused_setup.original_guest={1280,720};
  unused_setup.engine_draw_hook_verified=true;unused_setup.offline_shader_cache_verified=true;
  assert(!gpu::OriginalTargetGraphFitsBudget(invalid_unused,native::PlanFrame(unused_setup)));
  // The same selection is NOT safe if a real Resolve, Clear or Draw
  // attempts to consume it. No previous physical RT may stand in for it.
  auto consumed_color=frame;
  consumed_color.commands.insert(consumed_color.commands.begin()+2,temporary_rt);
  assert(!gpu::PlanOriginalNativeTargets(consumed_color,1280,720));
  consumed_color=frame;
  consumed_color.commands.insert(consumed_color.commands.begin()+4,temporary_rt);
  assert(!gpu::PlanOriginalNativeTargets(consumed_color,1280,720));
  consumed_color=frame;
  consumed_color.commands.insert(consumed_color.commands.begin()+5,temporary_rt);
  assert(!gpu::PlanOriginalNativeTargets(consumed_color,1280,720));
  auto aliased_color=transient_color;
  aliased_color.commands[3].gpr[2]=3; // intermediate Resolve destination
  assert(!gpu::PlanOriginalNativeTargets(aliased_color,1280,720));
  aliased_color.commands[3].gpr[2]=5; // final Present destination
  assert(!gpu::PlanOriginalNativeTargets(aliased_color,1280,720));
  // Next-frame target setup after the terminal Resolve cannot redirect
  // the already determined output to a different physical attachment.
  auto terminal=frame;
  terminal.commands.insert(terminal.commands.end()-1,{
      RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,0,77}},
      RawCommand{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1,2,88}},
      RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,99}}});
  assert(ValidateOriginalCommandTimeline(terminal));
  const auto terminal_plan=gpu::PlanOriginalNativeTargets(terminal,1280,720);
  assert(terminal_plan && terminal_plan->format.original_graph==plan->format.original_graph);
  assert(!terminal_plan->format.original_graph.HasColor(77));
  assert(!terminal_plan->format.original_graph.HasDepth(99));
  auto invalid_terminal=terminal;
  invalid_terminal.commands[invalid_terminal.commands.size()-4].gpr[1]=4;
  assert(!gpu::PlanOriginalNativeTargets(invalid_terminal,1280,720));
  invalid_terminal=terminal;
  invalid_terminal.commands[invalid_terminal.commands.size()-2].gpr[0]=2;
  assert(!gpu::PlanOriginalNativeTargets(invalid_terminal,1280,720));
  invalid_terminal=terminal;
  invalid_terminal.commands.insert(invalid_terminal.commands.end()-1,Clear(77,1280,720));
  assert(!gpu::PlanOriginalNativeTargets(invalid_terminal,1280,720));
  invalid_terminal=terminal;
  invalid_terminal.commands.insert(invalid_terminal.commands.end()-1,frame.commands[6]);
  assert(!gpu::PlanOriginalNativeTargets(invalid_terminal,1280,720));
  const auto& graph=plan->format.original_graph;
  assert(graph.first_color==2 && graph.final_color==4 && graph.front_buffer==5);
  assert(graph.HasColor(2) && graph.HasColor(4) && graph.HasResolve(3));
  assert(graph.extents.at(3).width==320 && graph.extents.at(3).height==180);
  native::FrameSetup setup{};setup.backbuffer={2560,1600};setup.original_guest={1280,720};
  setup.engine_draw_hook_verified=true;setup.offline_shader_cache_verified=true;
  setup.projection_hook_verified=true;setup.samples=plan->samples;
  assert(gpu::OriginalTargetGraphFitsBudget(graph,native::PlanFrame(setup)));
  auto rotated=frame;
  rotated.commands[rotated.commands.size()-2].gpr[3]=7;
  rotated.commands.back().gpr[1]=7;
  const auto next=gpu::PlanOriginalNativeTargets(rotated,1280,720);
  assert(next && next->format.original_graph.front_buffer==7);
  assert(gpu::SameOriginalTargetStorage(graph,next->format.original_graph));
  assert(graph!=next->format.original_graph);
  auto changed_start=next->format.original_graph;
  changed_start.first_color=changed_start.final_color;
  assert(changed_start!=next->format.original_graph);
  assert(gpu::SameOriginalTargetStorage(graph,changed_start));
  changed_start.first_color=UINT32_MAX;
  assert(!gpu::SameOriginalTargetStorage(graph,changed_start));
  auto incompatible=next->format.original_graph;
  incompatible.extents.at(2).width=640;
  assert(!gpu::SameOriginalTargetStorage(graph,incompatible));
  incompatible=next->format.original_graph;
  incompatible.front_buffer=2;
  assert(!gpu::SameOriginalTargetStorage(graph,incompatible));
  incompatible=next->format.original_graph;
  incompatible.sample_counts.at(7)=4;
  assert(!gpu::SameOriginalTargetStorage(graph,incompatible));
  // A color-only intermediate Resolve may occur while a depth target
  // belonging to the NEXT larger pass is already selected.
  auto mixed=frame;
  auto state=*mixed.commands[4].captured_clear_targets;
  state.original_depth_guest_object=8;
  state.original_depth_extent=OriginalSurfaceExtent{1280,720};
  mixed.commands[4].captured_clear_targets=std::make_shared<const OriginalVsMatrices>(state);
  // This is a real depth consumer, not just a retained matching binding.
  mixed.commands[4].captured_clear->flags=mixed.commands[4].gpr[1]=0x11u;
  mixed.calls[0].observed_vs_matrices=state;
  mixed.commands.insert(mixed.commands.begin()+2,
      RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,8}});
  auto mixed_plan=gpu::PlanOriginalNativeTargets(mixed,1280,720);
  assert(mixed_plan && mixed_plan->format.original_graph.HasDepth(8));
  // Original depth ALWAYS and stencil ALWAYS/KEEP do not observe the
  // old attachment. Preserve the real original pass without inventing
  // initialized depth/stencil; later LESS/EQUAL must still be rejected.
  auto independent_ds=mixed;
  independent_ds.commands[5].captured_clear->flags=1u;
  independent_ds.commands[5].gpr[1]=1u;
  auto ds_regs=std::make_shared<OriginalShaderRegisters>(*independent_ds.calls[0].observed_shader_constants);
  auto& ds_fixed=*ds_regs->fixed_graphics_state;
  constexpr size_t depth_index=16+21+5;
  ds_fixed.original_register_values[depth_index]=0x72u;
  independent_ds.calls[0].observed_shader_constants=ds_regs;
  assert(gpu::PlanOriginalNativeTargets(independent_ds,1280,720));
  ds_fixed.original_register_values[depth_index]=0x12u;
  const char* ds_reason=nullptr;
  assert(!gpu::PlanOriginalNativeTargets(independent_ds,1280,720,&ds_reason));
  assert(ds_reason && std::string_view(ds_reason)=="Draw compares uninitialized depth");
  ds_fixed.original_register_values[depth_index]=0x701u;
  ds_fixed.original_register_values[16+13]=0x00ffff00u;
  assert(gpu::PlanOriginalNativeTargets(independent_ds,1280,720));
  ds_fixed.original_register_values[depth_index]=0x201u;
  assert(!gpu::PlanOriginalNativeTargets(independent_ds,1280,720,&ds_reason));
  assert(ds_reason && std::string_view(ds_reason)=="Draw reads uninitialized stencil");
  ds_fixed.original_register_values[16+13]=0x00ff0000u;
  assert(gpu::PlanOriginalNativeTargets(independent_ds,1280,720));
  // NEVER/ALWAYS and zero-mask stencil comparisons select only their
  // reachable operation; disabled depth can never take the zfail branch.
  assert(!gpu::OriginalStencilReadsPrior(ds_fixed,0x3701u)); // unreachable fail
  assert(gpu::OriginalStencilReadsPrior(ds_fixed,0xc701u)); // reachable increment
  assert(!gpu::OriginalStencilReadsPrior(ds_fixed,0x60701u)); // depth disabled
  assert(gpu::OriginalStencilReadsPrior(ds_fixed,0x60703u)); // depth NEVER
  assert(!gpu::OriginalStencilReadsPrior(ds_fixed,0x60773u)); // depth ALWAYS
  assert(!gpu::OriginalStencilReadsPrior(ds_fixed,0x3201u)); // zero-mask EQUAL: fail unreachable
  assert(gpu::OriginalStencilReadsPrior(ds_fixed,0x3101u)); // zero-mask LESS: fail reachable
  // The real draw has a bound depth image, but only color was cleared.
  // Stencil NEVER/zero-mask LESS prevents the uninitialized depth test.
  ds_fixed.original_register_values[depth_index]=0x13u;
  assert(gpu::PlanOriginalNativeTargets(independent_ds,1280,720));
  ds_fixed.original_register_values[depth_index]=0x113u;
  assert(gpu::PlanOriginalNativeTargets(independent_ds,1280,720));
  // A possible passing face still requires initialized depth.
  ds_fixed.original_register_values[depth_index]=0x713u;
  assert(!gpu::PlanOriginalNativeTargets(independent_ds,1280,720,&ds_reason));
  ds_fixed.original_register_values[depth_index]=0x00700193u;
  assert(!gpu::PlanOriginalNativeTargets(independent_ds,1280,720,&ds_reason));
  assert(ds_reason && std::string_view(ds_reason)=="Draw compares uninitialized depth");
  // Back ALWAYS/front zero-mask LESS only needs prior depth if the
  // back-facing triangles are reachable. The exact PSO culls them.
  constexpr size_t raster_index=depth_index+5u;
  ds_fixed.original_register_values[raster_index]=2u;
  assert(gpu::OriginalStencilRasterFaces(independent_ds.calls[0],ds_fixed)==1u);
  assert(gpu::PlanOriginalNativeTargets(independent_ds,1280,720));
  ds_fixed.original_register_values[raster_index]=1u;
  assert(gpu::OriginalStencilRasterFaces(independent_ds.calls[0],ds_fixed)==2u);
  assert(!gpu::PlanOriginalNativeTargets(independent_ds,1280,720,&ds_reason));
  ds_fixed.original_register_values[raster_index]=0u;
  assert(gpu::OriginalStencilRasterFaces(independent_ds.calls[0],ds_fixed)==3u);
  auto rectangle=independent_ds.calls[0];
  rectangle.gpr[1]=kOriginalRectList;
  assert(IsOriginalRuntimeRectDraw(rectangle));
  assert(gpu::OriginalStencilRasterFaces(rectangle,ds_fixed)==1u);
  assert(!gpu::OriginalStencilMayPass(ds_fixed,0x00700193u,
      gpu::OriginalStencilRasterFaces(rectangle,ds_fixed)));
  // Single-sided mode uses the front equation even with front culling.
  assert(gpu::OriginalStencilMayPass(ds_fixed,0x701u,2u));
  assert(gpu::OriginalStencilReadsPrior(ds_fixed,0xc701u,2u));
  // A culled face's stencil comparison cannot read the attachment.
  ds_fixed.original_register_values[16+12]=0x00ffff00u;
  assert(gpu::OriginalStencilReadsPrior(ds_fixed,0x00200781u,3u));
  assert(!gpu::OriginalStencilReadsPrior(ds_fixed,0x00200781u,1u));
  ds_fixed.original_register_values[16+12]=0u;
  for(uint32_t compare=0;compare<8;++compare) {
    assert(gpu::OriginalDepthReadsPrior(2u|(compare<<4u))==(compare!=0u && compare!=7u));
    assert(!gpu::OriginalDepthReadsPrior(compare<<4u));
  }
  // An independently rebound depth target is unused by a color-only
  // clear. The later matching main pass proves its true size/sample count.
  auto color_only=mixed;
  auto color_clear=Clear(2,320,180);
  auto color_state=*color_clear.captured_clear_targets;
  color_state.original_depth_guest_object=8;
  color_state.original_depth_extent=OriginalSurfaceExtent{1280,720};
  color_clear.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(color_state);
  color_only.commands.insert(color_only.commands.begin()+3,color_clear);
  const auto color_plan=gpu::PlanOriginalNativeTargets(color_only,1280,720);
  assert(color_plan && color_plan->format.original_graph.HasDepth(8));
  assert(color_plan->format.original_graph.extents.at(8).width==1280);
  // An inactive depth snapshot can report a stale extent. Only the real
  // depth-consuming pass establishes the physical native image.
  auto stale_depth=color_only;
  auto stale_state=*stale_depth.commands[3].captured_clear_targets;
  stale_state.original_depth_extent=OriginalSurfaceExtent{320,180};
  stale_depth.commands[3].captured_clear_targets=
      std::make_shared<const OriginalVsMatrices>(stale_state);
  const char* rejection=nullptr;
  const auto stale_plan=gpu::PlanOriginalNativeTargets(stale_depth,1280,720,&rejection);
  assert(stale_plan && !rejection &&
         stale_plan->format.original_graph==color_plan->format.original_graph);
  // If the same operation really consumes depth, the mismatch remains
  // an error: the actual two physical allocations cannot be reconciled.
  stale_depth.commands[3].captured_clear->flags=stale_depth.commands[3].gpr[1]=0x11u;
  assert(!gpu::PlanOriginalNativeTargets(stale_depth,1280,720,&rejection));
  assert(rejection);
  // The very first source pass can already retain the larger depth
  // attachment. BeginScene must defer the incompatible Vulkan pair,
  // rather than binding it before replay reaches the color-only clear.
  auto initial_mismatch=mixed;
  auto initial=*initial_mismatch.commands[1].captured_clear_targets;
  initial.original_depth_guest_object=8;
  initial.original_depth_extent=OriginalSurfaceExtent{1280,720};
  initial_mismatch.commands[1].captured_clear_targets=
      std::make_shared<const OriginalVsMatrices>(initial);
  // Move the genuine depth selection ahead of the first clear.
  std::swap(initial_mismatch.commands[1],initial_mismatch.commands[2]);
  const auto initial_plan=gpu::PlanOriginalNativeTargets(initial_mismatch,1280,720);
  assert(initial_plan);
  const auto& initial_graph=initial_plan->format.original_graph;
  assert(initial_graph.first_color==2 && initial_graph.first_depth==8);
  assert(initial_graph.extents.at(2).width==320 &&
         initial_graph.extents.at(8).width==1280);
  // An actual color-only Draw before the depth owner is used at its
  // proper size must preserve both original draws and both resolves.
  auto color_draw=initial_mismatch;
  auto early_draw=color_draw.calls.front();
  early_draw.observed_vs_matrices=initial;
  auto early_constants=std::make_shared<OriginalShaderRegisters>();
  early_constants->fixed_graphics_state=Fixed(320);
  early_draw.observed_shader_constants=early_constants;
  color_draw.calls.insert(color_draw.calls.begin(),early_draw);
  for(auto& cmd:color_draw.commands)if(cmd.draw_ordinal!=UINT32_MAX)++cmd.draw_ordinal;
  color_draw.commands.insert(color_draw.commands.begin()+3,
      RawCommand{CommandKind::DrawIndexedVertices,early_draw.function,early_draw.lr,early_draw.gpr,0});
  const auto color_draw_plan=gpu::PlanOriginalNativeTargets(color_draw,1280,720);
  assert(color_draw_plan);
  const auto& draw_graph=color_draw_plan->format.original_graph;
  assert(!gpu::OriginalDrawDepthAttachment(draw_graph,initial));
  assert(gpu::OriginalDrawDepthAttachment(draw_graph,*color_draw.calls[1].observed_vs_matrices));
  auto invalid_early=Fixed(320);
  invalid_early.original_register_values[16+21+5]=2u; // depth enabled
  auto invalid_constants=std::make_shared<OriginalShaderRegisters>();
  invalid_constants->fixed_graphics_state=invalid_early;
  color_draw.calls[0].observed_shader_constants=invalid_constants;
  assert(!gpu::PlanOriginalNativeTargets(color_draw,1280,720));
  // Identical attachment owners and formats, different initial depth
  // selection; do not recreate GPU storage for a normal pass transition.
  assert(gpu::SameOriginalTargetStorage(mixed_plan->format.original_graph,initial_graph));
  // A retained depth attachment that is never consumed by this frame
  // has no proven sample count. The original color-only pass still
  // has a valid Vulkan graph and must not allocate a guessed depth image.
  auto unused=frame;
  auto retained=*unused.commands[1].captured_clear_targets;
  retained.original_depth_guest_object=8;
  retained.original_depth_extent=OriginalSurfaceExtent{1280,720};
  unused.commands[1].captured_clear_targets=
      std::make_shared<const OriginalVsMatrices>(retained);
  unused.commands.insert(unused.commands.begin(),
      RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,8}});
  unused.commands.insert(unused.commands.begin()+4,
      RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,0}});
  const auto unused_plan=gpu::PlanOriginalNativeTargets(unused,1280,720);
  assert(unused_plan && unused_plan->format.depth==gpu::NativeDepthFormat::None);
  const auto& unused_graph=unused_plan->format.original_graph;
  assert(unused_graph.first_depth==8 && unused_graph.HasDepth(8));
  assert(!unused_graph.HasDepthImage(8) && unused_graph.unused_depth_bindings.contains(8));
  assert(!unused_graph.sample_counts.contains(8));
  assert(gpu::OriginalTargetGraphFitsBudget(unused_graph,native::PlanFrame(setup)));
  // A retained unused depth pointer may have no readable size until
  // later use. This must not discard the original color-only frame.
  auto unknown_extent=unused;
  auto unknown_state=*unknown_extent.commands[2].captured_clear_targets;
  unknown_state.original_depth_extent.reset();
  unknown_extent.commands[2].captured_clear_targets=
      std::make_shared<const OriginalVsMatrices>(unknown_state);
  const auto unknown_plan=gpu::PlanOriginalNativeTargets(unknown_extent,1280,720);
  assert(unknown_plan && unknown_plan->format.original_graph.HasDepth(8));
  assert(!unknown_plan->format.original_graph.extents.contains(8));
  assert(!unknown_plan->format.original_graph.HasDepthImage(8));
  unknown_extent.commands[2].captured_clear->flags=unknown_extent.commands[2].gpr[1]=0x11u;
  assert(!gpu::PlanOriginalNativeTargets(unknown_extent,1280,720));
  // A transient depth selection may occur exclusively between Clear and
  // color Resolve. Replay the genuine selection without inventing storage.
  auto transient_depth=frame;
  transient_depth.commands.insert(transient_depth.commands.begin()+2,
      RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,8}});
  transient_depth.commands.insert(transient_depth.commands.begin()+4,
      RawCommand{CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1,0}});
  const auto transient_plan=gpu::PlanOriginalNativeTargets(transient_depth,1280,720);
  assert(transient_plan && transient_plan->format.original_graph.HasDepth(8));
  assert(!transient_plan->format.original_graph.HasDepthImage(8));
  assert(!transient_plan->format.original_graph.extents.contains(8));
  // Only physical allocations determine storage reuse. Per-frame
  // metadata still changes and must be adopted before the next replay.
  assert(gpu::SameOriginalTargetStorage(graph,unused_graph));
  assert(gpu::SameOriginalTargetStorage(unused_graph,graph));
  assert(gpu::SameOriginalTargetStorage(unused_graph,unknown_plan->format.original_graph));
  assert(gpu::SameOriginalTargetStorage(graph,transient_plan->format.original_graph));
  auto renamed_depth=unused_graph;
  renamed_depth.unused_depth_bindings.erase(8);
  renamed_depth.unused_depth_bindings.insert(9);
  renamed_depth.first_depth=9;
  renamed_depth.extents.erase(8);
  renamed_depth.extents.emplace(9,OriginalSurfaceExtent{320,180});
  assert(gpu::SameOriginalTargetStorage(unused_graph,renamed_depth));
  renamed_depth.sample_counts[9]=1;
  assert(!gpu::SameOriginalTargetStorage(unused_graph,renamed_depth));
  renamed_depth.sample_counts.erase(9);
  renamed_depth.extents.at(4).width=640;
  assert(!gpu::SameOriginalTargetStorage(unused_graph,renamed_depth));
  // A retained depth surface can have the same extent but an unsupported
  // depth encoding. A color-only operation never reads or writes it.
  auto same_extent=unused;
  auto same_state=*same_extent.commands[2].captured_clear_targets;
  same_state.original_depth_extent=OriginalSurfaceExtent{320,180};
  same_extent.commands[2].captured_clear_targets=
      std::make_shared<const OriginalVsMatrices>(same_state);
  auto unused_fixed=Fixed(320);
  unused_fixed.original_register_values[2]|=1u<<16; // 20e4 depth encoding
  same_extent.commands[2].captured_clear_fixed=
      std::make_shared<const OriginalXdkFixedGraphicsState>(unused_fixed);
  const auto same_plan=gpu::PlanOriginalNativeTargets(same_extent,1280,720);
  assert(same_plan && same_plan->format.depth==gpu::NativeDepthFormat::None);
  assert(same_plan->format.original_graph.unused_depth_bindings.contains(8));
  assert(!same_plan->format.original_graph.sample_counts.contains(8));
  // A real 1x ClearF authenticates the float24 owner. The original
  // unused-depth graph must not be reused for this distinct allocation.
  same_extent.commands[2].captured_clear->flags=0x31u;
  same_extent.commands[2].gpr[1]=0x31u;
  const auto float_plan=gpu::PlanOriginalNativeTargets(same_extent,1280,720);
  assert(float_plan && float_plan->format.original_graph.HasDepthImage(8));
  assert(float_plan->format.original_graph.float24_depth_owners.contains(8));
  assert(float_plan->format.original_graph.DepthFormat(8,gpu::NativeDepthFormat::D24S8)==gpu::NativeDepthFormat::D24FS8);
  auto changed_encoding=float_plan->format.original_graph;
  changed_encoding.float24_depth_owners.clear();
  assert(!gpu::SameOriginalTargetStorage(changed_encoding,float_plan->format.original_graph));
  auto sample_fixed=*same_extent.commands[2].captured_clear_fixed;
  sample_fixed.original_register_values[0]|=1u<<16u;
  assert(!gpu::ResolveOriginalXdkSurfaceFormats(same_state,sample_fixed));
  const auto clear_msaa=gpu::ResolveOriginalXdkSurfaceFormats(same_state,sample_fixed,true,true);
  assert(clear_msaa && clear_msaa->samples==2u && clear_msaa->format.depth==gpu::NativeDepthFormat::D24FS8);
  auto illegal_depth_clear=unused;
  illegal_depth_clear.commands[2].captured_clear->flags=0x11u;
  illegal_depth_clear.commands[2].gpr[1]=0x11u;
  assert(!gpu::PlanOriginalNativeTargets(illegal_depth_clear,1280,720));
  auto aliased_resolve_frame=unused;
  aliased_resolve_frame.commands[3].gpr[3]=8;
  assert(!gpu::PlanOriginalNativeTargets(aliased_resolve_frame,1280,720));
  auto invalid_start=initial_graph;
  invalid_start.first_depth=UINT32_MAX;
  assert(!gpu::SameOriginalTargetStorage(initial_graph,invalid_start));
  // Same extent does not prove same sample count. The first color-only
  // pass uses 1x; the retained depth belongs to the later 4x pass.
  auto sample_transition=initial_mismatch;
  auto early=State(2,1280,720);
  early.original_depth_guest_object=8;
  early.original_depth_extent=OriginalSurfaceExtent{1280,720};
  sample_transition.commands[2].captured_clear_targets=
      std::make_shared<const OriginalVsMatrices>(early);
  sample_transition.commands[2].captured_clear_fixed=
      std::make_shared<const OriginalXdkFixedGraphicsState>(Fixed(1280));
  auto main_fixed=Fixed(1280);
  main_fixed.original_register_values[0]|=2u<<16;
  sample_transition.commands[5].captured_clear_fixed=
      std::make_shared<const OriginalXdkFixedGraphicsState>(main_fixed);
  auto main_constants=std::make_shared<OriginalShaderRegisters>();
  main_constants->fixed_graphics_state=main_fixed;
  sample_transition.calls[0].observed_shader_constants=main_constants;
  const auto sample_plan=gpu::PlanOriginalNativeTargets(sample_transition,1280,720);
  assert(sample_plan);
  const auto& sample_graph=sample_plan->format.original_graph;
  assert(sample_graph.Samples(2,0)==1 && sample_graph.Samples(4,0)==4 &&
         sample_graph.Samples(8,0)==4);
  // Same-sized retained depth from a later 4x pass is not a 1x attachment.
  // The original early color-only Draw must not assign it the wrong samples.
  auto sample_draw=sample_transition;
  auto early_sample_draw=sample_draw.calls.front();
  early_sample_draw.observed_vs_matrices=early;
  auto early_sample_constants=std::make_shared<OriginalShaderRegisters>();
  auto early_sample_fixed=Fixed(1280);
  early_sample_fixed.original_register_values[2]|=1u<<16; // inactive depth encoding
  early_sample_constants->fixed_graphics_state=early_sample_fixed;
  early_sample_draw.observed_shader_constants=early_sample_constants;
  sample_draw.calls.insert(sample_draw.calls.begin(),early_sample_draw);
  for(auto& cmd:sample_draw.commands)if(cmd.draw_ordinal!=UINT32_MAX)++cmd.draw_ordinal;
  sample_draw.commands.insert(sample_draw.commands.begin()+3,
      RawCommand{CommandKind::DrawIndexedVertices,early_sample_draw.function,
                 early_sample_draw.lr,early_sample_draw.gpr,0});
  const auto sample_draw_plan=gpu::PlanOriginalNativeTargets(sample_draw,1280,720);
  assert(sample_draw_plan);
  assert(!gpu::OriginalDrawDepthAttachment(sample_draw_plan->format.original_graph,early));
  assert(sample_draw_plan->format.original_graph.Samples(8,0)==4);
  // A real combined clear in the first pass would instead consume
  // the depth at 1x and must reject the inconsistent subsequent 4x Draw.
  sample_transition.commands[2].captured_clear->flags=0x11u;
  sample_transition.commands[2].gpr[1]=0x11u;
  assert(!gpu::PlanOriginalNativeTargets(sample_transition,1280,720));
  // The same mismatched pair is still NOT legal for a combined clear.
  auto bad_clear=mixed;
  auto bad=Clear(2,320,180);
  bad.captured_clear->flags=0x11;bad.gpr[1]=0x11;
  auto bad_state=*bad.captured_clear_targets;
  bad_state.original_depth_guest_object=8;
  bad_state.original_depth_extent=OriginalSurfaceExtent{1280,720};
  bad.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(bad_state);
  bad_clear.commands.insert(bad_clear.commands.begin()+3,bad);
  assert(!gpu::PlanOriginalNativeTargets(bad_clear,1280,720));
  auto missing=frame;missing.commands[1].captured_clear_targets.reset();
  assert(!gpu::PlanOriginalNativeTargets(missing,1280,720));
  auto wrong=frame;auto wrong_state=*wrong.commands[1].captured_clear_targets;
  wrong_state.original_rt0_guest_object=6;
  wrong.commands[1].captured_clear_targets=std::make_shared<const OriginalVsMatrices>(wrong_state);
  assert(!gpu::PlanOriginalNativeTargets(wrong,1280,720));
  auto other_device=frame;auto wrong_clear_device_fixed=*other_device.commands[1].captured_clear_fixed;
  wrong_clear_device_fixed.original_guest_device=99;
  other_device.commands[1].captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(wrong_clear_device_fixed);
  assert(!gpu::PlanOriginalNativeTargets(other_device,1280,720));
  // The independent importer must accept source-only draws before a
  // later genuine clear, without granting an early Resolve or aliasing.
  {
    auto independent=Source();
    const auto shadow=[](OriginalVsMatrices state) {
      state.original_color_attachments.emplace();
      (*state.original_color_attachments)[0]={state.original_rt0_guest_object,state.original_color_extent};
      return state;
    };
    for(auto& cmd:independent.commands) {
      if(cmd.captured_clear_targets)cmd.captured_clear_targets=
          std::make_shared<const OriginalVsMatrices>(shadow(*cmd.captured_clear_targets));
      if(cmd.kind==CommandKind::Resolve) {
        const bool first=cmd.gpr[3]==3u;
        cmd.captured_resolve_color_owner=first?2u:4u;
        cmd.captured_resolve_targets=std::make_shared<const OriginalVsMatrices>(
            shadow(State(first?2u:4u,first?320u:1280u,first?180u:720u)));
      }
    }
    independent.calls[0].observed_vs_matrices=shadow(*independent.calls[0].observed_vs_matrices);
    assert(gpu::HasIndependentOriginalSurfaceEpochs(independent));
    {
      // A stale bound texture is not a shader read. Preserve the old
      // conservative rejection until its exact stage/Draw is known.
      auto alias=independent;
      auto& d=alias.calls[0];
      auto& alias_matrices=*d.observed_vs_matrices;
      alias_matrices.original_ps_guest_object=0x1000u;
      alias_matrices.original_texture_guest_objects[7]=4u;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(alias));
      auto& ps=d.observed_live_pixel_shader_header.emplace();
      ps.original_xdk_shader_guest_object=0x1000u;
      ps.original_virtual_header_guest_address=0x2000u;
      ps.original_object_to_header_abi_verified=true;
      ps.exact_original_guest_virtual_header={1};
      ps.original_frame_sequence=alias.sequence;ps.original_call_ordinal=0;
      ps.pixel_sampling.emplace().source[0]=1;
      ps.pixel_sampling->sampled_slots=1u;
      assert(gpu::HasIndependentOriginalSurfaceEpochs(alias));
      ps.pixel_sampling->sampled_slots=1u<<7;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(alias));
      ps.pixel_sampling->sampled_slots=0;
      ++ps.original_call_ordinal;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(alias));
      --ps.original_call_ordinal;
      ps.original_xdk_shader_guest_object+=4;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(alias));
      ps.original_xdk_shader_guest_object-=4;
      alias_matrices.original_vertex_texture_guest_objects[3]=2u;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(alias));
      alias_matrices.original_vs_guest_object=0x3000u;
      auto& vs=d.observed_live_vertex_shader_header.emplace();
      vs.original_xdk_shader_guest_object=0x3000u;
      vs.original_virtual_header_guest_address=0x4000u;
      vs.original_object_to_header_abi_verified=true;
      vs.exact_original_guest_virtual_header={1};
      vs.original_frame_sequence=alias.sequence;vs.original_call_ordinal=0;
      vs.vertex_sampling.emplace().source[0]=1;
      vs.vertex_sampling->sampled_slots=1u;
      assert(gpu::HasIndependentOriginalSurfaceEpochs(alias));
      vs.vertex_sampling->sampled_slots=8u;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(alias));
      vs.vertex_sampling->sampled_slots=16u;
      assert(!gpu::HasIndependentOriginalSurfaceEpochs(alias));
    }
    auto independent_color_draw=independent.calls.front();
    auto regs=std::make_shared<OriginalShaderRegisters>(*independent_color_draw.observed_shader_constants);
    independent_color_draw.observed_shader_constants=regs;
    independent.calls.insert(independent.calls.begin(),independent_color_draw);
    for(auto& cmd:independent.commands)if(cmd.draw_ordinal!=UINT32_MAX)++cmd.draw_ordinal;
    independent.commands.insert(independent.commands.begin()+4,
        RawCommand{CommandKind::DrawIndexedVertices,independent_color_draw.function,independent_color_draw.lr,independent_color_draw.gpr,0});
    regs->fixed_graphics_state->original_register_values[16+4]=0u;
    assert(gpu::HasIndependentOriginalSurfaceEpochs(independent));
    // A foreign device's zero mask must not prove independence.
    regs->fixed_graphics_state->original_guest_device=99u;
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(independent));
    regs->fixed_graphics_state->original_guest_device=1u;
    assert(gpu::HasIndependentOriginalSurfaceEpochs(independent));
    regs->fixed_graphics_state->original_register_values[16+4]=1u;
    regs->fixed_graphics_state->original_register_values[16+21+5+1]=0x00010001u;
    assert(gpu::HasIndependentOriginalSurfaceEpochs(independent));
    regs->fixed_graphics_state->original_register_values[16+21+5+1]=0x00010106u;
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(independent));
    regs->fixed_graphics_state->original_register_values[16+21+5+1]=0x00010001u;
    independent.commands.erase(independent.commands.begin()+5);
    independent.calls[1].observed_shader_constants=regs;
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(independent));
  }
  // A genuine fragment program can run before color initialization
  // with all RT0 components masked. The later full clear still owns
  // initialization; the masked draw must not authorize a Resolve.
  auto masked_before_clear=frame;
  auto masked_draw=masked_before_clear.calls.front();
  auto masked_regs=std::make_shared<OriginalShaderRegisters>(*masked_draw.observed_shader_constants);
  masked_regs->fixed_graphics_state->original_register_values[16+4]=0u;
  masked_draw.observed_shader_constants=masked_regs;
  masked_before_clear.calls.insert(masked_before_clear.calls.begin(),masked_draw);
  for(auto& cmd:masked_before_clear.commands)if(cmd.draw_ordinal!=UINT32_MAX)++cmd.draw_ordinal;
  masked_before_clear.commands.insert(masked_before_clear.commands.begin()+4,
      RawCommand{CommandKind::DrawIndexedVertices,masked_draw.function,
                 masked_draw.lr,masked_draw.gpr,0});
  assert(gpu::PlanOriginalNativeTargets(masked_before_clear,1280,720));
  masked_regs->fixed_graphics_state->original_register_values[16+4]=1u;
  // Destination contribution, MIN/MAX and a source factor that reads
  // destination alpha must still reject the uninitialized image.
  for(uint32_t blend:{0x00010106u,0x00010041u,0x00010061u,0x0001000au,0x00010010u}) {
    masked_regs->fixed_graphics_state->original_register_values[16+21+5+1]=blend;
    assert(!gpu::PlanOriginalNativeTargets(masked_before_clear,1280,720));
  }
  // Opaque and source-only equations are independent of prior color.
  // Neither establishes full coverage before the later authentic clear.
  for(uint32_t blend:{0x00010001u,0x00060006u,0x00010004u,0x00010026u,0x00010086u}) {
    masked_regs->fixed_graphics_state->original_register_values[16+21+5+1]=blend;
    assert(gpu::PlanOriginalNativeTargets(masked_before_clear,1280,720));
  }
  // Alpha equations consume scalar A, including original COLOR aliases.
  // Source-only alpha must not require an initialized color attachment;
  // the aliases of destination alpha still do.
  masked_regs->fixed_graphics_state->original_register_values[16+4]=8u;
  for(uint32_t alias : {4u,5u,16u}) {
    masked_regs->fixed_graphics_state->original_register_values[16+21+5+1]=alias<<16u;
    assert(!gpu::OriginalColorReadsPrior(*masked_regs->fixed_graphics_state,0u));
    assert(gpu::PlanOriginalNativeTargets(masked_before_clear,1280,720));
  }
  for(uint32_t alias : {8u,9u}) {
    masked_regs->fixed_graphics_state->original_register_values[16+21+5+1]=alias<<16u;
    assert(gpu::OriginalColorReadsPrior(*masked_regs->fixed_graphics_state,0u));
    assert(!gpu::PlanOriginalNativeTargets(masked_before_clear,1280,720));
  }
  // Alpha saturation is ONE, whereas RGB saturation depends on dst A.
  // The same canonical slot state feeds both PSO and the coverage proof.
  masked_regs->fixed_graphics_state->original_register_values[16+21+5+1]=(16u<<16u)|(16u<<24u);
  const auto saturation_slot=ReadOriginalColorSlotState(*masked_regs->fixed_graphics_state,0u);
  assert(saturation_slot && saturation_slot->blend==(1u|(1u<<16u)|(1u<<24u)));
  assert(gpu::OriginalColorReadsPrior(*masked_regs->fixed_graphics_state,0u));
  masked_regs->fixed_graphics_state->original_register_values[16+4]=7u;
  masked_regs->fixed_graphics_state->original_register_values[16+21+5+1]=16u;
  assert(gpu::OriginalColorReadsPrior(*masked_regs->fixed_graphics_state,0u));
  masked_regs->fixed_graphics_state->original_register_values[16+21+5+1]=0x00010001u;
  masked_regs->fixed_graphics_state->original_register_values[16+4]=0u;
  masked_before_clear.commands.erase(masked_before_clear.commands.begin()+5);
  // Both masked draws still cannot establish initialized color.
  masked_before_clear.calls[1].observed_shader_constants=masked_regs;
  assert(!gpu::PlanOriginalNativeTargets(masked_before_clear,1280,720));
  // The actual source may issue a full color clear and Resolve without
  // geometry during loading. A bare Present or uninitialized Resolve
  // remains inadmissible, even if the native device was created.
  auto clear_only=frame;
  clear_only.calls.clear();
  clear_only.commands.erase(clear_only.commands.begin()+5);
  assert(ValidateOriginalCommandTimeline(clear_only));
  const auto clear_only_plan=gpu::PlanOriginalNativeTargets(clear_only,1280,720);
  assert(clear_only_plan && clear_only_plan->format.original_graph.final_color==4);
  auto empty_resolve=clear_only;
  empty_resolve.commands.erase(empty_resolve.commands.begin()+4);
  assert(!gpu::PlanOriginalNativeTargets(empty_resolve,1280,720));
  clear_only.commands.erase(clear_only.commands.end()-2);
  assert(!ValidateOriginalCommandTimeline(clear_only));
  // Full-image writes require independent shader/geometry evidence; a
  // later Resolve alone or an opaque partial draw cannot prove contents.
  auto overwrite=frame;
  overwrite.commands.erase(overwrite.commands.begin()+4);
  auto overwrite_regs=std::make_shared<OriginalShaderRegisters>(*overwrite.calls[0].observed_shader_constants);
  overwrite_regs->fixed_graphics_state->original_register_values[16+21+5+1]=0x00010001u;
  overwrite.calls[0].observed_shader_constants=overwrite_regs;
  gpu::OriginalTargetFailureWitness witness;
  const char* witness_reason=nullptr;
  assert(!gpu::PlanOriginalNativeTargets(overwrite,1280,720,&witness_reason,nullptr,&witness));
  assert(witness_reason && std::string_view(witness_reason)=="Resolve requires initialized color target");
  assert(std::string_view(witness.phase)=="replay_timeline" && witness.command==5u &&
         witness.rt0==4u && !witness.color_ready);
  std::ostringstream dump;
  gpu::qa::WriteRejectedFrame(dump,overwrite,witness_reason,&witness);
  assert(dump.str().find("\"command\":5")!=std::string::npos);
  assert(dump.str().find("\"omitted_commands\":0")!=std::string::npos);
  // Projection failures identify a draw ordinal, not necessarily a
  // command index. A long frame must retain that draw and its metadata.
  {
    Frame long_frame;
    long_frame.commands.resize(600);
    for(auto& command:long_frame.commands)command.draw_ordinal=UINT32_MAX;
    long_frame.calls.resize(1);
    long_frame.commands[300].draw_ordinal=0;
    gpu::OriginalTargetFailureWitness rejected;
    rejected.phase="projection";rejected.draw=0;
    auto& projection=rejected.projection.emplace();
    projection.vertex_digest.fill(0xab);
    projection.unit_w_program=true;
    projection.complete_float_banks=true;
    projection.candidates[0]={17u,4u,true,true,false,0u};
    std::ostringstream private_dump;
    gpu::qa::WriteRejectedFrame(private_dump,long_frame,"projection rejected",&rejected);
    const auto json=private_dump.str();
    assert(json.find("\"index\":300,\"kind\"")!=std::string::npos);
    assert(json.find("\"vertex_sha256\":\"abababab")!=std::string::npos);
    assert(json.find("\"unit_w_program\":1,\"unit_w_geometry\":0")!=std::string::npos);
    assert(json.find("\"index\":17,\"count\":4,\"reads_all\":1")!=std::string::npos);
    assert(json.find("\"omitted_commands\":503")!=std::string::npos);
  }
  {
    // Actual fixed-state coverage gate: stencil can be enabled without
    // rejecting a fragment. This does NOT credit any DSV contents.
    auto fixed=*overwrite_regs->fixed_graphics_state;
    auto stencil_live=*overwrite.calls[0].observed_vs_matrices;
    stencil_live.original_depth_guest_object=8u;
    stencil_live.original_depth_extent=stencil_live.original_color_extent;
    auto& control=fixed.original_register_values[16u+21u+5u];
    auto& front=fixed.original_register_values[16u+13u];
    auto& back=fixed.original_register_values[16u+12u];
    for(uint32_t mask=0;mask<=255u;++mask) {
      front=back=mask<<8u;
      for(uint32_t cmp=0;cmp<8u;++cmp) {
        bool always=true;
        for(uint32_t a:{0u,255u})for(uint32_t b:{0u,255u}) {
          const auto x=a&mask,y=b&mask;
          const std::array<bool,8> predicates{false,x<y,x==y,x<=y,x>y,x!=y,x>=y,true};
          always &= predicates[cmp];
        }
        assert(gpu::NativeStencilComparisonAlwaysPass(cmp,static_cast<uint8_t>(mask))==always);
        control=1u|(cmp<<8u);
        assert(gpu::OriginalStencilCannotReject(fixed,control)==always);
        assert(gpu::OriginalFullColorOverwriteState(stencil_live,fixed)==always);
        control=1u|0x80u|(cmp<<8u)|(7u<<20u);
        assert(gpu::OriginalFullColorOverwriteState(stencil_live,fixed)==always);
        back^=1u;
        assert(!gpu::OriginalFullColorOverwriteState(stencil_live,fixed));
        back^=1u;
      }
    }
    control=1u|0x80u|(7u<<8u);
    assert(!gpu::OriginalFullColorOverwriteState(stencil_live,fixed)); // back NEVER
    control=1u|(7u<<8u)|2u|(1u<<4u);
    assert(!gpu::OriginalFullColorOverwriteState(stencil_live,fixed)); // depth LESS
    control=1u|(7u<<8u)|2u|(7u<<4u);
    assert(gpu::OriginalFullColorOverwriteState(stencil_live,fixed));
    stencil_live.original_depth_guest_object=0u;
    assert(!gpu::OriginalFullColorOverwriteState(stencil_live,fixed)); // missing DSV
  }
  gpu::OriginalFullColorOverwrites proof{overwrite.sequence,{0u}};
  {
    auto fixed=*overwrite_regs->fixed_graphics_state;
    const auto& overwrite_live=*overwrite.calls[0].observed_vs_matrices;
    fixed.original_register_values[raster_index]|=3u|(3u<<11u)|(1u<<20u);
    assert(!gpu::OriginalFullColorOverwriteState(overwrite_live,fixed));
    assert(gpu::OriginalFullColorOverwriteState(overwrite_live,fixed,true));
  }
  {
    auto native_overwrite=overwrite;
    const auto add_overwrite_shadow=[](OriginalVsMatrices state) {
      state.original_color_attachments.emplace();
      (*state.original_color_attachments)[0]={state.original_rt0_guest_object,state.original_color_extent};
      return state;
    };
    for(auto& evt:native_overwrite.commands) {
      if(evt.captured_clear_targets)evt.captured_clear_targets=
          std::make_shared<const OriginalVsMatrices>(add_overwrite_shadow(*evt.captured_clear_targets));
      if(evt.kind==CommandKind::Resolve) {
        const bool is_intermediate=evt.gpr[3]==3u;
        evt.captured_resolve_color_owner=is_intermediate?2u:4u;
        evt.captured_resolve_targets=std::make_shared<const OriginalVsMatrices>(
            add_overwrite_shadow(State(is_intermediate?2u:4u,is_intermediate?320u:1280u,is_intermediate?180u:720u)));
      }
    }
    native_overwrite.calls[0].observed_vs_matrices=
        add_overwrite_shadow(*native_overwrite.calls[0].observed_vs_matrices);
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(native_overwrite));
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(native_overwrite,&proof));
    assert(gpu::HasIndependentOriginalSurfaceEpochs(native_overwrite,&proof,gpu::OriginalFullColorOverwriteState));
    {
      // Two explicit lifetimes of the same logical owner; both are
      // initialized before consumption. The earlier actual Clear uses
      // a different historical tile placement, the later authenticated
      // Draw fully replaces it. Legacy placement is not an image identity.
      auto changing=native_overwrite;
      auto earlier=Clear(4u,1280u,720u);
      earlier.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(
          *changing.calls[0].observed_vs_matrices);
      auto old_fixed=*overwrite_regs->fixed_graphics_state;
      old_fixed.original_register_values[1]^=0x400u;
      earlier.captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(old_fixed);
      const auto epoch_rebind=changing.commands[3];
      assert(epoch_rebind.kind==CommandKind::SetRenderTarget && epoch_rebind.gpr[2]==4u);
      changing.commands.insert(changing.commands.begin()+4,{earlier,epoch_rebind});
      auto source=std::make_shared<const Frame>(std::move(changing));
      assert(ValidateOriginalCommandTimeline(*source));
      assert(gpu::HasIndependentOriginalSurfaceEpochs(*source,&proof,gpu::OriginalFullColorOverwriteState));
      const auto legacy=NormalizeOriginalSurfaceEpochs(source);
      assert(legacy && legacy!=source);
      assert(NormalizeOriginalSurfaceEpochs(source,&proof,gpu::OriginalFullColorOverwriteState)==source);
      unsigned analyzed=0;
      const auto selected=NormalizeOriginalSurfaceEpochsWithProof(source,[&](const Frame& original) {
        ++analyzed;assert(&original==source.get());return proof;
      },gpu::OriginalFullColorOverwriteState);
      assert(selected==source && analyzed==1u);
      const auto stale=NormalizeOriginalSurfaceEpochsWithProof(source,[&](const Frame&) {
        auto wrong=proof;++wrong.frame;return wrong;
      },gpu::OriginalFullColorOverwriteState);
      assert(stale && stale!=source);
      const auto unchanged=std::make_shared<const Frame>(native_overwrite);
      analyzed=0;
      assert(NormalizeOriginalSurfaceEpochsWithProof(unchanged,[&](const Frame&) {
        ++analyzed;return proof;
      },gpu::OriginalFullColorOverwriteState)==unchanged && !analyzed);
    }
    auto stale_overwrite_proof=proof;++stale_overwrite_proof.frame;
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(native_overwrite,&stale_overwrite_proof,gpu::OriginalFullColorOverwriteState));
    auto overwrite_prefix=native_overwrite;overwrite_prefix.commands.resize(overwrite_prefix.commands.size()-2u);
    assert(gpu::HasIndependentOriginalOpenSurfaceEpochs(overwrite_prefix,1u,5u,&proof,gpu::OriginalFullColorOverwriteState));
    native_overwrite.calls[0].observed_vs_matrices->raster->scissor_enabled=true;
    native_overwrite.calls[0].observed_vs_matrices->raster->scissor={0,0,640,360};
    assert(!gpu::HasIndependentOriginalSurfaceEpochs(native_overwrite,&proof,gpu::OriginalFullColorOverwriteState));
  }
  const auto overwrite_plan=gpu::PlanOriginalNativeTargets(overwrite,1280,720,nullptr,&proof);
  assert(overwrite_plan && overwrite_plan->format.full_color_overwrites==proof);
  // A separately certified full-output shader/geometry pair initializes
  // every native sample of a 2x/4x attachment. An uncertified Draw, a
  // partial scissor, or alpha-to-coverage still cannot authorize Resolve.
  for(uint32_t coverage_sample_code:{1u,2u}) {
    auto coverage_frame=overwrite;
    auto coverage_registers=std::make_shared<OriginalShaderRegisters>(*overwrite_regs);
    coverage_registers->fixed_graphics_state->original_register_values[0]|=coverage_sample_code<<16u;
    coverage_frame.calls[0].observed_shader_constants=coverage_registers;
    assert(!gpu::PlanOriginalNativeTargets(coverage_frame,1280,720));
    const auto coverage_plan=gpu::PlanOriginalNativeTargets(coverage_frame,1280,720,nullptr,&proof);
    assert(coverage_plan && coverage_plan->samples==(1u<<coverage_sample_code));
    coverage_frame.calls[0].observed_vs_matrices->raster->scissor_enabled=true;
    coverage_frame.calls[0].observed_vs_matrices->raster->scissor={0,0,1279,720};
    assert(!gpu::PlanOriginalNativeTargets(coverage_frame,1280,720,nullptr,&proof));
    coverage_frame.calls[0].observed_vs_matrices->raster->scissor={0,0,1280,720};
    coverage_registers->fixed_graphics_state->original_register_values[16+21+5+2]|=16u;
    assert(!gpu::PlanOriginalNativeTargets(coverage_frame,1280,720,nullptr,&proof));
  }
  auto next_epoch=overwrite;
  ++next_epoch.sequence;
  auto next_proof=proof;
  ++next_proof.frame;
  assert(!gpu::PlanOriginalNativeTargets(next_epoch,1280,720,nullptr,&proof));
  const auto next_plan=gpu::PlanOriginalNativeTargets(next_epoch,1280,720,nullptr,&next_proof);
  assert(next_plan && gpu::SameOriginalTargetStorage(overwrite_plan->format.original_graph,
                                                    next_plan->format.original_graph));
  assert(next_plan->format.full_color_overwrites!=overwrite_plan->format.full_color_overwrites);
  auto other_ordinals=next_proof;
  other_ordinals.ordinals.insert(1u);
  assert(other_ordinals!=next_proof);
  ++proof.frame;
  assert(!gpu::PlanOriginalNativeTargets(overwrite,1280,720,nullptr,&proof));
  --proof.frame;
  overwrite_regs->fixed_graphics_state->original_register_values[16+4]=7u;
  assert(!gpu::PlanOriginalNativeTargets(overwrite,1280,720,nullptr,&proof));
  overwrite_regs->fixed_graphics_state->original_register_values[16+4]=15u;
  overwrite.calls[0].observed_vs_matrices->raster->scissor_enabled=true;
  overwrite.calls[0].observed_vs_matrices->raster->scissor={0,0,640,360};
  assert(!gpu::PlanOriginalNativeTargets(overwrite,1280,720,nullptr,&proof));
  auto uninitialized=frame;uninitialized.commands.erase(uninitialized.commands.begin()+1);
  assert(!gpu::PlanOriginalNativeTargets(uninitialized,1280,720));
  auto partial=frame;partial.commands[1].captured_clear->has_rect=true;
  partial.commands[1].captured_clear->rect={0,0,16,16};
  assert(!gpu::PlanOriginalNativeTargets(partial,1280,720));
  // Two authentic adjacent Clears can establish a full color image
  // even with no individual full-surface Clear. An overlap is not a
  // substitute for the missing final column.
  {
    auto adjacent_clear_frame=frame;
    adjacent_clear_frame.commands[1].gpr[2]=0x1000;
    adjacent_clear_frame.commands[1].captured_clear->has_rect=true;
    adjacent_clear_frame.commands[1].captured_clear->rect={0,0,160,180};
    auto adjacent_clear_second=adjacent_clear_frame.commands[1];adjacent_clear_second.captured_clear->rect={160,0,320,180};
    adjacent_clear_frame.commands.insert(adjacent_clear_frame.commands.begin()+2,adjacent_clear_second);
    assert(gpu::PlanOriginalNativeTargets(adjacent_clear_frame,1280,720));
    adjacent_clear_frame.commands[2].captured_clear->rect={159,0,319,180};
    assert(!gpu::PlanOriginalNativeTargets(adjacent_clear_frame,1280,720));
  }
  auto early_partial=frame;
  auto small=early_partial.commands[1];small.gpr[2]=0x1000;
  small.captured_clear->has_rect=true;small.captured_clear->rect={0,0,16,16};
  early_partial.commands.insert(early_partial.commands.begin()+1,small);
  assert(gpu::PlanOriginalNativeTargets(early_partial,1280,720));
  auto again=partial.commands[1];
  again.gpr[2]=0x1000;
  auto updated=frame;
  updated.commands.insert(updated.commands.begin()+2,again);
  assert(gpu::PlanOriginalNativeTargets(updated,1280,720));
  updated.commands[2].captured_clear->rect[2]=321;
  assert(!gpu::PlanOriginalNativeTargets(updated,1280,720));
  // Initializing D24S8 depth does not initialize stencil, or vice versa.
  for(const uint32_t plane:{0x10u,0x20u}) {
    auto aspects=mixed;
    auto full=aspects.commands[5];
    full.captured_clear->flags=full.gpr[1]=1u|plane;
    aspects.commands[5]=full;
    auto bounded=full;
    bounded.captured_clear->flags=bounded.gpr[1]=plane;
    bounded.gpr[2]=0x1000;
    bounded.captured_clear->has_rect=true;
    bounded.captured_clear->rect={12,5,36,27};
    aspects.commands.insert(aspects.commands.begin()+6,bounded);
    assert(gpu::PlanOriginalNativeTargets(aspects,1280,720));
    aspects.commands[6].captured_clear->flags=aspects.commands[6].gpr[1]=plane^0x30u;
    // A partial clear of the other aspect is legal when no later Draw
    // reads it. Enable the missing aspect's actual comparison to prove
    // that incomplete initialization is still rejected.
    assert(gpu::PlanOriginalNativeTargets(aspects,1280,720));
    auto aspect_regs=std::make_shared<OriginalShaderRegisters>(*aspects.calls[0].observed_shader_constants);
    auto& fixed=*aspect_regs->fixed_graphics_state;
    fixed.original_register_values[16+21+5]=plane==0x10u ? 0x201u : 0x12u;
    fixed.original_register_values[16+13]=0x00ffff00u;
    aspects.calls[0].observed_shader_constants=aspect_regs;
    assert(!gpu::PlanOriginalNativeTargets(aspects,1280,720));
  }
}
