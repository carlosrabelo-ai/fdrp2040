#ifndef FDRP2040_USER_PRESENCE_H_
#define FDRP2040_USER_PRESENCE_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef FDRP2040_UP_GPIO
#define FDRP2040_UP_GPIO (-1)
#endif

void up_init(void);
bool up_button_is_pressed(void);
bool up_wait_for_present(uint32_t timeout_ms);
void up_wink(uint32_t duration_ms);
uint32_t up_millis_since_boot(void);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_USER_PRESENCE_H_ */
