################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../App/bsp/bsp.c 

OBJS += \
./App/bsp/bsp.o 

C_DEPS += \
./App/bsp/bsp.d 


# Each subdirectory must supply rules for building sources it contributes
App/bsp/%.o App/bsp/%.su App/bsp/%.cyclo: ../App/bsp/%.c App/bsp/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32G431xx -c -I../Core/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I"C:/work/git/solarai-solar-fence/firmware/App" -I"C:/work/git/solarai-solar-fence/firmware/App/ap" -I"C:/work/git/solarai-solar-fence/firmware/App/common" -I"C:/work/git/solarai-solar-fence/firmware/App/hw" -I"C:/work/git/solarai-solar-fence/firmware/App/hw/driver" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw" -I"C:/work/git/solarai-solar-fence/firmware/App/common/core" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw/include" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw/src" -I"C:/work/git/solarai-solar-fence/firmware/App/bsp" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw/include/qspi" -I"C:/work/git/solarai-solar-fence/firmware/App/ap/modules" -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-App-2f-bsp

clean-App-2f-bsp:
	-$(RM) ./App/bsp/bsp.cyclo ./App/bsp/bsp.d ./App/bsp/bsp.o ./App/bsp/bsp.su

.PHONY: clean-App-2f-bsp

