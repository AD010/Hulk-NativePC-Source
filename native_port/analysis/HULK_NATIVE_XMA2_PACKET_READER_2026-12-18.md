# NativePC XMA2 packet-navigation research — 2026-12-18

## Scope and separation

This branch isolates the format-only part of the private Hulk USA XMA reverse-engineering checkpoint CP274. It adds:

- \`native_port/src/eor_xma2_packet.h\`
- \`ci/eor_xma2_packet_test.cpp\`

It does not alter \`main\`, the production CMake graph, the Windows workflow, the NativePC executable, the XAudio2 mixer, or the existing audio bridge. It is not an XMA decoder and it is not a replacement for the original Xbox APU service.

The public helper accepts byte spans and returns packet/frame/seek positions. It deliberately contains no \`XMA_CONTEXT_DATA\`, kernel import wrappers, guest addresses, host pointers into emulated memory, context mutation, output-ring ownership, or APU scheduling.

## Authenticated Hulk USA evidence carried forward

Private CP274 was derived from the authenticated USA XEX:

- XEX SHA-256: \`346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0\`
- flat mapped image SHA-256: \`aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29\`
- XEX image base: \`0x82000000\`

The USA caller beginning at \`0x827A9D88\` directly invokes these XMA imports:

| Guest callsite | xboxkrnl ordinal | Recovered operation |
|---|---:|---|
| \`0x827A9FB0\` | \`0x0230\` | \`XMASetInputBuffer1Valid\` |
| \`0x827A9FBC\` | \`0x0238\` | \`XMAGetInputBufferReadOffset\` |
| \`0x827A9FCC\` | \`0x022B\` | \`XMAGetOutputBufferReadOffset\` |
| \`0x827A9FDC\` | \`0x0229\` | \`XMAGetOutputBufferWriteOffset\` |
| \`0x827A9FEC\` | \`0x022D\` | \`XMAIsOutputBufferValid\` |
| \`0x827AA0B0\` | \`0x0237\` | \`XMASetInputBufferReadOffset\` |

These calls demonstrate a per-resource streaming protocol. They are research evidence only; this NativePC helper does not implement them.

The USA caller loads the first XMA2 packet DWORD, applies \`rlwinm r11,r11,21,17,31\`, adds 32, and passes the result to \`XMASetInputBufferReadOffset\`. This establishes:

- \`FrameOffsetInBits = (packet_header >> 11) & 0x7FFF\`
- \`FirstFrameBitOffset = 32 + FrameOffsetInBits\`

The USA packet scheduler also advances the per-stream packet index by \`PacketSkipCount + 1\` and clears byte 3 of a consumed packet header. The imported helper therefore walks independent interleaved streams using the packet skip chain rather than assuming packets are contiguous per stream.

## Format operations implemented

\`Xma2PacketReader\` currently provides:

1. Decode the four-byte big-endian XMA2 packet header: frame count, first-frame data offset, metadata and skip count.
2. Read a 15-bit MSB-first frame-length field at any bit alignment.
3. Preserve \`0x7FFF\` as the invalid-final-frame marker; callers reject it when an ordinary preceding-frame length is required.
4. Locate a frame by following the selected stream's packet-skip chain and accumulating frames across packets.
5. Read an MSB-first 15-bit field at arbitrary bit alignment from a caller-supplied logical byte span. The frame indexer itself refuses to read through the next physically adjacent packet because that packet may belong to another interleaved stream.
6. Find the final seekable frame by retaining the last non-empty packet actually reached in the stream chain; do not infer a reverse step from the final packet's forward skip count.
7. Map a decoded sample to an XMA block using a big-endian cumulative seek table; exact cumulative boundaries select the next block.
8. Map the sample to a 512-sample frame and one of its 128-sample subframes.
9. Describe and copy a complete XMA frame across the stream-linked packet chain into the padding-prefixed packet format expected by a frame-oriented decoder.

The canonical format example \`0x30107902\` is checked as 12 frames, first-frame data offset 527 bits, metadata 1, skip count 2, absolute first-frame bit position 559.

## Test coverage and reproducibility

The standalone test validates:

- packet header field extraction and truncated-header rejection;
- an independent reference extraction of every 15-bit field alignment in a deterministic buffer;
- multi-stream packet skipping and sample-to-frame/subframe conversion;
- frame-position lookup across stream-linked packet transitions;
- rejection of an invalid second frame start that crosses the current physical packet boundary;
- stream-aware extraction of a frame whose 15-bit length header and payload continue in a later interleaved stream packet;
- preservation of output buffer canaries when a frame is truncated or the destination is too small;
- final-frame search with a trailing empty packet;
- rejection of a terminal packet with invalid metadata;
- big-endian cumulative seek-table boundaries and non-monotonic-table rejection.

Reproduced on Linux with both compilers:

\`\`\`sh
g++ -std=c++20 -Wall -Wextra -Werror -pedantic \\
  -fsanitize=address,undefined -fno-omit-frame-pointer \\
  ci/eor_xma2_packet_test.cpp -o xma2-test-gcc
./xma2-test-gcc

clang++ -std=c++20 -Wall -Wextra -Werror -pedantic \\
  -fsanitize=address,undefined -fno-omit-frame-pointer \\
  ci/eor_xma2_packet_test.cpp -o xma2-test-clang
./xma2-test-clang
\`\`\`

Both executables printed \`Hulk NativePC pure XMA2 packet-reader tests passed\`.

This is synthetic format-level validation. It is not a differential decode against a retail audio payload, Windows build evidence, or audible in-game verification.

## What was not copied from other projects

The Dead Rising 2 Case Zero decoder is useful as a diagnostic reference for decoder setup, bounded packet feeding, flushing, output sample counts and silence checks. It is not copied into this branch. Its \`AV_CODEC_ID_XMA2\` wrapper assumes its own stream framing and decoder extradata; Hulk's per-resource multi-stream schedule must first be reconstructed and matched to the real FSB samples.

The warning in that decoder's header is especially relevant: Xenia's XMA path parses individual XMA frames and uses a patched \`AV_CODEC_ID_XMAFRAMES\` path that is not part of ordinary upstream FFmpeg. Therefore, neither a whole-2048-byte-packet FFmpeg call nor Xenia's decoder call chain should be presumed compatible with Hulk without testing the exact Hulk payload and packet/block contract.

The current NativePC audio code already has:

- FSB3 bank/sample extraction;
- FSB3 IMA decode;
- FSB3 MPEG Layer II framing and Windows Media Foundation decode;
- FSB4 PCM8/PCM16 decode;
- asynchronous waveform preparation, a bounded native wave cache and XAudio2 output;
- live FEV event, DSP, spatial, Doppler and reverb handling.

The FSB4 parser explicitly rejects XMA rather than treating compressed bytes as PCM. The missing item is a compatible XMA production route, not a replacement mixer.

## Cross-check against Xenia's current decoder and FFmpeg fork

The Xenia Canary decoder has an internal special case for byte 3 equal to \`0xFF\`: it treats this as a full-packet-skip marker and advances to the next sequential 2 KB packet. That is a decoder-side Xenia behavior, not the arithmetic recovered in Hulk's own USA caller. The USA function at \`0x827A9EA0\`–\`0x827A9EB0\` extracts byte 3, adds one, and updates the per-resource stream slot without a visible \`0xFF\` special case. This NativePC file-level indexer therefore preserves the game's recovered \`PacketSkipCount + 1\` arithmetic, including \`0xFF\` advancing by 256 slots. Do not silently replace the game's call-site behavior with Xenia's decoder heuristic; a future decoder adapter may need to model the two layers separately.

Xenia Canary's current \`XmaContextNew\` uses a frame-oriented decoder rather than passing a complete source packet to a generic XMA2 decoder:

- it scans packet metadata and the 15-bit frame headers, including headers and frame bodies split across packet boundaries;
- it assembles the compressed frame bits and records start/end bit padding in a one-byte wrapper;
- it sends one frame packet to \`AV_CODEC_ID_XMAFRAMES\`;
- it converts decoded float planes into interleaved signed 16-bit PCM;
- it exposes decoded 512-sample frames through a 256-byte-block output ring, consumed in 128-sample subframes, with loop and seek-position handling.

The Xenia submodule points at \`has207/FFmpeg\` commit \`d980192e175e6ff95bcd287af77e16fcb6597974\`. Its \`libavcodec/wmaprodec.c\` contains the \`AV_CODEC_ID_XMAFRAMES\` decoder. That codec expects each input packet to contain one complete raw XMA frame preceded by the byte carrying start/end padding counts. The pinned commit also explicitly sets \`skip_frame = 0\`: dropping the first frame is appropriate for streaming overlap warmup but wrong when every XMAFRAMES packet is individually decodable.

This is the strongest decoder lead found so far. It is **not** a production dependency in this branch. Before adopting it, the Hulk source bytes must prove that the recovered frame boundaries, padding and stream layout agree, then the exact FFmpeg fork/commit, build options, license notices and output PCM must be reviewed. Ordinary FFmpeg \`AV_CODEC_ID_XMA2\` and the custom \`AV_CODEC_ID_XMAFRAMES\` input contracts are not interchangeable.

The 320-context array, XMA MMIO registers, guest 64-byte context layout, physical-address translation, kernel entrypoints, guest worker thread and context locks in Xenia are specifically excluded. The NativePC implementation should ultimately keep only a file/resource-level stream reader, a bounded native decoder producer and the existing XAudio2 consumer.

## Split-frame extraction and remaining parser limits

The indexer still locates frame starts using each packet's FrameCount and first-frame offset, and refuses to sum a preceding frame length past the current physical packet boundary. The new `DescribeFrame` and `WriteDecoderFramePacket` methods handle the separate operation after a frame start is known: they read the 15-bit length field through the next packet in the same USA skip chain, then copy the complete frame bitstream across as many stream-linked packet payloads as needed, excluding every 4-byte packet header. They emit the one-byte start/end padding descriptor used by frame-oriented XMA decoders and return the terminal packet/bit cursor. The copy is bounded by the supplied destination span and fails without modifying it when the continuation is unavailable or the output is too small.

The regression fixture splits the frame-length field across a physical packet boundary, places an unrelated interleaved stream packet between the two parts, and verifies all 512 encoded frame bits, padding values, final cursor and output-buffer guard bytes. This proves the file-level extraction primitive against synthetic data; actual Hulk FSB payloads and decoder output still need differential validation.

## Required next evidence before production integration

1. Recover the complete USA per-resource XMA state machine: input-buffer ownership, 2 KB packet ring or block boundaries, per-stream slot indices, cursor updates, valid-bit transitions, output-buffer ring ownership and the point where PCM becomes visible to the game's software mixer.
2. Identify the precise XMA payload variants actually referenced by Hulk's FSB/WaveBank samples: channel count, sample rate, block size, seek table, packet metadata and stream count.
3. Run candidate decoders against the real sample bytes. Compare decoded PCM length, channel layout, sample count, RMS/peak, frame boundaries and seek positions; reject silent, truncated, out-of-sync or channel-swapped output.
4. Preserve the existing native XAudio2 mixer and callback ownership rules. Decoder work belongs on a bounded producer/decode path; the XAudio2 callback must not allocate, wait for guest locks, or decode an entire stream.
5. Keep original playback as the fallback until complete event lifetimes, loop/seek handling, pause, voice retirement and Windows gameplay are demonstrated.

No change in this branch claims a complete NativePC audio implementation or Xbox-independent playback certification.
