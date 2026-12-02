//
// NetMicro, MIT licence (original work). System.Device.Adc back end for the Tahoe-II.
// The i.MXS has no ADC; the analog inputs are the TSC2046 touch controller on SPI1 (CS PD9):
//   channel 0 AUX  (J7 pin 10), channel 1 VBAT (J7 pin 9, the chip divides the input by 4),
//   channel 2 TEMP0, channel 3 TEMP1 (die temperature diode readings). 12 bit, single ended.
//
#ifndef SYS_DEV_ADC_NATIVE_TARGET_H
#define SYS_DEV_ADC_NATIVE_TARGET_H

#include <sys_dev_adc_native.h>

#define TAHOE_ADC_CHANNEL_COUNT 4

#endif // SYS_DEV_ADC_NATIVE_TARGET_H
