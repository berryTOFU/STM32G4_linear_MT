################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../App/ap/modules/linear_motor.c \
../App/ap/modules/motor_util.c 

OBJS += \
./App/ap/modules/linear_motor.o \
./App/ap/modules/motor_util.o 

C_DEPS += \
./App/ap/modules/linear_motor.d \
./App/ap/modules/motor_util.d 


# Each subdirectory must supply rules for building sources it contributes
App/ap/modules/%.o App/ap/modules/%.su App/ap/modules/%.cyclo: ../App/ap/modules/%.c App/ap/modules/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32G431xx -c -I../Core/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I"C:/work/git/solarai-solar-fence/firmware/App" -I"C:/work/git/solarai-solar-fence/firmware/App/ap" -I"C:/work/git/solarai-solar-fence/firmware/App/common" -I"C:/work/git/solarai-solar-fence/firmware/App/hw" -I"C:/work/git/solarai-solar-fence/firmware/App/hw/driver" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw" -I"C:/work/git/solarai-solar-fence/firmware/App/common/core" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw/include" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw/src" -I"C:/work/git/solarai-solar-fence/firmware/App/bsp" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw/include/qspi" -I"C:/work/git/solarai-solar-fence/firmware/App/ap/modules" -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-App-2f-ap-2f-modules

clean-App-2f-ap-2f-modules:
	-$(RM) ./App/ap/modules/linear_motor.cyclo ./App/ap/modules/linear_motor.d ./App/ap/modules/linear_motor.o ./App/ap/modules/linear_motor.su ./App/ap/modules/motor_util.cyclo ./App/ap/modules/motor_util.d ./App/ap/modules/motor_util.o ./App/ap/modules/motor_util.su

.PHONY: clean-App-2f-ap-2f-modules

