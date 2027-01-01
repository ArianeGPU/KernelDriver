#include "ariane_drv.h"
#include "ariane_regs.h"

#include <drm/ariane_drm.h>
#include <drm/drm_drv.h>
#include <drm/drm_file.h>
#include <drm/drm_ioctl.h>
#include <linux/dma-mapping.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/pci.h>

MODULE_AUTHOR("kbz_8");
MODULE_DESCRIPTION("ArianeGPU DRM driver");
MODULE_LICENSE("Dual MIT/GPL");

static int ariane_ioctl_get_param(struct drm_device* dev, void* data, struct drm_file* file_priv)
{
	struct ariane_device* adev = to_ariane_dev(dev);
	struct drm_ariane_get_param* args = data;

	(void)file_priv;

	if(args->pad != 0)
		return -EINVAL;

	switch(args->param)
	{
		case ARIANE_PARAM_MAGIC:
			args->value = adev->hw_magic;
			return 0;
		case ARIANE_PARAM_VERSION:
			args->value = adev->hw_version;
			return 0;
		case ARIANE_PARAM_WAVE_WIDTH:
			args->value = adev->wave_width;
			return 0;
		case ARIANE_PARAM_VRAM_SIZE:
			args->value = adev->vram_size;
			return 0;
		default:
			return -EINVAL;
	}
}

static const struct drm_ioctl_desc ariane_ioctls[] = {
	DRM_IOCTL_DEF_DRV(ARIANE_GET_PARAM, ariane_ioctl_get_param, DRM_RENDER_ALLOW),
};

static const struct file_operations ariane_drm_fops = {
	.owner = THIS_MODULE,
	.open = drm_open,
	.release = drm_release,
	.unlocked_ioctl = drm_ioctl,
	.compat_ioctl = drm_compat_ioctl,
	.poll = drm_poll,
	.read = drm_read,
	.llseek = noop_llseek,
	.fop_flags = FOP_UNSIGNED_OFFSET,
};

static const struct drm_driver ariane_drm_driver = {
	.driver_features = DRIVER_RENDER,
	.fops = &ariane_drm_fops,
	.ioctls = ariane_ioctls,
	.num_ioctls = ARRAY_SIZE(ariane_ioctls),
	.name = "ariane",
	.desc = "Ariane GPU Gen 1 - Mercure",
	.major = 1,
	.minor = 0,
};

static const struct pci_device_id ariane_pci_ids[] = {
	{ PCI_DEVICE(ARIANE_PCI_VENDOR_ID, ARIANE_PCI_DEVICE_ID) },
	{ 0 },
};
MODULE_DEVICE_TABLE(pci, ariane_pci_ids);

static int ariane_pci_probe(struct pci_dev* pdev, const struct pci_device_id* id)
{
	struct ariane_device* adev;
	resource_size_t bar2_len;
	u32 scratch;
	int ret;

	(void)id;

	adev = devm_drm_dev_alloc(&pdev->dev, &ariane_drm_driver, struct ariane_device, drm);
	if(IS_ERR(adev))
		return PTR_ERR(adev);

	adev->pdev = pdev;

	spin_lock_init(&adev->irq_lock);
	init_waitqueue_head(&adev->fence_wq);

	ret = pcim_enable_device(pdev);
	if(ret)
		return ret;

	pci_set_master(pdev);

	ret = dma_set_mask_and_coherent(&pdev->dev, DMA_BIT_MASK(64));
	if(ret)
	{
		dev_err(&pdev->dev, "failed to set 64-bit DMA mask: %d\n", ret);
		return ret;
	}

	ret = pcim_iomap_regions(pdev, BIT(0), "ariane");
	if(ret)
	{
		dev_err(&pdev->dev, "failed to map BAR0 MMIO: %d\n", ret);
		return ret;
	}
	adev->mmio = pcim_iomap_table(pdev)[0];

	adev->vram_phys = pci_resource_start(pdev, 2);
	bar2_len = pci_resource_len(pdev, 2);
	if(!bar2_len)
	{
		dev_err(&pdev->dev, "BAR2 VRAM is missing\n");
		return -ENODEV;
	}

	// Verify hardware identity & BAR0 R/W round-trip
	adev->hw_magic = ariane_read32(adev, ARIANE_REG_MAGIC);
	if(adev->hw_magic != ARIANE_REG_MAGIC_VALUE)
	{
		dev_err(&pdev->dev, "unexpected magic 0x%08x (expected 0x%08x)\n", adev->hw_magic, ARIANE_REG_MAGIC_VALUE);
		return -ENODEV;
	}

	ariane_write32(adev, ARIANE_REG_SCRATCH, 0xCAFEBABEu);
	scratch = ariane_read32(adev, ARIANE_REG_SCRATCH);
	if(scratch != 0xCAFEBABEu)
	{
		dev_err(&pdev->dev, "BAR0 scratch test failed (got 0x%08x)\n", scratch);
		return -EIO;
	}

	// Start from a clean hardware state
	ariane_write32(adev, ARIANE_REG_CTRL, ARIANE_CTRL_RESET);

	adev->hw_version = ariane_read32(adev, ARIANE_REG_VERSION);
	adev->wave_width = ariane_read32(adev, ARIANE_REG_WAVE_WIDTH);
	adev->vram_size = ariane_read64(adev, ARIANE_REG_VRAM_SIZE_LO);
	if(adev->vram_size != (u64)bar2_len)
	{
		dev_warn(&pdev->dev, "VRAM register (%llu) != BAR2 size (%llu); clamping to BAR2\n", adev->vram_size, (u64)bar2_len);
		adev->vram_size = (u64)bar2_len;
	}

	ret = ariane_irq_init(adev);
	if(ret)
		return ret;

	pci_set_drvdata(pdev, adev);

	ret = drm_dev_register(&adev->drm, 0);
	if(ret)
	{
		ariane_irq_fini(adev);
		return ret;
	}

	dev_info(&pdev->dev,
	         "Ariane GPU Gen 1 - Mercure v%u.%u (W=%u, VRAM=%llu MiB, %s)\n",
	         adev->hw_version >> 16,
	         adev->hw_version & 0xFFFF,
	         adev->wave_width,
	         adev->vram_size >> 20,
	         adev->msix_enabled ? "MSI-X" : "INTx");

	return 0;
}

static void ariane_pci_remove(struct pci_dev* pdev)
{
	struct ariane_device* adev = pci_get_drvdata(pdev);

	drm_dev_unplug(&adev->drm);
	ariane_write32(adev, ARIANE_REG_CTRL, ARIANE_CTRL_RESET);
	ariane_irq_fini(adev);
}

static struct pci_driver ariane_pci_driver = {
	.name = "ariane",
	.id_table = ariane_pci_ids,
	.probe = ariane_pci_probe,
	.remove = ariane_pci_remove,
};

module_pci_driver(ariane_pci_driver);
