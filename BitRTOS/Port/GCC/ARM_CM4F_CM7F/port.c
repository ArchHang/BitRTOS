/**
 * @file    port.c
 * @brief   Arm GNU Cortex-M4F / M7F 硬件浮点端口。仅编译本入口，见 Port/README.md。
 */
#if !defined(__ARM_ARCH_7EM__)
#error "The selected Cortex-M4F / M7F port does not match the target architecture"
#endif

#define PORT_HAS_FPU 1
#include "../common/cortex_m.inc"
