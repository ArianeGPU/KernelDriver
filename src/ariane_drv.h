#ifndef ARIANE_DRV_H
#define ARIANE_DRV_H

#include <drm/drm_device.h>
#include <linux/container_of.h>
#include <linux/io.h>
#include <linux/pci.h>
#include <linux/spinlock.h>
#include <linux/types.h>
#include <linux/wait.h>

struct ariane_device
{
	struct drm_device drm;
	struct pci_dev* pdev;

	void __iomem* mmio; // BAR0 (64 KiB)
	resource_size_t vram_phys;
	u64 vram_size;

	// Cached hardware identity read from BAR0 at probe
	u32 hw_magic;
	u32 hw_version;
	u32 wave_width;

	// IRQ & synchronization state
	int irq_count;
	bool msix_enabled;
	spinlock_t irq_lock;
	wait_queue_head_t fence_wq;
	u64 last_completed_fence;
	u32 last_fault_code;
	u32 last_fault_pc;
	u32 last_fault_wave_id;
};

static inline struct ariane_device* to_ariane_dev(struct drm_device* drm)
{
	return container_of(drm, struct ariane_device, drm);
}

// Helpers for BAR0 little-endian MMIO (memory-barrier safe on ARM64)
static inline u32 ariane_read32(struct ariane_device* adev, u32 offset)
{
	return readl(adev->mmio + offset);
}

static inline void ariane_write32(struct ariane_device* adev, u32 offset, u32 val)
{
	writel(val, adev->mmio + offset);
}

static inline u64 ariane_read64(struct ariane_device* adev, u32 lo_offset)
{
	u32 lo = readl(adev->mmio + lo_offset);
	u32 hi = readl(adev->mmio + lo_offset + 4);
	return ((u64)hi << 32) | lo;
}

int ariane_irq_init(struct ariane_device* adev);
void ariane_irq_fini(struct ariane_device* adev);

#endif
