/**
 * @file    port.c
 * @brief   Arm GNU Cortex-M33F 硬件浮点端口。仅编译本入口，见 Port/README.md。
 */
#if !defined(__ARM_ARCH_8M_MAIN__)
#error "The selected Cortex-M33F port does not match the target architecture"
#endif

#define PORT_HAS_FPU 1
#include "../common/cortex_m.inc"
