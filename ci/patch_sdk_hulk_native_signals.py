#!/usr/bin/env python3
"""Extract provider-free guest signal delivery without changing its timing owner.

Pinned SDK ElGuslml/rexglue-sdk 4348a344eb86ae456e1ccf7d393085d720cc6ce6.
The command processor remains an import adapter; the existing PassSignalGate
still orders memory writes and interrupts. No fake Vulkan completion, no new
wait, no suppression of other packets, and no change to legacy rendering.
"""
from pathlib import Path

INCLUDE = '#include <rex/graphics/command_processor.h>\n'
NATIVE_INCLUDE = INCLUDE + '#include <rex/graphics/hulk_native_guest_signal_service.h>\n'
EVENT = '''bool CommandProcessor::ExecutePacketType3_EVENT_WRITE_SHD(memory::RingBuffer* reader,
                                                          uint32_t packet, uint32_t count) {
  // generate a VS|PS_done event
  uint32_t initiator = reader->ReadAndSwap<uint32_t>();
  uint32_t address = reader->ReadAndSwap<uint32_t>();
  uint32_t value = reader->ReadAndSwap<uint32_t>();

  // Writeback initiator.
  WriteRegister(XE_GPU_REG_VGT_EVENT_INITIATOR, initiator & 0x3F);
  uint32_t data_value;
  if ((initiator >> 31) & 0x1) {
    // Write counter (GPU vblank counter?).
    data_value = counter_;
  } else {
    // Write value.
    data_value = value;
  }
  auto endianness = static_cast<xenos::Endian>(address & 0x3);
  address &= ~0x3;
  data_value = GpuSwap(data_value, endianness);
  memory::store(memory_->TranslatePhysical(address), data_value);
  return true;
}
'''
NATIVE_EVENT = EVENT.replace('  // Writeback initiator.\n', '''  if (!host_rendering()) {
    ::hulk::eor::gpu::DeliverNativeGuestCompletionWord({initiator, address, value},
        [this](uint32_t bits) { WriteRegister(XE_GPU_REG_VGT_EVENT_INITIATOR, bits); },
        [this]() { return counter_; },
        [this](uint32_t at, uint32_t word) { memory::store(memory_->TranslatePhysical(at), word); });
    // Exact physical execution witness for the USA two-word fence packet.
    // This does not establish native GPU completion or change its owner.
    static const bool hulk_signal_witness = rex::cvar::Query<bool>("hulk_eor_signal_witness");
    if (hulk_signal_witness && packet == 0xc0025800u && count == 3u && initiator == 3u) {
      const auto physical = ::hulk::eor::gpu::NativeGuestExecutedPacketAddress(
          uintptr_t(memory_->physical_membase()), uintptr_t(reader->buffer()),
          reader->capacity(), reader->read_offset());
      if (physical) {
        // Keep diagnostics bounded and off in normal retail execution.
        static thread_local uint32_t witness_count = 0;
        if (witness_count < 65536u) {
          ++witness_count;
          REXGPU_INFO("[HULK/EOR-SIGNAL-EXEC] packet={:08X} address={:08X} value={:08X} delivered=true",
                      *physical, address, value);
        }
      }
    }
    return true;
  }

  // Writeback initiator.
''', 1)
IRQ = '''bool CommandProcessor::ExecutePacketType3_INTERRUPT(memory::RingBuffer* reader, uint32_t packet,
                                                    uint32_t count) {
  SCOPE_profile_cpu_f("gpu");

  // generate interrupt from the command stream
  uint32_t cpu_mask = reader->ReadAndSwap<uint32_t>();
  for (int n = 0; n < 6; n++) {
    if (cpu_mask & (1 << n)) {
      if (graphics_system_) {
        graphics_system_->DispatchInterruptCallback(1, n);
      }
    }
  }
  return true;
}
'''
NATIVE_IRQ = IRQ.replace('  for (int n = 0; n < 6; n++) {\n', '''  if (!host_rendering()) {
    ::hulk::eor::gpu::DeliverNativeGuestInterruptMask(cpu_mask,
        [this](uint32_t source, uint32_t cpu) {
          if (graphics_system_) graphics_system_->DispatchInterruptCallback(source, cpu);
        });
    return true;
  }
  for (int n = 0; n < 6; n++) {
''', 1)
# These are the actual pre-delivery order constraints of the pinned
# command processor, not a substitute for observing a native Vulkan fence.
EVENT_GATE = '''    case PM4_EVENT_WRITE_SHD:
      PassSignalGate(system::GpuSignalKind::kMemoryWrite);
      result = ExecutePacketType3_EVENT_WRITE_SHD(reader, packet, count);
      break;'''
IRQ_GATE = '''    case PM4_INTERRUPT:
      PassSignalGate(system::GpuSignalKind::kInterrupt);
      result = ExecutePacketType3_INTERRUPT(reader, packet, count);
      break;'''

# Additional real guest memory paths in pinned SDK a54d6d8f460cc8155e2dc93806c5872e75483f11.
REG_TO_MEM = "bool CommandProcessor::ExecutePacketType3_REG_TO_MEM(memory::RingBuffer* reader, uint32_t packet,\n                                                     uint32_t count) {\n  // Copy Register to Memory (?)\n  // Count is 2, assuming a Register Addr and a Memory Addr.\n\n  uint32_t reg_addr = reader->ReadAndSwap<uint32_t>();\n  uint32_t mem_addr = reader->ReadAndSwap<uint32_t>();\n\n  uint32_t reg_val = ReadRegisterValue(reg_addr);\n\n  auto endianness = static_cast<xenos::Endian>(mem_addr & 0x3);\n  mem_addr &= ~0x3;\n  reg_val = GpuSwap(reg_val, endianness);\n  memory::store(memory_->TranslatePhysical(mem_addr), reg_val);\n\n  return true;\n}\n"
NATIVE_REG_TO_MEM = "bool CommandProcessor::ExecutePacketType3_REG_TO_MEM(memory::RingBuffer* reader, uint32_t packet,\n                                                     uint32_t count) {\n  // Copy Register to Memory (?)\n  // Count is 2, assuming a Register Addr and a Memory Addr.\n\n  uint32_t reg_addr = reader->ReadAndSwap<uint32_t>();\n  uint32_t mem_addr = reader->ReadAndSwap<uint32_t>();\n\n  if (!host_rendering()) {\n    ::hulk::eor::gpu::DeliverNativeGuestRegisterWord(reg_addr, mem_addr,\n        [this](uint32_t reg) { return ReadRegisterValue(reg); },\n        [this](uint32_t at, uint32_t word) { memory::store(memory_->TranslatePhysical(at), word); });\n    return true;\n  }\n\n  uint32_t reg_val = ReadRegisterValue(reg_addr);\n\n  auto endianness = static_cast<xenos::Endian>(mem_addr & 0x3);\n  mem_addr &= ~0x3;\n  reg_val = GpuSwap(reg_val, endianness);\n  memory::store(memory_->TranslatePhysical(mem_addr), reg_val);\n\n  return true;\n}\n"

MEM_WRITE = "bool CommandProcessor::ExecutePacketType3_MEM_WRITE(memory::RingBuffer* reader, uint32_t packet,\n                                                    uint32_t count) {\n  uint32_t write_addr = reader->ReadAndSwap<uint32_t>();\n  for (uint32_t i = 0; i < count - 1; i++) {\n    uint32_t write_data = reader->ReadAndSwap<uint32_t>();\n\n    auto endianness = static_cast<xenos::Endian>(write_addr & 0x3);\n    auto addr = write_addr & ~0x3;\n    write_data = GpuSwap(write_data, endianness);\n    memory::store(memory_->TranslatePhysical(addr), write_data);\n    write_addr += 4;\n  }\n\n  return true;\n}\n"
NATIVE_MEM_WRITE = "bool CommandProcessor::ExecutePacketType3_MEM_WRITE(memory::RingBuffer* reader, uint32_t packet,\n                                                    uint32_t count) {\n  uint32_t write_addr = reader->ReadAndSwap<uint32_t>();\n  if (!host_rendering()) {\n    ::hulk::eor::gpu::DeliverNativeGuestMemoryWords(write_addr, count - 1,\n        [reader]() { return reader->ReadAndSwap<uint32_t>(); },\n        [this](uint32_t at, uint32_t word) { memory::store(memory_->TranslatePhysical(at), word); });\n    return true;\n  }\n  for (uint32_t i = 0; i < count - 1; i++) {\n    uint32_t write_data = reader->ReadAndSwap<uint32_t>();\n\n    auto endianness = static_cast<xenos::Endian>(write_addr & 0x3);\n    auto addr = write_addr & ~0x3;\n    write_data = GpuSwap(write_data, endianness);\n    memory::store(memory_->TranslatePhysical(addr), write_data);\n    write_addr += 4;\n  }\n\n  return true;\n}\n"

COND_WRITE = "bool CommandProcessor::ExecutePacketType3_COND_WRITE(memory::RingBuffer* reader, uint32_t packet,\n                                                     uint32_t count) {\n  // conditional write to memory or register\n  uint32_t wait_info = reader->ReadAndSwap<uint32_t>();\n  uint32_t poll_reg_addr = reader->ReadAndSwap<uint32_t>();\n  uint32_t ref = reader->ReadAndSwap<uint32_t>();\n  uint32_t mask = reader->ReadAndSwap<uint32_t>();\n  uint32_t write_reg_addr = reader->ReadAndSwap<uint32_t>();\n  uint32_t write_data = reader->ReadAndSwap<uint32_t>();\n  uint32_t value;\n  if (wait_info & 0x10) {\n    // Memory.\n    auto endianness = static_cast<xenos::Endian>(poll_reg_addr & 0x3);\n    poll_reg_addr &= ~0x3;\n    value = memory::load<uint32_t>(memory_->TranslatePhysical(poll_reg_addr));\n    value = GpuSwap(value, endianness);\n  } else {\n    // Register.\n    value = ReadRegisterValue(poll_reg_addr);\n  }\n  bool matched = false;\n  switch (wait_info & 0x7) {\n    case 0x0:  // Never.\n      matched = false;\n      break;\n    case 0x1:  // Less than reference.\n      matched = (value & mask) < ref;\n      break;\n    case 0x2:  // Less than or equal to reference.\n      matched = (value & mask) <= ref;\n      break;\n    case 0x3:  // Equal to reference.\n      matched = (value & mask) == ref;\n      break;\n    case 0x4:  // Not equal to reference.\n      matched = (value & mask) != ref;\n      break;\n    case 0x5:  // Greater than or equal to reference.\n      matched = (value & mask) >= ref;\n      break;\n    case 0x6:  // Greater than reference.\n      matched = (value & mask) > ref;\n      break;\n    case 0x7:  // Always\n      matched = true;\n      break;\n  }\n  if (matched) {\n    // Write.\n    if (wait_info & 0x100) {\n      // Memory.\n      auto endianness = static_cast<xenos::Endian>(write_reg_addr & 0x3);\n      write_reg_addr &= ~0x3;\n      write_data = GpuSwap(write_data, endianness);\n      memory::store(memory_->TranslatePhysical(write_reg_addr), write_data);\n    } else {\n      // Register.\n      WriteRegister(write_reg_addr, write_data);\n    }\n  }\n  return true;\n}\n"
NATIVE_COND_WRITE = "bool CommandProcessor::ExecutePacketType3_COND_WRITE(memory::RingBuffer* reader, uint32_t packet,\n                                                     uint32_t count) {\n  // conditional write to memory or register\n  uint32_t wait_info = reader->ReadAndSwap<uint32_t>();\n  uint32_t poll_reg_addr = reader->ReadAndSwap<uint32_t>();\n  uint32_t ref = reader->ReadAndSwap<uint32_t>();\n  uint32_t mask = reader->ReadAndSwap<uint32_t>();\n  uint32_t write_reg_addr = reader->ReadAndSwap<uint32_t>();\n  uint32_t write_data = reader->ReadAndSwap<uint32_t>();\n  if (!host_rendering()) {\n    ::hulk::eor::gpu::DeliverNativeGuestConditionalWord(\n        {wait_info, poll_reg_addr, ref, mask, write_reg_addr, write_data},\n        [this](uint32_t reg) { return ReadRegisterValue(reg); },\n        [this](uint32_t at) { return memory::load<uint32_t>(memory_->TranslatePhysical(at)); },\n        [this](uint32_t reg, uint32_t word) { WriteRegister(reg, word); },\n        [this](uint32_t at, uint32_t word) { memory::store(memory_->TranslatePhysical(at), word); });\n    return true;\n  }\n  uint32_t value;\n  if (wait_info & 0x10) {\n    // Memory.\n    auto endianness = static_cast<xenos::Endian>(poll_reg_addr & 0x3);\n    poll_reg_addr &= ~0x3;\n    value = memory::load<uint32_t>(memory_->TranslatePhysical(poll_reg_addr));\n    value = GpuSwap(value, endianness);\n  } else {\n    // Register.\n    value = ReadRegisterValue(poll_reg_addr);\n  }\n  bool matched = false;\n  switch (wait_info & 0x7) {\n    case 0x0:  // Never.\n      matched = false;\n      break;\n    case 0x1:  // Less than reference.\n      matched = (value & mask) < ref;\n      break;\n    case 0x2:  // Less than or equal to reference.\n      matched = (value & mask) <= ref;\n      break;\n    case 0x3:  // Equal to reference.\n      matched = (value & mask) == ref;\n      break;\n    case 0x4:  // Not equal to reference.\n      matched = (value & mask) != ref;\n      break;\n    case 0x5:  // Greater than or equal to reference.\n      matched = (value & mask) >= ref;\n      break;\n    case 0x6:  // Greater than reference.\n      matched = (value & mask) > ref;\n      break;\n    case 0x7:  // Always\n      matched = true;\n      break;\n  }\n  if (matched) {\n    // Write.\n    if (wait_info & 0x100) {\n      // Memory.\n      auto endianness = static_cast<xenos::Endian>(write_reg_addr & 0x3);\n      write_reg_addr &= ~0x3;\n      write_data = GpuSwap(write_data, endianness);\n      memory::store(memory_->TranslatePhysical(write_reg_addr), write_data);\n    } else {\n      // Register.\n      WriteRegister(write_reg_addr, write_data);\n    }\n  }\n  return true;\n}\n"

READ_POINTER = "      PassSignalGate(system::GpuSignalKind::kReadPointer);\n      memory::store_and_swap<uint32_t>(memory_->TranslatePhysical(read_ptr_writeback_ptr_),\n                                       read_ptr_index_);"
NATIVE_READ_POINTER = "      PassSignalGate(system::GpuSignalKind::kReadPointer);\n      if (!host_rendering()) {\n        ::hulk::eor::gpu::StoreNativeGuestBigEndianWord(read_ptr_writeback_ptr_, read_ptr_index_,\n            [this](uint32_t at, uint32_t word) { memory::store(memory_->TranslatePhysical(at), word); });\n      } else {\n        memory::store_and_swap<uint32_t>(memory_->TranslatePhysical(read_ptr_writeback_ptr_),\n                                         read_ptr_index_);\n      }"

SCRATCH = "      PassSignalGate(system::GpuSignalKind::kScratch);\n      uint32_t scratch_addr = regs.values[XE_GPU_REG_SCRATCH_ADDR];\n      uint32_t mem_addr = scratch_addr + (scratch_reg * 4);\n      memory::store_and_swap<uint32_t>(memory_->TranslatePhysical(mem_addr), value);"
NATIVE_SCRATCH = "      PassSignalGate(system::GpuSignalKind::kScratch);\n      uint32_t scratch_addr = regs.values[XE_GPU_REG_SCRATCH_ADDR];\n      uint32_t mem_addr = scratch_addr + (scratch_reg * 4);\n      if (!host_rendering()) {\n        ::hulk::eor::gpu::StoreNativeGuestBigEndianWord(mem_addr, value,\n            [this](uint32_t at, uint32_t word) { memory::store(memory_->TranslatePhysical(at), word); });\n      } else {\n        memory::store_and_swap<uint32_t>(memory_->TranslatePhysical(mem_addr), value);\n      }"
WAIT_REG_MEM = "bool CommandProcessor::ExecutePacketType3_WAIT_REG_MEM(memory::RingBuffer* reader, uint32_t packet,\n                                                       uint32_t count) {\n  SCOPE_profile_cpu_f(\"gpu\");\n\n  // wait until a register or memory location is a specific value\n\n  uint32_t wait_info = reader->ReadAndSwap<uint32_t>();\n  uint32_t poll_reg_addr = reader->ReadAndSwap<uint32_t>();\n  uint32_t ref = reader->ReadAndSwap<uint32_t>();\n  uint32_t mask = reader->ReadAndSwap<uint32_t>();\n  uint32_t wait = reader->ReadAndSwap<uint32_t>();\n\n  bool is_memory = (wait_info & 0x10) != 0;\n\n  bool matched = false;\n  do {\n    uint32_t value = 0;\n    if (is_memory) {\n      value =\n          *reinterpret_cast<uint32_t*>(memory_->TranslatePhysical(poll_reg_addr & ~uint32_t(0x3)));\n      value = xenos::GpuSwap(value, static_cast<xenos::Endian>(poll_reg_addr & 0x3));\n    } else {\n      value = ReadRegisterValue(poll_reg_addr);\n      if (poll_reg_addr == XE_GPU_REG_COHER_STATUS_HOST) {\n        MakeCoherent();\n        value = ReadRegisterValue(poll_reg_addr);\n      }\n    }\n    switch (wait_info & 0x7) {\n      case 0x0:  // Never.\n        matched = false;\n        break;\n      case 0x1:  // Less than reference.\n        matched = (value & mask) < ref;\n        break;\n      case 0x2:  // Less than or equal to reference.\n        matched = (value & mask) <= ref;\n        break;\n      case 0x3:  // Equal to reference.\n        matched = (value & mask) == ref;\n        break;\n      case 0x4:  // Not equal to reference.\n        matched = (value & mask) != ref;\n        break;\n      case 0x5:  // Greater than or equal to reference.\n        matched = (value & mask) >= ref;\n        break;\n      case 0x6:  // Greater than reference.\n        matched = (value & mask) > ref;\n        break;\n      case 0x7:  // Always\n        matched = true;\n        break;\n    }\n    if (!matched) {\n      // Wait.\n      if (wait >= 0x100) {\n        PrepareForWait();\n        if (!REXCVAR_GET(vsync)) {\n          // User wants it fast and dangerous.\n          rex::thread::MaybeYield();\n        } else {\n          // The wait field is the GPU's poll interval in its own clocks: the console notices the\n          // value within microseconds. Sleeping wait / 0x100 ms (1 ms, and Windows rounds it up)\n          // made every wait for a value the CPU writes a few hundred microseconds later last a\n          // millisecond or two more, and the game's threads wait for the ring behind it.\n          rex::thread::PreciseSleep(std::chrono::microseconds(kWaitRegMemPollInterval));\n        }\n        rex::thread::SyncMemory();\n        ReturnFromWait();\n\n        if (!worker_running_) {\n          // Short-circuited exit.\n          return false;\n        }\n      } else {\n        rex::thread::MaybeYield();\n      }\n    }\n  } while (!matched);\n\n  return true;\n}\n"
NATIVE_WAIT_REG_MEM = "bool CommandProcessor::ExecutePacketType3_WAIT_REG_MEM(memory::RingBuffer* reader, uint32_t packet,\n                                                       uint32_t count) {\n  SCOPE_profile_cpu_f(\"gpu\");\n\n  // wait until a register or memory location is a specific value\n\n  uint32_t wait_info = reader->ReadAndSwap<uint32_t>();\n  uint32_t poll_reg_addr = reader->ReadAndSwap<uint32_t>();\n  uint32_t ref = reader->ReadAndSwap<uint32_t>();\n  uint32_t mask = reader->ReadAndSwap<uint32_t>();\n  uint32_t wait = reader->ReadAndSwap<uint32_t>();\n\n  bool is_memory = (wait_info & 0x10) != 0;\n\n  bool matched = false;\n  do {\n    if (!host_rendering()) {\n      matched = ::hulk::eor::gpu::PollNativeGuestWait(wait_info, poll_reg_addr, ref, mask,\n          XE_GPU_REG_COHER_STATUS_HOST,\n          [this](uint32_t reg) { return ReadRegisterValue(reg); },\n          [this](uint32_t at) { return *reinterpret_cast<uint32_t*>(memory_->TranslatePhysical(at)); },\n          [this]() { MakeCoherent(); });\n    } else {\n      uint32_t value = 0;\n      if (is_memory) {\n        value =\n            *reinterpret_cast<uint32_t*>(memory_->TranslatePhysical(poll_reg_addr & ~uint32_t(0x3)));\n        value = xenos::GpuSwap(value, static_cast<xenos::Endian>(poll_reg_addr & 0x3));\n      } else {\n        value = ReadRegisterValue(poll_reg_addr);\n        if (poll_reg_addr == XE_GPU_REG_COHER_STATUS_HOST) {\n          MakeCoherent();\n          value = ReadRegisterValue(poll_reg_addr);\n        }\n      }\n      switch (wait_info & 0x7) {\n        case 0x0:  // Never.\n          matched = false;\n          break;\n        case 0x1:  // Less than reference.\n          matched = (value & mask) < ref;\n          break;\n        case 0x2:  // Less than or equal to reference.\n          matched = (value & mask) <= ref;\n          break;\n        case 0x3:  // Equal to reference.\n          matched = (value & mask) == ref;\n          break;\n        case 0x4:  // Not equal to reference.\n          matched = (value & mask) != ref;\n          break;\n        case 0x5:  // Greater than or equal to reference.\n          matched = (value & mask) >= ref;\n          break;\n        case 0x6:  // Greater than reference.\n          matched = (value & mask) > ref;\n          break;\n        case 0x7:  // Always\n          matched = true;\n          break;\n      }\n    }\n    if (!matched) {\n      // Wait.\n      if (wait >= 0x100) {\n        PrepareForWait();\n        if (!REXCVAR_GET(vsync)) {\n          // User wants it fast and dangerous.\n          rex::thread::MaybeYield();\n        } else {\n          // The wait field is the GPU's poll interval in its own clocks: the console notices the\n          // value within microseconds. Sleeping wait / 0x100 ms (1 ms, and Windows rounds it up)\n          // made every wait for a value the CPU writes a few hundred microseconds later last a\n          // millisecond or two more, and the game's threads wait for the ring behind it.\n          rex::thread::PreciseSleep(std::chrono::microseconds(kWaitRegMemPollInterval));\n        }\n        rex::thread::SyncMemory();\n        ReturnFromWait();\n\n        if (!worker_running_) {\n          // Short-circuited exit.\n          return false;\n        }\n      } else {\n        rex::thread::MaybeYield();\n      }\n    }\n  } while (!matched);\n\n  return true;\n}\n"
REG_RMW = "bool CommandProcessor::ExecutePacketType3_REG_RMW(memory::RingBuffer* reader, uint32_t packet,\n                                                  uint32_t count) {\n  // register read/modify/write\n  // ? (used during shader upload and edram setup)\n  uint32_t rmw_info = reader->ReadAndSwap<uint32_t>();\n  uint32_t and_mask = reader->ReadAndSwap<uint32_t>();\n  uint32_t or_mask = reader->ReadAndSwap<uint32_t>();\n  uint32_t value = register_file_->values[rmw_info & 0x1FFF];\n  if ((rmw_info >> 31) & 0x1) {\n    // & reg\n    value &= register_file_->values[and_mask & 0x1FFF];\n  } else {\n    // & imm\n    value &= and_mask;\n  }\n  if ((rmw_info >> 30) & 0x1) {\n    // | reg\n    value |= register_file_->values[or_mask & 0x1FFF];\n  } else {\n    // | imm\n    value |= or_mask;\n  }\n  WriteRegister(rmw_info & 0x1FFF, value);\n  return true;\n}\n"
NATIVE_REG_RMW = "bool CommandProcessor::ExecutePacketType3_REG_RMW(memory::RingBuffer* reader, uint32_t packet,\n                                                  uint32_t count) {\n  // register read/modify/write\n  // ? (used during shader upload and edram setup)\n  uint32_t rmw_info = reader->ReadAndSwap<uint32_t>();\n  uint32_t and_mask = reader->ReadAndSwap<uint32_t>();\n  uint32_t or_mask = reader->ReadAndSwap<uint32_t>();\n  if (!host_rendering()) {\n    ::hulk::eor::gpu::DeliverNativeGuestRegisterRmw(rmw_info, and_mask, or_mask,\n        [this](uint32_t reg) { return register_file_->values[reg]; },\n        [this](uint32_t reg, uint32_t word) { WriteRegister(reg, word); });\n    return true;\n  }\n  uint32_t value = register_file_->values[rmw_info & 0x1FFF];\n  if ((rmw_info >> 31) & 0x1) {\n    // & reg\n    value &= register_file_->values[and_mask & 0x1FFF];\n  } else {\n    // & imm\n    value &= and_mask;\n  }\n  if ((rmw_info >> 30) & 0x1) {\n    // | reg\n    value |= register_file_->values[or_mask & 0x1FFF];\n  } else {\n    // | imm\n    value |= or_mask;\n  }\n  WriteRegister(rmw_info & 0x1FFF, value);\n  return true;\n}\n"
EXTRA_REPLACEMENTS = ((REG_RMW, NATIVE_REG_RMW), (WAIT_REG_MEM, NATIVE_WAIT_REG_MEM), (REG_TO_MEM, NATIVE_REG_TO_MEM), (MEM_WRITE, NATIVE_MEM_WRITE), (COND_WRITE, NATIVE_COND_WRITE), (READ_POINTER, NATIVE_READ_POINTER), (SCRATCH, NATIVE_SCRATCH))
EXTRA_GATES = ("    case PM4_REG_RMW:\n      result = ExecutePacketType3_REG_RMW(reader, packet, count);\n      break;", "    case PM4_WAIT_REG_MEM:\n      result = ExecutePacketType3_WAIT_REG_MEM(reader, packet, count);\n      break;", "    case PM4_REG_TO_MEM:\n      PassSignalGate(system::GpuSignalKind::kMemoryWrite);\n      result = ExecutePacketType3_REG_TO_MEM(reader, packet, count);\n      break;", "    case PM4_MEM_WRITE:\n      PassSignalGate(system::GpuSignalKind::kMemoryWrite);\n      result = ExecutePacketType3_MEM_WRITE(reader, packet, count);\n      break;", "    case PM4_COND_WRITE:\n      PassSignalGate(system::GpuSignalKind::kMemoryWrite);\n      result = ExecutePacketType3_COND_WRITE(reader, packet, count);\n      break;")


def patch(sdk: Path) -> None:
    cpp = sdk / 'src/graphics/command_processor.cpp'
    header = sdk / 'include/rex/graphics/hulk_native_guest_signal_service.h'
    source = cpp.read_text(encoding='utf-8')
    for gate in (EVENT_GATE, IRQ_GATE, *EXTRA_GATES):
        if source.count(gate) != 1:
            raise ValueError('Pinned SDK guest signal ordering changed')
    updated = source
    for before, after in ((INCLUDE, NATIVE_INCLUDE), (EVENT, NATIVE_EVENT), (IRQ, NATIVE_IRQ), *EXTRA_REPLACEMENTS):
        if updated.count(after) == 1:
            continue
        if updated.count(before) != 1 or after in updated:
            raise ValueError('Pinned SDK guest signal service anchor changed: ' + before[:90])
        updated = updated.replace(before, after, 1)
    native_header = (Path(__file__).resolve().parents[1] /
                     'native_port/src/eor_native_guest_signal_service.h').read_bytes()
    if header.exists() and header.read_bytes() != native_header:
        raise ValueError('Existing SDK native guest signal service differs from reviewed source')
    # Validate every input before changing either file.
    header.write_bytes(native_header)
    if updated != source:
        cpp.write_text(updated, encoding='utf-8', newline='\n')
