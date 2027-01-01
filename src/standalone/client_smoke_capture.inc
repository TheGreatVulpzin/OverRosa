/* Frame capture and state samples run on the rendering thread. */
static void json_string(FILE *file, const char *value)
{
    const unsigned char *p = (const unsigned char *)value;
    fputc('"', file);
    for (; *p; p++) {
        if (*p == '"' || *p == '\\') fputc('\\', file);
        if (*p < 32 || *p >= 127) fprintf(file, "\\u%04x", *p);
        else fputc(*p, file);
    }
    fputc('"', file);
}

static void slug(char *to, size_t capacity, const char *from)
{
    size_t i = 0;
    while (*from && i + 1 < capacity) {
        unsigned char c = (unsigned char)*from++;
        to[i++] = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c :
                  c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : '-';
    }
    to[i] = 0;
}

static void sample_player(void)
{
    frame.sounds = cl_data_audio_sound_count;
    frame.game_state = sr_data_game.state;
    frame.weapon_slot = frame.magazine_slot = -1;
    if (InterlockedCompareExchange(&observe_fire, 0, 0) && frame.sounds > InterlockedCompareExchange(&peak_sounds, 0, 0))
        InterlockedExchange(&peak_sounds, frame.sounds);
    frame.sound_calls = InterlockedCompareExchange(&sound_calls, 0, 0);
    frame.human = frame.weapon = frame.ammo = -1;
    frame.money = frame.player_menu = frame.cooldown = frame.trigger = 0;
    frame.net_on = sr_data_option.net_on;
    frame.voice_enabled = sr_data_option.voicechat;
    frame.voice_push = sr_data_option.voiceholdtotalk;
    frame.voice_key = sr_data_option.voicekey;
    frame.voice_mouse = sr_data_option.voicemb;
    frame.voice_off = sr_data_speex.voice_ring[sr_data_view >= 0 && sr_data_view < PLAYER_LIMIT ? sr_data_view : 0].voice_off;
    frame.voice_head = sr_data_speex.voice_ring[sr_data_view >= 0 && sr_data_view < PLAYER_LIMIT ? sr_data_view : 0].head;
    if (sr_data_view >= 0 && sr_data_view < PLAYER_LIMIT) {
        const Player *player = &sr_data_player[sr_data_view];
        frame.human = player->human_id;
        frame.money = player->money; frame.player_menu = player->menu; frame.yaw = player->yaw;
        frame.team = player->team;
        if (frame.human >= 0 && frame.human < HUMAN_LIMIT) {
            const Human *human = &sr_data_human[frame.human];
            int slot, child;
            frame.position = human->bones[0].pos;
            for (slot = 0; slot < 7; slot++) if (human->inventory[slot].count > 0) {
                int id = human->inventory[slot].items[0];
                const Item *item;
                if (id < 0 || id >= ITEM_LIMIT) continue;
                item = &sr_data_item[id];
                if (item->type < 0 || item->type >= SR_ITEMTYPE_CAPACITY || !sr_data_itemtype[item->type].is_gun) continue;
                frame.weapon = id; frame.weapon_slot = slot; frame.ammo = item->ammo;
                frame.cooldown = item->cooldown; frame.trigger = item->trigger_ticks;
                for (child = 0; child < item->num_children && child < 8; child++) {
                    int magazine = item->children[child];
                    if (magazine >= 0 && magazine < ITEM_LIMIT) frame.ammo += sr_data_item[magazine].ammo;
                }
                break;
            }
            if (frame.weapon >= 0) for (slot = 1; slot < 7; slot++) {
                const InventorySlot *inventory = &human->inventory[slot];
                if (inventory->count > 0) {
                    int id = inventory->items[0];
                    if (id >= 0 && id < ITEM_LIMIT && sr_data_item[id].type >= 0 && sr_data_item[id].type < SR_ITEMTYPE_CAPACITY &&
                        sr_data_itemtype[sr_data_item[id].type].fits_in[sr_data_item[frame.weapon].type]) {
                        frame.magazine_slot = slot;
                        break;
                    }
                }
            }
        }
    }
}

/* Write RGB rows as a 24 bit BMP. Each row starts on a four byte boundary. */
static int write_bitmap(const char *path, unsigned char *rgb, int width, int height)
{
    unsigned char header[54] = {0}, padding[3] = {0};
    uint32_t stride = ((uint32_t)width * 3 + 3) & ~3u;
    uint32_t size = 54 + stride * height, offset = 54, info = 40, bits = 24, planes = 1;
    FILE *file = fopen(path, "wb");
    int x, y, ok;
    if (!file) return 0;
    header[0] = 'B'; header[1] = 'M';
    memcpy(header + 2, &size, 4); memcpy(header + 10, &offset, 4);
    memcpy(header + 14, &info, 4); memcpy(header + 18, &width, 4); memcpy(header + 22, &height, 4);
    memcpy(header + 26, &planes, 2); memcpy(header + 28, &bits, 2);
    ok = fwrite(header, 1, sizeof header, file) == sizeof header;
    for (y = 0; ok && y < height; y++) {
        unsigned char *row = rgb + (size_t)y * width * 3;
        for (x = 0; x < width; x++) {
            unsigned char temp = row[x * 3]; row[x * 3] = row[x * 3 + 2]; row[x * 3 + 2] = temp;
        }
        ok = fwrite(row, 3, width, file) == (size_t)width &&
             fwrite(padding, 1, stride - width * 3, file) == stride - width * 3;
    }
    if (fclose(file)) ok = 0;
    return ok;
}

/* The variable SR_SMOKE_CROP (x0,y0,x1,y1 from the top left of the picture) keeps only that part in the file, so a run with many captures of one
 * character needs little disk. The checks of the capture look at the whole picture. Return the cut buffer (free it) or NULL when there is no
 * crop or it does not fit. */
static unsigned char *crop_picture(const unsigned char *rgb, int width, int height, int *cut_width, int *cut_height)
{
    const char *text = getenv("SR_SMOKE_CROP");
    int x0, y0, x1, y1, row;
    unsigned char *cut;

    if (text == NULL || sscanf(text, "%d,%d,%d,%d", &x0, &y0, &x1, &y1) != 4 || x0 < 0 || y0 < 0 || x1 > width || y1 > height || x1 <= x0 || y1 <= y0)
        return NULL;
    *cut_width = x1 - x0;
    *cut_height = y1 - y0;
    cut = (unsigned char *)malloc((size_t)*cut_width * *cut_height * 3);
    if (cut == NULL)
        return NULL;
    /* The rows of the buffer start at the bottom of the picture. */
    for (row = 0; row < *cut_height; row++)
        memcpy(cut + (size_t)row * *cut_width * 3, rgb + ((size_t)(height - y1 + row) * width + x0) * 3, (size_t)*cut_width * 3);
    return cut;
}

static int capture_buffer(void *window)
{
    int width = 0, height = 0, read_buffer, alignment, valid, ok;
    unsigned char *rgb, *colors;
    size_t pixels, bytes, i, black = 0, distinct = 0, different = 0;
    uint64_t sums[3] = {0, 0, 0};
    char path[SMOKE_PATH_MAX], relative[160];
    FILE *manifest;
    drawable_size(window, &width, &height);
    if (width <= 0 || height <= 0 || width > MAX_DIMENSION || height > MAX_DIMENSION)
        return fail("invalid drawable size");
    pixels = (size_t)width * height; bytes = pixels * 3;
    rgb = (unsigned char *)calloc(bytes, 1); colors = (unsigned char *)calloc(COLOR_BYTES, 1);
    if (!rgb || !colors) { free(rgb); free(colors); return fail("capture allocation"); }
    glGetIntegerv(GL_READ_BUFFER, &read_buffer); glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glReadBuffer(GL_BACK); glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    glPixelStorei(GL_PACK_ALIGNMENT, alignment); glReadBuffer(read_buffer);
    for (i = 0; i < pixels; i++) {
        unsigned char *p = rgb + i * 3;
        unsigned color = (unsigned)p[0] << 16 | (unsigned)p[1] << 8 | p[2];
        unsigned bit = 1u << (color & 7);
        if (!color) black++;
        if (!(colors[color >> 3] & bit)) { colors[color >> 3] |= bit; distinct++; }
        sums[0] += p[0]; sums[1] += p[1]; sums[2] += p[2];
        if (previous_size == bytes && memcmp(previous_pixels + i * 3, p, 3)) different++;
    }
    free(colors);
    shot_changed = previous_size == bytes && different > 0;
    free(previous_pixels); previous_pixels = (unsigned char *)malloc(bytes); previous_size = 0;
    if (previous_pixels) { memcpy(previous_pixels, rgb, bytes); previous_size = bytes; }
    snprintf(relative, sizeof relative, "shots/%02u-%s.bmp", ++shot_count, shot_name);
    snprintf(path, sizeof path, "%s/%s", output_dir, relative);
    {
        int cut_width = 0, cut_height = 0;
        unsigned char *cut = crop_picture(rgb, width, height, &cut_width, &cut_height);

        ok = cut != NULL ? write_bitmap(path, cut, cut_width, cut_height) : write_bitmap(path, rgb, width, height);
        free(cut);
    }
    free(rgb);
    valid = black < pixels && distinct > 1;
    snprintf(path, sizeof path, "%s/shots.jsonl", output_dir);
    manifest = fopen(path, "a");
    if (!manifest) return fail("capture manifest open");
    fputs("{\"name\":", manifest); json_string(manifest, shot_name);
    fputs(",\"path\":", manifest); json_string(manifest, relative);
    fprintf(manifest, ",\"width\":%d,\"height\":%d,\"black_fraction\":%.9f,\"distinct_colors\":%u,"
            "\"mean_rgb\":[%.6f,%.6f,%.6f],\"changed_percent\":%.6f,\"ok\":%s}\n",
            width, height, (double)black / pixels, (unsigned)distinct,
            (double)sums[0] / pixels, (double)sums[1] / pixels, (double)sums[2] / pixels,
            100.0 * different / pixels, ok && valid ? "true" : "false");
    if (fclose(manifest)) ok = 0;
    fprintf(stderr, "SMOKE SHOT %s colors=%u black=%.6f changed=%.6f%%\n",
            relative, (unsigned)distinct, (double)black / pixels, 100.0 * different / pixels);
    if (!ok) return fail("capture file write");
    return valid || fail("capture is all black or one color");
}

/* SR_SMOKE_VIDEO=file.mp4 sends every drawn frame to ffmpeg (SR_SMOKE_FFMPEG is its path, SR_SMOKE_VIDEO_FPS the pace, 20 by default). A run with a fixed
 * frame step (SR_FIXED_FRAME_MS) has the same pace in the video at any speed of the PC, so a slow recording is still smooth. If the pipe breaks, the
 * recording stops and the run goes on. This is for a run that nobody measures: the read back of each frame costs time. */
static HANDLE video_pipe, video_process;
static int video_state; /* 0 not started, 1 recording, 2 off */
static volatile LONG video_frames; /* written so far */

static void video_close(void)
{
    if (video_pipe) { CloseHandle(video_pipe); video_pipe = NULL; }
    if (video_process) { WaitForSingleObject(video_process, 60000); CloseHandle(video_process); video_process = NULL; }
}

static void video_start(int width, int height)
{
    const char *file = getenv("SR_SMOKE_VIDEO"), *tool = getenv("SR_SMOKE_FFMPEG"), *rate = getenv("SR_SMOKE_VIDEO_FPS");
    char command[1024];
    SECURITY_ATTRIBUTES inherit = {sizeof inherit, NULL, TRUE};
    STARTUPINFOA startup;
    PROCESS_INFORMATION info;
    HANDLE read_end = NULL, write_end = NULL, null_file;

    video_state = 2;
    if (!file || !*file) return;
    if (!tool || !*tool) tool = "ffmpeg";
    if (!CreatePipe(&read_end, &write_end, &inherit, 1 << 20)) return;
    SetHandleInformation(write_end, HANDLE_FLAG_INHERIT, 0);
    null_file = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, NULL);
    memset(&startup, 0, sizeof startup);
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = read_end;
    startup.hStdOutput = startup.hStdError = null_file;
    snprintf(command, sizeof command, "\"%s\" -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %s -i - -vf vflip,scale=trunc(iw/2)*2:trunc(ih/2)*2 "
             "-c:v libx264 -preset veryfast -crf 20 -pix_fmt yuv420p \"%s\"", tool, width, height, rate && *rate ? rate : "20", file);
    if (CreateProcessA(NULL, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup, &info)) {
        CloseHandle(info.hThread);
        video_process = info.hProcess;
        video_pipe = write_end;
        write_end = NULL;
        video_state = 1;
        atexit(video_close);
        fprintf(stderr, "SMOKE video recording to %s (%dx%d)\n", file, width, height);
    } else {
        fprintf(stderr, "SMOKE video: cannot start %s\n", tool);
    }
    if (write_end) CloseHandle(write_end);
    CloseHandle(read_end);
    if (null_file != INVALID_HANDLE_VALUE) CloseHandle(null_file);
}

static void video_frame(void *window)
{
    int width = 0, height = 0, read_buffer, alignment;
    unsigned char *rgb;
    DWORD written = 0;
    size_t bytes;

    if (video_state == 2) return;
    drawable_size(window, &width, &height);
    if (width <= 0 || height <= 0 || width > MAX_DIMENSION || height > MAX_DIMENSION) return;
    if (video_state == 0) {
        video_start(width, height);
        if (video_state != 1) return;
    }
    bytes = (size_t)width * height * 3;
    rgb = (unsigned char *)malloc(bytes);
    if (!rgb) return;
    glGetIntegerv(GL_READ_BUFFER, &read_buffer); glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glReadBuffer(GL_BACK); glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    glPixelStorei(GL_PACK_ALIGNMENT, alignment); glReadBuffer(read_buffer);
    if (!WriteFile(video_pipe, rgb, (DWORD)bytes, &written, NULL) || written != bytes) {
        fprintf(stderr, "SMOKE video: the pipe broke, the recording stops\n");
        video_close();
        video_state = 2;
    } else {
        InterlockedIncrement(&video_frames);
    }
    free(rgb);
}

uint32_t __cdecl SDL_GetRelativeMouseState(int *x, int *y)
{
    if (!relative_state) relative_state = (unsigned (__cdecl *)(int *, int *))real_function("SDL2.dll", "SDL_GetRelativeMouseState");
    relative_state(x, y);
    if (!smoke_active()) return 0;
    if (x) *x = (int)InterlockedExchange(&relative_x, 0);
    if (y) *y = (int)InterlockedExchange(&relative_y, 0);
    return held_buttons();
}