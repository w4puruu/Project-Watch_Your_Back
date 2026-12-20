#!/bin/sh

rmmod rear_sensor 2>/dev/null

if ! dtoverlay -l | grep -q "rear_sensor"; then
    dtoverlay -d . rear_sensor
fi

rm -f /dev/led /dev/us1 /dev/us2 /dev/switch1 /dev/switch2 /dev/buzzer /dev/motor

insmod rear_sensor.ko

mknod /dev/led          c 120 3
mknod /dev/us1          c 120 4
mknod /dev/us2          c 120 5
mknod /dev/switch1      c 120 6
mknod /dev/switch2      c 120 7
mknod /dev/buzzer       c 120 8
mknod /dev/motor        c 120 9

chmod 666 /dev/led /dev/us1 /dev/us2 /dev/switch1 /dev/switch2 /dev/buzzer /dev/motor
