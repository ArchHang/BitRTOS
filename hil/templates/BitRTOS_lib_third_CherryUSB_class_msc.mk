# Canonical HIL build template; also usable after CubeIDE regenerates Debug.
# Build directory: project-root/Debug; GNU Tools for STM32 11.3.rel1.

C_SRCS += \
../BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.c

OBJS += \
./BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.o

C_DEPS += \
./BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.d

BitRTOS/lib/third/CherryUSB/class/msc/%.o BitRTOS/lib/third/CherryUSB/class/msc/%.su BitRTOS/lib/third/CherryUSB/class/msc/%.cyclo: ../BitRTOS/lib/third/CherryUSB/class/msc/%.c BitRTOS/lib/third/CherryUSB/class/msc/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F446xx -c -I"../Core/Inc" -I"../AI/output/int8" -I"../BitRTOS/Core/Inc" -I"../BitRTOS/Core/Private" -I"../Drivers/STM32F4xx_HAL_Driver/Inc" -I"../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy" -I"../Drivers/CMSIS/Device/ST/STM32F4xx/Include" -I"../Drivers/CMSIS/Include" -I"../BitRTOS/lib/third/CherryUSB/core" -I"../BitRTOS/lib/third/CherryUSB/common" -I"../BitRTOS/lib/third/CherryUSB/class/cdc" -I"../BitRTOS/lib/third/CherryUSB/class/hid" -I"../BitRTOS/lib/third/CherryUSB/class/msc" -I"../BitRTOS/lib/third/CherryUSB/port/dwc2" -O2 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-BitRTOS-2f-lib-2f-third-2f-CherryUSB-2f-class-2f-msc

clean-BitRTOS-2f-lib-2f-third-2f-CherryUSB-2f-class-2f-msc:
	-$(RM) ./BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.cyclo ./BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.d ./BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.o ./BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.su

.PHONY: clean-BitRTOS-2f-lib-2f-third-2f-CherryUSB-2f-class-2f-msc
