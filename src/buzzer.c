#include <linux/init.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/uaccess.h>
#include <linux/pwm.h>
#include <linux/platform_device.h>
#include <linux/mod_devicetable.h>

#include "my_ioctl.h"
#include "rear_header.h"

#define DEVICE_NAME "buzzer"

static struct pwm_device *buzzer_pwm;

int buzzer_on(int freq)
{
	struct pwm_state state;

	if (IS_ERR_OR_NULL(buzzer_pwm))
		return -ENODEV;

	if (freq <= 0)
		return -EINVAL;

	pwm_init_state(buzzer_pwm, &state);
	state.period = NSEC_PER_SEC / freq;
	state.duty_cycle = state.period / 2;
	state.enabled = true;

	return pwm_apply_might_sleep(buzzer_pwm, &state);
}

void buzzer_off(void)
{
	struct pwm_state state;

	if (IS_ERR_OR_NULL(buzzer_pwm))
		return;

	pwm_init_state(buzzer_pwm, &state);
	state.duty_cycle = 0;
	state.enabled = false;
	pwm_apply_might_sleep(buzzer_pwm, &state);
}

long buzzer_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0, data;

	switch (cmd) {
	case MY_IOCTL_CMD_BUZZER_ON:
		if (copy_from_user(&data, (int __user *)arg, sizeof(int)))
			return -EFAULT;
		ret = buzzer_on(data);
		break;
	case MY_IOCTL_CMD_BUZZER_OFF:
		buzzer_off();
		break;
	default:
		printk(KERN_WARNING "rear_sensor: unknown command\n");
		ret = -EINVAL;
		break;
	}
	return ret;
}

static const struct of_device_id buzzer_of_match[] = {
	{ .compatible = "buzzer", },
	{ },
};
MODULE_DEVICE_TABLE(of, buzzer_of_match);

static int buzzer_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;

	buzzer_pwm = pwm_get(dev, NULL);
	if (IS_ERR(buzzer_pwm)) {
		int ret = PTR_ERR(buzzer_pwm);
		printk(KERN_ERR "rear_sensor: can't get PWM (ret=%d)\n", ret);
		buzzer_pwm = NULL;
		return ret; 
	}

	buzzer_off();
	printk(KERN_INFO "rear_sensor: buzzer_probe success\n");
	return 0;
}

static int buzzer_remove(struct platform_device *pdev)
{
	buzzer_off();
	if (!IS_ERR_OR_NULL(buzzer_pwm)) {
		pwm_put(buzzer_pwm);
		buzzer_pwm = NULL;
	}
	return 0;
}

static struct platform_driver buzzer_platform_driver = {
	.probe  = buzzer_probe,  
	.remove = buzzer_remove,
	.driver = {
		.name           = DEVICE_NAME,
		.owner          = THIS_MODULE,
		.of_match_table = buzzer_of_match,
	},
};

int buzzer_platform_init(void)
{
	int ret;

	ret = platform_driver_register(&buzzer_platform_driver);
	if (ret)
		printk(KERN_ERR "rear_sensor: buzzer platform_driver_register failed (ret=%d)\n", ret);

	return ret;
}

void buzzer_platform_exit(void)
{
	printk(KERN_INFO "rear_sensor: buzzer_platform_exit\n");
	platform_driver_unregister(&buzzer_platform_driver);
}