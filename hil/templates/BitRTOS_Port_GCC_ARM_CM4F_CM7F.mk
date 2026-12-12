# Canonical HIL build template; also usable after CubeIDE regenerates Debug.
# Build directory: project-root/Debug; GNU Tools for STM32 11.3.rel1.

C_SRCS += \
../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c

OBJS += \
./BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.o

C_DEPS += \
./BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.d

BitRTOS/Port/GCC/ARM_CM4F_CM7F/%.o BitRTOS/Port/GCC/ARM_CM4F_CM7F/%.su BitRTOS/Port/GCC/ARM_CM4F_CM7F/%.cyclo: ../BitRTOS/Port/GCC/ARM_CM4F_CM7F/%.c BitRTOS/Port/GCC/ARM_CM4F_CM7F/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F446xx -c -I"../Core/Inc" -I"../AI/output/int8" -I"../BitRTOS/Core/Inc" -I"../BitRTOS/Core/Private" -I"../Drivers/STM32F4xx_HAL_Driver/Inc" -I"../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy" -I"../Drivers/CMSIS/Device/ST/STM32F4xx/Include" -I"../Drivers/CMSIS/Include" -I"../BitRTOS/lib/third/CherryUSB/core" -I"../BitRTOS/lib/third/CherryUSB/common" -I"../BitRTOS/lib/third/CherryUSB/class/cdc" -I"../BitRTOS/lib/third/CherryUSB/class/hid" -I"../BitRTOS/lib/third/CherryUSB/class/msc" -I"../BitRTOS/lib/third/CherryUSB/port/dwc2" -O2 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-BitRTOS-2f-Port-2f-GCC-2f-ARM_CM4F_CM7F

clean-BitRTOS-2f-Port-2f-GCC-2f-ARM_CM4F_CM7F:
	-$(RM) ./BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.cyclo ./BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.d ./BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.o ./BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.su

.PHONY: clean-BitRTOS-2f-Port-2f-GCC-2f-ARM_CM4F_CM7F
