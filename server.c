/*
 * Web server kecil yang menyambungkan tampilan Figma (folder web/) dengan logika booking.c.
 * booking.c dipakai apa adanya: printf-nya ditangkap supaya pesan Error/Sukses bisa dikirim ke browser.
 * Kompilasi: gcc server.c -o booking_web.exe -lws2_32
 */
#ifdef _WIN32
#define _CRT_RAND_S
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
#define closesocket close
#define _strnicmp strncasecmp
#endif
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------- penangkap output ---------- */
static char out_buf[512 * 1024];
static size_t out_len = 0;
static int capture_printf(const char *fmt, ...) {
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(out_buf + out_len, sizeof out_buf - out_len, fmt, ap);
    va_end(ap);
    if (n > 0) out_len += (size_t)n < sizeof out_buf - out_len ? (size_t)n : sizeof out_buf - out_len - 1;
    return n;
}
static void capture_reset(void) { out_len = 0; out_buf[0] = '\0'; }

#define printf capture_printf
#define main console_main
#include "booking.c"
#undef main
#undef printf

/* ---------- JSON ---------- */
static char js[1024 * 1024];
static size_t js_len = 0;
static void j_raw(const char *fmt, ...) {
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(js + js_len, sizeof js - js_len, fmt, ap);
    va_end(ap);
    if (n > 0) js_len += (size_t)n < sizeof js - js_len ? (size_t)n : sizeof js - js_len - 1;
}
static void j_str(const char *s) {
    j_raw("\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') j_raw("\\%c", c);
        else if (c < 32) j_raw("\\u%04x", c);
        else j_raw("%c", c);
    }
    j_raw("\"");
}
static void j_field(const char *key, const char *val) { j_raw("\"%s\":", key); j_str(val); j_raw(","); }
/* hapus koma terakhir sebelum menutup objek/array */
static void j_close(char c) {
    if (js_len && js[js_len - 1] == ',') js_len--;
    j_raw("%c,", c);
}

/* Ambil baris "Error: ..." / "Sukses..." dari output booking.c */
static int result_from_output(void) {
    const char *err = strstr(out_buf, "Error:");
    const char *ok = strstr(out_buf, "Sukses");
    const char *p = err ? err : ok;
    char msg[200] = "";
    if (p) snprintf(msg, sizeof msg, "%.*s", (int)strcspn(p, "\n"), p);
    j_raw("\"ok\":%s,", err ? "false" : "true");
    j_field("message", msg);
    return err == NULL;
}
static void j_error(const char *msg) { j_raw("\"ok\":false,"); j_field("message", msg); }

static void j_booking(const Booking *b) {
    User *u = find_user(b->userId);
    Facility *f = find_facility(b->facilityId);
    j_raw("{");
    j_field("id", b->id);
    j_field("userId", b->userId);
    j_field("userName", u ? u->name : "");
    j_field("facilityId", b->facilityId);
    j_field("facilityName", f ? f->name : b->facilityId);
    j_field("date", b->date);
    j_raw("\"slot\":%d,", b->slot);
    j_field("purpose", b->purpose);
    j_field("status", b->status);
    j_field("cancelReason", b->cancelReason);
    j_raw("\"canCancel\":%s", !strcmp(b->status, ST_CONFIRMED) &&
          time(NULL) < slot_start(b->date, b->slot) ? "true" : "false");
    j_raw("},");
}
/* Urutan & filter booking mengikuti baris yang dicetak booking.c ("BK00001 | ...") */
static void j_bookings_from_output(const char *key) {
    const char *p = out_buf;
    j_raw("\"%s\":[", key);
    while (p && *p) {
        if (!strncmp(p, "BK", 2)) {
            char id[12];
            Booking *b;
            snprintf(id, sizeof id, "%.*s", (int)strcspn(p, " \n"), p);
            b = get_booking(id);
            if (b) j_booking(b);
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    j_close(']');
}

/* ---------- parameter form ---------- */
static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 32;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
static void param(const char *body, const char *key, char *out, size_t size) {
    size_t klen = strlen(key), n = 0;
    const char *p = body;
    out[0] = '\0';
    while (p && *p) {
        if (!strncmp(p, key, klen) && p[klen] == '=') {
            for (p += klen + 1; *p && *p != '&' && n + 1 < size; p++) {
                if (*p == '+') out[n++] = ' ';
                else if (*p == '%' && hexval(p[1]) >= 0 && hexval(p[2]) >= 0) {
                    out[n++] = (char)(hexval(p[1]) * 16 + hexval(p[2])); p += 2;
                } else out[n++] = *p;
            }
            out[n] = '\0';
            return;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
}
static int param_int(const char *body, const char *key) {
    char b[16];
    param(body, key, b, sizeof b);
    return b[0] ? atoi(b) : -1;
}

/* ---------- sesi web ---------- */
#define WEB_SESSIONS 64
typedef struct { char token[33], userId[16]; time_t lastActive; } WebSession;
static WebSession web[WEB_SESSIONS];
static void new_token(char *out) {
    unsigned char r[16];
#ifdef _WIN32
    for (int i = 0; i < 4; i++) {
        unsigned int v;
        rand_s(&v);
        memcpy(r + i * 4, &v, 4);
    }
#else
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f || fread(r, 1, sizeof r, f) != sizeof r) { perror("urandom"); exit(1); }
    fclose(f);
#endif
    for (int i = 0; i < 16; i++) snprintf(out + i * 2, 3, "%02x", r[i]);
}
static WebSession *session_by_token(const char *token) {
    if (strlen(token) != 32) return NULL;
    for (int i = 0; i < WEB_SESSIONS; i++) {
        WebSession *s = &web[i];
        if (strcmp(s->token, token)) continue;
        if (difftime(time(NULL), s->lastActive) >= TIMEOUT_LIMIT * 60 ||
            strcmp(get_account_status(s->userId), "Active")) { s->token[0] = '\0'; return NULL; }
        s->lastActive = time(NULL);
        return s;
    }
    return NULL;
}

/* ---------- endpoint ---------- */
static void api_login(const char *body) {
    char id[48], pw[64];
    WebSession *s = &web[0];
    param(body, "id", id, sizeof id);
    param(body, "password", pw, sizeof pw);
    if (!id[0] || !pw[0]) { j_error("Error: Semua kolom harus diisi!"); return; }
    if (!account_exists(id) || strcmp(get_account_status(id), "Active") || !check_password(id, pw)) {
        j_error("Error: User ID atau password salah, atau akun tidak aktif!"); return;
    }
    for (int i = 0; i < WEB_SESSIONS; i++) {
        if (!web[i].token[0]) { s = &web[i]; break; }
        if (web[i].lastActive < s->lastActive) s = &web[i];
    }
    new_token(s->token);
    snprintf(s->userId, sizeof s->userId, "%s", id);
    s->lastActive = time(NULL);
    j_raw("\"ok\":true,");
    j_field("token", s->token);
}

static void api_state(const char *userId) {
    User *me = find_user(userId);
    char today[11];
    time_t now = time(NULL);
    strftime(today, sizeof today, "%Y-%m-%d", localtime(&now));
    auto_complete_bookings();
    j_raw("\"ok\":true,");
    j_field("today", today);
    j_raw("\"me\":{");
    j_field("id", me->id); j_field("name", me->name); j_field("role", me->role);
    j_close('}');
    j_raw("\"facilities\":[");
    for (int i = 0; i < facCount; i++) {
        Facility *f = &facilities[i];
        int open = 0;
        for (int s = OPEN_HOUR; s < CLOSE_HOUR; s++)
            if (!strcmp(compute_slot_status(f->id, today, s), "Available")) open++;
        j_raw("{");
        j_field("id", f->id); j_field("name", f->name); j_field("type", f->type);
        j_field("location", f->location); j_field("status", f->status);
        j_raw("\"capacity\":%d,\"openToday\":%d},", f->capacity, open);
    }
    j_close(']');
}

static void api_availability(const char *body) {
    char fid[12], date[16];
    param(body, "facility", fid, sizeof fid);
    param(body, "date", date, sizeof date);
    if (!facility_exists(fid)) { j_error("Error: Fasilitas tidak ditemukan."); return; }
    if (!valid_date(date)) { j_error("Error: Format tanggal harus YYYY-MM-DD."); return; }
    auto_complete_bookings();
    j_raw("\"ok\":true,\"slots\":[");
    for (int s = OPEN_HOUR; s < CLOSE_HOUR; s++) {
        j_raw("{\"slot\":%d,", s);
        j_field("status", compute_slot_status(fid, date, s));
        j_close('}');
    }
    j_close(']');
}

static void api_book(const char *userId, const char *body) {
    char fid[12], date[16], purpose[60];
    int before = bookCount;
    param(body, "facility", fid, sizeof fid);
    param(body, "date", date, sizeof date);
    param(body, "purpose", purpose, sizeof purpose);
    create_booking(userId, fid, date, param_int(body, "slot"), purpose);
    result_from_output();
    if (bookCount > before) { j_raw("\"booking\":"); j_booking(&bookings[bookCount - 1]); }
}

static void api_history(const char *userId, const char *body) {
    char st[12], from[16], to[16];
    param(body, "status", st, sizeof st);
    param(body, "from", from, sizeof from);
    param(body, "to", to, sizeof to);
    view_history(userId, st, from, to);
    result_from_output();
    j_bookings_from_output("bookings");
}

static void api_cancel(const char *userId, const char *body) {
    char id[12], reason[60];
    param(body, "id", id, sizeof id);
    param(body, "reason", reason, sizeof reason);
    cancel_booking(id, userId, reason);
    result_from_output();
}

static int require_admin(const char *userId) {
    if (!strcmp(get_user_role(userId), "Administrator")) return 1;
    j_error("Error: Hanya Administrator yang dapat mengakses.");
    return 0;
}

static void api_users(const char *userId) {
    if (!require_admin(userId)) return;
    j_raw("\"ok\":true,\"users\":[");
    for (int i = 0; i < userCount; i++) {
        User *u = &users[i];
        j_raw("{");
        j_field("id", u->id); j_field("name", u->name); j_field("role", u->role);
        j_field("email", u->email); j_field("phone", u->phone); j_field("unit", u->unit);
        j_field("status", u->status);
        j_close('}');
    }
    j_close(']');
}

static void api_user_save(const char *admin, const char *body) {
    char mode[12], id[48], name[48], role[16], email[48], phone[20], unit[32], status[12], pw[32];
    param(body, "mode", mode, sizeof mode);
    param(body, "id", id, sizeof id);
    param(body, "name", name, sizeof name);
    param(body, "role", role, sizeof role);
    param(body, "email", email, sizeof email);
    param(body, "phone", phone, sizeof phone);
    param(body, "unit", unit, sizeof unit);
    param(body, "status", status, sizeof status);
    param(body, "password", pw, sizeof pw);
    if (strlen(id) > 15) { j_error("Error: User ID maksimal 15 karakter!"); return; }
    manage_user_account(admin, mode, id, name, role, email, phone, unit, status, pw);
    result_from_output();
}

static void api_facility_save(const char *admin, const char *body) {
    char mode[12], id[48], name[40], type[20], loc[40], status[20];
    param(body, "mode", mode, sizeof mode);
    param(body, "id", id, sizeof id);
    param(body, "name", name, sizeof name);
    param(body, "type", type, sizeof type);
    param(body, "location", loc, sizeof loc);
    param(body, "status", status, sizeof status);
    if (strlen(id) > 11) { j_error("Error: Facility ID maksimal 11 karakter!"); return; }
    manage_facility(admin, mode, id, name, type, param_int(body, "capacity"), loc, status);
    result_from_output();
}

static void api_schedule(const char *admin) {
    if (!require_admin(admin)) return;
    j_raw("\"ok\":true,\"open\":%d,\"close\":%d,\"duration\":%d,\"closures\":[", schedOpen, schedClose, schedDuration);
    for (int i = 0; i < closureCount; i++) {
        j_raw("{");
        j_field("date", closures[i].date);
        j_field("facilityId", closures[i].facilityId);
        j_field("reason", closures[i].reason);
        j_close('}');
    }
    j_close(']');
}

static void api_schedule_save(const char *admin, const char *body) {
    char date[16], scope[12], reason[60];
    param(body, "date", date, sizeof date);
    param(body, "scope", scope, sizeof scope);
    param(body, "reason", reason, sizeof reason);
    manage_schedule(admin, param_int(body, "open"), param_int(body, "close"),
                    param_int(body, "duration"), date, scope, reason);
    if (result_from_output()) {
        int n = 0;
        for (const char *p = out_buf; (p = strstr(p, "Terdampak:")) != NULL; p++) n++;
        j_raw("\"affected\":%d,", n);
    }
}

static void api_records(const char *admin, const char *body) {
    char q[40];
    if (!require_admin(admin)) return;
    param(body, "q", q, sizeof q);
    manage_booking_records(admin, q, "", "", "", "");
    j_raw("\"ok\":true,");
    j_bookings_from_output("bookings");
}

static void api_record_action(const char *admin, const char *body) {
    char id[12], action[12], st[12], reason[60];
    if (!require_admin(admin)) return;
    param(body, "id", id, sizeof id);
    param(body, "action", action, sizeof action);
    param(body, "status", st, sizeof st);
    param(body, "reason", reason, sizeof reason);
    /* kriteria "\x01" tidak cocok dengan data apa pun, jadi hanya aksinya yang dijalankan */
    manage_booking_records(admin, "\x01", id, action, st, reason);
    result_from_output();
}

static void api_report_daily(const char *admin, const char *body) {
    char date[16], fac[12];
    param(body, "date", date, sizeof date);
    param(body, "facility", fac, sizeof fac);
    daily_report(admin, date, fac);
    if (!result_from_output()) return;
    j_raw("\"rows\":[");
    for (int i = 0; i < facCount; i++) {
        Facility *f = &facilities[i];
        if (fac[0] && strcmp(f->id, fac)) continue;
        j_raw("{");
        j_field("id", f->id); j_field("name", f->name);
        j_raw("\"confirmed\":%d,\"cancelled\":%d,\"completed\":%d},",
              count_bookings(f->id, date, ST_CONFIRMED),
              count_bookings(f->id, date, ST_CANCELLED),
              count_bookings(f->id, date, ST_COMPLETED));
    }
    j_close(']');
}

static void line_value(const char *label, const char *key) {
    char v[64] = "-";
    const char *p = strstr(out_buf, label);
    if (p) { p += strlen(label); snprintf(v, sizeof v, "%.*s", (int)strcspn(p, "\n"), p); }
    j_field(key, v);
}

static void api_report_monthly(const char *admin, const char *body) {
    char fac[12];
    int month = param_int(body, "month"), year = param_int(body, "year"), days = param_int(body, "days");
    param(body, "facility", fac, sizeof fac);
    if (days > 31) { j_error("Error: Jumlah hari operasional tidak valid."); return; }
    monthly_report(admin, month, year, fac, days);
    if (!result_from_output()) return;
    line_value("Fasilitas tersibuk: ", "busiestFacility");
    line_value("Slot tersibuk: ", "busiestSlot");
    j_raw("\"available\":%d,\"rows\":[", SLOT_COUNT * days);
    for (int i = 0; i < facCount; i++) {
        Facility *f = &facilities[i];
        if (fac[0] && strcmp(f->id, fac)) continue;
        j_raw("{");
        j_field("id", f->id); j_field("name", f->name);
        j_raw("\"booked\":%d,\"cancelled\":%d},",
              count_bookings_month(f->id, month, year, ST_CONFIRMED, ST_COMPLETED),
              count_bookings_month(f->id, month, year, ST_CANCELLED, NULL));
    }
    j_close(']');
}

static void handle_api(const char *name, const char *token, const char *body) {
    WebSession *s;
    const char *uid;
    capture_reset();
    js_len = 0;
    j_raw("{");
    if (!strcmp(name, "login")) api_login(body);
    else if (!(s = session_by_token(token))) {
        j_raw("\"expired\":true,");
        j_error("Sesi berakhir, silakan login lagi.");
    } else {
        uid = s->userId;
        if (!strcmp(name, "logout")) { s->token[0] = '\0'; j_raw("\"ok\":true,"); }
        else if (!strcmp(name, "state")) api_state(uid);
        else if (!strcmp(name, "availability")) api_availability(body);
        else if (!strcmp(name, "book")) api_book(uid, body);
        else if (!strcmp(name, "history")) api_history(uid, body);
        else if (!strcmp(name, "cancel")) api_cancel(uid, body);
        else if (!strcmp(name, "users")) api_users(uid);
        else if (!strcmp(name, "user_save")) api_user_save(uid, body);
        else if (!strcmp(name, "facility_save")) api_facility_save(uid, body);
        else if (!strcmp(name, "schedule")) api_schedule(uid);
        else if (!strcmp(name, "schedule_save")) api_schedule_save(uid, body);
        else if (!strcmp(name, "records")) api_records(uid, body);
        else if (!strcmp(name, "record_action")) api_record_action(uid, body);
        else if (!strcmp(name, "report_daily")) api_report_daily(uid, body);
        else if (!strcmp(name, "report_monthly")) api_report_monthly(uid, body);
        else j_error("Error: Endpoint tidak dikenal.");
    }
    j_close('}');
    js_len--; /* buang koma penutup */
}

/* ---------- data contoh sesuai desain Figma ---------- */
static void demo_user(const char *id, const char *name, const char *role, const char *pw,
                      const char *email, const char *phone, const char *unit, const char *status) {
    User *u;
    add_seed_user(id, name, role, pw);
    u = &users[userCount - 1];
    snprintf(u->email, sizeof u->email, "%s", email);
    snprintf(u->phone, sizeof u->phone, "%s", phone);
    snprintf(u->unit, sizeof u->unit, "%s", unit);
    snprintf(u->status, sizeof u->status, "%s", status);
}
static void demo_booking(const char *userId, const char *fac, int dayOffset, int slot,
                         const char *purpose, const char *status) {
    Booking *b = &bookings[bookCount++];
    time_t t = time(NULL) + (time_t)dayOffset * 86400;
    memset(b, 0, sizeof *b);
    snprintf(b->id, sizeof b->id, "BK%05d", nextBookingNo++);
    snprintf(b->userId, sizeof b->userId, "%s", userId);
    snprintf(b->facilityId, sizeof b->facilityId, "%s", fac);
    strftime(b->date, sizeof b->date, "%Y-%m-%d", localtime(&t));
    snprintf(b->purpose, sizeof b->purpose, "%s", purpose);
    snprintf(b->status, sizeof b->status, "%s", status);
    b->slot = slot;
}
static void seed_demo(void) {
    seed_data();
    demo_user("2602145890", "Raka Pratama", "Student", "pass123", "raka.pratama@binus.ac.id", "081234567890", "Computer Science", "Active");
    demo_user("D6412", "Dr. Nadia Kusuma", "Lecturer", "pass123", "nadia.kusuma@binus.ac.id", "081298765432", "Visual Comm. Design", "Active");
    demo_user("STF089", "Bagus Santoso", "Staff", "pass123", "bagus.santoso@binus.edu", "081355443322", "Student Services", "Inactive");
    demo_user("ADM001", "Hendra Wijaya", "Administrator", "admin123", "hendra.wijaya@binus.edu", "081122334455", "Building & Facilities", "Active");
    demo_booking("2602145890", "F01", -5, 16, "UKM Futsal Practice", ST_COMPLETED);
    demo_booking("2602145890", "F03", -3, 10, "Doubles Friendly Match", ST_COMPLETED);
    demo_booking("2602145890", "F03", -2, 9, "Morning Singles Practice", ST_CANCELLED);
    demo_booking("2602145890", "F02", 1, 16, "Faculty Basketball Scrimmage", ST_CONFIRMED);
    demo_booking("2602145890", "F01", 3, 17, "HIMTI Friendly Match", ST_CONFIRMED);
    demo_booking("D6412", "F02", 0, 14, "Lecturer Game", ST_CONFIRMED);
    demo_booking("staff1", "F01", 1, 8, "Staff Morning Futsal", ST_CONFIRMED);
}

/* ---------- HTTP ---------- */
static int public_mode = 0;
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif
static void send_all(SOCKET c, const char *p, size_t n) {
    while (n) {
        int k = send(c, p, (int)n, SEND_FLAGS);
        if (k <= 0) return;
        p += k; n -= (size_t)k;
    }
}
static void respond(SOCKET c, const char *status, const char *type, const char *body, size_t len) {
    char head[256];
    int n = snprintf(head, sizeof head,
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nCache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n", status, type, (unsigned)len);
    send_all(c, head, (size_t)n);
    send_all(c, body, len);
}
static void send_file(SOCKET c, const char *path, const char *type) {
    static char data[2 * 1024 * 1024];
    FILE *f = fopen(path, "rb");
    size_t n;
    if (!f) { respond(c, "404 Not Found", "text/plain", "404", 3); return; }
    n = fread(data, 1, sizeof data, f);
    fclose(f);
    respond(c, "200 OK", type, data, n);
}
static const char *header(const char *req, const char *name) {
    size_t n = strlen(name);
    for (const char *p = strstr(req, "\r\n"); p; p = strstr(p + 2, "\r\n"))
        if (!_strnicmp(p + 2, name, n) && p[2 + n] == ':') {
            p += 3 + n;
            while (*p == ' ') p++;
            return p;
        }
    return NULL;
}
/* 1 = request sudah diproses, 0 = tunggu data berikutnya */
static int handle_request(SOCKET c, char *req, size_t len) {
    char method[8] = "", path[128] = "", token[40] = "";
    char *body = strstr(req, "\r\n\r\n");
    const char *h;
    if (!body) return 0;
    body += 4;
    h = header(req, "Content-Length");
    if (h && len - (size_t)(body - req) < (size_t)atoi(h)) return 0;
    sscanf(req, "%7s %127s", method, path);
    /* mode lokal hanya menerima akses lewat alamat lokal */
    h = header(req, "Host");
    if (!public_mode && (!h || (strncmp(h, "localhost", 9) && strncmp(h, "127.0.0.1", 9)))) {
        respond(c, "403 Forbidden", "text/plain", "403", 3);
        return 1;
    }
    if (!strcmp(method, "POST") && !strncmp(path, "/api/", 5)) {
        h = header(req, "X-Token");
        if (h) snprintf(token, sizeof token, "%.*s", (int)strcspn(h, "\r\n"), h);
        handle_api(path + 5, token, body);
        respond(c, "200 OK", "application/json; charset=utf-8", js, js_len);
    } else if (!strcmp(path, "/")) send_file(c, "web/index.html", "text/html; charset=utf-8");
    else if (!strcmp(path, "/app.js")) send_file(c, "web/app.js", "text/javascript; charset=utf-8");
    else if (!strcmp(path, "/style.css")) send_file(c, "web/style.css", "text/css; charset=utf-8");
    else if (!strcmp(path, "/court.png")) send_file(c, "web/court.png", "image/png");
    else respond(c, "404 Not Found", "text/plain", "404", 3);
    return 1;
}

#define CONNS 32
#define REQ_MAX 16384
int main(int argc, char **argv) {
    static struct { SOCKET s; size_t len; time_t since; char buf[REQ_MAX]; } conn[CONNS];
    const char *env = getenv("PORT");
    int port = env ? atoi(env) : argc > 1 ? atoi(argv[1]) : 8080;
    SOCKET ls;
    struct sockaddr_in addr;

    seed_demo();
    for (int i = 0; i < CONNS; i++) conn[i].s = INVALID_SOCKET;
    public_mode = env != NULL;
#ifdef _WIN32
    { WSADATA wsa; if (WSAStartup(MAKEWORD(2, 2), &wsa)) return 1; }
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    ls = socket(AF_INET, SOCK_STREAM, 0);
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(public_mode ? INADDR_ANY : INADDR_LOOPBACK);
    addr.sin_port = htons((unsigned short)port);
    if (bind(ls, (struct sockaddr *)&addr, sizeof addr) || listen(ls, 16)) {
        fprintf(stderr, "Port %d tidak bisa dipakai. Coba: booking_web.exe 8090\n", port);
        return 1;
    }
    printf("Buka http://localhost:%d  (Ctrl+C untuk berhenti)\n", port);
    fflush(stdout);

    for (;;) {
        fd_set rd;
        struct timeval tv = {1, 0};
        FD_ZERO(&rd);
        FD_SET(ls, &rd);
        for (int i = 0; i < CONNS; i++) if (conn[i].s != INVALID_SOCKET) FD_SET(conn[i].s, &rd);
        SOCKET top = ls;
        for (int i = 0; i < CONNS; i++) if (conn[i].s != INVALID_SOCKET && conn[i].s > top) top = conn[i].s;
        if (select((int)top + 1, &rd, NULL, NULL, &tv) == SOCKET_ERROR) break;
        if (FD_ISSET(ls, &rd)) {
            SOCKET c = accept(ls, NULL, NULL);
            int i = 0;
            while (i < CONNS && conn[i].s != INVALID_SOCKET) i++;
            if (i == CONNS) closesocket(c);
            else {
#ifdef _WIN32
                DWORD limit = 5000;
#else
                struct timeval limit = {5, 0};
#endif
                setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, (const char *)&limit, sizeof limit);
                conn[i].s = c; conn[i].len = 0; conn[i].since = time(NULL);
            }
        }
        for (int i = 0; i < CONNS; i++) {
            int done = 0;
            if (conn[i].s == INVALID_SOCKET) continue;
            if (FD_ISSET(conn[i].s, &rd)) {
                int k = recv(conn[i].s, conn[i].buf + conn[i].len, (int)(REQ_MAX - 1 - conn[i].len), 0);
                if (k <= 0) done = 1;
                else {
                    conn[i].len += (size_t)k;
                    conn[i].buf[conn[i].len] = '\0';
                    done = handle_request(conn[i].s, conn[i].buf, conn[i].len) || conn[i].len >= REQ_MAX - 1;
                }
            } else if (difftime(time(NULL), conn[i].since) > 30) done = 1;
            if (done) { closesocket(conn[i].s); conn[i].s = INVALID_SOCKET; }
        }
    }
    return 0;
}
