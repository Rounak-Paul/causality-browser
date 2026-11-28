#include "notices.h"
#include "widgets.h"

#include <ca_icons.h>

static const double notice_seconds = 6.0;

/** Dismisses the message. */
static void on_dismiss(Ca_Button *button, void *data)
{
    (void)button;
    browser_notices_show(data, "");
}

void browser_notices_build(BrowserNotices *notices)
{
    notices->row = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_HORIZONTAL, .style = "toast-row", .hidden = true, .no_hover = true,
        .position = CA_POSITION_ABSOLUTE, .z_index = 25,
    });
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "toast", .floating = true});
    notices->text = ca_text(&(Ca_TextDesc){.style = "toast-text"});
    browser_button(CA_ICON_NF_COD_CLOSE, "tool", NULL, on_dismiss, notices);
    ca_div_end();
    ca_div_end();
}

void browser_notices_show(BrowserNotices *notices, const char *message)
{
    if (!notices->row)
        return;
    if (*message)
        ca_set_text(notices->text, message);
    ca_set_hidden(notices->row, !*message);
    /* A negative deadline starts the countdown on the next frame. */
    notices->deadline = *message ? -1.0 : 0.0;
    ca_instance_wake();
}

void browser_notices_tick(BrowserNotices *notices, double now)
{
    if (notices->deadline == 0.0)
        return;
    if (notices->deadline < 0.0)
        notices->deadline = now + notice_seconds;
    double remaining = notices->deadline - now;
    if (remaining <= 0.0 || remaining > notice_seconds)
        browser_notices_show(notices, "");
    else
        ca_instance_request_frame_after(ca_window_instance(notices->window), remaining);
}
