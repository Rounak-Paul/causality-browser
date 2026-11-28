#include "widgets.h"

#include <string.h>

Ca_Button *browser_button(const char *text, const char *style, const char *hint,
                          Ca_ClickFn click, void *data)
{
    Ca_Button *button = ca_btn_begin(&(Ca_BtnDesc){
        .text = text, .style = style, .on_click = click, .click_data = data,
    });
    ca_btn_end();
    if (button && hint)
        ca_tooltip_for_widget(button, &(Ca_TooltipDesc){.text = hint});
    return button;
}

void browser_copy_label(char *label, size_t capacity, const char *text)
{
    size_t length = strlen(text);
    if (length >= capacity) {
        length = capacity - 1;
        while (length && ((unsigned char)text[length] & 0xc0) == 0x80)
            --length;
    }
    memcpy(label, text, length);
    label[length] = '\0';
}

void browser_display_address(const char *url, char *output, size_t capacity)
{
    if (strncmp(url, "https://", 8) == 0)
        url += 8;
    else if (strncmp(url, "http://", 7) == 0)
        url += 7;
    if (strncmp(url, "www.", 4) == 0)
        url += 4;
    browser_copy_label(output, capacity, url);
    size_t length = strlen(output);
    if (length > 1 && output[length - 1] == '/' && strchr(output, '/') == output + length - 1)
        output[length - 1] = '\0';
}
