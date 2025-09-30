#ifndef __GPIO_LIB_H__
#define __GPIO_LIB_H__

#include <Uefi/UefiBaseType.h>
#include <Library/BaseLib.h>

typedef UINTN GPIO_PIN;

#define GPIO_DISABLED ((UINTN)-1)

// Basic GPIO operations
RETURN_STATUS EFIAPI GpioSet(IN GPIO_PIN Pin, IN BOOLEAN Value);
RETURN_STATUS EFIAPI GpioGet(IN GPIO_PIN Pin, OUT BOOLEAN *Value);
RETURN_STATUS EFIAPI GpioToggle(IN GPIO_PIN Pin);
RETURN_STATUS EFIAPI GpioConfigure(IN GPIO_PIN Pin, IN UINTN Function);
RETURN_STATUS EFIAPI GpioRead(IN GPIO_PIN Pin, OUT UINTN *Value);
RETURN_STATUS EFIAPI GpioWrite(IN GPIO_PIN Pin, IN UINTN Value);

// Functions used by DriverLib.c
RETURN_STATUS EFIAPI GpioGetInputValue(IN GPIO_PIN Pin, OUT UINTN *Value);
RETURN_STATUS EFIAPI GpioSetOutputValue(IN GPIO_PIN Pin, IN UINTN Value);

#endif // __GPIO_LIB_H__