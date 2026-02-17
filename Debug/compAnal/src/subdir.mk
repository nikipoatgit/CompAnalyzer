################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../compAnal/src/bat.c \
../compAnal/src/cap.c \
../compAnal/src/freq.c \
../compAnal/src/home.c \
../compAnal/src/ind.c \
../compAnal/src/ui.c 

OBJS += \
./compAnal/src/bat.o \
./compAnal/src/cap.o \
./compAnal/src/freq.o \
./compAnal/src/home.o \
./compAnal/src/ind.o \
./compAnal/src/ui.o 

C_DEPS += \
./compAnal/src/bat.d \
./compAnal/src/cap.d \
./compAnal/src/freq.d \
./compAnal/src/home.d \
./compAnal/src/ind.d \
./compAnal/src/ui.d 


# Each subdirectory must supply rules for building sources it contributes
compAnal/src/%.o compAnal/src/%.su compAnal/src/%.cyclo: ../compAnal/src/%.c compAnal/src/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F407xx -c -I../USB_HOST/App -I../USB_HOST/Target -I../Core/Inc -I../Drivers/STM32F4xx_HAL_Driver/Inc -I../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy -I../Middlewares/ST/STM32_USB_Host_Library/Core/Inc -I../Middlewares/ST/STM32_USB_Host_Library/Class/CDC/Inc -I../Drivers/CMSIS/Device/ST/STM32F4xx/Include -I../Drivers/CMSIS/Include -I"D:/Embeded Systems/STM32/F407_learn_code/LiquidCrystal/inc" -I"D:/Embeded Systems/STM32/F407_learn_code/compAnal/inc" -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-compAnal-2f-src

clean-compAnal-2f-src:
	-$(RM) ./compAnal/src/bat.cyclo ./compAnal/src/bat.d ./compAnal/src/bat.o ./compAnal/src/bat.su ./compAnal/src/cap.cyclo ./compAnal/src/cap.d ./compAnal/src/cap.o ./compAnal/src/cap.su ./compAnal/src/freq.cyclo ./compAnal/src/freq.d ./compAnal/src/freq.o ./compAnal/src/freq.su ./compAnal/src/home.cyclo ./compAnal/src/home.d ./compAnal/src/home.o ./compAnal/src/home.su ./compAnal/src/ind.cyclo ./compAnal/src/ind.d ./compAnal/src/ind.o ./compAnal/src/ind.su ./compAnal/src/ui.cyclo ./compAnal/src/ui.d ./compAnal/src/ui.o ./compAnal/src/ui.su

.PHONY: clean-compAnal-2f-src

