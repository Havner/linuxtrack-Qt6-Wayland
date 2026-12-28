/*
 * ltr_hotkeyd - Global hotkey daemon for Linuxtrack
 *
 * Provides global hotkeys for controlling Linuxtrack from native Linux games
 * without needing to alt-tab.
 *
 * Default hotkeys (configurable via ltr_hotkey_gui):
 *   F12      - Recenter tracking
 *   Pause    - Toggle pause/resume tracking
 *   Ctrl+F12 - Quit daemon
 *
 * Usage: ltr_hotkeyd [--help] [--verbose]
 *
 * Configuration is read from ~/.config/linuxtrack/ltr_hotkey_gui.conf
 */

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <ctype.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef HAVE_WAYLAND
#include <gio/gio.h>
#include <glib.h>
#include <glib-unix.h>
#endif

/* Linuxtrack client API */
#include "linuxtrack.h"

/* State */
static volatile bool running = true;
static bool verbose = false;
static bool tracking_paused = false;
static const char *profile_name = NULL;  /* NULL = use "Default" profile */
static Display *display = NULL;
static Window root_window;

/* Hotkey definitions */
typedef struct {
  KeySym keysym;
  unsigned int modifiers;
  const char *name;
  void (*action)(void);
} hotkey_t;

/* Forward declarations */
static void action_recenter(void);
static void action_toggle_pause(void);
static void action_quit(void);

/* Default hotkeys - will be overridden by config */
static hotkey_t hotkeys[4] = {
    {XK_F12, 0, "Recenter", action_recenter},
    {XK_Pause, 0, "Toggle Pause", action_toggle_pause},
    {XK_F12, ControlMask, "Quit Daemon", action_quit},
    {0, 0, NULL, NULL} /* Sentinel */
};

static void log_msg(const char *fmt, ...) {
  if (!verbose)
    return;
  va_list args;
  va_start(args, fmt);
  fprintf(stderr, "[ltr_hotkeyd] ");
  vfprintf(stderr, fmt, args);
  fprintf(stderr, "\n");
  va_end(args);
}

/* Parse Qt key sequence string to X11 keysym and modifiers */
static bool parse_key_sequence(const char *seq, KeySym *keysym,
                               unsigned int *modifiers) {
  if (!seq || !*seq) {
    return false;
  }

  *modifiers = 0;
  *keysym = 0;

  char buf[256];
  strncpy(buf, seq, sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = '\0';

  /* Parse modifiers and key from Qt format: "Ctrl+Shift+F12" */
  char *token = strtok(buf, "+");
  char *last_token = NULL;

  while (token) {
    /* Trim whitespace */
    while (*token && isspace(*token))
      token++;
    char *end = token + strlen(token) - 1;
    while (end > token && isspace(*end))
      *end-- = '\0';

    last_token = token;

    if (strcasecmp(token, "Ctrl") == 0 || strcasecmp(token, "Control") == 0) {
      *modifiers |= ControlMask;
    } else if (strcasecmp(token, "Shift") == 0) {
      *modifiers |= ShiftMask;
    } else if (strcasecmp(token, "Alt") == 0) {
      *modifiers |= Mod1Mask;
    } else if (strcasecmp(token, "Meta") == 0 ||
               strcasecmp(token, "Super") == 0) {
      *modifiers |= Mod4Mask;
    }
    /* Otherwise it's the key itself - will be parsed after loop */

    token = strtok(NULL, "+");
  }

  if (!last_token) {
    return false;
  }

  /* Parse the actual key */
  /* Common key names */
  if (strcasecmp(last_token, "F1") == 0)
    *keysym = XK_F1;
  else if (strcasecmp(last_token, "F2") == 0)
    *keysym = XK_F2;
  else if (strcasecmp(last_token, "F3") == 0)
    *keysym = XK_F3;
  else if (strcasecmp(last_token, "F4") == 0)
    *keysym = XK_F4;
  else if (strcasecmp(last_token, "F5") == 0)
    *keysym = XK_F5;
  else if (strcasecmp(last_token, "F6") == 0)
    *keysym = XK_F6;
  else if (strcasecmp(last_token, "F7") == 0)
    *keysym = XK_F7;
  else if (strcasecmp(last_token, "F8") == 0)
    *keysym = XK_F8;
  else if (strcasecmp(last_token, "F9") == 0)
    *keysym = XK_F9;
  else if (strcasecmp(last_token, "F10") == 0)
    *keysym = XK_F10;
  else if (strcasecmp(last_token, "F11") == 0)
    *keysym = XK_F11;
  else if (strcasecmp(last_token, "F12") == 0)
    *keysym = XK_F12;
  else if (strcasecmp(last_token, "Pause") == 0)
    *keysym = XK_Pause;
  else if (strcasecmp(last_token, "Scroll_Lock") == 0 ||
           strcasecmp(last_token, "ScrollLock") == 0)
    *keysym = XK_Scroll_Lock;
  else if (strcasecmp(last_token, "Print") == 0 ||
           strcasecmp(last_token, "SysReq") == 0)
    *keysym = XK_Print;
  else if (strcasecmp(last_token, "Insert") == 0 ||
           strcasecmp(last_token, "Ins") == 0)
    *keysym = XK_Insert;
  else if (strcasecmp(last_token, "Delete") == 0 ||
           strcasecmp(last_token, "Del") == 0)
    *keysym = XK_Delete;
  else if (strcasecmp(last_token, "Home") == 0)
    *keysym = XK_Home;
  else if (strcasecmp(last_token, "End") == 0)
    *keysym = XK_End;
  else if (strcasecmp(last_token, "Page_Up") == 0 ||
           strcasecmp(last_token, "PgUp") == 0)
    *keysym = XK_Page_Up;
  else if (strcasecmp(last_token, "Page_Down") == 0 ||
           strcasecmp(last_token, "PgDown") == 0)
    *keysym = XK_Page_Down;
  else if (strcasecmp(last_token, "Space") == 0)
    *keysym = XK_space;
  else if (strcasecmp(last_token, "Escape") == 0 ||
           strcasecmp(last_token, "Esc") == 0)
    *keysym = XK_Escape;
  else if (strcasecmp(last_token, "Return") == 0 ||
           strcasecmp(last_token, "Enter") == 0)
    *keysym = XK_Return;
  else if (strcasecmp(last_token, "Tab") == 0)
    *keysym = XK_Tab;
  else if (strcasecmp(last_token, "Backspace") == 0)
    *keysym = XK_BackSpace;
  else if (strlen(last_token) == 1) {
    /* Single character key */
    *keysym = XStringToKeysym(last_token);
    if (*keysym == NoSymbol) {
      /* Try lowercase */
      char lower[2] = {(char)tolower(last_token[0]), 0};
      *keysym = XStringToKeysym(lower);
    }
  } else {
    /* Try XStringToKeysym directly */
    *keysym = XStringToKeysym(last_token);
  }

  return *keysym != NoSymbol && *keysym != 0;
}

/* Configured keys as written by ltr_hotkey_gui (Qt QKeySequence strings),
 * used as the preferred triggers of the Wayland portal shortcuts. */
static char cfg_recenter_key[64] = "F12";
static char cfg_pause_key[64] = "Pause";

/* Read config from QSettings file */
static void load_config(void) {
  char config_path[512];
  const char *home = getenv("HOME");
  if (!home) {
    log_msg("HOME not set, using defaults");
    return;
  }

  snprintf(config_path, sizeof(config_path),
           "%s/.config/linuxtrack/ltr_hotkey_gui.conf", home);

  FILE *fp = fopen(config_path, "r");
  if (!fp) {
    log_msg("Config file not found, using defaults: %s", config_path);
    return;
  }

  log_msg("Loading config from: %s", config_path);

  char line[256];
  while (fgets(line, sizeof(line), fp)) {
    /* Remove newline */
    line[strcspn(line, "\r\n")] = 0;

    /* Parse key=value */
    char *eq = strchr(line, '=');
    if (!eq)
      continue;

    *eq = '\0';
    char *key = line;
    char *value = eq + 1;

    /* Trim whitespace */
    while (*key && isspace(*key))
      key++;
    while (*value && isspace(*value))
      value++;

    KeySym keysym;
    unsigned int modifiers;

    if (strcmp(key, "recenter_key") == 0) {
      snprintf(cfg_recenter_key, sizeof(cfg_recenter_key), "%s", value);
      if (parse_key_sequence(value, &keysym, &modifiers)) {
        hotkeys[0].keysym = keysym;
        hotkeys[0].modifiers = modifiers;
        log_msg("Recenter key: %s (keysym=0x%lx, mods=0x%x)", value, keysym,
                modifiers);
      }
    } else if (strcmp(key, "pause_key") == 0) {
      snprintf(cfg_pause_key, sizeof(cfg_pause_key), "%s", value);
      if (parse_key_sequence(value, &keysym, &modifiers)) {
        hotkeys[1].keysym = keysym;
        hotkeys[1].modifiers = modifiers;
        log_msg("Pause key: %s (keysym=0x%lx, mods=0x%x)", value, keysym,
                modifiers);
      }
    } else if (strcmp(key, "quit_key") == 0) {
      if (parse_key_sequence(value, &keysym, &modifiers)) {
        hotkeys[2].keysym = keysym;
        hotkeys[2].modifiers = modifiers;
        log_msg("Quit key: %s (keysym=0x%lx, mods=0x%x)", value, keysym,
                modifiers);
      }
    }
  }

  fclose(fp);
}

static void action_recenter(void) {
  linuxtrack_state_type state = linuxtrack_get_tracking_state();
  log_msg("Recentering tracking (current state: %s)...", linuxtrack_explain(state));
  linuxtrack_recenter();
}

static void action_toggle_pause(void) {
  linuxtrack_state_type state = linuxtrack_get_tracking_state();
  if (tracking_paused) {
    log_msg("Resuming tracking (current state: %s)...", linuxtrack_explain(state));
    linuxtrack_wakeup();
    tracking_paused = false;
  } else {
    log_msg("Pausing tracking (current state: %s)...", linuxtrack_explain(state));
    linuxtrack_suspend();
    tracking_paused = true;
  }
}

static void action_quit(void) {
  log_msg("Quit requested.");
  running = false;
}

static void signal_handler(int sig) {
  (void)sig;
  running = false;
}

static bool grab_hotkeys(void) {
  for (int i = 0; hotkeys[i].keysym != 0; i++) {
    KeyCode keycode = XKeysymToKeycode(display, hotkeys[i].keysym);
    if (keycode == 0) {
      fprintf(stderr, "Warning: No keycode for keysym %s\n", hotkeys[i].name);
      continue;
    }

    /* Grab with and without NumLock/CapsLock modifiers */
    unsigned int mods[] = {0, Mod2Mask, LockMask, Mod2Mask | LockMask};
    for (unsigned int m = 0; m < 4; m++) {
      int result = XGrabKey(display, keycode, hotkeys[i].modifiers | mods[m],
                            root_window, True, GrabModeAsync, GrabModeAsync);
      if (result != 0) {
        log_msg("Grabbed %s (mod variant %d)", hotkeys[i].name, m);
      }
    }
  }
  return true;
}

static void ungrab_hotkeys(void) {
  if (!display) return;
  for (int i = 0; hotkeys[i].keysym != 0; i++) {
    KeyCode keycode = XKeysymToKeycode(display, hotkeys[i].keysym);
    if (keycode != 0) {
      XUngrabKey(display, keycode, AnyModifier, root_window);
    }
  }
}

static void process_key_event(XKeyEvent *ke) {
  KeySym keysym = XLookupKeysym(ke, 0);

  /* Remove NumLock/CapsLock from consideration */
  unsigned int clean_mods = ke->state & ~(Mod2Mask | LockMask);

  for (int i = 0; hotkeys[i].keysym != 0; i++) {
    if (keysym == hotkeys[i].keysym &&
        (clean_mods & ~ShiftMask) == hotkeys[i].modifiers) {
      log_msg("Hotkey pressed: %s", hotkeys[i].name);
      if (hotkeys[i].action) {
        hotkeys[i].action();
      }
      return;
    }
  }
}

static int run_x11_daemon(void) {
  /* Connect to X11 */
  display = XOpenDisplay(NULL);
  if (!display) {
    fprintf(stderr, "Error: Cannot open X display. Are you running X11?\n");
    return 1;
  }

  root_window = DefaultRootWindow(display);
  log_msg("Connected to X11 display.");

  /* Initialize Linuxtrack with specified profile */
  linuxtrack_state_type state = linuxtrack_init(profile_name);
  if (state < LINUXTRACK_OK) {
    fprintf(stderr, "Error: Cannot initialize Linuxtrack: %s\n",
            linuxtrack_explain(state));
    XCloseDisplay(display);
    return 1;
  }

  /* Wait for tracker to be running */
  int timeout = 0;
  while (timeout < 50) {
    state = linuxtrack_get_tracking_state();
    if (state == RUNNING || state == PAUSED) {
      break;
    }
    usleep(100000);
    timeout++;
  }

  if (state != RUNNING && state != PAUSED) {
    fprintf(stderr, "Warning: Tracker not running (state: %s)\n",
            linuxtrack_explain(state));
    fprintf(stderr, "X11 Hotkeys will work once tracking starts.\n");
  } else {
    log_msg("Linuxtrack connected (state: %s)", linuxtrack_explain(state));
  }

  /* Grab global hotkeys */
  if (!grab_hotkeys()) {
    fprintf(stderr, "Error: Failed to grab X11 hotkeys.\n");
    linuxtrack_shutdown();
    XCloseDisplay(display);
    return 1;
  }

  printf("ltr_hotkeyd: Ready (X11 backend). Hotkeys active.\n");
  printf("  Recenter     = %s%s\n",
         hotkeys[0].modifiers & ControlMask ? "Ctrl+" : "",
         XKeysymToString(hotkeys[0].keysym));
  printf("  Toggle Pause = %s%s\n",
         hotkeys[1].modifiers & ControlMask ? "Ctrl+" : "",
         XKeysymToString(hotkeys[1].keysym));

  /* Main event loop */
  XEvent event;
  while (running) {
    if (XPending(display) > 0) {
      XNextEvent(display, &event);
      if (event.type == KeyPress) {
        process_key_event(&event.xkey);
      }
    } else {
      usleep(50000); /* 50ms idle */
    }
  }

  /* Cleanup */
  printf("\nltr_hotkeyd: Shutting down X11 backend...\n");
  ungrab_hotkeys();
  linuxtrack_shutdown();
  XCloseDisplay(display);
  return 0;
}

#ifdef HAVE_WAYLAND
/*
 * Wayland backend: org.freedesktop.portal.GlobalShortcuts.
 *
 * Flow: register the app id (host apps have none otherwise), CreateSession,
 * BindShortcuts (GNOME asks the user to confirm/assign the keys the first
 * time and remembers them per app), then Activated signals. Portal methods
 * answer through a Request object; its path is predicted from handle_token
 * and subscribed to before the call, so the Response cannot be missed.
 */
#define LTR_PORTAL_BUS "org.freedesktop.portal.Desktop"
#define LTR_PORTAL_PATH "/org/freedesktop/portal/desktop"
#define LTR_PORTAL_GS "org.freedesktop.portal.GlobalShortcuts"
#define LTR_APP_ID "linuxtrack" /* matches linuxtrack.desktop */

static GMainLoop *wl_loop = NULL;
static GDBusConnection *wl_conn = NULL;
static gchar *wl_session = NULL;

static gboolean on_unix_signal(gpointer data) {
    (void)data;
    log_msg("Signal received, quitting.");
    if (wl_loop) {
        g_main_loop_quit(wl_loop);
    }
    return G_SOURCE_CONTINUE;
}

static gchar *request_path(const char *token) {
    const char *unique = g_dbus_connection_get_unique_name(wl_conn); /* ":1.42" */
    gchar *sender = g_strdup(unique + 1);
    g_strdelimit(sender, ".", '_');
    gchar *path = g_strdup_printf(LTR_PORTAL_PATH "/request/%s/%s", sender, token);
    g_free(sender);
    return path;
}

/* Qt key sequence ("Ctrl+Shift+F12") -> XDG shortcut trigger ("CTRL+SHIFT+F12") */
static gchar *qt_to_xdg_trigger(const char *qt) {
    gchar **parts = g_strsplit(qt, "+", -1);
    guint n = g_strv_length(parts);
    GString *out = g_string_new(NULL);
    for (guint i = 0; i < n; ++i) {
        const char *p = parts[i];
        if (i + 1 < n) {
            if (g_ascii_strcasecmp(p, "Ctrl") == 0) p = "CTRL";
            else if (g_ascii_strcasecmp(p, "Alt") == 0) p = "ALT";
            else if (g_ascii_strcasecmp(p, "Shift") == 0) p = "SHIFT";
            else if (g_ascii_strcasecmp(p, "Meta") == 0) p = "LOGO";
        }
        if (out->len > 0) {
            g_string_append_c(out, '+');
        }
        g_string_append(out, p);
    }
    g_strfreev(parts);
    return g_string_free(out, FALSE);
}

static guint subscribe_response(const char *path, GDBusSignalCallback cb) {
    return g_dbus_connection_signal_subscribe(wl_conn, LTR_PORTAL_BUS,
                                              "org.freedesktop.portal.Request",
                                              "Response", path, NULL,
                                              G_DBUS_SIGNAL_FLAGS_NO_MATCH_RULE,
                                              cb, NULL, NULL);
}

static void on_shortcut_activated(GDBusConnection *connection,
                                  const gchar *sender_name,
                                  const gchar *object_path,
                                  const gchar *interface_name,
                                  const gchar *signal_name,
                                  GVariant *parameters,
                                  gpointer user_data) {
    (void)connection; (void)sender_name; (void)object_path;
    (void)interface_name; (void)signal_name; (void)user_data;

    if (!g_variant_is_of_type(parameters, G_VARIANT_TYPE("(osta{sv})"))) {
        log_msg("Activated with unexpected signature %s",
                g_variant_get_type_string(parameters));
        return;
    }
    const gchar *session = NULL;
    const gchar *id = NULL;
    guint64 ts = 0;
    g_variant_get(parameters, "(&o&sta{sv})", &session, &id, &ts, NULL);
    if (wl_session == NULL || strcmp(session, wl_session) != 0) {
        return; /* another session */
    }
    log_msg("Shortcut activated: %s", id);
    if (strcmp(id, "recenter") == 0) {
        action_recenter();
    } else if (strcmp(id, "toggle_pause") == 0) {
        action_toggle_pause();
    }
}

static void on_bind_response(GDBusConnection *connection,
                             const gchar *sender_name,
                             const gchar *object_path,
                             const gchar *interface_name,
                             const gchar *signal_name,
                             GVariant *parameters,
                             gpointer user_data) {
    (void)connection; (void)sender_name; (void)object_path;
    (void)interface_name; (void)signal_name; (void)user_data;
    guint32 response;
    GVariant *results;
    g_variant_get(parameters, "(u@a{sv})", &response, &results);
    if (response != 0) {
        printf("ltr_hotkeyd: Shortcuts not bound (portal response %u; cancelled?)\n",
               response);
        g_variant_unref(results);
        return;
    }
    GVariant *shortcuts = g_variant_lookup_value(results, "shortcuts",
                                                 G_VARIANT_TYPE("a(sa{sv})"));
    if (shortcuts) {
        GVariantIter iter;
        const gchar *id;
        GVariant *opts;
        g_variant_iter_init(&iter, shortcuts);
        while (g_variant_iter_loop(&iter, "(&s@a{sv})", &id, &opts)) {
            const gchar *desc = NULL;
            if (!g_variant_lookup(opts, "trigger_description", "&s", &desc)) {
                desc = "(not assigned)";
            }
            printf("ltr_hotkeyd: %s = %s\n", id, desc);
        }
        g_variant_unref(shortcuts);
    }
    printf("ltr_hotkeyd: Ready (Wayland portal). Keys can be changed in the "
           "desktop's keyboard shortcut settings.\n");
    g_variant_unref(results);
}

static void bind_shortcuts(void) {
    gchar *recenter = qt_to_xdg_trigger(cfg_recenter_key);
    gchar *pause = qt_to_xdg_trigger(cfg_pause_key);
    log_msg("Preferred triggers: recenter=%s pause=%s", recenter, pause);

    GVariantBuilder shortcuts;
    g_variant_builder_init(&shortcuts, G_VARIANT_TYPE("a(sa{sv})"));
    GVariantBuilder o1;
    g_variant_builder_init(&o1, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&o1, "{sv}", "description", g_variant_new_string("Recenter tracking"));
    g_variant_builder_add(&o1, "{sv}", "preferred_trigger", g_variant_new_string(recenter));
    g_variant_builder_add(&shortcuts, "(sa{sv})", "recenter", &o1);
    GVariantBuilder o2;
    g_variant_builder_init(&o2, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&o2, "{sv}", "description", g_variant_new_string("Toggle tracking pause"));
    g_variant_builder_add(&o2, "{sv}", "preferred_trigger", g_variant_new_string(pause));
    g_variant_builder_add(&shortcuts, "(sa{sv})", "toggle_pause", &o2);
    g_free(recenter);
    g_free(pause);

    GVariantBuilder opts;
    g_variant_builder_init(&opts, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&opts, "{sv}", "handle_token", g_variant_new_string("ltr_bind"));

    gchar *path = request_path("ltr_bind");
    subscribe_response(path, on_bind_response);
    g_free(path);

    GError *error = NULL;
    GVariant *res = g_dbus_connection_call_sync(
        wl_conn, LTR_PORTAL_BUS, LTR_PORTAL_PATH, LTR_PORTAL_GS, "BindShortcuts",
        g_variant_new("(oa(sa{sv})sa{sv})", wl_session, &shortcuts, "", &opts),
        NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (!res) {
        fprintf(stderr, "ltr_hotkeyd: BindShortcuts failed: %s\n", error->message);
        g_error_free(error);
        g_main_loop_quit(wl_loop);
        return;
    }
    g_variant_unref(res);
}

static void on_session_response(GDBusConnection *connection,
                                const gchar *sender_name,
                                const gchar *object_path,
                                const gchar *interface_name,
                                const gchar *signal_name,
                                GVariant *parameters,
                                gpointer user_data) {
    (void)connection; (void)sender_name; (void)object_path;
    (void)interface_name; (void)signal_name; (void)user_data;
    guint32 response;
    GVariant *results;
    g_variant_get(parameters, "(u@a{sv})", &response, &results);
    if (response != 0) {
        fprintf(stderr, "ltr_hotkeyd: Portal session refused (response %u)\n", response);
        g_variant_unref(results);
        g_main_loop_quit(wl_loop);
        return;
    }
    /* "s" per spec, "o" in some implementations */
    GVariant *handle = g_variant_lookup_value(results, "session_handle", NULL);
    if (handle && (g_variant_is_of_type(handle, G_VARIANT_TYPE_STRING) ||
                   g_variant_is_of_type(handle, G_VARIANT_TYPE_OBJECT_PATH))) {
        wl_session = g_strdup(g_variant_get_string(handle, NULL));
        log_msg("Portal session: %s", wl_session);
        bind_shortcuts();
    } else {
        fprintf(stderr, "ltr_hotkeyd: Portal session has no handle\n");
        g_main_loop_quit(wl_loop);
    }
    if (handle) {
        g_variant_unref(handle);
    }
    g_variant_unref(results);
}

int run_wayland_daemon(void) {
    GError *error = NULL;
    wl_conn = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
    if (!wl_conn) {
        log_msg("Failed to connect to session bus: %s", error->message);
        g_error_free(error);
        return 1;
    }

    /* Is there a GlobalShortcuts portal at all? */
    GVariant *ver = g_dbus_connection_call_sync(
        wl_conn, LTR_PORTAL_BUS, LTR_PORTAL_PATH, "org.freedesktop.DBus.Properties",
        "Get", g_variant_new("(ss)", LTR_PORTAL_GS, "version"),
        NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (!ver) {
        log_msg("GlobalShortcuts portal not available: %s", error->message);
        g_error_free(error);
        g_object_unref(wl_conn);
        return 1;
    }
    g_variant_unref(ver);

    /* Give this host (non-sandboxed) process an app id; must be the first
     * portal call. Older portals lack the registry: carry on without it. */
    GVariantBuilder reg_opts;
    g_variant_builder_init(&reg_opts, G_VARIANT_TYPE_VARDICT);
    GVariant *reg = g_dbus_connection_call_sync(
        wl_conn, LTR_PORTAL_BUS, LTR_PORTAL_PATH, "org.freedesktop.host.portal.Registry",
        "Register", g_variant_new("(sa{sv})", LTR_APP_ID, &reg_opts),
        NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (reg) {
        g_variant_unref(reg);
    } else {
        log_msg("App id registration failed (continuing): %s", error->message);
        g_clear_error(&error);
    }

    /* Tracking client for the actions */
    linuxtrack_state_type state = linuxtrack_init(profile_name);
    if (state < LINUXTRACK_OK) {
        fprintf(stderr, "Error: Cannot initialize Linuxtrack: %s\n", linuxtrack_explain(state));
        g_object_unref(wl_conn);
        return 1;
    }

    wl_loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGINT, on_unix_signal, NULL);
    g_unix_signal_add(SIGTERM, on_unix_signal, NULL);

    g_dbus_connection_signal_subscribe(wl_conn, LTR_PORTAL_BUS, LTR_PORTAL_GS,
                                       "Activated", LTR_PORTAL_PATH, NULL,
                                       G_DBUS_SIGNAL_FLAGS_NONE,
                                       on_shortcut_activated, NULL, NULL);

    gchar *path = request_path("ltr_session");
    subscribe_response(path, on_session_response);
    g_free(path);

    GVariantBuilder opts;
    g_variant_builder_init(&opts, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&opts, "{sv}", "handle_token", g_variant_new_string("ltr_session"));
    g_variant_builder_add(&opts, "{sv}", "session_handle_token", g_variant_new_string("linuxtrack"));
    GVariant *res = g_dbus_connection_call_sync(
        wl_conn, LTR_PORTAL_BUS, LTR_PORTAL_PATH, LTR_PORTAL_GS, "CreateSession",
        g_variant_new("(a{sv})", &opts), NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error);
    if (!res) {
        fprintf(stderr, "ltr_hotkeyd: CreateSession failed: %s\n", error->message);
        g_error_free(error);
        linuxtrack_shutdown();
        g_main_loop_unref(wl_loop);
        g_object_unref(wl_conn);
        return 1;
    }
    g_variant_unref(res);

    printf("ltr_hotkeyd: Wayland backend, waiting for the portal...\n");
    g_main_loop_run(wl_loop);

    printf("ltr_hotkeyd: Shutting down Wayland backend...\n");
    g_main_loop_unref(wl_loop);
    wl_loop = NULL;
    g_free(wl_session);
    wl_session = NULL;
    linuxtrack_shutdown();
    g_object_unref(wl_conn); /* closing the connection ends the portal session */
    wl_conn = NULL;
    return 0;
}
#endif

static void print_usage(const char *progname) {
  printf("Usage: %s [OPTIONS]\n"
         "\n"
         "Global hotkey daemon for Linuxtrack (X11, or Wayland via the desktop portal).\n"
         "\n"
         "Options:\n"
         "  --help, -h      Show this help message\n"
         "  --verbose, -v   Print verbose messages\n"
         "  --profile=NAME  Use specified profile (default: Default)\n"
         "\n"
         "Default Hotkeys (configurable via ltr_hotkey_gui):\n"
         "  F12             Recenter tracking\n"
         "  Pause           Toggle pause/resume tracking\n"
         "  Ctrl+F12        Quit this daemon\n"
         "\n"
         "Configuration is read from:\n"
         "  ~/.config/linuxtrack/ltr_hotkey_gui.conf\n"
         "\n"
         "The daemon must be running alongside ltr_gui or ltr_server1.\n",
         progname);
}

int main(int argc, char *argv[]) {
  /* Parse arguments */
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
      print_usage(argv[0]);
      return 0;
    } else if (strcmp(argv[i], "--verbose") == 0 ||
               strcmp(argv[i], "-v") == 0) {
      verbose = true;
    } else if (strncmp(argv[i], "--profile=", 10) == 0) {
      profile_name = argv[i] + 10;
    }
  }

  printf("ltr_hotkeyd: Starting global hotkey daemon for Linuxtrack...\n");

  /* Load configuration */
  load_config();

  /* Set up signal handlers */
  signal(SIGINT, signal_handler);
  signal(SIGTERM, signal_handler);

#ifdef HAVE_WAYLAND
  const char *session_type = getenv("XDG_SESSION_TYPE");
  const char *wayland_display = getenv("WAYLAND_DISPLAY");
  if ((session_type && strcmp(session_type, "wayland") == 0) || wayland_display) {
      log_msg("Detected Wayland session. Attempting Wayland backend...");
      extern int run_wayland_daemon(void);
      if (run_wayland_daemon() == 0) {
          return 0;
      }
      log_msg("Wayland backend failed or unavailable, falling back to X11.");
  }
#endif

  return run_x11_daemon();
}
