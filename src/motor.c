#include <linux/init.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <asm/io.h>

#include "my_ioctl.h"
#include "rear_header.h"

#include <linux/mutex.h>   

#define MOTOR_TARGET_DEG          15
#define MOTOR_DEG_TO_STEPS(deg) (((4096 * (deg)) + 180) / 360)
#define MOTOR_CW_DIR            1

static const int motor_pins[4] = {
	GPIO_MOTOR_1 , GPIO_MOTOR_2, GPIO_MOTOR_3, GPIO_MOTOR_4
};

static const u8 half_step_seq[8][4] = {
	{1, 0, 0, 0},
	{1, 1, 0, 0},
	{0, 1, 0, 0},
	{0, 1, 1, 0},
	{0, 0, 1, 0},
	{0, 0, 1, 1},
	{0, 0, 0, 1},
	{1, 0, 0, 1}
};

static volatile unsigned long io_base;
static volatile unsigned long rio_base;
static volatile unsigned long pads_base;

static void motor_hw_init(void);
static void motor_coils_off(void);
static void motor_rotate_steps(int steps);
static int motor_set_idle(void);
ssize_t motor_write(const char __user *buf, size_t count);
long motor_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);
static int motor_move_to(int target_pos);


static DEFINE_MUTEX(motor_lock);     
static int current_pos = 0;
static int current_seq_idx = 0;	 

static void motor_hw_init(void)
{
	int i;
	for (i = 0; i < 4; i++) {
		int pin = motor_pins[i];
		iowrite32((0x1 << pin), (void *)(rio_base + RIO_CLR_OUT));
		iowrite32((0x1 << pin), (void *)(rio_base + RIO_SET_OE));
		iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(pin))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0),
			  (void *)(io_base + IO_GPIOn_CTRL(pin)));
		iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(pin))) & ~(0x1 << 7)) | (0x1 << 6),
			  (void *)(pads_base + PADS_GPIOn(pin)));
	}
}
static void motor_coils_off(void)
{
	int i;
	if (!rio_base)
		return;
	for (i = 0; i < 4; i++)
		iowrite32((0x1 << motor_pins[i]), (void *)(rio_base + RIO_CLR_OUT));
}


static void motor_rotate_steps(int steps)
{
	int dir = (steps >= 0) ? 1 : -1;
	int total = (steps >= 0) ? steps : -steps;
	int s, p;

	if (!rio_base || total == 0)
		return;

	for (s = 0; s < total; s++) {
		current_seq_idx = (current_seq_idx + dir + 8) % 8;
		for (p = 0; p < 4; p++) {
			if (half_step_seq[current_seq_idx][p])
				iowrite32((0x1 << motor_pins[p]), (void *)(rio_base + RIO_SET_OUT));
			else
				iowrite32((0x1 << motor_pins[p]), (void *)(rio_base + RIO_CLR_OUT));
		}
		
		usleep_range(1200, 1500);
	}

	motor_coils_off();
}
static int motor_move_to(int target_pos)
{
	int delta;

	if (!mutex_trylock(&motor_lock))
		return -EBUSY;

	delta = target_pos - current_pos;
	if (delta != 0) {
		motor_rotate_steps(delta);
		current_pos = target_pos;
	}

	mutex_unlock(&motor_lock);
	return 0;
}

static int motor_set_idle(void)
{
	if (!mutex_trylock(&motor_lock))
		return -EBUSY;

	current_pos = 0;

	mutex_unlock(&motor_lock);
	return 0;
}

ssize_t motor_write(const char __user *buf, size_t count)
{
	int steps = 0;
	if (count < sizeof(int))
		return -EINVAL;
	if (copy_from_user(&steps, buf, sizeof(int)))
		return -EFAULT;

	motor_rotate_steps(steps);
	return sizeof(int);
}

long motor_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int steps = 0;
	int target_steps = MOTOR_DEG_TO_STEPS(MOTOR_TARGET_DEG);

	switch (cmd) {
		case MY_IOCTL_CMD_MOTOR_STEP:
			if (copy_from_user(&steps, (int __user *)arg, sizeof(int)))
				return -EFAULT;
			printk(KERN_INFO "rear_sensor: motor rotate %d steps\n", steps);
			motor_rotate_steps(steps);
			return 0;

		case MY_IOCTL_CMD_MOTOR_STOP:
			motor_coils_off();
			return 0;

		case MY_IOCTL_CMD_MOTOR_SET_IDLE:
			printk(KERN_INFO "rear_sensor: motor set idle (0)\n");
			return motor_set_idle();

		case MY_IOCTL_CMD_MOTOR_IDLE:
			printk(KERN_INFO "rear_sensor: motor move to IDLE\n");
			return motor_move_to(0);

		case MY_IOCTL_CMD_MOTOR_UP:
			printk(KERN_INFO "rear_sensor: motor move to UP (+%d deg)\n", MOTOR_TARGET_DEG );
			return motor_move_to(-target_steps);

		case MY_IOCTL_CMD_MOTOR_DOWN:
			printk(KERN_INFO "rear_sensor: motor move to DOWN (-%d deg)\n", MOTOR_TARGET_DEG );
			return motor_move_to(target_steps);

		default:
			return -EINVAL;
	}
}

int motor_init(void)
{
	io_base = (unsigned long)ioremap(IO_PHY_BASE, IO_PHY_SIZE);
	if (!io_base)
		return -EIO;

	rio_base = (unsigned long)ioremap(RIO_PHY_BASE, RIO_PHY_SIZE);
	if (!rio_base) {
		iounmap((void *)io_base);
		return -EIO;
	}

	pads_base = (unsigned long)ioremap(PADS_PHY_BASE, PADS_PHY_SIZE);
	if (!pads_base) {
		iounmap((void *)rio_base);
		iounmap((void *)io_base);
		return -EIO;
	}

	motor_hw_init();
	printk(KERN_INFO "rear_sensor: motor_platform_init success\n");
	return 0;
}

void motor_exit(void)
{  
	motor_move_to(0);
	motor_coils_off();
	if (pads_base) iounmap((void *)pads_base);
	if (rio_base)  iounmap((void *)rio_base);
	if (io_base)   iounmap((void *)io_base);
}