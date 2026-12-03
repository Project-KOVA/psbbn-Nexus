/* SPDX-License-Identifier: MIT */
#ifndef NETLINK_FAVORITES_H
#define NETLINK_FAVORITES_H
#define FAVORITE_LIMIT 512
typedef struct { unsigned count, keys[FAVORITE_LIMIT]; } Favorites;
int favorites_load(Favorites *list);
typedef struct { unsigned key; int add; } FavoriteChange;
int favorites_save(const FavoriteChange *changes, unsigned count, Favorites *list);
int favorites_contains(const Favorites *list, unsigned key);
#endif
