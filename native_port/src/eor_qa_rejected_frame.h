#pragma once
// Private metadata-only flight recorder for rejected original EoR frames.
// No buffer, texture, shader bytecode, floating constant bank or guest
// memory dump is exported. This writer never changes admission or rendering.
#include "eor_diligent_scene_targets.h"
#include <algorithm>
#include <bit>
#include <ostream>
#include <string_view>

namespace hulk::eor::gpu::qa {
inline void String(std::ostream& out,std::string_view value) {
  out << '"';
  constexpr char hex[]="0123456789abcdef";
  for(unsigned char c:value) {
    if(c=='"' || c=='\\')out << '\\' << static_cast<char>(c);
    else if(c<32u || c>=127u)out << "\\u00" << hex[c>>4] << hex[c&15u];
    else out << static_cast<char>(c);
  }
  out << '"';
}
template<class T> inline void Array(std::ostream& out,const T& values) {
  out << '[';bool first=true;
  for(const auto value:values) {
    if(!first)out << ',';
    first=false;out << +value;
  }
  out << ']';
}
inline void Extent(std::ostream& out,const std::optional<xdk::OriginalSurfaceExtent>& size) {
  if(!size)out << "null";
  else out << '[' << size->width << ',' << size->height << ']';
}
inline void Raster(std::ostream& out,const std::optional<xdk::OriginalRasterWindow>& raster) {
  if(!raster){out << "null";return;}
  const auto& r=*raster;
  // Exact float bits avoid invalid JSON for NaN and preserve signs.
  out << "{\"viewport_f32_bits\":";
  Array(out,std::array{std::bit_cast<uint32_t>(r.x),std::bit_cast<uint32_t>(r.y),
      std::bit_cast<uint32_t>(r.width),std::bit_cast<uint32_t>(r.height),
      std::bit_cast<uint32_t>(r.min_depth),std::bit_cast<uint32_t>(r.max_depth)});
  out << ",\"scissor_enabled\":" << unsigned(r.scissor_enabled) << ",\"scissor\":";
  Array(out,r.scissor);out << '}';
}
inline void Targets(std::ostream& out,const xdk::OriginalVsMatrices* t) {
  if(!t){out << "null";return;}
  out << "{\"device\":" << t->original_guest_device
      << ",\"rt0\":" << t->original_rt0_guest_object
      << ",\"depth\":" << t->original_depth_guest_object
      << ",\"vs\":" << t->original_vs_guest_object
      << ",\"ps\":" << t->original_ps_guest_object
      << ",\"color_extent\":";
  Extent(out,t->original_color_extent);out << ",\"depth_extent\":";
  Extent(out,t->original_depth_extent);out << ",\"raster\":";
  Raster(out,t->raster);
  out << ",\"colors\":";
  if(!t->original_color_attachments)out << "null";
  else {
    out << '[';bool first=true;
    for(const auto& a:*t->original_color_attachments) {
      if(!first)out << ',';
      first=false;out << "{\"owner\":" << a.guest_object << ",\"extent\":";
      Extent(out,a.extent);out << '}';
    }
    out << ']';
  }
  out << ",\"pixel_textures\":";Array(out,t->original_texture_guest_objects);
  out << ",\"vertex_textures\":";Array(out,t->original_vertex_texture_guest_objects);
  out << '}';
}
inline void Fixed(std::ostream& out,const xdk::OriginalXdkFixedGraphicsState* f) {
  if(!f){out << "null";return;}
  out << '{';bool first=true;
  // Known register IDs, including all MRT, depth, stencil and raster fields.
  for(const uint32_t reg:{0x2000u,0x2001u,0x2002u,0x2003u,0x2004u,0x2005u,
      0x2104u,0x210cu,0x210du,0x210eu,0x2200u,0x2201u,0x2202u,0x2204u,
      0x2205u,0x2209u,0x220au,0x220bu}) {
    if(!first)out << ',';
    first=false;out << '"' << reg << "\":";
    const auto value=f->ReadOriginalXenosRegister(reg);
    if(value)out << *value;else out << "null";
  }
  out << '}';
}
inline void WriteRejectedFrame(std::ostream& out,const xdk::Frame& frame,
    std::string_view reason,const OriginalTargetFailureWitness* failure) {
  out << "{\"schema\":1,\"sequence\":" << frame.sequence
      << ",\"draw_count\":" << frame.calls.size()
      << ",\"command_count\":" << frame.commands.size()
      << ",\"dropped_draws\":" << frame.dropped
      << ",\"dropped_commands\":" << frame.dropped_commands
      << ",\"reason\":";
  String(out,reason.substr(0,512));
  out << ",\"failure\":";
  if(!failure)out << "null";
  else {
    out << "{\"phase\":";String(out,failure->phase);
    out << ",\"command\":";
    if(failure->command==SIZE_MAX)out << "null";else out << failure->command;
    out << ",\"draw\":";
    if(failure->draw==UINT32_MAX)out << "null";else out << failure->draw;
    out << ",\"rt0\":" << failure->rt0 << ",\"depth\":" << failure->depth
        << ",\"depth_known\":" << unsigned(failure->depth_known)
        << ",\"color_ready\":" << unsigned(failure->color_ready)
        << ",\"depth_ready\":" << unsigned(failure->depth_ready)
        << ",\"stencil_ready\":" << unsigned(failure->stencil_ready);
    if(failure->projection) {
      const auto& p=*failure->projection;
      out << ",\"projection\":{\"vertex_sha256\":\"";
      constexpr char hex[]="0123456789abcdef";
      for(const auto byte:p.vertex_digest)out << hex[byte>>4] << hex[byte&15u];
      out << "\",\"static_clip\":" << unsigned(p.static_clip)
          << ",\"unit_w_program\":" << unsigned(p.unit_w_program)
          << ",\"unit_w_geometry\":" << unsigned(p.unit_w_geometry)
          << ",\"pixel_ui\":" << unsigned(p.pixel_ui)
          << ",\"complete_float_banks\":" << unsigned(p.complete_float_banks)
          << ",\"matrix_candidates\":[";
      bool first_matrix=true;
      for(const auto& m:p.candidates) {
        if(!first_matrix)out << ',';
        first_matrix=false;
        out << "{\"index\":" << m.index << ",\"count\":" << m.count
            << ",\"reads_all\":" << unsigned(m.reads_all)
            << ",\"complete\":" << unsigned(m.complete)
            << ",\"pixel_space\":" << unsigned(m.pixel_space)
            << ",\"perspective_convention\":" << m.perspective_convention << '}';
      }
      out << "]}";
    }
    out << '}';
  }
  out << ",\"commands\":[";
  bool first=true;size_t written=0;
  for(size_t i=0;i<frame.commands.size();++i) {
    // Keep the entire attachment/Clear/Resolve/Present chronology even
    // when thousands of Draws must be sampled. In #306 the shadow atlas
    // writers were outside the failed Draw neighborhood; omitting them
    // made the sampled texture's coverage impossible to reconstruct.
    const auto& c=frame.commands[i];
    const bool failed_draw=failure && failure->draw!=UINT32_MAX &&
        c.draw_ordinal==failure->draw;
    const bool target_operation=c.kind==xdk::CommandKind::SetRenderTarget ||
        c.kind==xdk::CommandKind::SetDepthStencilSurface ||
        c.kind==xdk::CommandKind::ClearF || c.kind==xdk::CommandKind::Resolve ||
        c.kind==xdk::CommandKind::Present;
    if(frame.commands.size()>512u && i>=64u && frame.commands.size()-i>32u && !failed_draw && !target_operation &&
       (!failure || failure->command==SIZE_MAX ||
        (i>failure->command ? i-failure->command : failure->command-i)>64u))continue;
    if(!first)out << ',';
    first=false;++written;
    out << "{\"index\":" << i << ",\"kind\":" << unsigned(c.kind)
        << ",\"function\":" << c.function << ",\"lr\":" << c.lr << ",\"gpr\":";
    Array(out,c.gpr);out << ",\"draw\":";
    if(c.draw_ordinal==UINT32_MAX)out << "null";else out << c.draw_ordinal;
    if(c.draw_ordinal<frame.calls.size()) {
      const auto& d=frame.calls[c.draw_ordinal];
      out << ",\"targets\":";Targets(out,d.observed_vs_matrices?&*d.observed_vs_matrices:nullptr);
      out << ",\"fixed\":";
      Fixed(out,d.observed_shader_constants && d.observed_shader_constants->fixed_graphics_state ?
          &*d.observed_shader_constants->fixed_graphics_state:nullptr);
      out << ",\"program_verified\":" << unsigned(xdk::HasOriginalDrawProgram(d))
          << ",\"registers_verified\":" << unsigned(xdk::HasRequiredReplayRegisters(d))
          << ",\"snapshot_verified\":" << unsigned(xdk::HasRequiredReplaySnapshot(d))
          << ",\"inline_failure\":";
      if(d.inline_capture_failure)String(out,d.inline_capture_failure);else out << "null";
      // Preserve only the failed Draw's source declaration and binding
      // metadata. Never export vertex/index bytes or extra per-frame dumps.
      if(failed_draw) {
        const auto* declaration=d.inline_vertices?&d.inline_vertices->declaration:
            d.vertex_declaration?&*d.vertex_declaration:nullptr;
        out << ",\"vertex_declaration\":";
        if(!declaration)out << "null";
        else {
          out << "{\"object\":" << declaration->object << ",\"streams\":" << declaration->streams
              << ",\"elements\":[";
          bool first_element=true;
          for(const auto& element:declaration->elements) {
            if(!first_element)out << ',';
            first_element=false;
            out << "{\"stream\":" << element.stream << ",\"offset\":" << element.byte_offset
                << ",\"packed_type\":" << element.original_packed_type
                << ",\"packed_usage\":" << element.original_packed_usage << '}';
          }
          out << "]}";
        }
        out << ",\"vertex_bindings\":[";
        bool first_binding=true;
        for(size_t slot=0;slot<d.vertex_bindings.size();++slot) {
          const auto& binding=d.vertex_bindings[slot];
          if(!binding)continue;
          if(!first_binding)out << ',';
          first_binding=false;
          out << "{\"slot\":" << slot << ",\"object\":" << binding->object
              << ",\"offset\":" << binding->offset << ",\"length\":" << binding->length
              << ",\"stride\":" << binding->stride << '}';
        }
        out << ']';
      }
      if(d.inline_topology_witness) {
        const auto& t=*d.inline_topology_witness;
        out << ",\"inline_topology\":{\"primitive\":" << t.primitive
            << ",\"stride\":" << t.stride << ",\"vertex_count\":" << t.vertex_count
            << ",\"entry_lr\":" << t.entry_lr << '}';
      }
      if(d.observed_live_eor_effect_pass)
        out << ",\"effect\":" << d.observed_live_eor_effect_pass->effect_hash
            << ",\"pass\":" << d.observed_live_eor_effect_pass->pass_index;
      if(d.observed_live_pixel_shader_header && d.observed_live_pixel_shader_header->pixel_sampling)
        out << ",\"pixel_sampled_slots\":" << +d.observed_live_pixel_shader_header->pixel_sampling->sampled_slots;
      if(d.observed_live_vertex_shader_header && d.observed_live_vertex_shader_header->vertex_sampling)
        out << ",\"vertex_sampled_slots\":" << +d.observed_live_vertex_shader_header->vertex_sampling->sampled_slots;
      if(d.observed_shader_constants) {
        const auto& s=*d.observed_shader_constants;
        out << ",\"pixel_fetch_valid\":" << +s.valid_pixel_fetch
            << ",\"vertex_fetch_valid\":" << +s.valid_vertex_fetch;
        // Descriptor metadata only: no texture bytes or constant banks.
        // Needed to distinguish unsupported sign/format from missing
        // ownership and dynamic, non-archived source images.
        out << ",\"pixel_fetch_descriptors\":[";
        bool first_fetch=true;
        for(uint32_t slot=0;slot<16u;++slot)if(s.valid_pixel_fetch&(1u<<slot)) {
          if(!first_fetch)out << ',';
          first_fetch=false;
          const auto& words=s.pixel_fetch[slot];
          const auto& owner=d.original_pixel_texture_owners[slot];
          out << "{\"slot\":" << slot << ",\"words\":";
          Array(out,words);
          out << ",\"archive_hash\":" << d.original_pixel_texture_keys[slot]
              << ",\"owner\":" << owner.asset << ",\"wrapper\":" << owner.wrapper
              << ",\"xdk\":" << owner.xdk
              << ",\"runtime_image\":" << unsigned(bool(d.original_runtime_pixel_images[slot])) << '}';
        }
        out << ']';
      }
    }
    if(c.captured_clear) {
      const auto& clear=*c.captured_clear;
      out << ",\"clear\":{\"flags\":" << clear.flags
          << ",\"has_rect\":" << unsigned(clear.has_rect)
          << ",\"has_color\":" << unsigned(clear.has_color)
          << ",\"rect\":";Array(out,clear.rect);out << ",\"depth_bits\":"
          << std::bit_cast<uint32_t>(clear.depth) << ",\"stencil\":" << +clear.stencil << '}';
      out << ",\"targets\":";Targets(out,c.captured_clear_targets.get());
      out << ",\"fixed\":";Fixed(out,c.captured_clear_fixed.get());
    }
    if(c.kind==xdk::CommandKind::Resolve) {
      out << ",\"resolve_owner\":" << c.captured_resolve_color_owner << ",\"resolve_raster\":";
      Raster(out,c.captured_resolve_raster);
      out << ",\"resolve_targets\":";Targets(out,c.captured_resolve_targets.get());
      out << ",\"resolve_fixed\":";Fixed(out,c.captured_resolve_fixed.get());
      if(c.captured_resolve) {
        out << ",\"source_rect\":";Array(out,c.captured_resolve->source);
        out << ",\"destination_point\":";Array(out,c.captured_resolve->destination);
      }
    }
    out << '}';
  }
  out << "],\"omitted_commands\":" << frame.commands.size()-written << "}\n";
}
} // namespace hulk::eor::gpu::qa
