# Canonical HIL build template; also usable after CubeIDE regenerates Debug.
# Build directory: project-root/Debug; GNU Tools for STM32 11.3.rel1.

C_SRCS += \
../BitRTOS/Memory/rtos_heap.c \
../BitRTOS/Memory/rtos_mempool.c

OBJS += \
./BitRTOS/Memory/rtos_heap.o \
./BitRTOS/Memory/rtos_mempool.o

C_DEPS += \
./BitRTOS/Memory/rtos_heap.d \
./BitRTOS/Memory/rtos_mempool.d

BitRTOS/Memory/%.o BitRTOS/Memory/%.su BitRTOS/Memory/%.cyclo: ../BitRTOS/Memory/%.c BitRTOS/Memory/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F446xx -c -I"../Core/Inc" -I"../AI/output/int8" -I"../BitRTOS/Core/Inc" -I"../BitRTOS/Core/Private" -I"../Drivers/STM32F4xx_HAL_Driver/Inc" -I"../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy" -I"../Drivers/CMSIS/Device/ST/STM32F4xx/Include" -I"../Drivers/CMSIS/Include" -I"../BitRTOS/lib/third/CherryUSB/core" -I"../BitRTOS/lib/third/CherryUSB/common" -I"../BitRTOS/lib/third/CherryUSB/class/cdc" -I"../BitRTOS/lib/third/CherryUSB/class/hid" -I"../BitRTOS/lib/third/CherryUSB/class/msc" -I"../BitRTOS/lib/third/CherryUSB/port/dwc2" -O2 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-BitRTOS-2f-Memory

clean-BitRTOS-2f-Memory:
	-$(RM) ./BitRTOS/Memory/rtos_heap.cyclo ./BitRTOS/Memory/rtos_heap.d ./BitRTOS/Memory/rtos_heap.o ./BitRTOS/Memory/rtos_heap.su ./BitRTOS/Memory/rtos_mempool.cyclo ./BitRTOS/Memory/rtos_mempool.d ./BitRTOS/Memory/rtos_mempool.o ./BitRTOS/Memory/rtos_mempool.su

.PHONY: clean-BitRTOS-2f-Memory
