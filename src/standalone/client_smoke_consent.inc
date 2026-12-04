/* The consent scenarios: join overrosa_host.exe, a host program that offers two mods, and look at the
 * OverRosa screens. instrumentation/client/smoke.py starts the host (SR_SMOKE_JOIN is its address and
 * SR_SMOKE_SERVER_NAME its name in the server list).
 *
 *   consent        the consent screen, a toggle, Remember my choice, the download, the session layer on,
 *                  Cancel (the session layer off), and a second join that skips the consent screen.
 *   consentrefuse  the host refuses the client: the screen "You cannot join this server".
 *   consentinfo    the host has no mods: the screen with the information of the server only.
 *   consentbad     a file of the host changes after the offer: "Download failed", Try again, and Cancel.
 *   consentmany    the host offers 8 mods: the scroll bar of the table, and all 8 are in use after the download.
 *   consentsources the host gives addresses on two websites that the client does not trust: one question for
 *                  each website. The answers are Yes and remember my choice, then No. Only the first is in trusted.txt.
 *   consentsourcesno  the same two questions with the answers swapped: No, then Yes and remember my choice.
 *
 *   modmanager     (no host) the Mod Manager from the main menu: three local mods, toggles, the mod with scripts that
 *                  cannot be turned on, the other tab, and Back.
 *
 * The host is not a game server, so a join that the host lets in never gets a reply: the client stays on
 * "Connecting..." and the scenario leaves with Cancel. */
int asset_core_session_active(void);
int asset_core_session_mod_count(void);
int asset_core_mod_count(void);

/* The tabs and the toggles of the table of mods (see overrosa_join.c). */
enum { CONSENT_TAB_MODS = 6, CONSENT_TAB_INFO = 7, CONSENT_SCROLL_UP = 16, CONSENT_SCROLL_DOWN = 17, CONSENT_SCROLL_TRACK = 18, CONSENT_SCROLL_THUMB = 19, CONSENT_FIRST_TOGGLE = 10 };

static int consent_screen(const SmokeFrame *v) { return item_index(v, "Remember my choice") >= 0; }
/* The screen of a server without mods: Cancel and Join, and nothing to remember. */
static int info_screen(const SmokeFrame *v) { return item_index(v, "Join") >= 0 && item_index(v, "Cancel") >= 0 && item_index(v, "Remember my choice") < 0; }
/* The question about the websites of the files: it has the button that keeps the answer. */
static int sources_screen(const SmokeFrame *v) { return item_index(v, "Yes and remember my choice") >= 0; }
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
static int download_failed_screen(const SmokeFrame *v) { return item_index(v, "Try again") >= 0; }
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

/* The Mod Manager: the first item of the rows is 6 (see mod_manager_menu.c). */
enum { MM_FIRST_ROW = 6, MM_TAB_SITES = 3 };
static int manager_screen(const SmokeFrame *v) { return item_index(v, "Trusted Websites") >= 0; }

static int modmanager(void)
{
    if (!shot("main-before") || !wait_screen(main_screen, 3, 0, STEP_MS, "main menu") || !click("Mod Manager") ||
        !wait_screen(manager_screen, 3, 0, STEP_MS, "Mod Manager screen") || !shot("manager")) return 0;
    if (!consent_assert("manager-no-mod-on", asset_core_mod_count() == 0)) return 0;
    /* Turn the first mod on, then off, then the second on. */
    if (!click_item(MM_FIRST_ROW, "toggle of the first mod") || !wait_screen(manager_screen, 3, 0, STEP_MS, "first mod on") || !shot("manager-on") ||
        !consent_assert("manager-one-mod-on", asset_core_mod_count() == 1) ||
        !click_item(MM_FIRST_ROW, "toggle of the first mod again") || !wait_screen(manager_screen, 3, 0, STEP_MS, "first mod off") ||
        !consent_assert("manager-none-on-again", asset_core_mod_count() == 0) ||
        !click_item(MM_FIRST_ROW + 2, "toggle of the second mod") || !wait_screen(manager_screen, 3, 0, STEP_MS, "second mod on") ||
        !consent_assert("manager-second-on", asset_core_mod_count() == 1)) return 0;
    /* The third mod has scripts: its toggle is disabled, so a click cannot turn it on. */
    {
        SmokeFrame view = snapshot();

        if (!consent_assert("manager-scripts-toggle-disabled", view.count > MM_FIRST_ROW + 4 && view.items[MM_FIRST_ROW + 4].disabled)) return 0;
    }
    if (!click_item(MM_TAB_SITES, "tab Trusted Websites") || !wait_screen(manager_screen, 3, 0, STEP_MS, "websites tab") || !shot("manager-sites") ||
        !click("Back") || !consent_back_to_main()) return 0;
    /* The list stays on the disk: a second visit shows the same mod on. */
    if (!click("Mod Manager") || !wait_screen(manager_screen, 3, 0, STEP_MS, "Mod Manager screen again") ||
        !consent_assert("manager-list-kept", asset_core_mod_count() == 1) || !shot("manager-again") || !click("Back")) return 0;
    return consent_back_to_main() && shot("main-after");
}

/* A real game server with the folder overrosa/mods: the client gets the offer from the server, downloads the
 * files and joins the game with the mods on. The session ends when the player leaves. */
static int consentgame(void)
{
    const char *target = getenv("SR_SMOKE_JOIN"), *name = getenv("SR_SMOKE_SERVER_NAME");

    if (!target || !name) return fail("consentgame needs SR_SMOKE_JOIN and SR_SMOKE_SERVER_NAME");
    if (!shot("main-before") || !consent_open_host(target, name) ||
        !wait_screen(consent_screen, 3, 0, 60000, "consent screen of the game server") || !shot("consent")) return 0;
    if (!consent_assert("game-no-session-before", !asset_core_session_active()) || !click("Join")) return 0;
    if (!wait_screen(game_screen, 10, 0, START_MS, "joined game with mods") || !shot("joined")) return 0;
    if (!consent_assert("game-mods-in-use", asset_core_session_active() && asset_core_session_mod_count() == 2)) return 0;
    if (!leave_game(main_screen)) return 0;
    return consent_assert("game-session-off-after-leave", !asset_core_session_active()) && shot("main-after");
}

void leveleditor_counts(int *intersections, int *streets, int *buildings);

/* A real game server with a map mod (a city with 3 buildings). The client takes the offer, loads the same city as the
 * server, and puts the city of the game back when it leaves. */
static int mapgame(void)
{
    const char *target = getenv("SR_SMOKE_JOIN"), *name = getenv("SR_SMOKE_SERVER_NAME");
    int intersections, streets, buildings, game_buildings;

    if (!target || !name) return fail("mapgame needs SR_SMOKE_JOIN and SR_SMOKE_SERVER_NAME");
    leveleditor_counts(&intersections, &streets, &game_buildings);
    if (!consent_assert("map-game-city-before", game_buildings > 3)) return 0;
    if (!shot("main-before") || !consent_open_host(target, name) ||
        !wait_screen(consent_screen, 3, 0, 60000, "consent screen of the game server") || !shot("consent") ||
        !click("Join")) return 0;
    if (!wait_screen(game_screen, 10, 0, START_MS, "joined game with a map mod") || !shot("joined")) return 0;
    leveleditor_counts(&intersections, &streets, &buildings);
    if (!consent_assert("map-game-mods-in-use", asset_core_session_active() && asset_core_session_mod_count() == 3) ||
        !consent_assert("map-game-city-from-mod", buildings == 3)) return 0;
    if (!leave_game(main_screen)) return 0;
    leveleditor_counts(&intersections, &streets, &buildings);
    return consent_assert("map-game-session-off-after-leave", !asset_core_session_active()) &&
           consent_assert("map-game-city-back", buildings == game_buildings) && shot("main-after");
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
    if (!strcmp(scenario, "consentbad")) {
        /* A file of the host changed after the offer: the download fails the hash check, and nothing is in use. */
        if (!wait_screen(consent_screen, 3, 0, 60000, "consent screen") || !click("Join") ||
            !wait_screen(download_failed_screen, 3, 0, 60000, "download failed") || !shot("download-failed") ||
            !consent_assert("bad-no-session", !asset_core_session_active()) ||
            !click("Try again") || !wait_screen(download_failed_screen, 3, 0, 60000, "download failed again") ||
            !consent_assert("bad-still-no-session", !asset_core_session_active()) || !click("Cancel")) return 0;
        return consent_back_to_main();
    }
    if (!strcmp(scenario, "consentmany")) {
        /* Eight mods: the table shows six rows and has a scroll bar. The arrow down scrolls one row, a click at
         * the bottom of the track takes the thumb there, a click on the arrow up scrolls one row back, and a click
         * at the top of the track takes the thumb back. The last mod is required. */
        if (!wait_screen(consent_screen, 3, 0, 60000, "consent screen") || !shot("many-top") ||
            !click_item_at(CONSENT_SCROLL_DOWN, 0.5, 0.5, 1, "arrow down") || !wait_screen(consent_screen, 3, 0, STEP_MS, "one row down") ||
            !shot("many-one-row") ||
            !click_item_at(CONSENT_SCROLL_TRACK, 0.5, 0.98, 1, "track bottom") || !wait_screen(consent_screen, 3, 0, STEP_MS, "scrolled down") ||
            !shot("many-bottom") ||
            !click_item_at(CONSENT_SCROLL_UP, 0.5, 0.5, 1, "arrow up") || !wait_screen(consent_screen, 3, 0, STEP_MS, "one row up") ||
            !shot("many-one-row-up") ||
            !click_item_at(CONSENT_SCROLL_TRACK, 0.5, 0.02, 1, "track top") || !wait_screen(consent_screen, 3, 0, STEP_MS, "scrolled up") ||
            !shot("many-top-again") ||
            !click("Join")) return 0;
        if (!wait_screen(session_is_on, 3, 0, 60000, "files downloaded and in use") ||
            !consent_assert("many-eight-mods", asset_core_session_mod_count() == 8) ||
            !wait_screen(connecting_screen, 3, 0, STEP_MS, "connecting after the download") || !click("Cancel")) return 0;
        return consent_back_to_main();
    }
    if (!strcmp(scenario, "consentsources") || !strcmp(scenario, "consentsourcesno")) {
        int remember_first = !strcmp(scenario, "consentsources");

        if (!wait_screen(consent_screen, 3, 0, 60000, "consent screen") || !shot("consent") ||
            !click("CLIENT MODS") || !wait_screen(manager_screen, 3, 0, STEP_MS, "Mod Manager from the consent screen") || !shot("manager-from-consent") ||
            !click("Back") || !wait_screen(consent_screen, 3, 0, STEP_MS, "back to the consent screen") || !click("Join") ||
            !wait_screen(sources_screen, 3, 0, STEP_MS, "websites question") || !shot("sources")) return 0;
        if (!consent_assert("sources-no-session", !asset_core_session_active()) || !consent_assert("sources-not-trusted-yet", !trusted_has("untrusted.example"))) return 0;
        /* Each website has its own question. Yes and remember my choice keeps a website in trusted.txt. No gets the
         * files of that website from the host itself. The first answer must not answer the second question. */
        if (!click(remember_first ? "Yes and remember my choice" : "No")) return 0;
        if (!wait_screen(sources_screen, 3, 0, STEP_MS, "question about the second website") || !shot("sources-second") ||
            !consent_assert("sources-second-open", !asset_core_session_active())) return 0;
        if (!click(remember_first ? "No" : "Yes and remember my choice")) return 0;
        if (!wait_screen(session_is_on, 3, 0, 60000, "files downloaded and in use") ||
            !consent_assert("sources-first-answer", trusted_has("untrusted.example") == remember_first) ||
            !consent_assert("sources-second-answer", trusted_has("other.example") == !remember_first) ||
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
