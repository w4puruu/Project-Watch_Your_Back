#include <linux/init.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/errno.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <linux/ioport.h>
#include <asm/io.h>
#include <linux/interrupt.h>
#include <linux/gpio.h>

#include "my_ioctl.h"
#include "rear_header.h"

static volatile unsigned long io_base;
static volatile unsigned long rio_base;
static volatile unsigned long pads_base;

#include <linux/platform_device.h>
#define DEVICE_NAME "us"

#include <linux/version.h>
#include <linux/mod_devicetable.h>
#include <linux/property.h>
#include <linux/mutex.h>
#include <linux/ktime.h>

static resource_size_t io_phy_base;
static resource_size_t io_phy_size;
static resource_size_t rio_phy_base;
static resource_size_t rio_phy_size;
static resource_size_t pads_phy_base;
static resource_size_t pads_phy_size;

static int irq1;
static int irq2;

#include <linux/sched.h>
#include <linux/wait.h>
static DECLARE_WAIT_QUEUE_HEAD(my_waitqueue);   


static int my_flag_1;    
static int my_flag_2; 
static int isr_count_1;     
static int isr_count_2;
static int measuring_1;    
static int measuring_2;
static int got_rising_1; 
static int got_rising_2;

static int dist_us_1;     
static int dist_us_2;

static int us_ready;    
static DEFINE_MUTEX(us_lock);
#define US_TIMEOUT_MS 35    


static void us1_init(void){
	iowrite32((0x1 << GPIO_US1_TRIG), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << GPIO_US1_TRIG), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(GPIO_US1_TRIG))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(GPIO_US1_TRIG)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_US1_TRIG))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_US1_TRIG)));
}
static void us2_init(void){
	iowrite32((0x1 << GPIO_US2_TRIG), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << GPIO_US2_TRIG), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(GPIO_US2_TRIG))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(GPIO_US2_TRIG)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_US2_TRIG))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_US2_TRIG)));
}

static void us1_trig_high(void){
	iowrite32((0x1 << GPIO_US1_TRIG), (void *)(rio_base + RIO_SET_OUT));
}

static void us1_trig_low(void){
	iowrite32((0x1 << GPIO_US1_TRIG), (void *)(rio_base + RIO_CLR_OUT));
}

static void us2_trig_high(void){
	iowrite32((0x1 << GPIO_US2_TRIG), (void *)(rio_base + RIO_SET_OUT));
}

static void us2_trig_low(void){
	iowrite32((0x1 << GPIO_US2_TRIG), (void *)(rio_base + RIO_CLR_OUT));
}


static void us1_interrupt_init(void)
{
	u32 ctrl, pad;

	iowrite32((0x1 << GPIO_US1_ECHO), (void *)(rio_base + RIO_CLR_OE));

	ctrl = ioread32((void *)(io_base + IO_GPIOn_CTRL(GPIO_US1_ECHO)));
	ctrl = (ctrl & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0);
	iowrite32(ctrl, (void *)(io_base + IO_GPIOn_CTRL(GPIO_US1_ECHO)));

	pad = ioread32((void *)(pads_base + PADS_GPIOn(GPIO_US1_ECHO)));
	pad = (pad & ~(0x3 << 2)) | (0x1 << 6) | (0x1 << 2);
	iowrite32(pad, (void *)(pads_base + PADS_GPIOn(GPIO_US1_ECHO)));
}

static void us2_interrupt_init(void)
{
	u32 ctrl, pad;

	iowrite32((0x1 << GPIO_US2_ECHO), (void *)(rio_base + RIO_CLR_OE));

	ctrl = ioread32((void *)(io_base + IO_GPIOn_CTRL(GPIO_US2_ECHO)));
	ctrl = (ctrl & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0);
	iowrite32(ctrl, (void *)(io_base + IO_GPIOn_CTRL(GPIO_US2_ECHO)));

	pad = ioread32((void *)(pads_base + PADS_GPIOn(GPIO_US2_ECHO)));
	pad = (pad & ~(0x3 << 2)) | (0x1 << 6) | (0x1 << 2);
	iowrite32(pad, (void *)(pads_base + PADS_GPIOn(GPIO_US2_ECHO)));
}


long us1_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0;
	long left;
	int dist;

	if (!us_ready)                
		return -ENODEV;
	switch(cmd) {
		case MY_IOCTL_CMD_GET_DIST:
			if (mutex_lock_interruptible(&us_lock)) return -ERESTARTSYS;

			my_flag_1 = 0;
			isr_count_1 = 0;
			dist_us_1 = -1;
			measuring_1 = 1;            
			got_rising_1 = 0;

			us1_trig_high();
			usleep_range(10,20);
			us1_trig_low();

			left = wait_event_interruptible_timeout(my_waitqueue, READ_ONCE(my_flag_1) != 0, msecs_to_jiffies(US_TIMEOUT_MS));
			measuring_1 = 0;
			mutex_unlock(&us_lock);

			if (left < 0) return -ERESTARTSYS;
			dist = (left > 0) ? dist_us_1 : -1;

			if(copy_to_user((int*)arg,&dist,sizeof(int))){return -EFAULT;}
			break;

		default:
			printk("devtest: unknown command\n");
			ret = -EINVAL;
			break;
	}

	return ret;
}

long us2_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0;
	long left;
	int dist;

	if (!us_ready)
		return -ENODEV;

	switch(cmd) {
		case MY_IOCTL_CMD_GET_DIST:
			if (mutex_lock_interruptible(&us_lock))	return -ERESTARTSYS;

			my_flag_2 = 0;
			isr_count_2 = 0;
			dist_us_2 = -1;
			measuring_2 = 1;
			got_rising_2 = 0;

			us2_trig_high();
			usleep_range(10,20);
			us2_trig_low();

			left = wait_event_interruptible_timeout(my_waitqueue, READ_ONCE(my_flag_2) != 0, msecs_to_jiffies(US_TIMEOUT_MS));
			measuring_2 = 0;
			mutex_unlock(&us_lock);

			if (left < 0) return -ERESTARTSYS;
			dist = (left > 0) ? dist_us_2 : -1;

			if(copy_to_user((int*)arg,&dist,sizeof(int))){return -EFAULT;}
			break;

		default:
			printk("devtest: unknown command\n");
			ret = -EINVAL;
			break;
	}
	return ret;
}

irqreturn_t us1_isr(int irq, void *dev_id)
{
	static ktime_t start;
	ktime_t end;
	int val;

	if (!measuring_1)
		return IRQ_HANDLED;

	val = gpio_get_value(GPIO_BASE + GPIO_US1_ECHO);

	if (val == 1) {
		start = ktime_get();
		got_rising_1 = 1;
	} 
	else if (val == 0 && got_rising_1) {
		end = ktime_get();
		dist_us_1 = ktime_us_delta(end, start);
		got_rising_1 = 0;
		measuring_1 = 0;
		WRITE_ONCE(my_flag_1, 1);
		wake_up_interruptible(&my_waitqueue);
	}
	return IRQ_HANDLED;
}

irqreturn_t us2_isr(int irq, void *dev_id)
{
	static ktime_t start;
	ktime_t end;
	int val;

	if (!measuring_2)
		return IRQ_HANDLED;

	val = gpio_get_value(GPIO_BASE + GPIO_US2_ECHO);

	if (val == 1) {
		start = ktime_get();
		got_rising_2 = 1;
	} 
	else if (val == 0 && got_rising_2) {
		end = ktime_get();
		dist_us_2 = ktime_us_delta(end, start);
		got_rising_2 = 0;
		measuring_2 = 0;
		WRITE_ONCE(my_flag_2, 1);
		wake_up_interruptible(&my_waitqueue);
	}
	return IRQ_HANDLED;
}
static const struct of_device_id us_of_match[] = {
	{ .compatible = "us", },
	{ },
};
MODULE_DEVICE_TABLE(of, us_of_match);

static int driver_probe(struct platform_device *pdev)
{
	int ret;
	struct resource *res;

	printk("us_init\n");

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);   
	if (!res) {
		printk("devtest: can't allocate resource\n");
		return -ENODEV;
	}
	io_phy_base = res->start;
	io_phy_size = resource_size(res);       

	res = platform_get_resource(pdev, IORESOURCE_MEM, 1);    
	if (!res) {
		printk("devtest: can't allocate resource\n");
		return -ENODEV;
	}
	rio_phy_base = res->start;
	rio_phy_size = resource_size(res);

	res = platform_get_resource(pdev, IORESOURCE_MEM, 2);   
	if (!res) {
		printk("devtest: can't allocate resource\n");
		return -ENODEV;
	}
	pads_phy_base = res->start;
	pads_phy_size = resource_size(res);

	irq1 = platform_get_irq(pdev, 0);
	if (irq1 <= 0) {
		printk("devtest: can't find IRQ 0\n");
		return -ENODEV;
	}
	irq2 = platform_get_irq(pdev, 1);
	if (irq2 <= 0) {
		printk("devtest: can't find IRQ 1\n");
		return -ENODEV;
	}

	io_base = (unsigned long)ioremap(io_phy_base, io_phy_size);
	if (io_base == 0) {
		printk("devtest: ioremap error\n");
		return -EIO;                    
	}

	rio_base = (unsigned long)ioremap(rio_phy_base, rio_phy_size);
	if (rio_base == 0) {
		printk("devtest: ioremap error\n");
		ret = -EIO;
		goto err6;
	}

	pads_base = (unsigned long)ioremap(pads_phy_base, pads_phy_size);
	if (pads_base == 0) {
		printk("devtest: ioremap error\n");
		ret = -EIO;
		goto err7;
	}

	us1_init();
	us2_init();
	us1_interrupt_init();
	us2_interrupt_init();

	if(request_irq(irq1, us1_isr, 0, "us1_int", NULL)) {
		printk("devtest: IRQ %d is not free\n", irq1);
		ret = -EIO;
		goto err8;
	}
	if(request_irq(irq2, us2_isr, 0, "us2_int", NULL)) {  
		printk("devtest: IRQ %d is not free\n", irq2);
		ret = -EIO;
		goto err9;
	}
	printk("devtest: IRQ %d, %d are enabled\n", irq1, irq2);
	us_ready = 1;

	return 0;

err9:
	free_irq(irq1, NULL);
err8:
	iounmap((void *)pads_base);
err7:
	iounmap((void *)rio_base);
err6:
	iounmap((void *)io_base);
	return ret;
}

static void us_cleanup(void)
{
	us_ready = 0;
	free_irq(irq2, NULL);
	free_irq(irq1, NULL);

	iounmap((void *)pads_base);
	iounmap((void *)rio_base);
	iounmap((void *)io_base);
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 11, 0)
static void driver_remove(struct platform_device *pdev)
{
	printk("devtest: device_exit\n");
	us_cleanup();
}
#else
static int driver_remove(struct platform_device *pdev)
{
	printk("devtest: device_exit\n");
	us_cleanup();
	return 0;
}
#endif

static struct platform_driver my_platform_driver = {
	.probe          = driver_probe,
	.remove         = driver_remove,
	.driver         = {
		.name   = DEVICE_NAME,
		.owner  = THIS_MODULE,
		.of_match_table = us_of_match,
	},
};

int __init platform_us_init(void)
{
	int ret;

	printk("devtest: platform_us_init\n");

	ret = platform_driver_register(&my_platform_driver);
	if(ret) {
		printk("platform_driver_register failed (ret=%d)\n", ret);
	}

	return ret;
}

void platform_us_exit(void)
{
	printk("devtest: platform_us_exit\n");
	platform_driver_unregister(&my_platform_driver);
}
