################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../LiquidCrystal/src/liquidcrystal_i2c.c 

OBJS += \
./LiquidCrystal/src/liquidcrystal_i2c.o 

C_DEPS += \
./LiquidCrystal/src/liquidcrystal_i2c.d 


# Each subdirectory must supply rules for building sources it contributes
LiquidCrystal/src/%.o LiquidCrystal/src/%.su LiquidCrystal/src/%.cyclo: ../LiquidCrystal/src/%.c LiquidCrystal/src/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F407xx -c -I../USB_HOST/App -I../USB_HOST/Target -I../Core/Inc -I../Drivers/STM32F4xx_HAL_Driver/Inc -I../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy -I../Middlewares/ST/STM32_USB_Host_Library/Core/Inc -I../Middlewares/ST/STM32_USB_Host_Library/Class/CDC/Inc -I../Drivers/CMSIS/Device/ST/STM32F4xx/Include -I../Drivers/CMSIS/Include -I"D:/Embeded Systems/STM32/F407_learn_code/LiquidCrystal/inc" -I"D:/Embeded Systems/STM32/F407_learn_code/compAnal/inc" -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-LiquidCrystal-2f-src

clean-LiquidCrystal-2f-src:
	-$(RM) ./LiquidCrystal/src/liquidcrystal_i2c.cyclo ./LiquidCrystal/src/liquidcrystal_i2c.d ./LiquidCrystal/src/liquidcrystal_i2c.o ./LiquidCrystal/src/liquidcrystal_i2c.su

.PHONY: clean-LiquidCrystal-2f-src

