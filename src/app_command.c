#include "app_command.h"

/* Standard includes */
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static const char *skip_spaces(const char *s)
{
	while (*s != '\0' && isspace((unsigned char)*s)) {
		s++;
	}

	return s;
}

/* Case-insensitive match of a lower-case keyword; returns the rest of the input or NULL */
static const char *match_keyword(const char *s, const char *keyword)
{
	while (*keyword != '\0') {
		if (tolower((unsigned char)*s) != *keyword) {
			return NULL;
		}

		s++;
		keyword++;
	}

	return s;
}

static bool is_end(const char *s)
{
	return *skip_spaces(s) == '\0';
}

static int parse_duration(const char *s, uint32_t max_pulse_ms, uint32_t *duration_ms)
{
	if (!isdigit((unsigned char)*s)) {
		return -EINVAL;
	}

	uint64_t value = 0;

	while (isdigit((unsigned char)*s)) {
		value = value * 10 + (uint64_t)(*s - '0');

		/* Keeps the multiplication below far from overflow */
		if (value > UINT32_MAX) {
			return -ERANGE;
		}

		s++;
	}

	s = skip_spaces(s);

	const char *rest;
	uint64_t multiplier;

	if ((rest = match_keyword(s, "ms")) != NULL) {
		multiplier = 1;
	} else if ((rest = match_keyword(s, "s")) != NULL) {
		multiplier = 1000;
	} else if ((rest = match_keyword(s, "m")) != NULL) {
		multiplier = 60 * 1000;
	} else if ((rest = match_keyword(s, "h")) != NULL) {
		multiplier = 60 * 60 * 1000;
	} else {
		rest = s;
		multiplier = 1;
	}

	if (!is_end(rest)) {
		return -EINVAL;
	}

	value *= multiplier;

	if (value == 0 || value > max_pulse_ms) {
		return -ERANGE;
	}

	*duration_ms = (uint32_t)value;

	return 0;
}

int app_command_parse(const char *s, uint32_t max_pulse_ms, struct app_command *cmd)
{
	if (s == NULL || cmd == NULL) {
		return -EINVAL;
	}

	const char *rest;

	s = skip_spaces(s);

	if ((rest = match_keyword(s, "on")) != NULL && is_end(rest)) {
		cmd->type = APP_COMMAND_ON;
		cmd->duration_ms = 0;
		return 0;
	}

	if ((rest = match_keyword(s, "off")) != NULL && is_end(rest)) {
		cmd->type = APP_COMMAND_OFF;
		cmd->duration_ms = 0;
		return 0;
	}

	if ((rest = match_keyword(s, "pulse")) != NULL) {
		rest = skip_spaces(rest);

		if (*rest == ':' || *rest == '=') {
			rest = skip_spaces(rest + 1);
		}

		uint32_t duration_ms;

		int ret = parse_duration(rest, max_pulse_ms, &duration_ms);
		if (ret) {
			return ret;
		}

		cmd->type = APP_COMMAND_PULSE;
		cmd->duration_ms = duration_ms;
		return 0;
	}

	return -EINVAL;
}
