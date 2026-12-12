# Canonical HIL build template; also usable after CubeIDE regenerates Debug.
# Build directory: project-root/Debug; GNU Tools for STM32 11.3.rel1.

C_SRCS += \
../BitRTOS/Services/rtos_perf.c \
../BitRTOS/Services/rtos_timer.c \
../BitRTOS/Services/rtos_watchdog.c

OBJS += \
./BitRTOS/Services/rtos_perf.o \
./BitRTOS/Services/rtos_timer.o \
./BitRTOS/Services/rtos_watchdog.o

C_DEPS += \
./BitRTOS/Services/rtos_perf.d \
./BitRTOS/Services/rtos_timer.d \
./BitRTOS/Services/rtos_watchdog.d

BitRTOS/Services/%.o BitRTOS/Services/%.su BitRTOS/Services/%.cyclo: ../BitRTOS/Services/%.c BitRTOS/Services/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F446xx -c -I"../Core/Inc" -I"../AI/output/int8" -I"../BitRTOS/Core/Inc" -I"../BitRTOS/Core/Private" -I"../Drivers/STM32F4xx_HAL_Driver/Inc" -I"../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy" -I"../Drivers/CMSIS/Device/ST/STM32F4xx/Include" -I"../Drivers/CMSIS/Include" -I"../BitRTOS/lib/third/CherryUSB/core" -I"../BitRTOS/lib/third/CherryUSB/common" -I"../BitRTOS/lib/third/CherryUSB/class/cdc" -I"../BitRTOS/lib/third/CherryUSB/class/hid" -I"../BitRTOS/lib/third/CherryUSB/class/msc" -I"../BitRTOS/lib/third/CherryUSB/port/dwc2" -O2 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-BitRTOS-2f-Services

clean-BitRTOS-2f-Services:
	-$(RM) ./BitRTOS/Services/rtos_watchdog.cyclo ./BitRTOS/Services/rtos_watchdog.d ./BitRTOS/Services/rtos_watchdog.o ./BitRTOS/Services/rtos_watchdog.su
	-$(RM) ./BitRTOS/Services/rtos_perf.cyclo ./BitRTOS/Services/rtos_perf.d ./BitRTOS/Services/rtos_perf.o ./BitRTOS/Services/rtos_perf.su ./BitRTOS/Services/rtos_timer.cyclo ./BitRTOS/Services/rtos_timer.d ./BitRTOS/Services/rtos_timer.o ./BitRTOS/Services/rtos_timer.su

.PHONY: clean-BitRTOS-2f-Services
