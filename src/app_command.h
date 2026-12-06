#ifndef APP_COMMAND_H_
#define APP_COMMAND_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum app_command_type {
	APP_COMMAND_ON,
	APP_COMMAND_OFF,
	APP_COMMAND_PULSE,
};

struct app_command {
	enum app_command_type type;

	/* Valid for APP_COMMAND_PULSE only */
	uint32_t duration_ms;
};

/*
 * Parse a text command (the downlink payload is plain ASCII):
 *
 *   on
 *   off
 *   pulse <duration>    duration = number + optional unit ms | s | m | h
 *                       (no unit = milliseconds), e.g. "pulse 500",
 *                       "pulse 5s", "pulse 2m"
 *
 * Case-insensitive; "pulse" and the duration may be separated by a space,
 * ':' or '=' (or nothing at all).
 *
 * Returns 0 on success, -EINVAL for a malformed command, -ERANGE when the
 * pulse duration is zero or longer than max_pulse_ms.
 */
int app_command_parse(const char *s, uint32_t max_pulse_ms, struct app_command *cmd);

#ifdef __cplusplus
}
#endif

#endif /* APP_COMMAND_H_ */
