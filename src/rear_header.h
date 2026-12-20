#ifndef _REAR_HEADER_H_
#define _REAR_HEADER_H_

#include <linux/fs.h>
#include <linux/types.h>

#define RP1_PERI_BASE       0x1f00000000UL

#define IO_PHY_BASE		(RP1_PERI_BASE + 0xd0000)
#define IO_PHY_SIZE		0x100
#define IO_GPIOn_CTRL(n)	(0x004 + (n) * 8)

#define RIO_PHY_BASE		(RP1_PERI_BASE + 0xe0000)
#define RIO_PHY_SIZE		0x4000
#define RIO_SET_OUT		0x2000
#define RIO_SET_OE		0x2004
#define RIO_CLR_OUT		0x3000
#define RIO_CLR_OE		0x3004

#define PADS_PHY_BASE		(RP1_PERI_BASE + 0xf0000)
#define PADS_PHY_SIZE		0x100
#define PADS_GPIOn(n)		(0x04 + (n) * 4)

#define GPIO_BASE 569

#define GPIO_LED_R            17
#define GPIO_LED_G            27
#define GPIO_LED_B            22
#define GPIO_US1_TRIG         21
#define GPIO_US1_ECHO         25
#define GPIO_US2_TRIG         24
#define GPIO_US2_ECHO         23
#define GPIO_SW1              16
#define GPIO_SW2              20
#define GPIO_BUZZER           18
#define GPIO_MOTOR_1           6
#define GPIO_MOTOR_2          13
#define GPIO_MOTOR_3          19
#define GPIO_MOTOR_4          26

int led_init(void);
void led_exit(void);

int switch_init(void);
void switch_exit(void);

int platform_us_init(void);
void platform_us_exit(void);

int buzzer_platform_init(void);
void buzzer_platform_exit(void);

int motor_init(void);
void motor_exit(void);

ssize_t switch_read(int ch, char __user *buf, size_t count);

ssize_t motor_write(const char __user *buf, size_t count);
ssize_t led_write(const char __user *buf, size_t count);

long led_ioctl(struct file *filp, unsigned int cmd);
long switch_ioctl(int ch, unsigned int cmd, unsigned long arg);
long us1_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);
long us2_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);
long buzzer_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);
long motor_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);

#endif 