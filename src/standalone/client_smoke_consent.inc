/* The consent scenarios: join overrosa_host.exe, a host program that offers two mods, and look at the
 * OverRosa screens. instrumentation/client/smoke.py starts the host (SR_SMOKE_JOIN is its address and
 * SR_SMOKE_SERVER_NAME its name in the server list).
 *
 *   consent        the consent screen, a toggle, Remember my choice, the download, the session layer on,
 *                  Cancel (the session layer off), and a second join that skips the consent screen.
 *   consentrefuse  the host refuses the client: the screen "You cannot join this server".
 *   consentinfo    the host has no mods: the screen with the information of the server only.
 *   consentsources the host gives an address on a website that the client does not trust: the screen
 *                  that asks about it, Cancel back to the consent screen, the answer, trusted.txt.
 *
 * The host is not a game server, so a join that the host lets in never gets a reply: the client stays on
 * "Connecting..." and the scenario leaves with Cancel. */
int asset_core_session_active(void);
int asset_core_session_mod_count(void);

/* The tabs and the toggles of the table of mods (see overrosa_join.c). */
enum { CONSENT_TAB_MODS = 6, CONSENT_TAB_INFO = 7, CONSENT_FIRST_TOGGLE = 10 };

static int consent_screen(const SmokeFrame *v) { return item_index(v, "Remember my choice") >= 0; }
/* The screen of a server without mods: Cancel and Join, and nothing to remember. */
static int info_screen(const SmokeFrame *v) { return item_index(v, "Join") >= 0 && item_index(v, "Cancel") >= 0 && item_index(v, "Remember my choice") < 0; }
/* The screen about the websites of the files: it has the toggle that keeps the answers. */
static int sources_screen(const SmokeFrame *v) { return item_index(v, "Add to my trusted list") >= 0; }
static int trusted_has(const char *host)
{
    char text[512];
    size_t got;
    FILE *file = fopen("overrosa/trusted.txt", "rb");

    if (!file) return 0;
    got = fread(text, 1, sizeof text - 1, file);
    fclose(file);
    text[got] = 0;
    return strstr(text, host) != NULL;
}
static int session_is_on(const SmokeFrame *v) { (void)v; return asset_core_session_active(); }
static int session_is_off(const SmokeFrame *v) { (void)v; return !asset_core_session_active(); }
/* The screens with a Back button as their only item: "You cannot join this server" and its kin. */
static int back_only_screen(const SmokeFrame *v) { return v->count == 2 && item_index(v, "Back") == 1 && v->items[0].text[0] == 0; }
static int connecting_screen(const SmokeFrame *v) { return v->count == 1 && item_index(v, "Cancel") == 0; }

static int consent_assert(const char *name, int ok)
{
    fprintf(stderr, "SMOKE ASSERT %s %s\n", name, ok ? "PASS" : "FAIL");
    return ok || fail(name);
}

/* From the main menu to the click on the server of the host. */
static int consent_open_host(const char *target, const char *name)
{
    wanted_text = name;
    return click("Join") && wait_screen(join_screen, 30, MENU_MS, STEP_MS, "join menu") &&
           click("Direct IP") && type_address(target) && key_press(KEY_RETURN) &&
           wait_screen(has_wanted_text, 3, 0, 60000, "host in the list") && click(name);
}

/* The connect screen ends, and the join menu ends with it: the game is at the main menu. */
static int consent_back_to_main(void)
{
    return wait_screen(main_screen, INPUT_FRAMES, 0, STEP_MS, "back to main");
}

static int consent(void)
{
    const char *target = getenv("SR_SMOKE_JOIN"), *name = getenv("SR_SMOKE_SERVER_NAME");
    int refuse = !strcmp(scenario, "consentrefuse");

    if (!target || !name) return fail("consent needs SR_SMOKE_JOIN and SR_SMOKE_SERVER_NAME");
    if (!shot("main-before") || !consent_open_host(target, name)) return 0;

    if (!strcmp(scenario, "consentinfo")) {
        if (!wait_screen(info_screen, 3, 0, 60000, "information screen") || !shot("info") ||
            !consent_assert("info-no-session", !asset_core_session_active()) || !click("Join") ||
            !wait_screen(connecting_screen, 3, 0, STEP_MS, "connecting after Join") || !click("Cancel")) return 0;
        return consent_back_to_main();
    }
    if (!strcmp(scenario, "consentsources")) {
        if (!wait_screen(consent_screen, 3, 0, 60000, "consent screen") || !shot("consent") || !click("Join") ||
            !wait_screen(sources_screen, 3, 0, STEP_MS, "websites screen") || !shot("sources")) return 0;
        if (!consent_assert("sources-no-session", !asset_core_session_active()) || !consent_assert("sources-not-trusted-yet", !trusted_has("untrusted.example"))) return 0;
        /* Cancel goes back to the consent screen, and Join asks again. */
        if (!click("Cancel") || !wait_screen(consent_screen, 3, 0, STEP_MS, "back to consent") || !click("Join") ||
            !wait_screen(sources_screen, 3, 0, STEP_MS, "websites screen again")) return 0;
        if (!click_item(CONSENT_FIRST_TOGGLE, "toggle of the website") || !wait_screen(sources_screen, 3, 0, STEP_MS, "website on") ||
            !click("Add to my trusted list") || !wait_screen(sources_screen, 3, 0, STEP_MS, "trusted list on") || !shot("sources-allowed") || !click("Join")) return 0;
        if (!wait_screen(session_is_on, 3, 0, 60000, "files downloaded and in use") ||
            !consent_assert("sources-host-in-trusted-file", trusted_has("untrusted.example")) ||
            !wait_screen(connecting_screen, 3, 0, STEP_MS, "connecting after the download") || !click("Cancel")) return 0;
        return consent_back_to_main();
    }
    if (refuse) {
        if (!wait_screen(back_only_screen, 3, 0, 60000, "incompatible screen") || !shot("incompatible") ||
            !consent_assert("refused-no-session", !asset_core_session_active()) || !click("Back")) return 0;
        return consent_back_to_main();
    }

    /* The first join: the consent screen. */
    if (!wait_screen(consent_screen, 3, 0, 60000, "consent screen") || !shot("consent")) return 0;
    {
        SmokeFrame view = snapshot();

        if (!consent_assert("consent-has-join", item_index(&view, "Join") >= 0) ||
            !consent_assert("consent-has-no-optional", item_index(&view, "Join without optional mods") >= 0) ||
            !consent_assert("consent-has-cancel", item_index(&view, "Cancel") >= 0) ||
            !consent_assert("consent-no-session-yet", !asset_core_session_active())) return 0;
    }
    /* The other tab, and back. */
    if (!click_item(CONSENT_TAB_INFO, "tab Server Info") || !wait_screen(consent_screen, 3, 0, STEP_MS, "info tab") || !shot("consent-info") ||
        !click_item(CONSENT_TAB_MODS, "tab Server Mods") || !wait_screen(consent_screen, 3, 0, STEP_MS, "mods tab")) return 0;
    /* Look at the toggle of an optional mod and at the Remember box. */
    if (!click_item(CONSENT_FIRST_TOGGLE, "toggle of the first mod") || !wait_screen(consent_screen, 3, 0, STEP_MS, "toggle off") || !shot("consent-optional-off") ||
        !click_item(CONSENT_FIRST_TOGGLE, "toggle of the first mod") || !wait_screen(consent_screen, 3, 0, STEP_MS, "toggle on") ||
        !click("Remember my choice") || !wait_screen(consent_screen, 3, 0, STEP_MS, "remember on") || !shot("consent-remember") ||
        !click("Join")) return 0;
    if (!wait_screen(session_is_on, 3, 0, 60000, "files downloaded and in use") ||
        !consent_assert("session-has-two-mods", asset_core_session_mod_count() == 2) ||
        !wait_screen(connecting_screen, 3, 0, STEP_MS, "connecting after the download") || !shot("connecting-with-files")) return 0;
    if (!click("Cancel") || !wait_screen(session_is_off, 3, 0, STEP_MS, "session layer off after Cancel") ||
        !consent_assert("leave-ends-session", !asset_core_session_active()) || !consent_back_to_main()) return 0;

    /* The second join: the offer was remembered, so the consent screen does not show. */
    if (!consent_open_host(target, name) || !wait_screen(session_is_on, 3, 0, 60000, "remembered offer: files in use")) return 0;
    {
        SmokeFrame view = snapshot();

        if (!consent_assert("remembered-no-consent-screen", !consent_screen(&view)) ||
            !consent_assert("remembered-two-mods", asset_core_session_mod_count() == 2)) return 0;
    }
    if (!click("Cancel") || !wait_screen(session_is_off, 3, 0, STEP_MS, "session layer off again")) return 0;
    return consent_back_to_main() && shot("main-after");
}
