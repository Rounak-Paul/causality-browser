#include "passwords.h"

#include <stdio.h>
#include <string.h>

#define SEPARATOR '\x1f'

/* Runs in an isolated world, so pages can neither call it nor read what it is sent. It reports
   usernames and submitted passwords from trusted input, and fills empty sign-in fields. */
static const char page_script[] =
    "(function(){"
    "if(!window.isSecureContext)return;"
    "var port=window.webkit.messageHandlers.causality,SEP='\\u001f',last='',asked=new WeakSet(),timer=0;"
    "function send(parts){if(!parts.some(function(p){return p.indexOf(SEP)>=0}))port.postMessage(parts.join(SEP));}"
    "function usable(e){return !e.disabled&&!e.readOnly&&e.getClientRects().length>0&&"
    "getComputedStyle(e).visibility!=='hidden';}"
    "function secrets(){return Array.from(document.querySelectorAll('input[type=password]')).filter(usable);}"
    "function nameField(p){var all=Array.from((p.form||document).querySelectorAll('input'));"
    "for(var i=all.indexOf(p)-1;i>=0;--i)"
    "if(['text','email','tel'].indexOf(all[i].type)>=0&&usable(all[i]))return all[i];return null;}"
    "function isName(e){return e instanceof HTMLInputElement&&"
    "(e.type==='email'||/(^| )username( |$)/.test(e.getAttribute('autocomplete')||''));}"
    "function noteName(e){if(isName(e)&&e.value)send(['user',e.value]);}"
    "function capture(){var filled=secrets().filter(function(p){return p.value});if(!filled.length)return;"
    "var p=filled.filter(function(f){return f.autocomplete==='new-password'}).pop()||filled[0];"
    "var u=nameField(p),name=u?u.value:'',key=name+SEP+p.value;if(key===last)return;last=key;"
    "send(['save',name,p.value]);}"
    "function scan(){timer=0;var p=secrets().find(function(f){"
    "return !f.value&&f.autocomplete!=='new-password'&&!asked.has(f)});if(!p)return;asked.add(p);"
    "var u=nameField(p);send(['query',u?u.value:'']);}"
    "function later(){if(!timer)timer=setTimeout(scan,300);}"
    "addEventListener('change',function(e){if(e.isTrusted)noteName(e.target);},true);"
    "addEventListener('submit',function(e){if(e.isTrusted)capture();},true);"
    "addEventListener('keydown',function(e){if(!e.isTrusted||e.key!=='Enter')return;"
    "noteName(e.target);if(e.target.type==='password'||isName(e.target))capture();},true);"
    "addEventListener('click',function(e){if(e.isTrusted&&e.target.closest&&"
    "e.target.closest('button,input[type=submit],[role=button]'))capture();},true);"
    "addEventListener('focusin',later,true);"
    "function start(){new MutationObserver(later).observe(document.documentElement,"
    "{subtree:true,childList:true,attributes:true,attributeFilter:['style','class','hidden','type']});later();}"
    "if(document.readyState==='loading')addEventListener('DOMContentLoaded',start);else start();"
    "function put(e,v){e.value=v;e.dispatchEvent(new Event('input',{bubbles:true}));"
    "e.dispatchEvent(new Event('change',{bubbles:true}));}"
    "globalThis.causalityReceive=function(message){var m=message.split(SEP);"
    "if(m[0]!=='fill'||m[1]!==location.origin)return;"
    "secrets().some(function(p){if(p.value||p.autocomplete==='new-password')return false;"
    "var u=nameField(p);if(u&&u.value&&u.value!==m[2])return false;"
    "if(u&&!u.value)put(u,m[2]);put(p,m[3]);return true;});};"
    "})();";

const char *browser_passwords_script(void)
{
    return browser_credentials_supported() ? page_script : NULL;
}

/** Overwrites memory that held a password in a way the compiler cannot remove. */
static void wipe(void *memory, size_t size)
{
    volatile unsigned char *byte = memory;
    while (size--)
        *byte++ = 0;
}

/** Closes the prompt and forgets the offered password. */
static void dismiss(BrowserPasswords *passwords)
{
    wipe(&passwords->pending, sizeof(passwords->pending));
    passwords->pending_origin[0] = '\0';
    ca_set_hidden(passwords->card, true);
}

/** Saves the offered sign-in. */
static void on_save(Ca_Button *button, void *data)
{
    (void)button;
    BrowserPasswords *passwords = data;
    if (*passwords->pending_origin &&
        !browser_credentials_save(passwords->pending_origin, &passwords->pending))
        passwords->on_error("The password could not be saved to the keychain.", passwords->data);
    dismiss(passwords);
}

/** Declines the offered sign-in. */
static void on_decline(Ca_Button *button, void *data)
{
    (void)button;
    dismiss(data);
}

void browser_passwords_build(BrowserPasswords *passwords)
{
    passwords->card = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "popover card", .hidden = true, .floating = true,
        .position = CA_POSITION_ABSOLUTE, .z_index = 28,
    });
    passwords->title = ca_text(&(Ca_TextDesc){.text = "Save password?", .style = "card-title"});
    passwords->question = ca_text(&(Ca_TextDesc){.style = "card-text", .wrap = true});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "card-actions"});
    ca_btn_begin(&(Ca_BtnDesc){
        .text = "Not now", .style = "action", .on_click = on_decline, .click_data = passwords,
    });
    ca_btn_end();
    ca_btn_begin(&(Ca_BtnDesc){
        .text = "Save", .style = "primary", .on_click = on_save, .click_data = passwords,
    });
    ca_btn_end();
    ca_div_end();
    ca_div_end();
}

/** Passwords are only handled for encrypted sites and this computer. */
static bool protected_origin(const char *origin)
{
    static const char *const local[] = {"http://localhost", "http://127.0.0.1"};
    if (strlen(origin) >= BROWSER_ORIGIN_MAX)
        return false;
    if (strncmp(origin, "https://", 8) == 0)
        return true;
    for (size_t i = 0; i < sizeof(local) / sizeof(local[0]); ++i) {
        size_t length = strlen(local[i]);
        if (strncmp(origin, local[i], length) == 0 &&
            (origin[length] == '\0' || origin[length] == ':'))
            return true;
    }
    return false;
}

/** Copies the field ending at the next separator or the end of text, if it fits. */
static bool take_field(const char **cursor, char *field, size_t capacity)
{
    if (!*cursor)
        return false;
    const char *end = strchr(*cursor, SEPARATOR);
    size_t length = end ? (size_t)(end - *cursor) : strlen(*cursor);
    if (length >= capacity)
        return false;
    memcpy(field, *cursor, length);
    field[length] = '\0';
    *cursor = end ? end + 1 : NULL;
    return true;
}

/** Sends a saved sign-in to the page that asked for one. */
static void fill(Ca_WebView *view, const char *origin, const char *username)
{
    BrowserCredential found;
    if (!browser_credentials_find(origin, username, &found))
        return;
    char message[BROWSER_ORIGIN_MAX + sizeof(found) + 8];
    snprintf(message, sizeof(message), "fill%c%s%c%s%c%s", SEPARATOR, origin, SEPARATOR,
             found.username, SEPARATOR, found.password);
    ca_webview_post_isolated_message(view, message);
    wipe(message, sizeof(message));
    wipe(&found, sizeof(found));
}

/** Prompts to keep a submitted sign-in unless it is already saved. */
static void offer(BrowserPasswords *passwords, const char *origin,
                  const BrowserCredential *submitted)
{
    BrowserCredential saved;
    bool known = browser_credentials_find(origin, submitted->username, &saved) &&
                 strcmp(saved.username, submitted->username) == 0;
    bool unchanged = known && strcmp(saved.password, submitted->password) == 0;
    wipe(&saved, sizeof(saved));
    if (unchanged)
        return;
    passwords->pending = *submitted;
    snprintf(passwords->pending_origin, sizeof(passwords->pending_origin), "%s", origin);
    char question[BROWSER_ORIGIN_MAX + BROWSER_USERNAME_MAX + 64];
    snprintf(question, sizeof(question), "%s%s%s", submitted->username,
             *submitted->username ? " on " : "", origin);
    ca_set_text(passwords->title, known ? "Update password?" : "Save password?");
    ca_set_text(passwords->question, question);
    ca_set_hidden(passwords->card, false);
}

void browser_passwords_receive(BrowserPasswords *passwords, Ca_WebView *view,
                               const char *origin, const char *message)
{
    if (!protected_origin(origin))
        return;
    const char *cursor = message;
    char kind[8];
    BrowserCredential credential = {0};
    if (!take_field(&cursor, kind, sizeof(kind)) ||
        !take_field(&cursor, credential.username, sizeof(credential.username)))
        return;

    if (strcmp(kind, "user") == 0) {
        passwords->typed_view = view;
        snprintf(passwords->typed_origin, sizeof(passwords->typed_origin), "%s", origin);
        memcpy(passwords->typed_username, credential.username, sizeof(credential.username));
    } else if (strcmp(kind, "query") == 0) {
        fill(view, origin, credential.username);
    } else if (strcmp(kind, "save") == 0 &&
               take_field(&cursor, credential.password, sizeof(credential.password)) &&
               *credential.password) {
        /* Sign-ins split across two pages ask for the name before the password. */
        if (!*credential.username && passwords->typed_view == view &&
            strcmp(passwords->typed_origin, origin) == 0)
            memcpy(credential.username, passwords->typed_username, sizeof(credential.username));
        offer(passwords, origin, &credential);
    }
    wipe(&credential, sizeof(credential));
}

void browser_passwords_destroy(BrowserPasswords *passwords)
{
    wipe(&passwords->pending, sizeof(passwords->pending));
}
