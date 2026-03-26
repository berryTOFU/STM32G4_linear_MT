################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../lib/littlefs/lfs.c \
../lib/littlefs/lfs_util.c 

OBJS += \
./lib/littlefs/lfs.o \
./lib/littlefs/lfs_util.o 

C_DEPS += \
./lib/littlefs/lfs.d \
./lib/littlefs/lfs_util.d 


# Each subdirectory must supply rules for building sources it contributes
lib/littlefs/%.o lib/littlefs/%.su lib/littlefs/%.cyclo: ../lib/littlefs/%.c lib/littlefs/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32G431xx -c -I../Core/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I"C:/work/git/solarai-solar-fence/firmware/App" -I"C:/work/git/solarai-solar-fence/firmware/App/ap" -I"C:/work/git/solarai-solar-fence/firmware/App/common" -I"C:/work/git/solarai-solar-fence/firmware/App/hw" -I"C:/work/git/solarai-solar-fence/firmware/App/hw/driver" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw" -I"C:/work/git/solarai-solar-fence/firmware/App/common/core" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw/include" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw/src" -I"C:/work/git/solarai-solar-fence/firmware/App/bsp" -I"C:/work/git/solarai-solar-fence/firmware/App/common/hw/include/qspi" -I"C:/work/git/solarai-solar-fence/firmware/App/ap/modules" -I"C:/work/git/solarai-solar-fence/firmware/lib" -I"C:/work/git/solarai-solar-fence/firmware/lib/littlefs" -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-lib-2f-littlefs

clean-lib-2f-littlefs:
	-$(RM) ./lib/littlefs/lfs.cyclo ./lib/littlefs/lfs.d ./lib/littlefs/lfs.o ./lib/littlefs/lfs.su ./lib/littlefs/lfs_util.cyclo ./lib/littlefs/lfs_util.d ./lib/littlefs/lfs_util.o ./lib/littlefs/lfs_util.su

.PHONY: clean-lib-2f-littlefs

