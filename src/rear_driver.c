#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/errno.h>
#include <linux/uaccess.h>

#include "my_ioctl.h"
#include "rear_header.h"

static unsigned int device_major = 120;
static unsigned int device_minor_start = 3;
static unsigned int device_minor_count = 7;
static dev_t devt;
static struct cdev *my_cdev;

static int device_open(struct inode *inode, struct file *filp)
{
	int minor = iminor(inode);
	printk(KERN_INFO "rear_driver: device_open (minor = %d)\n", minor);
	return 0;
}

static int device_release(struct inode *inode, struct file *filp)
{
	int minor = iminor(inode);
	printk(KERN_INFO "rear_driver: device_release (minor = %d)\n", minor);
	return 0;
}

static ssize_t device_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos)
{
	int minor = iminor(filp->f_path.dentry->d_inode);

	switch (minor) {
	case 6: 
		return switch_read(6, buf, count);
	case 7: 
		return switch_read(7, buf, count);
	default:
		printk(KERN_WARNING "rear_driver: minor %d does not support read\n", minor);
		return -EINVAL;
	}
}

static ssize_t device_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	int minor = iminor(filp->f_path.dentry->d_inode);

	switch (minor) {
	case 3: 
		return led_write(buf, count);
	case 9:
		return motor_write(buf, count);
	default:
		printk(KERN_WARNING "rear_driver: minor %d does not support write\n", minor);
		return -EACCES;
	}
}

static long device_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int minor = iminor(filp->f_path.dentry->d_inode);

	switch (minor) {
	case 3: 
		return led_ioctl(filp, cmd);
	case 4: 
		return us1_ioctl(filp, cmd, arg);
	case 5:
		return us2_ioctl(filp, cmd, arg);
	case 6:
		return switch_ioctl(minor, cmd, arg);
	case 7: 
		return switch_ioctl(minor, cmd, arg);
	case 8:
		return buzzer_ioctl(filp, cmd, arg);
	case 9:
		return motor_ioctl(filp, cmd, arg);
	default:
		return -ENOTTY;
	}
}

static const struct file_operations my_fops = {
	.owner          = THIS_MODULE,
	.open           = device_open,
	.release        = device_release,
	.read           = device_read,
	.write          = device_write,
	.unlocked_ioctl = device_ioctl,
};

static int __init device_init(void)
{
	int ret;

	printk(KERN_INFO "rear_driver: device_init\n");

	devt = MKDEV(device_major, device_minor_start);
	ret = register_chrdev_region(devt, device_minor_count, "rear_sensor_dev");
	if (ret < 0) {
		printk(KERN_ERR "rear_driver: can't get major %d\n", device_major);
		return ret;
	}

	my_cdev = cdev_alloc();
	if (!my_cdev) {
		unregister_chrdev_region(devt, device_minor_count);
		return -ENOMEM;
	}
	my_cdev->ops = &my_fops;
	my_cdev->owner = THIS_MODULE;

	ret = cdev_add(my_cdev, devt, device_minor_count);
	if (ret) {
		printk(KERN_ERR "rear_driver: can't add cdev\n");
		unregister_chrdev_region(devt, device_minor_count);
		return ret;
	}

	if ((ret = led_init()) < 0)    goto err_led;
	if ((ret = switch_init()) < 0) goto err_switch;
	if ((ret = platform_us_init()) < 0) goto err_us1;
	if ((ret = buzzer_platform_init()) < 0) goto err_us2;
	if ((ret = motor_init()) < 0) goto err_motor;

	printk(KERN_INFO "rear_driver: LED & Switch & US1 initialized\n");
	return 0;

err_motor:
	buzzer_platform_exit();
err_us2:
	platform_us_exit();
err_us1:
	switch_exit();
err_switch:
	led_exit();
err_led:
	cdev_del(my_cdev);
	unregister_chrdev_region(devt, device_minor_count);
	return ret;
}

static void __exit device_exit(void)
{
	printk(KERN_INFO "rear_driver: device_exit\n");

	motor_exit();
	buzzer_platform_exit();
	platform_us_exit();
	switch_exit();
	led_exit();

	cdev_del(my_cdev);
	unregister_chrdev_region(devt, device_minor_count);
}

module_init(device_init);
module_exit(device_exit);

MODULE_LICENSE("GPL");