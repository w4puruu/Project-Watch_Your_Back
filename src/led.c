#include <linux/init.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/uaccess.h>
#include <asm/io.h>

#include "my_ioctl.h"
#include "rear_header.h"

#define RP1_PERI_BASE       0x1f00000000UL

static volatile unsigned long io_base;
static volatile unsigned long rio_base;
static volatile unsigned long pads_base;

static void led_hw_init(void) 
{
	iowrite32((0x1 << GPIO_LED_R), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << GPIO_LED_R), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(GPIO_LED_R))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(GPIO_LED_R)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_LED_R))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_LED_R)));

	iowrite32((0x1 << GPIO_LED_G), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << GPIO_LED_G), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(GPIO_LED_G))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(GPIO_LED_G)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_LED_G))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_LED_G)));

	iowrite32((0x1 << GPIO_LED_B), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << GPIO_LED_B), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(GPIO_LED_B))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(GPIO_LED_B)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_LED_B))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_LED_B)));
}

static void led_r_on(void)
{
	iowrite32((0x1 << GPIO_LED_R), (void *)(rio_base + RIO_SET_OUT));
}
static void led_r_off(void)
{
	iowrite32((0x1 << GPIO_LED_R), (void *)(rio_base + RIO_CLR_OUT));
}

static void led_rgb_off(void)
{
	iowrite32((0x1 << GPIO_LED_R), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << GPIO_LED_G), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << GPIO_LED_B), (void *)(rio_base + RIO_CLR_OUT));
}

ssize_t led_write(const char __user *buf, size_t count)
{
	char val;

	if (count < 1)
		return -EINVAL;
	if (copy_from_user(&val, buf, 1))
		return -EFAULT;

	if (val == 'R')
		iowrite32((0x1 << GPIO_LED_R), (void *)(rio_base + RIO_SET_OUT));
	else if (val == 'G'){
		iowrite32((0x1 << GPIO_LED_G), (void *)(rio_base + RIO_SET_OUT));
		iowrite32((0x1 << GPIO_LED_B), (void *)(rio_base + RIO_CLR_OUT));
	}
	else if (val == 'B'){
		iowrite32((0x1 << GPIO_LED_B), (void *)(rio_base + RIO_SET_OUT));
		iowrite32((0x1 << GPIO_LED_G), (void *)(rio_base + RIO_CLR_OUT));
	}
	else if (val == '0') {
		led_rgb_off();
	}
	else {
		return -EINVAL;
	}

	return count;
}

long led_ioctl(struct file *filp, unsigned int cmd)
{
	switch (cmd) {
	case MY_IOCTL_CMD_LED_R_ON:
		led_r_on();
		return 0;
	case MY_IOCTL_CMD_LED_R_OFF:
		led_r_off();
		return 0;
	case MY_IOCTL_CMD_LED_OFF:
		led_rgb_off();
		return 0;
	default:
		return -EINVAL;
	}
}

int led_init(void)
{
	io_base = (unsigned long)ioremap(IO_PHY_BASE, IO_PHY_SIZE);
	if (!io_base) {
		printk(KERN_ERR "led: io_base ioremap error\n");
		return -EIO;
	}

	rio_base = (unsigned long)ioremap(RIO_PHY_BASE, RIO_PHY_SIZE);
	if (!rio_base) {
		printk(KERN_ERR "led: rio_base ioremap error\n");
		iounmap((void *)io_base);
		io_base = 0;
		return -EIO;
	}

	pads_base = (unsigned long)ioremap(PADS_PHY_BASE, PADS_PHY_SIZE);
	if (!pads_base) {
		printk(KERN_ERR "led: pads_base ioremap error\n");
		iounmap((void *)rio_base);
		iounmap((void *)io_base);
		rio_base = 0;
		io_base = 0;
		return -EIO;
	}

	led_hw_init();
	printk(KERN_INFO "rear_sensor: led_platform_init success (GPIO %d)\n", GPIO_LED_R);
	return 0;
}

void led_exit(void)
{
	printk(KERN_INFO "rear_sensor: led_platform_exit\n");

	led_write("0",1);

	if (pads_base) {
		iounmap((void *)pads_base);
		pads_base = 0;
	}
	if (rio_base) {
		iounmap((void *)rio_base);
		rio_base = 0;
	}
	if (io_base) {
		iounmap((void *)io_base);
		io_base = 0;
	}
}