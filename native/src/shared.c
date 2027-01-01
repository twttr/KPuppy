/* See shared.h. The code's digits are few, so they're never what anything is encrypted with: the two devices agree on a key by SPAKE2
 * (RFC 9382, P-256), in which who listens learns nothing to try codes on, and who takes part, the server too, has one guess. */
#include "shared.h"
#include "cinema.h"
#include "disk.h"
#include "json.h"
#include "log.h"

#include <openssl/bn.h>
#include <openssl/crypto.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/obj_mac.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef KPUPPY_SHARED
#define KPUPPY_SHARED "" /* the server's address; without one there's nothing of this in the app */
#endif
enum { KEY = 32, POINT = 65, NONCE = 12, MARK = 16, SLOT = 3, SECRET = 5, VALID_MS = 5 * 60000 };
typedef unsigned char Byte;

static const Cinema *const cinemas[] = { &kinopub, &vokino };
static char base[200] = KPUPPY_SHARED, file[600];
static SDL_mutex *lock; /* S; the cinemas' own locks are taken under it, never the other way round */
static SDL_mutex *busy; /* one talk with the server at a time */
static struct {
    int on;
    Byte key[KEY];
    int version[2]; /* of the record that's here, 0: there's none */
    int late[2];    /* the server hasn't got it yet */
} S;

static int index_of(const Cinema *c) { return c == &vokino; }

/* ---- bytes ---- */

static void to_hex(char *out, const Byte *in, size_t n) { for (size_t i = 0; i < n; i++) sprintf(out + 2 * i, "%02x", in[i]); out[2 * n] = 0; }

/* How many bytes; -1: it isn't hex, or has no room. */
static int from_hex(Byte *out, size_t cap, const char *in)
{
    size_t n = strlen(in) / 2;
    if (strlen(in) % 2 || n > cap || strspn(in, "0123456789abcdef") != 2 * n) return -1;
    for (size_t i = 0; i < n; i++) {
        unsigned v;
        sscanf(in + 2 * i, "%2x", &v);
        out[i] = (Byte)v;
    }
    return (int)n;
}

/* Another key out of one, for that use. */
static void derive(Byte out[KEY], const Byte key[KEY], const char *use)
{
    unsigned n = KEY;
    HMAC(EVP_sha256(), key, KEY, (const Byte *)use, strlen(use), out, &n);
}

/* AES-256-GCM, in hex: nonce, text, mark. place: where it belongs, so it can't be passed off as another. malloc'd; NULL: it failed. */
static char *seal(const Byte key[KEY], const char *place, const char *text)
{
    int n = (int)strlen(text), k = 0, ok;
    Byte *b = malloc((size_t)n + NONCE + MARK);
    char *out = malloc(2 * ((size_t)n + NONCE + MARK) + 1);
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
    ok = b && out && c && RAND_bytes(b, NONCE) == 1 && EVP_EncryptInit_ex(c, EVP_aes_256_gcm(), NULL, key, b) == 1 && EVP_EncryptUpdate(c, NULL, &k, (const Byte *)place, (int)strlen(place)) == 1
      && EVP_EncryptUpdate(c, b + NONCE, &k, (const Byte *)text, n) == 1 && EVP_EncryptFinal_ex(c, b + NONCE + n, &k) == 1
      && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, MARK, b + NONCE + n) == 1;
    if (ok) to_hex(out, b, (size_t)n + NONCE + MARK);
    else free(out), out = NULL;
    EVP_CIPHER_CTX_free(c);
    free(b);
    return out;
}

/* The text, malloc'd; NULL: it isn't of that key and place. */
static char *unseal(const Byte key[KEY], const char *place, const char *sealed)
{
    size_t cap = strlen(sealed) / 2;
    Byte *b = malloc(cap + 1);
    char *out = malloc(cap + 1);
    int n = b ? from_hex(b, cap, sealed) - NONCE - MARK : -1, k = 0, ok;
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
    ok = n >= 0 && out && c && EVP_DecryptInit_ex(c, EVP_aes_256_gcm(), NULL, key, b) == 1 && EVP_DecryptUpdate(c, NULL, &k, (const Byte *)place, (int)strlen(place)) == 1
      && EVP_DecryptUpdate(c, (Byte *)out, &k, b + NONCE, n) == 1 && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, MARK, b + NONCE + n) == 1
      && EVP_DecryptFinal_ex(c, (Byte *)out + n, &k) == 1;
    if (ok) out[n] = 0;
    else free(out), out = NULL;
    EVP_CIPHER_CTX_free(c);
    free(b);
    return out;
}

/* ---- what's kept here ---- */

/* Under lock. */
static void save(void)
{
    char key[2 * KEY + 1];
    to_hex(key, S.key, KEY);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "key", key);
    cJSON_AddItemToObject(o, "version", cJSON_CreateIntArray(S.version, 2));
    cJSON_AddItemToObject(o, "late", cJSON_CreateIntArray(S.late, 2));
    char *text = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!keep_file(file, text)) say("shared sign-in: it could not be saved");
    free(text);
}

void shared_init(const char *data_dir)
{
    lock = SDL_CreateMutex();
    busy = SDL_CreateMutex();
    const char *other = getenv("KPUPPY_SHARED"); /* (a stand-in, on a computer) */
    if (other) snprintf(base, sizeof base, "%s", other);
    snprintf(file, sizeof file, "%s/shared.json", data_dir);
    char text[500] = "";
    FILE *f = base[0] ? fopen(file, "r") : NULL;
    if (f) {
        text[fread(text, 1, sizeof text - 1, f)] = 0;
        fclose(f);
    }
    memset(&S, 0, sizeof S);
    cJSON *o = cJSON_Parse(text);
    S.on = from_hex(S.key, KEY, str(o, "key")) == KEY;
    for (int i = 0; i < 2; i++) {
        const cJSON *v = cJSON_GetArrayItem(at(o, "version"), i), *l = cJSON_GetArrayItem(at(o, "late"), i);
        S.version[i] = cJSON_IsNumber(v) ? (int)v->valuedouble : 0;
        S.late[i] = truth(l);
    }
    cJSON_Delete(o);
}

int shared_there(void) { return base[0] != 0; }

int shared_on(void)
{
    SDL_LockMutex(lock);
    int on = S.on;
    SDL_UnlockMutex(lock);
    return on;
}

void shared_off(void)
{
    SDL_LockMutex(lock);
    memset(&S, 0, sizeof S);
    unlink(file);
    SDL_UnlockMutex(lock);
}

/* ---- the records: a cinema's sign-in each ---- */

/* The key as it is now, and what follows from it for a cinema. 0: nothing is shared. */
typedef struct { Byte key[KEY], with[KEY]; char id[2 * KEY + 1]; int version, late; } Record;
static int record_of(const Cinema *c, Record *r)
{
    char use[20];
    Byte id[KEY];
    int i = index_of(c);
    SDL_LockMutex(lock);
    int on = S.on;
    memcpy(r->key, S.key, KEY);
    r->version = S.version[i];
    r->late = S.late[i];
    SDL_UnlockMutex(lock);
    snprintf(use, sizeof use, "record %d", i);
    derive(id, r->key, use);
    to_hex(r->id, id, KEY);
    derive(r->with, r->key, "seal");
    return on;
}

/* What's known of the record now; text: a sign-in to take with it. 0: meanwhile this device has left. */
static int learn(const Cinema *c, const Record *r, int version, int late, const char *text)
{
    int i = index_of(c);
    SDL_LockMutex(lock);
    int same = S.on && !CRYPTO_memcmp(S.key, r->key, KEY);
    if (same && (S.version[i] != version || S.late[i] != late)) {
        S.version[i] = version;
        S.late[i] = late;
        save();
    }
    if (same && text) c->take(text);
    SDL_UnlockMutex(lock);
    return same;
}

static Reply ask(const char *kind, const char *name, const char *post)
{
    char url[400];
    snprintf(url, sizeof url, "%s/%s%s", base, kind, name);
    return http(url, post, NULL);
}

/* The record in an answer is taken. 1: it's here now. */
static int take(const Cinema *c, const Record *r, const Reply *a)
{
    cJSON *o = a->body ? cJSON_Parse(a->body) : NULL;
    char *text = unseal(r->with, r->id, str(o, "data"));
    int version = (int)num(o, "v"), ok = text && version > 0 && learn(c, r, version, 0, text);
    if (!text) say("shared sign-in: %s's record can't be read", c->name);
    else if (ok) say("shared sign-in: %s's taken, version %d", c->name, version);
    free(text);
    cJSON_Delete(o);
    return ok;
}

/* The server has nothing of this key any more. 410: another device has deleted it, so what's signed in here goes as well, and no place in an
 * account with it: that's the other device's. 404: nobody had asked for so long; this device goes on by itself. */
static void ended(int status)
{
    say("shared sign-in: it's over, status %d", status);
    shared_off();
    for (int i = 0; i < 2 && status == 410; i++) cinemas[i]->sign_out();
}

/* Under busy. 1: the server has it, or what it has is here; 0: it doesn't answer. */
static int tell(const Cinema *c)
{
    Record r;
    char *text = record_of(c, &r) ? c->keep() : NULL;
    if (!text) return 1;
    char *sealed = seal(r.with, r.id, text);
    free(text);
    if (!sealed) return 0;
    size_t cap = strlen(sealed) + 60;
    char *post = malloc(cap);
    int done = 0;
    if (post) {
        snprintf(post, cap, "{\"v\":%d,\"data\":\"%s\"}", r.version, sealed);
        Reply a = ask("r/", r.id, post);
        say("shared sign-in: %s's told, status %d", c->name, a.status);
        if (a.status == 200) done = learn(c, &r, r.version + 1, 0, NULL);
        else if (a.status == 409) done = take(c, &r, &a); /* another device's is newer */
        else if (a.status == 410 || a.status == 404) ended(a.status);
        else learn(c, &r, r.version, 1, NULL);
        free(a.body);
    }
    free(post);
    free(sealed);
    return done;
}

/* Under busy. The status; fresh: what was newer is here. */
static int look(const Cinema *c, int *fresh)
{
    Record r;
    *fresh = 0;
    if (!record_of(c, &r)) return 0;
    Reply a = ask("r/", r.id, NULL);
    cJSON *o = a.status == 200 && a.body ? cJSON_Parse(a.body) : NULL;
    if (o && (int)num(o, "v") > r.version) *fresh = take(c, &r, &a);
    else if (o && r.late) tell(c);
    else if (a.status == 410 || (a.status == 404 && r.version)) ended(a.status);
    else if (a.status == 404) tell(c); /* this cinema's first */
    cJSON_Delete(o);
    free(a.body);
    return a.status;
}

int shared_newer(const Cinema *c)
{
    int fresh = 0;
    if (!shared_on()) return 0;
    SDL_LockMutex(busy);
    look(c, &fresh);
    SDL_UnlockMutex(busy);
    return fresh;
}

void shared_tell(const Cinema *c)
{
    if (!shared_on()) return;
    SDL_LockMutex(busy);
    tell(c);
    SDL_UnlockMutex(busy);
}

void shared_refresh(Result *r)
{
    int fresh = 0;
    r->status = 204;
    SDL_LockMutex(busy);
    for (int i = 0; i < 2 && shared_on(); i++) {
        int one;
        if (look(cinemas[i], &one) == 410) r->status = 410;
        fresh += one;
    }
    SDL_UnlockMutex(busy);
    if (r->status != 410 && fresh) r->status = 200;
}

void shared_remove(Result *r)
{
    Record of[2];
    char post[2 * sizeof of[0].id + 40];
    SDL_LockMutex(busy);
    int on = record_of(cinemas[0], &of[0]) && record_of(cinemas[1], &of[1]);
    snprintf(post, sizeof post, "{\"ids\":[\"%s\",\"%s\"]}", of[0].id, of[1].id);
    Reply a = on ? ask("d", "", post) : (Reply){ .status = 200 };
    r->status = a.status == 200 ? 200 : 0;
    if (on) say("shared sign-in: deleted, status %d", a.status);
    if (r->status == 200) shared_off();
    free(a.body);
    SDL_UnlockMutex(busy);
}

/* ---- SPAKE2 ---- */

/* The RFC's M and N: whose discrete logarithm nobody knows. */
static const char *const blinds[] = { "02886e2f97ace46e55ba9dd7242579f2993b64e16ef3dcab95afd497333d8fa12f", "03d8bbd6c639c62937b04d997f38c3770719c629d7014d49a24b4f98baa1292b49" };

/* side 0: who shows the code, 1: who has typed it. */
typedef struct { int side; EC_GROUP *g; BN_CTX *c; BIGNUM *w, *x; Byte mine[POINT]; } Talk;

static void talk_end(Talk *t)
{
    EC_GROUP_free(t->g);
    BN_CTX_free(t->c);
    BN_clear_free(t->w);
    BN_clear_free(t->x);
    memset(t, 0, sizeof *t);
}

static EC_POINT *blind(const Talk *t, int side)
{
    Byte b[33];
    EC_POINT *p = EC_POINT_new(t->g);
    if (p && from_hex(b, sizeof b, blinds[side]) == sizeof b && EC_POINT_oct2point(t->g, p, b, sizeof b, t->c) == 1) return p;
    EC_POINT_free(p);
    return NULL;
}

/* mine = x G + w M (or N) */
static int talk_begin(Talk *t, int side, const char *secret)
{
    Byte h[SHA512_DIGEST_LENGTH];
    char said[40];
    *t = (Talk){ .side = side, .g = EC_GROUP_new_by_curve_name(NID_X9_62_prime256v1), .c = BN_CTX_new(), .w = BN_new(), .x = BN_new() };
    if (!t->g || !t->c || !t->w || !t->x) return 0;
    const BIGNUM *order = EC_GROUP_get0_order(t->g);
    snprintf(said, sizeof said, "KPuppy's code %s", secret);
    SHA512((const Byte *)said, strlen(said), h);
    EC_POINT *m = blind(t, side), *p = EC_POINT_new(t->g);
    int ok = m && p && BN_bin2bn(h, sizeof h, t->w) && BN_mod(t->w, t->w, order, t->c) == 1;
    do ok = ok && BN_rand_range(t->x, order) == 1; while (ok && BN_is_zero(t->x));
    ok = ok && EC_POINT_mul(t->g, p, t->x, m, t->w, t->c) == 1 && EC_POINT_point2oct(t->g, p, POINT_CONVERSION_UNCOMPRESSED, t->mine, POINT, t->c) == POINT;
    EC_POINT_free(m);
    EC_POINT_free(p);
    return ok;
}

/* The key both have if the code was the same: of x (theirs - w N), and all that was said. 0: theirs is no point. */
static int talk_key(const Talk *t, const char *theirs_hex, Byte key[KEY])
{
    Byte theirs[POINT], k[POINT], w[KEY], all[3 * POINT + KEY];
    if (from_hex(theirs, POINT, theirs_hex) != POINT) return 0;
    EC_POINT *n = blind(t, !t->side), *p = EC_POINT_new(t->g), *q = EC_POINT_new(t->g);
    int ok = n && p && q && EC_POINT_oct2point(t->g, p, theirs, POINT, t->c) == 1 /* (it looks whether it's on the curve) */
          && EC_POINT_mul(t->g, q, NULL, n, t->w, t->c) == 1 && EC_POINT_invert(t->g, q, t->c) == 1 && EC_POINT_add(t->g, p, p, q, t->c) == 1
          && EC_POINT_mul(t->g, q, NULL, p, t->x, t->c) == 1 && !EC_POINT_is_at_infinity(t->g, q)
          && EC_POINT_point2oct(t->g, q, POINT_CONVERSION_UNCOMPRESSED, k, POINT, t->c) == POINT && BN_bn2binpad(t->w, w, KEY) == KEY;
    if (ok) {
        memcpy(all, t->side ? theirs : t->mine, POINT);
        memcpy(all + POINT, t->side ? t->mine : theirs, POINT);
        memcpy(all + 2 * POINT, k, POINT);
        memcpy(all + 3 * POINT, w, KEY);
        SHA256(all, sizeof all, key);
    }
    EC_POINT_free(n);
    EC_POINT_free(p);
    EC_POINT_free(q);
    return ok;
}

/* ---- letting another device in ---- */

static struct { Talk talk; char slot[SLOT + 1]; Uint32 since; } P; /* under busy */

void shared_begin(Result *r)
{
    char secret[SECRET + 1], mine[2 * POINT + 1], post[2 * POINT + 20];
    unsigned number;
    Byte key[KEY];
    SDL_LockMutex(busy);
    int there = 1;
    r->status = 0;
    for (int i = 0; i < 2 && shared_on(); i++) if (look(cinemas[i], &(int){ 0 }) == 410) r->status = 410;
    if (r->status) goto out;
    int fresh = !shared_on();
    if (RAND_bytes(key, KEY) != 1 || RAND_bytes((Byte *)&number, sizeof number) != 1) goto out;
    if (fresh) {
        SDL_LockMutex(lock);
        memset(&S, 0, sizeof S);
        memcpy(S.key, key, KEY);
        S.on = 1;
        save();
        SDL_UnlockMutex(lock);
    }
    for (int i = 0; i < 2 && fresh; i++) there &= tell(cinemas[i]);
    if (fresh && !there) {
        shared_off();
        goto out;
    }
    snprintf(secret, sizeof secret, "%05u", number % 100000);
    talk_end(&P.talk);
    if (!talk_begin(&P.talk, 0, secret)) goto out;
    to_hex(mine, P.talk.mine, POINT);
    snprintf(post, sizeof post, "{\"a\":\"%s\"}", mine);
    Reply a = ask("p", "", post);
    cJSON *o = a.status == 200 && a.body ? cJSON_Parse(a.body) : NULL;
    snprintf(P.slot, sizeof P.slot, "%s", str(o, "slot"));
    P.since = SDL_GetTicks();
    if (strlen(P.slot) == SLOT && (r->body = malloc(SLOT + SECRET + 1))) {
        sprintf(r->body, "%s%s", P.slot, secret);
        r->status = 200;
    }
    say("shared sign-in: a code for another device, status %d", a.status);
    cJSON_Delete(o);
    free(a.body);
out:
    SDL_UnlockMutex(busy);
}

void shared_meet(Result *r)
{
    char path[20], post[500];
    SDL_LockMutex(busy);
    snprintf(path, sizeof path, "%s", P.slot);
    Reply a = P.talk.g ? ask("p/", path, NULL) : (Reply){ .status = 404 };
    cJSON *o = a.status == 200 && a.body ? cJSON_Parse(a.body) : NULL;
    r->status = a.status == 404 || SDL_GetTicks() - P.since > VALID_MS ? 410 : 202;
    if (r->status == 202 && *str(o, "b")) {
        Byte key[KEY], use[KEY], said[KEY];
        char hex[2 * KEY + 1], *sealed = NULL;
        int right = talk_key(&P.talk, str(o, "b"), key);
        if (right) {
            derive(use, key, "typed");
            right = from_hex(said, KEY, str(o, "c")) == KEY && !CRYPTO_memcmp(use, said, KEY);
        }
        if (right) {
            SDL_LockMutex(lock);
            right = S.on;
            to_hex(hex, S.key, KEY);
            SDL_UnlockMutex(lock);
            derive(use, key, "key");
            if (right) sealed = seal(use, P.slot, hex);
        }
        snprintf(post, sizeof post, "{\"k\":\"%s\"}", sealed ? sealed : "");
        snprintf(path, sizeof path, "%s/k", P.slot);
        Reply b = ask("p/", path, post);
        r->status = b.status != 200 ? 0 : sealed ? 200 : 403;
        say("shared sign-in: another device came, status %d", r->status);
        free(b.body);
        free(sealed);
        OPENSSL_cleanse(hex, sizeof hex);
    }
    if (r->status != 202) talk_end(&P.talk);
    cJSON_Delete(o);
    free(a.body);
    SDL_UnlockMutex(busy);
}

/* The key out of the other device's hands. */
static int meet_as_second(const char *code, Byte got[KEY])
{
    Talk t = { 0 };
    Byte key[KEY], use[KEY];
    char slot[SLOT + 1], path[20], hex[2 * KEY + 1], mine[2 * POINT + 1], post[2 * POINT + 2 * KEY + 40];
    if (strlen(code) != SLOT + SECRET) return 404;
    snprintf(slot, sizeof slot, "%.3s", code);
    Reply a = ask("p/", slot, NULL);
    cJSON *o = a.status == 200 && a.body ? cJSON_Parse(a.body) : NULL;
    int status = a.status == 404 || a.status == 400 || *str(o, "b") ? 404 : o ? 200 : 0;
    if (status == 200 && (!talk_begin(&t, 1, code + SLOT) || !talk_key(&t, str(o, "a"), key))) status = 403;
    cJSON_Delete(o);
    free(a.body);
    if (status == 200) {
        derive(use, key, "typed");
        to_hex(hex, use, KEY);
        to_hex(mine, t.mine, POINT);
        snprintf(post, sizeof post, "{\"b\":\"%s\",\"c\":\"%s\"}", mine, hex);
        snprintf(path, sizeof path, "%s/b", slot);
        a = ask("p/", path, post);
        status = a.status == 200 ? 202 : a.status == 409 ? 404 : 0;
        free(a.body);
    }
    derive(use, key, "key");
    for (Uint32 since = SDL_GetTicks(); status == 202;) {
        SDL_Delay(1000);
        a = ask("p/", slot, NULL);
        o = a.status == 200 && a.body ? cJSON_Parse(a.body) : NULL;
        if (cJSON_IsString(at(o, "k"))) {
            char *text = unseal(use, slot, str(o, "k"));
            status = text && from_hex(got, KEY, text) == KEY ? 200 : 403;
            free(text);
        } else if (a.status == 404 || SDL_GetTicks() - since > 30000) status = a.status ? 404 : 0;
        cJSON_Delete(o);
        free(a.body);
    }
    talk_end(&t);
    return status;
}

void shared_join(Result *r)
{
    Byte key[KEY];
    Reply a[2];
    SDL_LockMutex(busy);
    r->status = meet_as_second(r->body ? r->body : "", key);
    if (r->status == 200) {
        SDL_LockMutex(lock);
        memset(&S, 0, sizeof S);
        memcpy(S.key, key, KEY);
        S.on = 1;
        SDL_UnlockMutex(lock);
        /* both are asked for before anything that's here goes */
        Record of[2];
        for (int i = 0; i < 2; i++) {
            record_of(cinemas[i], &of[i]);
            a[i] = ask("r/", of[i].id, NULL);
            if (a[i].status != 200 && a[i].status != 404) r->status = 0;
        }
        if (r->status == 200) {
            SDL_LockMutex(lock);
            save();
            SDL_UnlockMutex(lock);
        } else shared_off();
        for (int i = 0; i < 2; i++) {
            if (r->status == 200 && a[i].status == 200) {
                char *own = cinemas[i]->keep();
                if (own) { /* this device had a place of its own in the account */
                    cinemas[i]->sign_out();
                    cinemas[i]->leave(&(Result){ 0 });
                }
                free(own);
                take(cinemas[i], &of[i], &a[i]);
            } else if (r->status == 200) tell(cinemas[i]);
            free(a[i].body);
        }
    }
    say("shared sign-in: with a code, status %d", r->status);
    SDL_UnlockMutex(busy);
}
