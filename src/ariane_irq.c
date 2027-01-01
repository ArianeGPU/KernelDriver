#include "ariane_drv.h"
#include "ariane_regs.h"

#include <linux/interrupt.h>

static void ariane_handle_complete(struct ariane_device* adev)
{
	unsigned long flags;
	u64 fence;

	ariane_write32(adev, ARIANE_REG_IRQ_STATUS, ARIANE_IRQ_COMPLETE);
	fence = ariane_read64(adev, ARIANE_REG_FENCE_DONE_LO);

	spin_lock_irqsave(&adev->irq_lock, flags);
	adev->last_completed_fence = fence;
	spin_unlock_irqrestore(&adev->irq_lock, flags);

	wake_up_all(&adev->fence_wq);
}

static void ariane_handle_fault(struct ariane_device* adev)
{
	unsigned long flags;
	u32 code = ariane_read32(adev, ARIANE_REG_FAULT_CODE);
	u32 pc = ariane_read32(adev, ARIANE_REG_FAULT_PC);
	u32 wave_id = ariane_read32(adev, ARIANE_REG_FAULT_WAVE_ID);

	ariane_write32(adev, ARIANE_REG_IRQ_STATUS, ARIANE_IRQ_FAULT);

	spin_lock_irqsave(&adev->irq_lock, flags);
	adev->last_fault_code = code;
	adev->last_fault_pc = pc;
	adev->last_fault_wave_id = wave_id;
	spin_unlock_irqrestore(&adev->irq_lock, flags);

	dev_err(&adev->pdev->dev, "GPU fault code=%u wave=%u pc=%u\n", code, wave_id, pc);
	wake_up_all(&adev->fence_wq);
}

static irqreturn_t ariane_irq_complete(int irq, void* data)
{
	(void)irq;
	ariane_handle_complete(data);
	return IRQ_HANDLED;
}

static irqreturn_t ariane_irq_fault(int irq, void* data)
{
	(void)irq;
	ariane_handle_fault(data);
	return IRQ_HANDLED;
}

static irqreturn_t ariane_irq_shared(int irq, void* data)
{
	struct ariane_device* adev = data;
	u32 status = ariane_read32(adev, ARIANE_REG_IRQ_STATUS);

	(void)irq;

	if(!(status & (ARIANE_IRQ_COMPLETE | ARIANE_IRQ_FAULT)))
		return IRQ_NONE;

	if(status & ARIANE_IRQ_COMPLETE)
		ariane_handle_complete(adev);
	if(status & ARIANE_IRQ_FAULT)
		ariane_handle_fault(adev);

	return IRQ_HANDLED;
}

int ariane_irq_init(struct ariane_device* adev)
{
	struct pci_dev* pdev = adev->pdev;
	int nvec;
	int ret;

	ariane_write32(adev, ARIANE_REG_IRQ_MASK, 0);
	ariane_write32(adev, ARIANE_REG_IRQ_STATUS, ARIANE_IRQ_COMPLETE | ARIANE_IRQ_FAULT);

	nvec = pci_alloc_irq_vectors(pdev, 1, 2, PCI_IRQ_MSIX | PCI_IRQ_INTX);
	if(nvec < 0)
	{
		dev_err(&pdev->dev, "failed to allocate IRQ vectors: %d\n", nvec);
		return nvec;
	}

	adev->irq_count = nvec;
	adev->msix_enabled = pdev->msix_enabled;

	if(nvec >= 2 && adev->msix_enabled)
	{
		ret = request_irq(pci_irq_vector(pdev, ARIANE_MSIX_VEC_COMPLETE), ariane_irq_complete, 0, "ariane-complete", adev);
		if(ret)
			goto err_vectors;

		ret = request_irq(pci_irq_vector(pdev, ARIANE_MSIX_VEC_FAULT), ariane_irq_fault, 0, "ariane-fault", adev);
		if(ret)
		{
			free_irq(pci_irq_vector(pdev, ARIANE_MSIX_VEC_COMPLETE), adev);
			goto err_vectors;
		}
	}
	else
	{
		unsigned long irq_flags = adev->msix_enabled ? 0 : IRQF_SHARED;

		ret = request_irq(pci_irq_vector(pdev, 0), ariane_irq_shared, irq_flags, "ariane", adev);
		if(ret)
			goto err_vectors;
	}

	ariane_write32(adev, ARIANE_REG_IRQ_MASK, ARIANE_IRQ_COMPLETE | ARIANE_IRQ_FAULT);
	return 0;

err_vectors:
	pci_free_irq_vectors(pdev);
	adev->irq_count = 0;
	adev->msix_enabled = false;
	return ret;
}

void ariane_irq_fini(struct ariane_device* adev)
{
	struct pci_dev* pdev = adev->pdev;

	ariane_write32(adev, ARIANE_REG_IRQ_MASK, 0);

	if(adev->irq_count >= 2 && adev->msix_enabled)
	{
		free_irq(pci_irq_vector(pdev, ARIANE_MSIX_VEC_FAULT), adev);
		free_irq(pci_irq_vector(pdev, ARIANE_MSIX_VEC_COMPLETE), adev);
	}
	else if(adev->irq_count >= 1)
	{
		free_irq(pci_irq_vector(pdev, 0), adev);
	}

	if(adev->irq_count > 0)
	{
		pci_free_irq_vectors(pdev);
		adev->irq_count = 0;
		adev->msix_enabled = false;
	}
}
