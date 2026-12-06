#ifndef APP_OUTPUT_H_
#define APP_OUTPUT_H_

#include "app_command.h"

/* Standard includes */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct app_output_state {
	bool is_on;

	/* Time left until the running pulse ends (0 = no pulse in progress) */
	uint32_t pulse_remaining_ms;
};

/* Called (from the system workqueue) when a pulse ends by itself */
typedef void (*app_output_pulse_done_cb)(void);

int app_output_init(app_output_pulse_done_cb cb);

/* Execute a command on CHESTER-X9 (slot A), output channel 1 */
int app_output_apply(const struct app_command *cmd);

void app_output_get_state(struct app_output_state *state);

#ifdef __cplusplus
}
#endif

#endif /* APP_OUTPUT_H_ */
