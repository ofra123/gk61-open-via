/* Forced into the firmware sources for PC tests: pretend chip registers. */
#include <stdint.h>
extern uint32_t sim_gpio[4][10];
#define GPIOA_BASE ((uintptr_t)sim_gpio[0])
#define GPIOB_BASE ((uintptr_t)sim_gpio[1])
#define GPIOC_BASE ((uintptr_t)sim_gpio[2])
#define GPIOD_BASE ((uintptr_t)sim_gpio[3])
