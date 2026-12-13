#ifndef COMMAND_BUTTONS_H
#define COMMAND_BUTTONS_H
#include <stdint.h>
typedef struct {uint32_t changed_ms;uint8_t raw,stable,armed;} CommandButton;
void CommandButtons_Init(CommandButton keys[2],uint32_t now);
/* raw_on/off:1=松开，0=接GND。返回1开、2关、0无事件。
 * 稳定40ms消抖，必须先松开才能再次触发；启动按住和双键同时按下均不发令。 */
uint8_t CommandButtons_Update(CommandButton keys[2],uint8_t raw_on,uint8_t raw_off,uint32_t now);
#endif
