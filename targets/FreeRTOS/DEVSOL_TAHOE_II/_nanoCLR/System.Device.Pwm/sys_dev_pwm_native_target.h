//
// NetMicro, MIT licence (original work). System.Device.Pwm back end for the Tahoe-II.
// The i.MXS has one PWM output, PWMO on port A pin 2 (GPIO pin number 2; the Tahoe-II brings it to the
// expansion headers). So there is one controller with one channel. Registers at 0x00208000: PWMC, PWMS, PWMP, PWMCNT.
//
#ifndef SYS_DEV_PWM_NATIVE_TARGET_H
#define SYS_DEV_PWM_NATIVE_TARGET_H

#include <sys_dev_pwm_native.h>

#define TAHOE_PWM_PIN 2

#endif // SYS_DEV_PWM_NATIVE_TARGET_H
