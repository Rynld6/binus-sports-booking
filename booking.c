#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define OPEN_HOUR 6
#define CLOSE_HOUR 19
#define SLOT_COUNT 13
#define TIMEOUT_LIMIT 15
#define MAX_USERS 100
#define MAX_FACILITIES 50
#define MAX_BOOKINGS 2000
#define MAX_CLOSURES 100
#define MAX_SESSIONS 50
#define ST_CONFIRMED "Confirmed"
#define ST_CANCELLED "Cancelled"
#define ST_COMPLETED "Completed"
typedef struct {
    char id[16], name[48], role[16], email[48], phone[20], unit[32], status[12];
    unsigned long pwHash;
} User;
typedef struct {
    char id[12], name[40], type[20], location[40], status[20];
    int capacity;
} Facility;
typedef struct {
    char id[12], userId[16], facilityId[12], date[11], purpose[60], status[12], cancelReason[60];
    int slot;
} Booking;
typedef struct {
    char date[11], facilityId[12];
    char reason[60];
} Closure;
typedef struct {
    int id, active;
    char userId[16];
    time_t lastActive;
} Session;
static User users[MAX_USERS]; static int userCount = 0;
static Facility facilities[MAX_FACILITIES]; static int facCount = 0;
static Booking bookings[MAX_BOOKINGS]; static int bookCount = 0;
static Closure closures[MAX_CLOSURES]; static int closureCount = 0;
static Session sessions[MAX_SESSIONS]; static int sessionCount = 0;
static int nextBookingNo = 1;
static int schedOpen = OPEN_HOUR, schedClose = CLOSE_HOUR, schedDuration = 1;
static void read_line(const char *prompt, char *buf, size_t size) {
    size_t n;
    printf("%s", prompt);
    if (!fgets(buf, (int)size, stdin)) { buf[0] = '\0'; return; }
    n = strlen(buf);
    if (n && buf[n - 1] == '\n') buf[n - 1] = '\0';
}
static int read_int(const char *prompt) {
    char b[32];
    read_line(prompt, b, sizeof b);
    return b[0] ? atoi(b) : -1;
}
static unsigned long hash(const char *s) {
    unsigned long h = 5381;
    while (*s) h = h * 33 + (unsigned char)*s++;
    return h;
}
static int in_list(const char *v, const char *list[], int n) {
    for (int i = 0; i < n; i++) if (strcmp(v, list[i]) == 0) return 1;
    return 0;
}
static int valid_date(const char *d) {
    int y, m, dd;
    if (strlen(d) != 10 || sscanf(d, "%d-%d-%d", &y, &m, &dd) != 3) return 0;
    return y >= 2000 && m >= 1 && m <= 12 && dd >= 1 && dd <= 31;
}
static time_t slot_start(const char *date, int slot) {
    struct tm t; int y, m, d;
    memset(&t, 0, sizeof t);
    sscanf(date, "%d-%d-%d", &y, &m, &d);
    t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d;
    t.tm_hour = slot; t.tm_isdst = -1;
    return mktime(&t);
}
static time_t slot_end(const char *date, int slot) { return slot_start(date, slot + 1); }
static time_t get_current_datetime(void) { return time(NULL); }
static int is_past(const char *date, int slot) { return get_current_datetime() >= slot_start(date, slot); }
static User *find_user(const char *id) {
    for (int i = 0; i < userCount; i++) if (strcmp(users[i].id, id) == 0) return &users[i];
    return NULL;
}
static Facility *find_facility(const char *id) {
    for (int i = 0; i < facCount; i++) if (strcmp(facilities[i].id, id) == 0) return &facilities[i];
    return NULL;
}
static Booking *get_booking(const char *id) {
    for (int i = 0; i < bookCount; i++) if (strcmp(bookings[i].id, id) == 0) return &bookings[i];
    return NULL;
}
static int account_exists(const char *id) { return find_user(id) != NULL; }
static const char *get_account_status(const char *id) { User *u = find_user(id); return u ? u->status : ""; }
static const char *get_user_role(const char *id) { User *u = find_user(id); return u ? u->role : ""; }
static int check_password(const char *id, const char *pw) {
    User *u = find_user(id); return u && u->pwHash == hash(pw);
}
static int facility_exists(const char *id) { return find_facility(id) != NULL; }
static const char *get_facility_status(const char *id) { Facility *f = find_facility(id); return f ? f->status : ""; }
static int has_active_booking(const char *facId, const char *date, int slot) {
    for (int i = 0; i < bookCount; i++)
        if (!strcmp(bookings[i].facilityId, facId) && !strcmp(bookings[i].date, date) &&
            bookings[i].slot == slot && !strcmp(bookings[i].status, ST_CONFIRMED)) return 1;
    return 0;
}
static int user_has_active_booking(const char *userId, const char *date, int slot) {
    for (int i = 0; i < bookCount; i++)
        if (!strcmp(bookings[i].userId, userId) && !strcmp(bookings[i].date, date) &&
            bookings[i].slot == slot && !strcmp(bookings[i].status, ST_CONFIRMED)) return 1;
    return 0;
}
static int create_session(const char *userId) {
    Session *s = (sessionCount < MAX_SESSIONS) ? &sessions[sessionCount++] : &sessions[0];
    s->id = sessionCount; s->active = 1; s->lastActive = time(NULL);
    strcpy(s->userId, userId);
    return s->id;
}
static Session *find_session(int id) {
    for (int i = 0; i < sessionCount; i++) if (sessions[i].id == id) return &sessions[i];
    return NULL;
}
static double get_idle_time(int sessionId) {
    Session *s = find_session(sessionId);
    return s ? difftime(time(NULL), s->lastActive) / 60.0 : 0;
}
static int logout(int sessionId, const char *trigger) {
    if (strcmp(trigger, "CLICK") == 0 ||
        (strcmp(trigger, "TIMEOUT") == 0 && get_idle_time(sessionId) >= TIMEOUT_LIMIT)) {
        Session *s = find_session(sessionId);
        if (s) { s->active = 0; s->userId[0] = '\0'; }
        printf("Anda telah keluar (logged out).\n");
        return 1;
    }
    return 0;
}
static void auto_complete_bookings(void);
static int is_facility_closed(const char *facId, const char *date) {
    for (int i = 0; i < closureCount; i++)
        if (!strcmp(closures[i].date, date) &&
            (closures[i].facilityId[0] == '\0' || !strcmp(closures[i].facilityId, facId))) return 1;
    return 0;
}
static const char *compute_slot_status(const char *facId, const char *date, int slot) {
    if (strcmp(get_facility_status(facId), "Active") != 0 ||
        is_facility_closed(facId, date) || is_past(date, slot)) return "Closed";
    if (has_active_booking(facId, date, slot)) return "Booked";
    return "Available";
}
static void check_availability(const char *facId, const char *date) {
    auto_complete_bookings();
    for (int slot = OPEN_HOUR; slot <= CLOSE_HOUR - 1; slot++)
        printf("%02d:00 - %02d:00 | %s\n", slot, slot + 1, compute_slot_status(facId, date, slot));
}
static void refresh_availability(const char *facId, const char *date) {
    printf("-- Availability terbaru %s | %s --\n", facId, date);
    for (int slot = OPEN_HOUR; slot <= CLOSE_HOUR - 1; slot++)
        printf("%02d:00 | %s\n", slot, compute_slot_status(facId, date, slot));
}
static void update_availability(const char *bookingId, const char *newStatus) {
    Booking *b = get_booking(bookingId);
    if (!b) return;
    if (!strcmp(newStatus, ST_CONFIRMED) || !strcmp(newStatus, ST_CANCELLED))
        refresh_availability(b->facilityId, b->date);
}
static void refresh_availability_range(const char *facId) {
    printf("Availability fasilitas %s dihitung ulang (non-Active tampil Closed).\n", facId);
}
static int valid_transition(const char *from, const char *to) {
    return !strcmp(from, ST_CONFIRMED) && (!strcmp(to, ST_CANCELLED) || !strcmp(to, ST_COMPLETED));
}
static void update_booking_status(const char *bookingId, const char *newStatus) {
    Booking *b = get_booking(bookingId);
    if (!b) { printf("Error: Booking tidak ditemukan.\n"); return; }
    if (!valid_transition(b->status, newStatus)) {
        printf("Error: Perubahan status tidak valid.\n");
    } else {
        strcpy(b->status, newStatus);
        update_availability(bookingId, newStatus);
    }
}
static void auto_complete_bookings(void) {
    for (int i = 0; i < bookCount; i++)
        if (!strcmp(bookings[i].status, ST_CONFIRMED) &&
            get_current_datetime() >= slot_end(bookings[i].date, bookings[i].slot))
            strcpy(bookings[i].status, ST_COMPLETED);
}
static void display_dashboard(const char *role, const char *userId);
static void verify_authentication(const char *userId, const char *password) {
    if (account_exists(userId) && !strcmp(get_account_status(userId), "Active") &&
        check_password(userId, password)) {
        char role[16];
        strcpy(role, get_user_role(userId));
        int sessionId = create_session(userId);
        printf("Login Berhasil! Role: %s\n", role);
        display_dashboard(role, userId);
        (void)sessionId;
    } else {
        printf("Error: User ID atau password salah, atau akun tidak aktif!\n");
    }
}
static void manage_user_account(const char *adminId, const char *mode, const char *userId,
        const char *fullName, const char *role, const char *email, const char *phone,
        const char *unit, const char *status, const char *initialPassword) {
    const char *roles[] = {"Student", "Lecturer", "Staff", "Administrator"};
    if (strcmp(get_user_role(adminId), "Administrator") != 0)
        printf("Error: Hanya Administrator yang dapat mengelola akun.\n");
    else if (!userId[0] || !fullName[0] || !role[0])
        printf("Error: Data wajib belum lengkap!\n");
    else if (!in_list(role, roles, 4))
        printf("Error: Role tidak valid!\n");
    else if (!strcmp(mode, "ADD") && account_exists(userId))
        printf("Error: User ID sudah terdaftar!\n");
    else if (!strcmp(mode, "ADD") && !initialPassword[0])
        printf("Error: Password awal wajib diisi untuk akun baru!\n");
    else if (!strcmp(mode, "UPDATE") && !account_exists(userId))
        printf("Error: User ID tidak ditemukan!\n");
    else if (strcmp(status, "Active") != 0 && strcmp(status, "Inactive") != 0)
        printf("Error: Status harus Active atau Inactive!\n");
    else {
        User *u;
        if (!strcmp(mode, "ADD")) {
            if (userCount >= MAX_USERS) { printf("Error: Kapasitas data penuh.\n"); return; }
            u = &users[userCount++];
            strncpy(u->id, userId, sizeof u->id - 1); u->id[sizeof u->id - 1] = '\0';
            u->pwHash = hash(initialPassword);
        } else {
            u = find_user(userId);
        }
        snprintf(u->name, sizeof u->name, "%s", fullName);
        snprintf(u->role, sizeof u->role, "%s", role);
        snprintf(u->email, sizeof u->email, "%s", email);
        snprintf(u->phone, sizeof u->phone, "%s", phone);
        snprintf(u->unit, sizeof u->unit, "%s", unit);
        snprintf(u->status, sizeof u->status, "%s", status);
        printf("Sukses: Data akun disimpan.\n");
    }
}
static void create_booking(const char *userId, const char *facId, const char *date,
        int timeSlot, const char *purpose) {
    const char *bookerRoles[] = {"Student", "Lecturer", "Staff"};
    if (!account_exists(userId) || strcmp(get_account_status(userId), "Active") != 0)
        printf("Error: Akun tidak terdaftar atau tidak aktif.\n");
    else if (!in_list(get_user_role(userId), bookerRoles, 3))
        printf("Error: Hanya Student, Lecturer, dan Staff yang dapat memesan.\n");
    else if (!valid_date(date))
        printf("Error: Format tanggal harus YYYY-MM-DD.\n");
    else if (timeSlot < OPEN_HOUR || timeSlot >= CLOSE_HOUR || is_past(date, timeSlot))
        printf("Error: Slot harus 06:00-19:00 dan belum lewat.\n");
    else if (!facility_exists(facId))
        printf("Error: Fasilitas tidak ditemukan.\n");
    else if (strcmp(get_facility_status(facId), "Active") != 0 || is_facility_closed(facId, date))
        printf("Error: Fasilitas ditutup / dalam pemeliharaan.\n");
    else if (has_active_booking(facId, date, timeSlot))
        printf("Error: Slot sudah dipesan pengguna lain.\n");
    else if (user_has_active_booking(userId, date, timeSlot))
        printf("Error: Anda sudah punya reservasi di jam yang sama.\n");
    else if (bookCount >= MAX_BOOKINGS)
        printf("Error: Kapasitas data booking penuh.\n");
    else {
        Booking *b = &bookings[bookCount++];
        snprintf(b->id, sizeof b->id, "BK%05d", nextBookingNo++);
        snprintf(b->userId, sizeof b->userId, "%s", userId);
        snprintf(b->facilityId, sizeof b->facilityId, "%s", facId);
        snprintf(b->date, sizeof b->date, "%s", date);
        snprintf(b->purpose, sizeof b->purpose, "%s", purpose);
        strcpy(b->status, ST_CONFIRMED);
        b->cancelReason[0] = '\0';
        b->slot = timeSlot;
        update_availability(b->id, ST_CONFIRMED);
        printf("Sukses! ID: %s | %s | %s | %d:00 | Confirmed\n", b->id, facId, date, timeSlot);
    }
}
static int cmp_hist(const void *a, const void *b) {
    const Booking *x = *(const Booking *const *)a, *y = *(const Booking *const *)b;
    int c = strcmp(y->date, x->date);
    return c ? c : y->slot - x->slot;
}
static void view_history(const char *userId, const char *statusFilter,
        const char *dateFrom, const char *dateTo) {
    Booking *list[MAX_BOOKINGS]; int n = 0;
    auto_complete_bookings();
    if (dateFrom[0] && dateTo[0] && strcmp(dateFrom, dateTo) > 0) {
        printf("Error: Tanggal awal tidak boleh melebihi tanggal akhir.\n");
        return;
    }
    for (int i = 0; i < bookCount; i++) {
        Booking *b = &bookings[i];
        if (strcmp(b->userId, userId) != 0) continue;
        if (statusFilter[0] && strcmp(b->status, statusFilter) != 0) continue;
        if (dateFrom[0] && strcmp(b->date, dateFrom) < 0) continue;
        if (dateTo[0] && strcmp(b->date, dateTo) > 0) continue;
        list[n++] = b;
    }
    qsort(list, n, sizeof list[0], cmp_hist);
    if (n == 0) { printf("Tidak ada booking yang ditemukan.\n"); return; }
    for (int i = 0; i < n; i++) {
        Facility *f = find_facility(list[i]->facilityId);
        printf("%s | %s | %s | %d:00 | %s\n", list[i]->id, f ? f->name : list[i]->facilityId,
               list[i]->date, list[i]->slot, list[i]->status);
    }
}
static void cancel_booking(const char *bookingId, const char *actorId, const char *reason) {
    Booking *b = get_booking(bookingId);
    if (!b)
        printf("Error: Booking tidak ditemukan.\n");
    else if (strcmp(b->userId, actorId) != 0 && strcmp(get_user_role(actorId), "Administrator") != 0)
        printf("Error: Anda tidak berhak membatalkan booking ini.\n");
    else if (strcmp(b->status, ST_CONFIRMED) != 0)
        printf("Error: Booking tidak aktif.\n");
    else if (get_current_datetime() >= slot_start(b->date, b->slot))
        printf("Error: Waktu bermain sudah dimulai.\n");
    else {
        strcpy(b->status, ST_CANCELLED);
        snprintf(b->cancelReason, sizeof b->cancelReason, "%s", reason);
        update_availability(bookingId, ST_CANCELLED);
        printf("Sukses: Booking dibatalkan.\n");
    }
}
static void manage_facility(const char *adminId, const char *mode, const char *facId,
        const char *name, const char *type, int capacity, const char *location, const char *status) {
    const char *sts[] = {"Active", "Inactive", "Under Maintenance"};
    if (strcmp(get_user_role(adminId), "Administrator") != 0)
        printf("Error: Hanya Administrator yang dapat mengelola fasilitas.\n");
    else if (!facId[0] || !name[0] || !type[0])
        printf("Error: Data wajib belum lengkap!\n");
    else if (!in_list(status, sts, 3) || capacity <= 0)
        printf("Error: Status atau kapasitas tidak valid!\n");
    else if (!strcmp(mode, "ADD") && facility_exists(facId))
        printf("Error: Facility ID sudah terdaftar!\n");
    else if (!strcmp(mode, "UPDATE") && !facility_exists(facId))
        printf("Error: Facility ID tidak ditemukan!\n");
    else {
        Facility *f;
        if (!strcmp(mode, "ADD")) {
            if (facCount >= MAX_FACILITIES) { printf("Error: Kapasitas data penuh.\n"); return; }
            f = &facilities[facCount++];
            snprintf(f->id, sizeof f->id, "%s", facId);
        } else f = find_facility(facId);
        snprintf(f->name, sizeof f->name, "%s", name);
        snprintf(f->type, sizeof f->type, "%s", type);
        snprintf(f->location, sizeof f->location, "%s", location);
        snprintf(f->status, sizeof f->status, "%s", status);
        f->capacity = capacity;
        refresh_availability_range(facId);
        printf("Sukses: Data fasilitas disimpan.\n");
    }
}
static void manage_schedule(const char *adminId, int openTime, int closeTime, int slotDuration,
        const char *closureDate, const char *facilityScope, const char *reason) {
    if (strcmp(get_user_role(adminId), "Administrator") != 0) {
        printf("Error: Hanya Administrator yang dapat mengatur jadwal.\n"); return;
    }
    if (openTime >= closeTime) {
        printf("Error: Jam buka harus lebih awal dari jam tutup.\n"); return;
    }
    if (slotDuration <= 0) {
        printf("Error: Durasi slot harus lebih dari 0.\n"); return;
    }
    int slotCount = (closeTime - openTime) / slotDuration;
    if (closureDate[0]) {
        const char *targetId;
        if (!valid_date(closureDate)) { printf("Error: Format tanggal harus YYYY-MM-DD.\n"); return; }
        if (strcmp(facilityScope, "ALL") != 0 && !facility_exists(facilityScope)) {
            printf("Error: Fasilitas tidak ditemukan.\n"); return;
        }
        if (closureCount >= MAX_CLOSURES) { printf("Error: Kapasitas data penuh.\n"); return; }
        targetId = strcmp(facilityScope, "ALL") == 0 ? "" : facilityScope;
        schedOpen = openTime; schedClose = closeTime; schedDuration = slotDuration;
        snprintf(closures[closureCount].date, sizeof closures[0].date, "%s", closureDate);
        snprintf(closures[closureCount].facilityId, sizeof closures[0].facilityId, "%s", targetId);
        snprintf(closures[closureCount].reason, sizeof closures[0].reason, "%s", reason);
        closureCount++;
        for (int i = 0; i < bookCount; i++) {
            Booking *b = &bookings[i];
            if (!strcmp(b->date, closureDate) && !strcmp(b->status, ST_CONFIRMED) &&
                (targetId[0] == '\0' || !strcmp(b->facilityId, targetId)))
                printf("Terdampak: %s | %s | %s | %d:00\n", b->id, b->userId, b->facilityId, b->slot);
        }
    } else {
        schedOpen = openTime; schedClose = closeTime; schedDuration = slotDuration;
    }
    printf("Sukses: Jadwal disimpan. Jumlah slot: %d\n", slotCount);
}
static void manage_booking_records(const char *adminId, const char *criteria,
        const char *bookingId, const char *action, const char *newStatus, const char *reason) {
    if (strcmp(get_user_role(adminId), "Administrator") != 0) {
        printf("Error: Hanya Administrator yang dapat mengelola catatan booking.\n"); return;
    }
    auto_complete_bookings();
    for (int i = 0; i < bookCount; i++) {
        Booking *b = &bookings[i];
        Facility *f = find_facility(b->facilityId);
        if (criteria[0] && !strstr(b->id, criteria) && !strstr(b->userId, criteria) &&
            !strstr(b->facilityId, criteria) && !strstr(b->date, criteria) && !strstr(b->status, criteria))
            continue;
        printf("%s | %s | %s | %s | %d:00 | %s\n", b->id, b->userId,
               f ? f->name : b->facilityId, b->date, b->slot, b->status);
    }
    if (!strcmp(action, "UPDATE"))
        update_booking_status(bookingId, newStatus);
    else if (!strcmp(action, "CANCEL"))
        cancel_booking(bookingId, adminId, reason);
}
static int count_bookings(const char *facId, const char *date, const char *status) {
    int c = 0;
    for (int i = 0; i < bookCount; i++)
        if (!strcmp(bookings[i].facilityId, facId) && !strcmp(bookings[i].date, date) &&
            !strcmp(bookings[i].status, status)) c++;
    return c;
}
static void daily_report(const char *adminId, const char *reportDate, const char *facilityFilter) {
    if (strcmp(get_user_role(adminId), "Administrator") != 0) {
        printf("Error: Akses laporan ditolak.\n"); return;
    }
    if (!valid_date(reportDate)) { printf("Error: Format tanggal harus YYYY-MM-DD.\n"); return; }
    auto_complete_bookings();
    printf("--- LAPORAN RESERVASI HARIAN: %s ---\n", reportDate);
    for (int i = 0; i < facCount; i++) {
        Facility *f = &facilities[i];
        if (facilityFilter[0] && strcmp(f->id, facilityFilter) != 0) continue;
        printf("%s | Confirmed: %d | Cancelled: %d | Completed: %d\n", f->name,
               count_bookings(f->id, reportDate, ST_CONFIRMED),
               count_bookings(f->id, reportDate, ST_CANCELLED),
               count_bookings(f->id, reportDate, ST_COMPLETED));
    }
    printf("Laporan siap diunduh (PDF / Excel).\n");
}
static int count_bookings_month(const char *facId, int month, int year, const char *s1, const char *s2) {
    char prefix[8]; int c = 0;
    snprintf(prefix, sizeof prefix, "%04d-%02d", year, month);
    for (int i = 0; i < bookCount; i++)
        if (!strcmp(bookings[i].facilityId, facId) && !strncmp(bookings[i].date, prefix, 7) &&
            (!strcmp(bookings[i].status, s1) || (s2 && !strcmp(bookings[i].status, s2)))) c++;
    return c;
}
static void monthly_report(const char *adminId, int month, int year,
        const char *facilityFilter, int operatingDays) {
    int availableHours, bestFacCount = -1, bestSlotCount = -1, bestSlot = -1;
    char bestFac[40] = "-"; char prefix[8]; int slotTotals[24] = {0};
    if (strcmp(get_user_role(adminId), "Administrator") != 0) {
        printf("Error: Akses laporan ditolak.\n"); return;
    }
    availableHours = SLOT_COUNT * operatingDays;
    if (availableHours <= 0) { printf("Error: Jumlah hari operasional tidak valid.\n"); return; }
    if (month < 1 || month > 12) { printf("Error: Bulan tidak valid.\n"); return; }
    auto_complete_bookings();
    printf("--- LAPORAN UTILISASI BULANAN ---\n");
    for (int i = 0; i < facCount; i++) {
        Facility *f = &facilities[i];
        int booked, cancelled; double util;
        if (facilityFilter[0] && strcmp(f->id, facilityFilter) != 0) continue;
        booked = count_bookings_month(f->id, month, year, ST_CONFIRMED, ST_COMPLETED);
        cancelled = count_bookings_month(f->id, month, year, ST_CANCELLED, NULL);
        util = (double)booked / availableHours * 100.0;
        printf("%s | Jam: %d | Utilisasi: %.2f%% | Batal: %d\n", f->name, booked, util, cancelled);
        if (booked > bestFacCount) { bestFacCount = booked; snprintf(bestFac, sizeof bestFac, "%s", f->name); }
    }
    snprintf(prefix, sizeof prefix, "%04d-%02d", year, month);
    for (int i = 0; i < bookCount; i++)
        if (!strncmp(bookings[i].date, prefix, 7) &&
            (!strcmp(bookings[i].status, ST_CONFIRMED) || !strcmp(bookings[i].status, ST_COMPLETED)))
            slotTotals[bookings[i].slot]++;
    for (int s = OPEN_HOUR; s < CLOSE_HOUR; s++)
        if (slotTotals[s] > bestSlotCount) { bestSlotCount = slotTotals[s]; bestSlot = s; }
    printf("Fasilitas tersibuk: %s\n", bestFacCount > 0 ? bestFac : "-");
    if (bestSlotCount > 0) printf("Slot tersibuk: %02d:00 - %02d:00\n", bestSlot, bestSlot + 1);
    else printf("Slot tersibuk: -\n");
    printf("Laporan siap diunduh (PDF / Excel).\n");
}
static void ui_availability(void) {
    char fid[12], date[16];
    read_line("Facility ID: ", fid, sizeof fid);
    read_line("Tanggal (YYYY-MM-DD): ", date, sizeof date);
    if (!facility_exists(fid)) printf("Error: Fasilitas tidak ditemukan.\n");
    else if (!valid_date(date)) printf("Error: Format tanggal harus YYYY-MM-DD.\n");
    else check_availability(fid, date);
}
static void list_facilities(void) {
    printf("Daftar fasilitas:\n");
    for (int i = 0; i < facCount; i++)
        printf("  %s | %s | %s | kapasitas %d | %s | %s\n", facilities[i].id, facilities[i].name,
               facilities[i].type, facilities[i].capacity, facilities[i].location, facilities[i].status);
}
static void ui_manage_user(const char *adminId) {
    char mode[12], id[16], name[48], role[16], email[48], phone[20], unit[32], status[12], pw[32];
    read_line("Mode (ADD/UPDATE): ", mode, sizeof mode);
    read_line("User ID: ", id, sizeof id);
    read_line("Nama lengkap: ", name, sizeof name);
    read_line("Role (Student/Lecturer/Staff/Administrator): ", role, sizeof role);
    read_line("Email: ", email, sizeof email);
    read_line("Telepon: ", phone, sizeof phone);
    read_line("Unit: ", unit, sizeof unit);
    read_line("Status (Active/Inactive): ", status, sizeof status);
    pw[0] = '\0';
    if (!strcmp(mode, "ADD")) read_line("Password awal: ", pw, sizeof pw);
    manage_user_account(adminId, mode, id, name, role, email, phone, unit, status, pw);
}
static void ui_manage_facility(const char *adminId) {
    char mode[12], id[12], name[40], type[20], loc[40], status[20];
    int cap;
    list_facilities();
    read_line("Mode (ADD/UPDATE): ", mode, sizeof mode);
    read_line("Facility ID: ", id, sizeof id);
    read_line("Nama: ", name, sizeof name);
    read_line("Tipe: ", type, sizeof type);
    cap = read_int("Kapasitas: ");
    read_line("Lokasi: ", loc, sizeof loc);
    read_line("Status (Active/Inactive/Under Maintenance): ", status, sizeof status);
    manage_facility(adminId, mode, id, name, type, cap, loc, status);
}
static void ui_manage_schedule(const char *adminId) {
    char date[16], scope[12], reason[60];
    int open = read_int("Jam buka (mis. 6): "), close = read_int("Jam tutup (mis. 19): ");
    int dur = read_int("Durasi slot (jam): ");
    read_line("Tanggal penutupan (YYYY-MM-DD, kosong = tidak ada): ", date, sizeof date);
    scope[0] = reason[0] = '\0';
    if (date[0]) {
        read_line("Cakupan (ALL atau Facility ID): ", scope, sizeof scope);
        read_line("Alasan: ", reason, sizeof reason);
    }
    manage_schedule(adminId, open, close, dur, date, scope, reason);
}
static void ui_manage_records(const char *adminId) {
    char crit[40], id[12], action[12], st[12], reason[60];
    read_line("Kriteria pencarian (kosong = semua): ", crit, sizeof crit);
    read_line("Aksi (UPDATE/CANCEL/kosong): ", action, sizeof action);
    id[0] = st[0] = reason[0] = '\0';
    if (action[0]) read_line("Booking ID: ", id, sizeof id);
    if (!strcmp(action, "UPDATE")) read_line("Status baru (Cancelled/Completed): ", st, sizeof st);
    if (!strcmp(action, "CANCEL")) read_line("Alasan: ", reason, sizeof reason);
    manage_booking_records(adminId, crit, id, action, st, reason);
}
static int menu_dashboard(const char *userId, int isAdmin, int sessionId) {
    int choice;
    char a[40], b[40], c[40], d[40], e[60];
    printf("\n=== DASHBOARD (%s) ===\n", userId);
    if (isAdmin)
        printf("1 Kelola Akun | 2 Kelola Fasilitas | 3 Jadwal Operasional | 4 Catatan Booking\n"
               "5 Laporan Harian | 6 Laporan Bulanan | 7 Cek Availability | 0 Logout\n");
    else
        printf("1 Cek Availability | 2 Buat Booking | 3 Riwayat Booking | 4 Batalkan Booking | 0 Logout\n");
    choice = read_int("Pilih: ");
    if (logout(sessionId, "TIMEOUT")) return 0;
    find_session(sessionId)->lastActive = time(NULL);
    if (choice == 0) { logout(sessionId, "CLICK"); return 0; }
    if (isAdmin) {
        switch (choice) {
        case 1: ui_manage_user(userId); break;
        case 2: ui_manage_facility(userId); break;
        case 3: ui_manage_schedule(userId); break;
        case 4: ui_manage_records(userId); break;
        case 5:
            read_line("Tanggal laporan (YYYY-MM-DD): ", a, sizeof a);
            read_line("Filter Facility ID (kosong = semua): ", b, sizeof b);
            daily_report(userId, a, b); break;
        case 6: {
            int m = read_int("Bulan (1-12): "), y = read_int("Tahun: ");
            read_line("Filter Facility ID (kosong = semua): ", b, sizeof b);
            monthly_report(userId, m, y, b, read_int("Jumlah hari operasional: ")); break; }
        case 7: list_facilities(); ui_availability(); break;
        default: printf("Pilihan tidak valid.\n");
        }
    } else {
        switch (choice) {
        case 1: list_facilities(); ui_availability(); break;
        case 2: {
            list_facilities();
            read_line("Facility ID: ", a, sizeof a);
            read_line("Tanggal (YYYY-MM-DD): ", b, sizeof b);
            int slot = read_int("Jam mulai (6-18): ");
            read_line("Keperluan: ", e, sizeof e);
            create_booking(userId, a, b, slot, e); break; }
        case 3:
            read_line("Filter status (kosong = semua): ", a, sizeof a);
            read_line("Dari tanggal (kosong = bebas): ", b, sizeof b);
            read_line("Sampai tanggal (kosong = bebas): ", c, sizeof c);
            view_history(userId, a, b, c); break;
        case 4:
            read_line("Booking ID: ", a, sizeof a);
            read_line("Alasan: ", d, sizeof d);
            cancel_booking(a, userId, d); break;
        default: printf("Pilihan tidak valid.\n");
        }
    }
    return 1;
}
static void display_dashboard(const char *role, const char *userId) {
    int sessionId = sessionCount;
    char uid[16];
    int isAdmin = strcmp(role, "Administrator") == 0;
    snprintf(uid, sizeof uid, "%s", userId);
    while (menu_dashboard(uid, isAdmin, sessionId)) { }
    printf("Kembali ke halaman login.\n");
}
static void add_seed_user(const char *id, const char *name, const char *role, const char *pw) {
    User *u = &users[userCount++];
    snprintf(u->id, sizeof u->id, "%s", id); snprintf(u->name, sizeof u->name, "%s", name);
    snprintf(u->role, sizeof u->role, "%s", role); strcpy(u->status, "Active");
    u->email[0] = u->phone[0] = u->unit[0] = '\0'; u->pwHash = hash(pw);
}
static void add_seed_facility(const char *id, const char *name, const char *type, int cap, const char *loc) {
    Facility *f = &facilities[facCount++];
    snprintf(f->id, sizeof f->id, "%s", id); snprintf(f->name, sizeof f->name, "%s", name);
    snprintf(f->type, sizeof f->type, "%s", type); snprintf(f->location, sizeof f->location, "%s", loc);
    strcpy(f->status, "Active"); f->capacity = cap;
}
static void seed_data(void) {
    add_seed_user("admin", "Administrator", "Administrator", "admin123");
    add_seed_user("student1", "Mahasiswa Demo", "Student", "pass123");
    add_seed_user("lecturer1", "Dosen Demo", "Lecturer", "pass123");
    add_seed_user("staff1", "Staff Demo", "Staff", "pass123");
    add_seed_facility("F01", "Lapangan Futsal", "Futsal", 12, "Gedung Olahraga");
    add_seed_facility("F02", "Lapangan Basket", "Basket", 10, "Gedung Olahraga");
    add_seed_facility("F03", "Lapangan Badminton", "Badminton", 4, "Gedung Olahraga");
}
int main(void) {
    char userId[16], password[32];
    seed_data();
    for (;;) {
        printf("\n=== BINUS Sports Facility Booking System (BINUS @Malang) ===\n");
        printf("(kosongkan keduanya lalu Enter untuk keluar dari program)\n");
        read_line("Masukkan User ID: ", userId, sizeof userId);
        read_line("Masukkan Password: ", password, sizeof password);
        if (feof(stdin)) break;
        if (!userId[0] && !password[0]) {
            printf("Program selesai.\n");
            break;
        }
        if (!userId[0] || !password[0])
            printf("Error: Semua kolom harus diisi!\n");
        else
            verify_authentication(userId, password);
    }
    return 0;
}
