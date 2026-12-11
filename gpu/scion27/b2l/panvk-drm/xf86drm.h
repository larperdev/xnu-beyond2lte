/*
 * B2L: the xf86drm.h PanVK is built against (Scion's patches name src/starbite-drm; mk-panvk-b2l.sh puts this
 * directory there): our hakios-drm's header (gpu/mesa/hakios-drm/xf86drm.h, copied beside this one as
 * hakios_xf86drm.h), and what Vulkan's runtime and Scion's PanVK patches take from libdrm beyond it, declared as
 * Scion's starbite-drm/xf86drm.h declares them. The functions are in starbite_drm.c here.
 */
#ifndef B2L_PANVK_XF86DRM_H
#define B2L_PANVK_XF86DRM_H

#include "hakios_xf86drm.h"

int drmSyncobjSignal(int fd, const uint32_t *handles, uint32_t count);
int drmSyncobjTimelineSignal(int fd, const uint32_t *handles, uint64_t *points, uint32_t count);
int drmSyncobjQuery(int fd, uint32_t *handles, uint64_t *points, uint32_t count);
int drmSyncobjQuery2(int fd, uint32_t *handles, uint64_t *points, uint32_t count, uint32_t flags);

/* What an IOSurface is like as a buffer: struct hakios_drm_surface, and two words Scion's has after it. */
struct starbite_drm_surface {
	uint32_t surface, handle;
	uint64_t size;
	uint32_t offset, row_bytes;
	uint32_t width, height, pixel_format, planes;
	uint32_t flags, pad;
};
int starbite_drm_surface(int fd, struct starbite_drm_surface *surface);

/* Devices (PanVK enumerates through these): one platform device, the Mali, whose nodes are /dev/null. */
#define DRM_NODE_MAX            3
#define DRM_BUS_PCI             0
#define DRM_BUS_USB             1
#define DRM_BUS_PLATFORM        2
#define DRM_BUS_HOST1X          3
#define DRM_DEVICE_GET_PCI_REVISION (1 << 0)
typedef struct _drmPlatformBusInfo {
	char fullname[512];
} drmPlatformBusInfo, *drmPlatformBusInfoPtr;
typedef struct _drmPlatformDeviceInfo {
	char **compatible;
} drmPlatformDeviceInfo, *drmPlatformDeviceInfoPtr;
typedef struct _drmPciBusInfo {
	uint16_t domain;
	uint8_t bus, dev, func;
} drmPciBusInfo, *drmPciBusInfoPtr;
typedef struct _drmPciDeviceInfo {
	uint16_t vendor_id, device_id, subvendor_id, subdevice_id;
	uint8_t revision_id;
} drmPciDeviceInfo, *drmPciDeviceInfoPtr;
typedef struct _drmDevice {
	char **nodes;
	int available_nodes;
	int bustype;
	union {
		drmPciBusInfoPtr pci;
		void *usb, *host1x;
		drmPlatformBusInfoPtr platform;
	} businfo;
	union {
		drmPciDeviceInfoPtr pci;
		void *usb, *host1x;
		drmPlatformDeviceInfoPtr platform;
	} deviceinfo;
} drmDevice, *drmDevicePtr;
int drmGetDevices2(uint32_t flags, drmDevicePtr devices[], int max_devices);
void drmFreeDevices(drmDevicePtr devices[], int count);
int drmGetDevice2(int fd, uint32_t flags, drmDevicePtr *device);
void drmFreeDevice(drmDevicePtr *device);
int drmDevicesEqual(drmDevicePtr a, drmDevicePtr b);

#endif
