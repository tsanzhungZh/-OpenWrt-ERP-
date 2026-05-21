#ifndef AVATAR_H
#define AVATAR_H

#define AVATAR_DIR "/etc/app_data/avatars"
#define AVATAR_MAX_SIZE (512 * 1024)

void avatar_init(void);

int avatar_save(const char *username, const char *mime, const unsigned char *data, int size);
int avatar_load(const char *username, unsigned char *buf, int buf_size);
int avatar_get_size(const char *username);
int avatar_get_mime(const char *username, char *mime, int mime_size);
int avatar_exists(const char *username);
int avatar_delete(const char *username);

#endif