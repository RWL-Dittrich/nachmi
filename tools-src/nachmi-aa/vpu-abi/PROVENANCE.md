# Where vpu_lib.h and vpu_io.h come from

nachmi's own declarations of the decoder part of the NAC unit's `/usr/lib/libvpu.so.4` (NAC firmware 44.07.33.32,
94644 bytes), written 2026-12-16 for interoperability: nachmi-aa (through libimxvpuapi) calls that library on the
unit. NXP's imx-vpu headers were not used to write them and are not needed to build.

Sources, and only these:
- **Names**: libimxvpuapi's source (LGPL 2.1, our fork in `libimxvpuapi/` at the top of the repo), which calls the library by them.
  Building it with empty headers made the compiler list every name the decoder needs (20 types, 37 constants, 17
  functions; the encoder is left out with `IMXVPUAPI_NO_ENCODER`). Names nothing in libimxvpuapi uses (the
  `reserved_*` words, `NachmiVpuBufInfo`, `maxDecFrame*`, `kernel_addr`) are ours.
- **Layout and values**: the unit's `libvpu.so.4`, decompiled with Ghidra (EU Directive 2009/24/EC art. 6,
  decompilation by the lawful user for interoperability). The decompiled code stays in the workspace, never in git.
- **Meaning of the VPU registers** the library reads and writes: the Linux kernel's coda driver (GPL-2.0-or-later,
  v5.15 `drivers/media/platform/coda/coda_regs.h`, `coda-bit.c`), an independent driver for the same VPU.

Addresses are in `libvpu.so.4`. "Word n" = byte offset 4n.

## Sizes

| Type | Size | Evidence |
|---|---|---|
| `DecOpenParam` | 0x58 | `vpu_DecOpen` (0x1e8dc) copies it with `memcpy(inst + 0x34, param, 0x58)` |
| `DecInitialInfo` | 0xd0 | `vpu_DecGetInitialInfo` (0x1f1ec) copies it with `memcpy(inst + 0x8c, info, 0xd0)` |
| `DecOutputInfo` | 0x16c | `vpu_DecGetOutputInfo` (0x21618) starts with `memset(info, 0, 0x16c)` |
| `DecParam` | 0x34 | `vpu_DecStartOneFrame` (0x20a10) reads words 0 to 12, no more |
| `DecBufInfo` | 0x1c | `vpu_DecRegisterFrameBuffer` (0x1fdd8) reads words 0 to 6, no more |
| `FrameBuffer` | 0x1c | `vpu_DecRegisterFrameBuffer` steps through the array by 0x1c |
| `vpu_mem_desc` | 0x10 | `IOPhyMemCheck` (0x1347c) builds one from four stack words for ioctl 0x560f |

## DecOpenParam (`vpu_DecOpen`, `CheckDecOpenParam` 0x14c10, `vpu_DecGetInitialInfo`)

The open parameters are kept at codec instance + 0x34 (instance word 13 + n = parameter word n).

| Word | Field | Evidence |
|---|---|---|
| 0 | `bitstreamFormat` | the `switch` mapping it to the VPU decoder mode; range check in `CheckDecOpenParam` |
| 1 | `bitstreamBuffer` | alignment check (& 0x1ff); stored as ring-buffer start and read pointer |
| 2 | `pBitStream` | stored apart (instance word 0x327), never written to a register: the virtual address |
| 3 | `bitstreamBufferSize` | must be a multiple of 1 KB, 1 KB to 16 MB; ring-buffer end = word 1 + word 3 |
| 4 | `qpReport` | bit 0 of `CMD_DEC_SEQ_OPTION` (0x188) on the i.MX27 (`CODADX6_QP_REPORT`) |
| 5 | `mp4DeblkEnable` | bit 0 of 0x188 on the others (`CODA7_MP4_DEBLK_ENABLE`); allowed only for formats 0, 4, 5 |
| 6 | `reorderEnable` | bit 1 of 0x188 (`CODA_REORDER_ENABLE`) |
| 7 | `chromaInterleave` | the "bitstreamMode, chromaInterleave, mapType, tiled2LinearEnable" log line in `vpu_DecOpen`, which prints words 20, 7, 18, 19 |
| 8 | `filePlayEnable` | bit 2 of 0x188 on older chips; gates `SEQ_SRC_SIZE` and `SEQ_START_BYTE`; refused on the i.MX5/6 |
| 9, 10 | `picWidth`, `picHeight` | written as word 9 << 16 \| word 10 to `CMD_DEC_SEQ_SRC_SIZE` (0x18c) |
| 11 | `avcExtension` | read only for format 2 (AVC), as the codec's auxiliary mode |
| 12 | `dynamicAllocEnable` | bit 3 of 0x188 on older chips, only with word 8 set |
| 13 | `streamStartByteOffset` | `CMD_DEC_SEQ_START_BYTE` (0x190) |
| 14 | `mjpg_thumbNailDecEnable` | `CMD_DEC_SEQ_JPG_THUMB_EN` (0x19c) for MJPEG; JPEG thumbnail checks |
| 15, 16 | `psSaveBuffer`, `psSaveBufferSize` | `CMD_DEC_SEQ_PS_BB_START` (0x194) and `_SIZE` (0x198, / 1024), AVC only |
| 17 | `mp4Class` | `CMD_DEC_SEQ_MP4_ASP_CLASS` (0x19c) for MPEG-4 |
| 18, 19, 20 | `mapType`, `tiled2LinearEnable`, `bitstreamMode` | the same log line (word 20 also sets the ring-buffer flag 8) |
| 21 | `jpgLineBufferMode` | skips the buffer size check for MJPEG; JPEG line-buffer code in `vpu_DecStartOneFrame` |

## Constants

| Constants | Evidence |
|---|---|
| `STD_MPEG4` 0, `STD_H263` 1, `STD_AVC` 2, `STD_VC1` 3, `STD_MPEG2` 4, `STD_MJPG` 7, `STD_VP8` 9 | `vpu_DecOpen` maps them to the decoder modes 3, 3 (`CheckDecOpenParam` turns 1 into 0), 0, 1, 2, 6, 7: the kernel's `CODA9_MODE_DECODE_MP4` 3, `_H264` 0, `_VC1` 1, `_MP2` 2, `_MJPG` 6, `_VPX` 7. Mode 1 is the only one with the VC-1 range-reduction flags, mode 7 reads VP8's 2+14-bit scale/size pairs |
| `FORMAT_420` 0, `_422` 1, `_224` 2, `_444` 3, `_400` 4 | `JpegDecodeHeader` (0x18f10) by value: MCU 16x16, 16x8, 8x16, 8x8, and 8x8 with one component |
| `SET_MIRROR_DIRECTION` 6, `SET_ROTATION_ANGLE` 7, `SET_ROTATOR_OUTPUT` 8, `SET_ROTATOR_STRIDE` 9 | `vpu_DecGiveCommand` (0x225a0): 6 takes 0 to 3; 7 takes 0, 90, 180, 270; 8 copies a 7-word frame buffer; 9 takes a multiple of 8 at least the width |
| `RETCODE_*` 0 to -20 | where each is returned: 0 success; -1 failure; -2 `Check*InstanceValidity`; -3 NULL or bad argument; -4 a command the codec does not take; -5 rotation without an output; -6 closing the instance a frame is running on; -7 `IOPhyMemCheck` fails on a frame buffer; -8 fewer frame buffers than needed; -9 a bad rotator stride; -10 frame buffers before the stream info; -11 rotation without a stride; -12 stream info or frame buffers a second time; -13 VPU not initialised; -15 a command the i.MX27 lacks; -17 `semaphore_wait` failed; -19 and -20 a failed JPEG header with or without the end-of-stream flag. By context only: -16 (a command needing a buffer that is not set: report buffer), -18 (the run status register negative: memory access violation), -14 (the one left: deblocking output) |

## DecInitialInfo (`vpu_DecGetInitialInfo`)

| Word | Field | Evidence |
|---|---|---|
| 0, 1 | `picWidth`, `picHeight` | `RET_DEC_SEQ_SRC_SIZE` (0x1c4) >> 16 and & 0xffff; the JPEG path fills them from the JPEG header. `vpu_DecGetOutputInfo` halves them for VC-1 range reduction |
| 3, 4 | `frameRateRes`, `frameRateDiv` | `RET_DEC_SEQ_FRATE_NR` (0x1e4) and `_DR` (0x1e8) on the i.MX5/6 (numerator, denominator) |
| 13 | `minFrameBufferCount` | `RET_DEC_SEQ_FRAME_NEED` (0x1cc); the JPEG path sets 1 |
| 19 | `mjpg_sourceFormat` | the JPEG source format (`JpegDecodeHeader`'s value; 0x1e4 & 7 on older chips) |
| 23 | `interlace` | bit 16 of `CODA7_RET_DEC_SEQ_HEADER_REPORT` (0x1ec), after profile (bits 0-7) and level (8-15). **Inferred**: the kernel names only profile and level; libimxvpuapi only passes it on |

## DecOutputInfo (`vpu_DecGetOutputInfo`)

libimxvpuapi's debug line prints the fields in an order that matches the words wherever the binary proves them; it
decided between the candidates the binary left open.

| Word | Field | Evidence |
|---|---|---|
| 0 | `indexFrameDisplay` | `RET_DEC_PIC_FRAME_IDX` (0x1c4); the JPEG path sets -1 at the end of the stream |
| 1 | `indexFrameDecoded` | `RET_DEC_PIC_CUR_IDX` (0x1dc) |
| 2 | `NumDecFrameBuf` | `RET_DEC_PIC_FRAME_NEED` (0x1ec) on older chips |
| 3 | `picType` | `RET_DEC_PIC_TYPE` (0x1cc) & 7 (& 0x3f for VC-1 advanced profile); the kernel reads the same bits |
| 5 | `idrFlg` | bits 6-7 of 0x1cc (2 bits; libimxvpuapi tests bit 0 for H.264 IDR). First taken as word 4 (bits 3-5, the log order allows 4 or 5); the black-box comparison below flagged it; word 4 is 3 bits wide like `picType`, word 5 a 2-bit flag pair |
| 6 | `numOfErrMBs` | `RET_DEC_PIC_ERR_MB` (0x1c8) |
| 8, 9 | `hScaleFlag`, `vScaleFlag` | bits 1 and 2 of 0x1d0 for VC-1; word 8 halves the width (word 24), word 9 the height (word 23) |
| 12, 13 | `notSufficientPsBuffer`, `notSufficientSliceBuffer` | bits 3 and 2 of `RET_DEC_PIC_SUCCESS` (0x1d8) for AVC; coda-bit.c: bit 3 "insufficient PS buffer", bit 2 "insufficient slice buffer" |
| 14 | `decodingSuccess` | bit 0 of 0x1d8 (with flags 0x10 and 0x100000 on the i.MX5/6) |
| 15 | `interlacedFrame` | bit 18 of 0x1cc (bit 16 on the i.MX27) |
| 16 | `mp4PackedPBframe` | bit 16 of 0x1d8, MPEG-4 only |
| 17 | `h264Npf` | bits 16-17 of 0x1cc (libimxvpuapi expects 1 and 2) |
| 18 | `pictureStructure` | bits 19-20 of 0x1cc |
| 19, 20 | `topFieldFirst`, `repeatFirstField` | bits 21 and 22 of 0x1cc |
| 22 | `fieldSequence` | bits 25-27 of 0x1cc (3 bits, as MPEG-2's field sequence) |
| 23, 24 | `decPicHeight`, `decPicWidth` | `RET_DEC_PIC_SIZE` (0x1bc) & 0xffff and >> 16 (coda-bit.c: width = val >> 16) |

## DecParam (`vpu_DecStartOneFrame`)

| Word | Field | Evidence |
|---|---|---|
| 6 | `chunkSize` | `CMD_DEC_PIC_CHUNK_SIZE` (0x19c); JPEG line-buffer mode refuses it below 1 |
| 11 | `phyJpgChunkBase` | JPEG line-buffer mode: written to the JPEG unit's registers (0x3230, 0x320c = base + size) |
| 12 | `virtJpgChunkBase` | JPEG line-buffer mode: handed to the library's own JPEG header parser |

## DecBufInfo, FrameBuffer (`vpu_DecRegisterFrameBuffer`, `vpu_DecGiveCommand`, `vpu_DecStartOneFrame`)

| Word | Field | Evidence |
|---|---|---|
| DecBufInfo 0, 1 | `avcSliceBufInfo.bufferBase`, `.bufferSize` | registers 0x188 and 0x18c (/ 1024), format AVC only |
| DecBufInfo 2, 3 | `vp8MbDataBufInfo` | word 2 to 0x1b0 for decoder mode 7 (VP8) |
| DecBufInfo 4-6 | ours: maximum frame in macroblocks | register 0x1b8; all 0 makes the library use 0x78 x 0x44 (1920 x 1088), 0x1fe0 macroblocks |
| FrameBuffer 2 | `myIndex` | the rotator frame buffer's word 2 goes to 0x184 (`CODA9_CMD_DEC_PIC_ROT_INDEX`) |
| FrameBuffer 3, 4, 5 | `bufY`, `bufCb`, `bufCr` | `IOPhyMemCheck` on all three (word 5 only without chroma interleave); the i.MX27 path copies them in that order; the rotator writes them to 0x188, 0x18c, 0x190 (`CODA9_CMD_DEC_PIC_ROT_ADDR_Y/CB/CR`) |
| FrameBuffer 6 | `bufMvCol` | written per frame for AVC (co-located motion vectors), once for MPEG-4, VC-1, MJPEG |
| FrameBuffer 0, 1 | `strideY`, `strideC` | the library copies them but never reads them (the stride is `SET_ROTATOR_STRIDE`'s): their order is not proven |

## vpu_mem_desc (`IOGetPhyMem` 0x1334c, `IOGetVirtMem` 0x135c4, `IOFreeVirtMem` 0x13688)

| Word | Field | Evidence |
|---|---|---|
| 0 | `size` | the `mmap` length; `vpu_DecOpen` sets it before `IOGetPhyMem` |
| 1 | `phy_addr` | the `mmap` offset (physical address); cleared when the ioctl fails |
| 2 | ours: `kernel_addr` | cleared when the ioctl fails; not used here |
| 3 | `virt_uaddr` | `IOGetVirtMem` stores the mapping there, `IOFreeVirtMem` unmaps it |

## Functions

Prototypes from libimxvpuapi's calls; on ARM every argument is one word, so only their order matters, and the
library's entry points take as many as the calls pass (`vpu_DecRegisterFrameBuffer` five, `vpu_WaitForInt` one, ...).

## Check against the old build

nachmi-aa ran on the car built with NXP's imx-vpu 5.4.27 headers (accepted by the owner, never in git). After the
declarations above were written, a probe compiled against both printed only the names whose offsets, sizes or values
differ, never NXP's numbers. First result: `idrFlg` (corrected above, from the bit widths). Then: none of the 108
(every field, size and constant libimxvpuapi uses). The two sizes NXP's 5.4.27 headers declare smaller
(`DecInitialInfo`, `DecOutputInfo`) were left out of the probe: the unit's library writes 208 and 364 bytes.
