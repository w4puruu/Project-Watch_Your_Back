#include <linux/init.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/uaccess.h>
#include <linux/interrupt.h>
#include <linux/gpio.h>
#include <linux/delay.h>
#include <asm/io.h>

#include <linux/pid.h>           
#include <linux/sched/signal.h>  

#include "my_ioctl.h"
#include "rear_header.h"

static volatile unsigned long io_base;
static volatile unsigned long pads_base;

static int irq_sw1;
static int irq_sw2;
static bool irq_enabled = 0;
static bool sig_enabled = 0;

static volatile int sw1_pressed = 0;
static volatile int sw2_pressed = 0;

static struct pid *target_pid = NULL;

static void SW1_interrupt_init(void)
{
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(GPIO_SW1))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0),
		  (void *)(io_base + IO_GPIOn_CTRL(GPIO_SW1)));

	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_SW1))) & ~(0x3 << 2)) | (0x1 << 7) | (0x1 << 6) | (0x1 << 1),
		  (void *)(pads_base + PADS_GPIOn(GPIO_SW1)));
}

static void SW2_interrupt_init(void)
{
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(GPIO_SW2))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0),
		  (void *)(io_base + IO_GPIOn_CTRL(GPIO_SW2)));

	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_SW2))) & ~(0x3 << 2)) | (0x1 << 7) | (0x1 << 6) | (0x1 << 1),
		  (void *)(pads_base + PADS_GPIOn(GPIO_SW2)));
}

static irqreturn_t sw_hard_isr(int irq, void *dev_id)
{
	if (!irq_enabled) return IRQ_HANDLED;

	return IRQ_WAKE_THREAD;
}

static irqreturn_t sw1_thread_fn(int irq, void *dev_id)
{
	msleep(20);
	sw1_pressed = 1;

	return IRQ_HANDLED;
}

static irqreturn_t sw2_thread_fn(int irq, void *dev_id)
{
	msleep(20);
	sw2_pressed = 1;
	if (sig_enabled && target_pid) {
		kill_pid(target_pid, SIGTERM, 1);
	}
	return IRQ_HANDLED;
}

ssize_t switch_read(int ch, char __user *buf, size_t count)
{
	int val = 0;

	if (count < sizeof(int))
		return -EINVAL;

	if (ch == 6) {
		val = sw1_pressed;
		sw1_pressed = 0;
	} 
	else if (ch == 7) {
		val = sw2_pressed;
		sw2_pressed = 0;
	} 
	else {
		return -EINVAL;
	}

	if (copy_to_user(buf, &val, sizeof(int))) return -EFAULT;

	return sizeof(int);
}

long switch_ioctl(int ch, unsigned int cmd, unsigned long arg)
{
	switch (cmd) {
	case MY_IOCTL_CMD_IRQ2_EN:
		if (target_pid) put_pid(target_pid);
		target_pid = get_pid(task_pid(current));
		irq_enabled = 1;
		sig_enabled = 1;
		printk(KERN_INFO "rear_sensor: SW2 target PID registered (%d)\n",
		       pid_vnr(target_pid));
		return 0;

	case MY_IOCTL_CMD_IRQ2_DIS:
		irq_enabled = 0;
		sig_enabled = 0;
		return 0;

	default:
		return -EINVAL;
	}
}

int switch_init(void)
{
	int ret;

	io_base = (unsigned long)ioremap(IO_PHY_BASE, IO_PHY_SIZE);
	if (!io_base)
		return -EIO;

	pads_base = (unsigned long)ioremap(PADS_PHY_BASE, PADS_PHY_SIZE);
	if (!pads_base) {
		iounmap((void *)io_base);
		return -EIO;
	}

	SW1_interrupt_init();
	SW2_interrupt_init();

	irq_sw1 = gpio_to_irq(GPIO_BASE + GPIO_SW1);
	ret = request_threaded_irq(irq_sw1, sw_hard_isr, sw1_thread_fn, IRQF_TRIGGER_FALLING | IRQF_ONESHOT, "sw1_irq", NULL);
	if (ret) {
		printk(KERN_ERR "rear_sensor: failed to request SW1 IRQ\n");
		goto err_unmap;
	}

	irq_sw2 = gpio_to_irq(GPIO_BASE + GPIO_SW2);
	ret = request_threaded_irq(irq_sw2, sw_hard_isr, sw2_thread_fn,
				   IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
				   "sw2_irq", NULL);
	if (ret) {
		printk(KERN_ERR "rear_sensor: failed to request SW2 IRQ\n");
		free_irq(irq_sw1, NULL);
		goto err_unmap;
	}

	irq_enabled = true;
	printk(KERN_INFO "rear_sensor: switch_init success (SW1=%d, SW2=%d)\n",
	       GPIO_SW1, GPIO_SW2);
	return 0;

err_unmap:
	iounmap((void *)pads_base);
	iounmap((void *)io_base);
	return -EIO;
}

void switch_exit(void)
{
	irq_enabled = false;
	free_irq(irq_sw2, NULL);
	free_irq(irq_sw1, NULL);

	if (target_pid) {
		put_pid(target_pid);
		target_pid = NULL;
	}

	if (pads_base) iounmap((void *)pads_base);
	if (io_base)   iounmap((void *)io_base);

	printk(KERN_INFO "rear_sensor: switch_exit\n");
}