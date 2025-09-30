#include "GpioLib.h"

// Set a GPIO pin (stub does nothing)
RETURN_STATUS EFIAPI GpioSet(IN GPIO_PIN Pin, IN BOOLEAN Value) 
{ 
    return RETURN_SUCCESS; 
}

// Get a GPIO pin (stub always returns FALSE)
RETURN_STATUS EFIAPI GpioGet(IN GPIO_PIN Pin, OUT BOOLEAN *Value)
{
    if (Value != NULL) {
        *Value = FALSE;
    }
    return RETURN_SUCCESS;
}

// Toggle a GPIO pin (stub does nothing)
RETURN_STATUS EFIAPI GpioToggle(IN GPIO_PIN Pin) 
{ 
    return RETURN_SUCCESS; 
}

// Configure a GPIO pin (stub does nothing)
RETURN_STATUS EFIAPI GpioConfigure(IN GPIO_PIN Pin, IN UINTN Function) 
{ 
    return RETURN_SUCCESS; 
}

// Read GPIO input (stub always returns 0)
RETURN_STATUS EFIAPI GpioRead(IN GPIO_PIN Pin, OUT UINTN *Value)
{
    if (Value != NULL) {
        *Value = 0;
    }
    return RETURN_SUCCESS;
}

// Write GPIO output (stub does nothing)
RETURN_STATUS EFIAPI GpioWrite(IN GPIO_PIN Pin, IN UINTN Value) 
{ 
    return RETURN_SUCCESS; 
}

// Get GPIO input value - used by DriverLib.c
RETURN_STATUS EFIAPI GpioGetInputValue(IN GPIO_PIN Pin, OUT UINTN *Value)
{
    if (Value != NULL) {
        *Value = 0; // Default to 0 (card present for active-low detection)
    }
    return RETURN_SUCCESS;
}

// Set GPIO output value - used by DriverLib.c  
RETURN_STATUS EFIAPI GpioSetOutputValue(IN GPIO_PIN Pin, IN UINTN Value)
{
    return RETURN_SUCCESS; // Stub does nothing
}