#include "app.h"
#include "app_output.h"

/* Zephyr includes */
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

/* Standard includes */
#include <errno.h>
#include <stddef.h>
#include <string.h>

static int cmd_output(const struct shell *shell, size_t argc, char **argv)
{
	if (argc < 2) {
		struct app_output_state state;

		app_output_get_state(&state);

		shell_print(shell, "output: %s", state.is_on ? "on" : "off");
		shell_print(shell, "pulse remaining: %u ms", state.pulse_remaining_ms);

		return 0;
	}

	/* Re-assemble the arguments so the shell exercises the very same parser as a downlink */
	char text[48] = "";

	for (size_t i = 1; i < argc; i++) {
		if (strlen(text) + strlen(argv[i]) + 2 > sizeof(text)) {
			shell_error(shell, "command too long");
			return -EINVAL;
		}

		if (i > 1) {
			strcat(text, " ");
		}

		strcat(text, argv[i]);
	}

	int ret = app_execute(text);
	if (ret == -ERANGE) {
		shell_error(shell, "pulse duration out of range (max %d s)",
			    CONFIG_APP_PULSE_MAX_DURATION);
		return ret;
	} else if (ret) {
		shell_error(shell, "invalid command (use: on | off | pulse <n>[ms|s|m|h])");
		return ret;
	}

	return 0;
}

SHELL_CMD_ARG_REGISTER(output, NULL,
		       "Show or control output 1 of CHESTER-X9 "
		       "(format: [on | off | pulse <n>[ms|s|m|h]]).",
		       cmd_output, 1, 3);
