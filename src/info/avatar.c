#include "avatar.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <dirent.h>

void avatar_init(void) {
    mkdir(AVATAR_DIR, 0755);
}

static void build_path(const char *username, char *out, int out_size) {
    snprintf(out, out_size, AVATAR_DIR "/%s", username);
}

static void build_mime_path(const char *username, char *out, int out_size) {
    snprintf(out, out_size, AVATAR_DIR "/%s.mime", username);
}

int avatar_save(const char *username, const char *mime, const unsigned char *data, int size) {
    if (!username || !data || size <= 0 || size > AVATAR_MAX_SIZE) return -1;

    avatar_init();

    char path[256];
    build_path(username, path, sizeof(path));

    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    size_t wrote = fwrite(data, 1, size, fp);
    fclose(fp);
    if ((int)wrote != size) {
        unlink(path);
        return -1;
    }

    char mime_path[256];
    build_mime_path(username, mime_path, sizeof(mime_path));
    fp = fopen(mime_path, "w");
    if (fp) {
        fputs(mime ? mime : "image/png", fp);
        fclose(fp);
    }

    return 0;
}

int avatar_load(const char *username, unsigned char *buf, int buf_size) {
    if (!username || !buf || buf_size <= 0) return -1;

    char path[256];
    build_path(username, path, sizeof(path));

    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;

    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (sz <= 0 || sz > buf_size) {
        fclose(fp);
        return -1;
    }

    size_t read_sz = fread(buf, 1, sz, fp);
    fclose(fp);
    return (int)read_sz;
}

int avatar_get_size(const char *username) {
    if (!username) return -1;

    char path[256];
    build_path(username, path, sizeof(path));

    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return (int)st.st_size;
}

int avatar_get_mime(const char *username, char *mime, int mime_size) {
    if (!username || !mime || mime_size <= 0) return -1;

    char mime_path[256];
    build_mime_path(username, mime_path, sizeof(mime_path));

    FILE *fp = fopen(mime_path, "r");
    if (!fp) {
        strncpy(mime, "image/png", mime_size - 1);
        mime[mime_size - 1] = '\0';
        return 0;
    }

    if (!fgets(mime, mime_size, fp)) {
        strncpy(mime, "image/png", mime_size - 1);
        mime[mime_size - 1] = '\0';
    }
    fclose(fp);

    int len = strlen(mime);
    while (len > 0 && (mime[len - 1] == '\n' || mime[len - 1] == '\r'))
        mime[--len] = '\0';

    return 0;
}

int avatar_exists(const char *username) {
    if (!username) return 0;

    char path[256];
    build_path(username, path, sizeof(path));

    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

int avatar_delete(const char *username) {
    if (!username) return -1;

    char path[256];
    build_path(username, path, sizeof(path));
    unlink(path);

    char mime_path[256];
    build_mime_path(username, mime_path, sizeof(mime_path));
    unlink(mime_path);

    return 0;
}