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


def patch(sdk: Path) -> None:
    cpp = sdk / 'src/graphics/command_processor.cpp'
    header = sdk / 'include/rex/graphics/hulk_native_guest_signal_service.h'
    source = cpp.read_text(encoding='utf-8')
    for gate in (EVENT_GATE, IRQ_GATE):
        if source.count(gate) != 1:
            raise ValueError('Pinned SDK guest signal ordering changed')
    updated = source
    for before, after in ((INCLUDE, NATIVE_INCLUDE), (EVENT, NATIVE_EVENT), (IRQ, NATIVE_IRQ)):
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
