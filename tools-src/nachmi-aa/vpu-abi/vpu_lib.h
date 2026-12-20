/* The decoder interface of the NAC unit's /usr/lib/libvpu.so.4 (the i.MX6 VPU library), as libimxvpuapi uses it.
 * nachmi's own declarations, not NXP's header: the names are the ones libimxvpuapi's source uses, every layout and
 * value is taken from the unit's library itself, each with its evidence in PROVENANCE.md (offsets from the code that
 * reads or writes the field, the meaning from the VPU register it goes to, as the Linux kernel's coda driver names
 * them). Only what the decoder needs: libimxvpuapi is built with IMXVPUAPI_NO_ENCODER. Words nothing here uses are
 * reserved_* (libimxvpuapi clears every structure it passes in). ARM 32-bit only: every field is one word. */
#ifndef NACHMI_VPU_LIB_H
#define NACHMI_VPU_LIB_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned char Uint8;
typedef unsigned int Uint32;
typedef Uint32 PhysicalAddress;
typedef struct NachmiVpuCodecInstance *DecHandle;  /* opaque: the library's codec instance */

typedef enum {
	RETCODE_SUCCESS = 0,
	RETCODE_FAILURE = -1,
	RETCODE_INVALID_HANDLE = -2,
	RETCODE_INVALID_PARAM = -3,
	RETCODE_INVALID_COMMAND = -4,
	RETCODE_ROTATOR_OUTPUT_NOT_SET = -5,
	RETCODE_FRAME_NOT_COMPLETE = -6,
	RETCODE_INVALID_FRAME_BUFFER = -7,
	RETCODE_INSUFFICIENT_FRAME_BUFFERS = -8,
	RETCODE_INVALID_STRIDE = -9,
	RETCODE_WRONG_CALL_SEQUENCE = -10,
	RETCODE_ROTATOR_STRIDE_NOT_SET = -11,
	RETCODE_CALLED_BEFORE = -12,
	RETCODE_NOT_INITIALIZED = -13,
	RETCODE_DEBLOCKING_OUTPUT_NOT_SET = -14,
	RETCODE_NOT_SUPPORTED = -15,
	RETCODE_REPORT_BUF_NOT_SET = -16,
	RETCODE_FAILURE_TIMEOUT = -17,
	RETCODE_MEMORY_ACCESS_VIOLATION = -18,
	RETCODE_JPEG_EOS = -19,
	RETCODE_JPEG_BIT_EMPTY = -20
} RetCode;

/* DecOpenParam.bitstreamFormat (the library maps them to the VPU's decoder modes) */
enum { STD_MPEG4 = 0, STD_H263 = 1, STD_AVC = 2, STD_VC1 = 3, STD_MPEG2 = 4, STD_MJPG = 7, STD_VP8 = 9 };

/* DecInitialInfo.mjpg_sourceFormat: the JPEG's chroma subsampling */
enum { FORMAT_420 = 0, FORMAT_422 = 1, FORMAT_224 = 2, FORMAT_444 = 3, FORMAT_400 = 4 };

/* vpu_DecGiveCommand() commands */
enum { SET_MIRROR_DIRECTION = 6, SET_ROTATION_ANGLE = 7, SET_ROTATOR_OUTPUT = 8, SET_ROTATOR_STRIDE = 9 };

typedef struct {
	int bitstreamFormat;
	PhysicalAddress bitstreamBuffer;
	Uint8 *pBitStream;
	int bitstreamBufferSize;
	int qpReport;
	int mp4DeblkEnable;
	int reorderEnable;
	int chromaInterleave;
	int filePlayEnable;
	int picWidth;
	int picHeight;
	int avcExtension;
	int dynamicAllocEnable;
	int streamStartByteOffset;
	int mjpg_thumbNailDecEnable;
	PhysicalAddress psSaveBuffer;
	int psSaveBufferSize;
	int mp4Class;
	int mapType;
	int tiled2LinearEnable;
	int bitstreamMode;
	int jpgLineBufferMode;
} DecOpenParam;

typedef struct {
	int picWidth;
	int picHeight;
	Uint32 reserved_2;
	Uint32 frameRateRes;
	Uint32 frameRateDiv;
	Uint32 reserved_5[8];
	int minFrameBufferCount;
	Uint32 reserved_14[5];
	int mjpg_sourceFormat;
	Uint32 reserved_20[3];
	int interlace;
	Uint32 reserved_24[28];
} DecInitialInfo;

typedef struct {
	int indexFrameDisplay;
	int indexFrameDecoded;
	int NumDecFrameBuf;
	int picType;
	Uint32 reserved_4;  /* 3 bits like picType: most likely the first field's picture type */
	int idrFlg;         /* 2 bits; bit 0 set: an H.264 IDR frame */
	int numOfErrMBs;
	Uint32 reserved_7;
	int hScaleFlag;
	int vScaleFlag;
	Uint32 reserved_10[2];
	int notSufficientPsBuffer;
	int notSufficientSliceBuffer;
	int decodingSuccess;
	int interlacedFrame;
	int mp4PackedPBframe;
	int h264Npf;
	int pictureStructure;
	int topFieldFirst;
	int repeatFirstField;
	Uint32 reserved_21;
	int fieldSequence;
	int decPicHeight;
	int decPicWidth;
	Uint32 reserved_25[66];
} DecOutputInfo;

typedef struct {
	Uint32 reserved_0[6];
	int chunkSize;
	Uint32 reserved_7[4];
	PhysicalAddress phyJpgChunkBase;
	Uint8 *virtJpgChunkBase;
} DecParam;

typedef struct {
	PhysicalAddress bufferBase;
	int bufferSize;
} NachmiVpuBufInfo;

typedef struct {
	NachmiVpuBufInfo avcSliceBufInfo;
	NachmiVpuBufInfo vp8MbDataBufInfo;
	Uint32 maxDecFrameMbX;   /* 0 in all three: the library takes 1920 x 1088 */
	Uint32 maxDecFrameMbY;
	Uint32 maxDecFrameMbNum;
} DecBufInfo;

typedef struct {
	int strideY;  /* the library never reads these two (copied only): their order is not proven */
	int strideC;
	int myIndex;
	PhysicalAddress bufY;
	PhysicalAddress bufCb;
	PhysicalAddress bufCr;
	PhysicalAddress bufMvCol;
} FrameBuffer;

RetCode vpu_Init(void *callback);
void vpu_UnInit(void);
RetCode vpu_WaitForInt(int timeout_ms);
RetCode vpu_DecOpen(DecHandle *handle, DecOpenParam *param);
RetCode vpu_DecClose(DecHandle handle);
RetCode vpu_DecGetInitialInfo(DecHandle handle, DecInitialInfo *info);
RetCode vpu_DecRegisterFrameBuffer(DecHandle handle, FrameBuffer *buffers, int count, int stride, DecBufInfo *info);
RetCode vpu_DecStartOneFrame(DecHandle handle, DecParam *param);
RetCode vpu_DecGetOutputInfo(DecHandle handle, DecOutputInfo *info);
RetCode vpu_DecGiveCommand(DecHandle handle, int command, void *param);
RetCode vpu_DecGetBitstreamBuffer(DecHandle handle, PhysicalAddress *read, PhysicalAddress *write, Uint32 *free_bytes);
RetCode vpu_DecUpdateBitstreamBuffer(DecHandle handle, Uint32 size);
RetCode vpu_DecBitBufferFlush(DecHandle handle);
RetCode vpu_DecClrDispFlag(DecHandle handle, int index);
RetCode vpu_DecSetEscSeqInit(DecHandle handle, int escape);

#if defined(__arm__)
/* The sizes and offsets in PROVENANCE.md, checked by the compiler */
#define NACHMI_VPU_AT(type, field, offset) _Static_assert(offsetof(type, field) == (offset), #type "." #field)
_Static_assert(sizeof(DecOpenParam) == 0x58, "DecOpenParam: vpu_DecOpen copies 0x58 bytes");
_Static_assert(sizeof(DecInitialInfo) == 0xd0, "DecInitialInfo: vpu_DecGetInitialInfo copies 0xd0 bytes");
_Static_assert(sizeof(DecOutputInfo) == 0x16c, "DecOutputInfo: vpu_DecGetOutputInfo clears 0x16c bytes");
_Static_assert(sizeof(DecParam) == 0x34, "DecParam: vpu_DecStartOneFrame reads words 0 to 12");
_Static_assert(sizeof(DecBufInfo) == 0x1c, "DecBufInfo: vpu_DecRegisterFrameBuffer reads words 0 to 6");
_Static_assert(sizeof(FrameBuffer) == 0x1c, "FrameBuffer: vpu_DecRegisterFrameBuffer steps by 0x1c");
NACHMI_VPU_AT(DecOpenParam, bitstreamBuffer, 0x04);
NACHMI_VPU_AT(DecOpenParam, bitstreamBufferSize, 0x0c);
NACHMI_VPU_AT(DecOpenParam, chromaInterleave, 0x1c);
NACHMI_VPU_AT(DecOpenParam, avcExtension, 0x2c);
NACHMI_VPU_AT(DecOpenParam, psSaveBuffer, 0x3c);
NACHMI_VPU_AT(DecOpenParam, mapType, 0x48);
NACHMI_VPU_AT(DecOpenParam, bitstreamMode, 0x50);
NACHMI_VPU_AT(DecOpenParam, jpgLineBufferMode, 0x54);
NACHMI_VPU_AT(DecInitialInfo, frameRateRes, 0x0c);
NACHMI_VPU_AT(DecInitialInfo, minFrameBufferCount, 0x34);
NACHMI_VPU_AT(DecInitialInfo, mjpg_sourceFormat, 0x4c);
NACHMI_VPU_AT(DecInitialInfo, interlace, 0x5c);
NACHMI_VPU_AT(DecOutputInfo, idrFlg, 0x14);
NACHMI_VPU_AT(DecOutputInfo, numOfErrMBs, 0x18);
NACHMI_VPU_AT(DecOutputInfo, hScaleFlag, 0x20);
NACHMI_VPU_AT(DecOutputInfo, notSufficientPsBuffer, 0x30);
NACHMI_VPU_AT(DecOutputInfo, decodingSuccess, 0x38);
NACHMI_VPU_AT(DecOutputInfo, fieldSequence, 0x58);
NACHMI_VPU_AT(DecOutputInfo, decPicWidth, 0x60);
NACHMI_VPU_AT(DecParam, chunkSize, 0x18);
NACHMI_VPU_AT(DecParam, phyJpgChunkBase, 0x2c);
NACHMI_VPU_AT(DecBufInfo, vp8MbDataBufInfo, 0x08);
NACHMI_VPU_AT(DecBufInfo, maxDecFrameMbNum, 0x18);
NACHMI_VPU_AT(FrameBuffer, myIndex, 0x08);
NACHMI_VPU_AT(FrameBuffer, bufY, 0x0c);
NACHMI_VPU_AT(FrameBuffer, bufCr, 0x14);
NACHMI_VPU_AT(FrameBuffer, bufMvCol, 0x18);
#undef NACHMI_VPU_AT
#endif

#ifdef __cplusplus
}
#endif

#endif
