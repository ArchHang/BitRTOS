# Canonical HIL build template; also usable after CubeIDE regenerates Debug.
# Build directory: project-root/Debug; GNU Tools for STM32 11.3.rel1.

C_SRCS += \
../BitRTOS/IPC/rtos_sem.c \
../BitRTOS/IPC/rtos_mutex.c \
../BitRTOS/IPC/rtos_queue.c \
../BitRTOS/IPC/rtos_event.c

OBJS += \
./BitRTOS/IPC/rtos_sem.o \
./BitRTOS/IPC/rtos_mutex.o \
./BitRTOS/IPC/rtos_queue.o \
./BitRTOS/IPC/rtos_event.o

C_DEPS += \
./BitRTOS/IPC/rtos_sem.d \
./BitRTOS/IPC/rtos_mutex.d \
./BitRTOS/IPC/rtos_queue.d \
./BitRTOS/IPC/rtos_event.d

BitRTOS/IPC/%.o BitRTOS/IPC/%.su BitRTOS/IPC/%.cyclo: ../BitRTOS/IPC/%.c BitRTOS/IPC/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F446xx -c -I"../Core/Inc" -I"../AI/output/int8" -I"../BitRTOS/Core/Inc" -I"../BitRTOS/Core/Private" -I"../Drivers/STM32F4xx_HAL_Driver/Inc" -I"../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy" -I"../Drivers/CMSIS/Device/ST/STM32F4xx/Include" -I"../Drivers/CMSIS/Include" -I"../BitRTOS/lib/third/CherryUSB/core" -I"../BitRTOS/lib/third/CherryUSB/common" -I"../BitRTOS/lib/third/CherryUSB/class/cdc" -I"../BitRTOS/lib/third/CherryUSB/class/hid" -I"../BitRTOS/lib/third/CherryUSB/class/msc" -I"../BitRTOS/lib/third/CherryUSB/port/dwc2" -O2 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-BitRTOS-2f-IPC

clean-BitRTOS-2f-IPC:
	-$(RM) ./BitRTOS/IPC/rtos_sem.cyclo ./BitRTOS/IPC/rtos_sem.d ./BitRTOS/IPC/rtos_sem.o ./BitRTOS/IPC/rtos_sem.su ./BitRTOS/IPC/rtos_mutex.cyclo ./BitRTOS/IPC/rtos_mutex.d ./BitRTOS/IPC/rtos_mutex.o ./BitRTOS/IPC/rtos_mutex.su ./BitRTOS/IPC/rtos_queue.cyclo ./BitRTOS/IPC/rtos_queue.d ./BitRTOS/IPC/rtos_queue.o ./BitRTOS/IPC/rtos_queue.su ./BitRTOS/IPC/rtos_event.cyclo ./BitRTOS/IPC/rtos_event.d ./BitRTOS/IPC/rtos_event.o ./BitRTOS/IPC/rtos_event.su

.PHONY: clean-BitRTOS-2f-IPC
