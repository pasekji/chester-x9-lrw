#ifndef APP_H_
#define APP_H_

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Parse and execute a text command ("on", "off", "pulse <duration>") and
 * schedule a status uplink. Used for both LoRaWAN downlinks and the shell.
 *
 * Returns 0 on success or a negative error code (see app_command_parse()).
 */
int app_execute(const char *text);

#ifdef __cplusplus
}
#endif

#endif /* APP_H_ */
