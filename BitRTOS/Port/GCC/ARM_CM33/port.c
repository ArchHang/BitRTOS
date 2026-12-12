/**
 * @file    port.c
 * @brief   Arm GNU Cortex-M33 整数端口。仅编译本入口，见 Port/README.md。
 */
#if !defined(__ARM_ARCH_8M_MAIN__)
#error "The selected Cortex-M33 port does not match the target architecture"
#endif

#define PORT_HAS_FPU 0
#include "../common/cortex_m.inc"
