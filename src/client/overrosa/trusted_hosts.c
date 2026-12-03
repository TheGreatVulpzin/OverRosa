/* The hosts that the player trusts. See trusted_hosts.h. */
#include "trusted_hosts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FILE_MAX 32768

static CacheFs fs;
static char path[200];

void trusted_hosts_init(const CacheFs *disk, const char *file)
{
    memset(&fs, 0, sizeof fs);
    path[0] = 0;
    if (disk == NULL || file == NULL || strlen(file) >= sizeof path || disk->read == NULL || disk->write_atomic == NULL)
        return;
    fs = *disk;
    strcpy(path, file);
}

/* A name is good when "https://<name>/" passes the rules of the address, and the name is in lower case. */
static int name_ok(const char *name)
{
    char url[URL_HOST_MAX + 16], host[URL_HOST_MAX + 1];

    if (strlen(name) > URL_HOST_MAX)
        return 0;
    snprintf(url, sizeof url, "https://%s/", name);
    return url_host_of(url, host) && strcmp(host, name) == 0;
}

int trusted_hosts_load(char hosts[][URL_HOST_MAX + 1], int max)
{
    unsigned char *data;
    size_t size = 0, at = 0;
    int count = 0, i;

    if (fs.read == NULL || path[0] == 0 || max < 1)
        return 0;
    data = fs.read(fs.context, path, FILE_MAX, &size);
    if (data == NULL)
        return 0;
    while (at < size && count < max && count < TRUSTED_HOSTS_MAX) {
        size_t end = at, length;
        char name[URL_HOST_MAX + 2];

        while (end < size && data[end] != '\n')
            end++;
        length = end - at;
        if (length > 0 && data[at + length - 1] == '\r')
            length--;
        if (length > 0 && length <= URL_HOST_MAX) {
            memcpy(name, data + at, length);
            name[length] = 0;
            if (name_ok(name)) {
                int same = 0;

                for (i = 0; i < count; i++)
                    if (strcmp(hosts[i], name) == 0)
                        same = 1;
                if (!same)
                    strcpy(hosts[count++], name);
            }
        }
        at = end + 1;
    }
    free(data);
    return count;
}

static int write_list(char hosts[][URL_HOST_MAX + 1], int count)
{
    char *text = malloc((size_t)count * (URL_HOST_MAX + 2) + 1);
    size_t used = 0;
    int i, ok;

    if (text == NULL)
        return 0;
    for (i = 0; i < count; i++)
        used += (size_t)sprintf(text + used, "%s\n", hosts[i]);
    ok = fs.write_atomic(fs.context, path, text, used);
    free(text);
    return ok;
}

int trusted_hosts_add(const char *host)
{
    static char hosts[TRUSTED_HOSTS_MAX][URL_HOST_MAX + 1];
    int count, i;

    if (host == NULL || fs.write_atomic == NULL || !name_ok(host))
        return 0;
    count = trusted_hosts_load(hosts, TRUSTED_HOSTS_MAX);
    for (i = 0; i < count; i++)
        if (strcmp(hosts[i], host) == 0)
            return 1;
    if (count >= TRUSTED_HOSTS_MAX) {
        memmove(hosts[0], hosts[1], sizeof hosts[0] * (size_t)(count - 1));
        count--;
    }
    strcpy(hosts[count++], host);
    return write_list(hosts, count);
}

int trusted_hosts_remove(const char *host)
{
    static char hosts[TRUSTED_HOSTS_MAX][URL_HOST_MAX + 1];
    int count, i, kept = 0;

    if (host == NULL || fs.write_atomic == NULL)
        return 0;
    count = trusted_hosts_load(hosts, TRUSTED_HOSTS_MAX);
    for (i = 0; i < count; i++)
        if (strcmp(hosts[i], host) != 0) {
            if (kept != i)
                strcpy(hosts[kept], hosts[i]);
            kept++;
        }
    if (kept == count)
        return 0;
    return write_list(hosts, kept);
}
