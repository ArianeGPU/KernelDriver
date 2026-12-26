#ifndef _UAPI_ARIANE_DRM_H
#define _UAPI_ARIANE_DRM_H

#include <drm/drm.h>

#define DRM_ARIANE_GET_PARAM 0x00

#define ARIANE_PARAM_MAGIC 0      // "ARN1" (0x41524E31)
#define ARIANE_PARAM_VERSION 1    // (major << 16) | minor
#define ARIANE_PARAM_WAVE_WIDTH 2 // 8 for Gen 1 - Mercure
#define ARIANE_PARAM_VRAM_SIZE 3  // BAR2 VRAM size in bytes

struct drm_ariane_get_param
{
	__u32 param;
	__u32 pad;
	__u64 value;
};

#define DRM_IOCTL_ARIANE_GET_PARAM DRM_IOWR(DRM_COMMAND_BASE + DRM_ARIANE_GET_PARAM, struct drm_ariane_get_param)

#endif
