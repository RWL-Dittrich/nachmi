/* The memory part of the NAC unit's /usr/lib/libvpu.so.4: physically contiguous buffers from the VPU kernel driver.
 * nachmi's own declarations (see vpu_lib.h and PROVENANCE.md). */
#ifndef NACHMI_VPU_IO_H
#define NACHMI_VPU_IO_H

#include "vpu_lib.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Filled in by the kernel (ioctl 0x5600) and by IOGetVirtMem (mmap); the library's own copy is 4 words */
typedef struct {
	int size;                  /* set by the caller */
	unsigned long phy_addr;
	unsigned long kernel_addr; /* the driver's side; not used here */
	unsigned long virt_uaddr;  /* IOGetVirtMem's mapping */
} vpu_mem_desc;

int IOGetPhyMem(vpu_mem_desc *buffer);   /* 0, or -1 */
int IOFreePhyMem(vpu_mem_desc *buffer);
int IOGetVirtMem(vpu_mem_desc *buffer);  /* the mapping, or -1 */
int IOFreeVirtMem(vpu_mem_desc *buffer);

#if defined(__arm__)
_Static_assert(sizeof(vpu_mem_desc) == 16, "vpu_mem_desc: IOPhyMemCheck builds it from 4 words");
_Static_assert(offsetof(vpu_mem_desc, virt_uaddr) == 12, "vpu_mem_desc.virt_uaddr: IOGetVirtMem writes word 3");
#endif

#ifdef __cplusplus
}
#endif

#endif
