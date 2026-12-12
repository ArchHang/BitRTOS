# Canonical HIL build template; also usable after CubeIDE regenerates Debug.
# Build directory: project-root/Debug; GNU Tools for STM32 11.3.rel1.

C_SRCS += \
../BitRTOS/Core/Src/rtos_kernel.c \
../BitRTOS/Core/Src/rtos_task.c \
../BitRTOS/Core/Src/rtos_sched.c \
../BitRTOS/Core/Src/rtos_wait.c

OBJS += \
./BitRTOS/Core/Src/rtos_kernel.o \
./BitRTOS/Core/Src/rtos_task.o \
./BitRTOS/Core/Src/rtos_sched.o \
./BitRTOS/Core/Src/rtos_wait.o

C_DEPS += \
./BitRTOS/Core/Src/rtos_kernel.d \
./BitRTOS/Core/Src/rtos_task.d \
./BitRTOS/Core/Src/rtos_sched.d \
./BitRTOS/Core/Src/rtos_wait.d

BitRTOS/Core/Src/%.o BitRTOS/Core/Src/%.su BitRTOS/Core/Src/%.cyclo: ../BitRTOS/Core/Src/%.c BitRTOS/Core/Src/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F446xx -c -I"../Core/Inc" -I"../AI/output/int8" -I"../BitRTOS/Core/Inc" -I"../BitRTOS/Core/Private" -I"../Drivers/STM32F4xx_HAL_Driver/Inc" -I"../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy" -I"../Drivers/CMSIS/Device/ST/STM32F4xx/Include" -I"../Drivers/CMSIS/Include" -I"../BitRTOS/lib/third/CherryUSB/core" -I"../BitRTOS/lib/third/CherryUSB/common" -I"../BitRTOS/lib/third/CherryUSB/class/cdc" -I"../BitRTOS/lib/third/CherryUSB/class/hid" -I"../BitRTOS/lib/third/CherryUSB/class/msc" -I"../BitRTOS/lib/third/CherryUSB/port/dwc2" -O2 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-BitRTOS-2f-Core-2f-Src

clean-BitRTOS-2f-Core-2f-Src:
	-$(RM) ./BitRTOS/Core/Src/rtos_kernel.cyclo ./BitRTOS/Core/Src/rtos_kernel.d ./BitRTOS/Core/Src/rtos_kernel.o ./BitRTOS/Core/Src/rtos_kernel.su ./BitRTOS/Core/Src/rtos_task.cyclo ./BitRTOS/Core/Src/rtos_task.d ./BitRTOS/Core/Src/rtos_task.o ./BitRTOS/Core/Src/rtos_task.su ./BitRTOS/Core/Src/rtos_sched.cyclo ./BitRTOS/Core/Src/rtos_sched.d ./BitRTOS/Core/Src/rtos_sched.o ./BitRTOS/Core/Src/rtos_sched.su ./BitRTOS/Core/Src/rtos_wait.cyclo ./BitRTOS/Core/Src/rtos_wait.d ./BitRTOS/Core/Src/rtos_wait.o ./BitRTOS/Core/Src/rtos_wait.su

.PHONY: clean-BitRTOS-2f-Core-2f-Src
