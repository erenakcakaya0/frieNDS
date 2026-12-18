#include "common.h"
#include <dirent.h>
// "Hesap" ekranlari. Alt panel: dokunulan liste; ust panel: secilenin ayrintisi.
enum { PG_HOME, PG_GAMES, PG_ACH, PG_TIME, PG_FRIENDS, PG_AVATAR, PG_RA, PG_SETTINGS, PG_SETUP, PG_WELCOME, PG_REGISTER, PG_LOGIN, PG_VERIFY };
void prepare(void);
static int page, stack_[8], ny, selection[13];
static bool quit_, dirty, theme_dirty, lang_changed, es_changed;
static char look_pending[12], accent_pending[12]; // appearance chosen in Settings, written to ES when it restarts
static SDL_Window *win_;
static float scroll_y, speed, transition;
static double last_refresh, toast_until;
static char toast[160], game_id[16], game_title[160];
static int confirm_remove = -1;
static AvatarMove move;
static double move_start, last_input;
static float yaw, yaw_goal, focus;
static bool avatar_seen;
static Table tb_games, tb_ach, tb_time, tb_friends, tb_profile, tb_recent, tb_status, tb_cloud, tb_update, tb_apps;
static double sent_at;
static bool asked; // bu sayfada sunucuya bir sey soruldu: hata yalniz o zaman gosterilir
static bool cloud_, deleting, waiting; // sunuculu hesap acik mi; silme / kayit istegi suruyor mu
static char form_mail[128], form_pass[128];
static long total_sec;
static int *by_time; // sureye gore sirali dizin

static const char *lookup(Table *t, const char *k) {
  for (int i = 0; i < t->n; i++)
    if (!strcmp(cell(t, i, 0), k)) return cell(t, i, 1);
  return "";
}
static void thousands(const char *s, char *c) {
  long v = atol(s);
  char b[24];
  int n = snprintf(b, 24, "%ld", v), k = 0;
  for (int i = 0; i < n; i++) {
    if (i && (n - i) % 3 == 0) c[k++] = !strcmp(lang_, "en") ? ',' : '.';
    c[k++] = b[i];
  }
  c[k] = 0;
}
static void percent(char *b, long v) { snprintf(b, 64, strcmp(lang_, "tr") ? "%ld%%" : "%%%ld", v); }
static void notify(const char *s) {
  snprintf(toast, sizeof toast, "%s", s);
  toast_until = now_sec() + 2.6;
  dirty = true;
}
static int compare_time(const void *a, const void *b) {
  long x = atol(cell(&tb_time, *(int *)a, 3)), y = atol(cell(&tb_time, *(int *)b, 3));
  return (y > x) - (y < x);
}
static void wipe_form(void) {
  explicit_bzero(form_pass, sizeof form_pass);
}
static void apply_cloud(void);
static bool busy(void);
static void refresh_tables(void) {
  char y[300];
  bool d = table_refresh(&tb_profile, DATA_DIR "/profile.tsv") | table_refresh(&tb_games, DATA_DIR "/ra_games.tsv") |
           table_refresh(&tb_friends, DATA_DIR "/friends.tsv") | table_refresh(&tb_recent, DATA_DIR "/recent.tsv") |
           table_refresh(&tb_status, DATA_DIR "/status.tsv") | table_refresh(&tb_update, DATA_DIR "/update.tsv") |
           table_refresh(&tb_apps, DATA_DIR "/apps.tsv");
  if (table_refresh(&tb_time, DATA_DIR "/playtime.tsv")) {
    d = true;
    by_time = realloc(by_time, sizeof(int) * (tb_time.n + 1));
    total_sec = 0;
    for (int i = 0; i < tb_time.n; i++) {
      by_time[i] = i;
      total_sec += atol(cell(&tb_time, i, 3));
    }
    qsort(by_time, tb_time.n, sizeof(int), compare_time);
  }
  if (*game_id) {
    snprintf(y, sizeof y, DATA_DIR "/ach_%s.tsv", game_id);
    d |= table_refresh(&tb_ach, y);
  }
  if (cloud_ && table_refresh(&tb_cloud, DATA_DIR "/cloud.tsv")) {
    d = true;
    apply_cloud();
  }
  if (deleting && sent_at && now_sec() - sent_at > 1 && !busy() && *cell(&tb_status, 0, 1)) { // silinemedi: hesap yerinde duruyor
    deleting = false;
    notify(T(cell(&tb_status, 0, 1)));
  }
  if (d) {
    dirty = true;
    tex_retry_missing();
  }
}
static void avatar_do(AvatarMove m) {
  move = m;
  move_start = now_sec();
  dirty = true;
}
static bool has_account(void) { return *get_str(cloud_ ? "cloud_uid" : "account_created", ""); }
static bool busy(void) { return !strcmp(cell(&tb_status, 0, 0), "busy"); }
static const char *link_code(void) { // dogrulama bekleyen kod; suresi dolduysa bos
  return atol(lookup(&tb_cloud, "code_until")) > time(NULL) ? lookup(&tb_cloud, "code") : "";
}
static bool link_page(void) { return page == PG_RA && cloud_ && !*get_str("ra_user", ""); }
static bool linked(void) { return *get_str("ra_key", "") && *get_str("ra_user", ""); }

// ---- sayfa tanimlari
static const struct {
  const char *name_, *ik;
  int s;
} TILES[] = {{"acc_ach", "parts/h_trophy", PG_GAMES},
             {"acc_time", "parts/h_clock", PG_TIME},
             {"acc_friends", "parts/h_friend", PG_FRIENDS},
             {"acc_avatar", "parts/h_smile", PG_AVATAR},
             {"acc_ra", "parts/h_link", PG_RA},
             {"acc_settings", "parts/h_settings", PG_SETTINGS}};
static const char *PAGE_TITLES[] = {"account", "acc_ach",      "",           "acc_time", "acc_friends", "acc_avatar",
                                    "acc_ra",  "acc_settings", "setup_title", "account", "sign_new", "sign_in", "verify_title"};
enum { AV_CODE_ROW = AVATAR_OPTIONS + 1, AV_ROWS }; // 0: ad, 1-16: AVATAR_OPTION, son: avatar kodu
static const struct {
  const char *kod, *es, *name_;
} LANGS[] = {{"tr", "tr_TR", "Türkçe"},  {"en", "en_US", "English"},   {"de", "de_DE", "Deutsch"},   {"fr", "fr_FR", "Français"},
             {"es", "es_ES", "Español"}, {"it", "it_IT", "Italiano"},  {"pt", "pt_BR", "Português"}, {"ru", "ru_RU", "Русский"},
             {"pl", "pl_PL", "Polski"},  {"nl", "nl_NL", "Nederlands"}};
enum { S_LANG, S_LOOK, S_ACCENT, S_BRIGHT_LINK, S_BRIGHT_TOP, S_BRIGHT_BOTTOM, S_HAPTICS, S_MENU, S_ANIM, S_SHAKE, S_SCRAPE, S_SCRAPE_NOW, S_RASYNC, S_PANEL_STYLE, S_PANEL_ACTIONS, S_UPDATE, S_BROWSER, S_UNINSTALL, S_DELETE, S_LOGOUT, S_COUNT };
static int row_count(void) {
  switch (page) {
  case PG_HOME: return 6;
  case PG_GAMES: return tb_games.n;
  case PG_ACH: return tb_ach.n;
  case PG_TIME: return tb_time.n;
  case PG_FRIENDS: return tb_friends.n + 1;
  case PG_AVATAR: return AV_ROWS - cloud_; // sunucuda avatar kendiliginden gorunur, kod gerekmez
  case PG_RA: return link_page() ? 2 : 6;
  case PG_SETUP: return 5;   // the last row opens Settings without an account
  case PG_WELCOME: return 3;
  case PG_REGISTER: return 5;
  case PG_LOGIN: return 4;
  case PG_VERIFY: return 3;
  case PG_SETTINGS: return has_account() ? S_COUNT - !cloud_ : S_DELETE; // no account: nothing to delete or sign out of
  }
  return 0;
}
static float row_height(void) {
  return page == PG_HOME ? 0 : page >= PG_SETUP || link_page() ? 82 : page == PG_AVATAR ? 52 : page == PG_RA || page == PG_SETTINGS ? 56 : 64;
}
#define LIST_TOP 52
#define LIST_BOTTOM 478
static float scroll_max(void) { return fmaxf(0, row_count() * row_height() + 12 - (LIST_BOTTOM - LIST_TOP)); }
static void ensure_visible(void) {
  float h = row_height(), y = selection[page] * h;
  if (y < scroll_y) scroll_y = y;
  if (y + h + 12 > scroll_y + LIST_BOTTOM - LIST_TOP) scroll_y = y + h + 12 - (LIST_BOTTOM - LIST_TOP);
  scroll_y = CLAMP(scroll_y, 0, scroll_max());
  speed = 0;
}
static void go_to(int s) {
  asked = false;
  stack_[ny++] = page;
  page = s;
  scroll_y = speed = 0;
  transition = 1;
  confirm_remove = -1;
  if (s != PG_ACH) ensure_visible();
  if (selection[s] >= row_count()) selection[s] = 0;
  if (s == PG_RA || s == PG_FRIENDS) avatar_do(MOVE_WAVE);
  if (s == PG_SETTINGS && time(NULL) - atol(lookup(&tb_update, "checked")) > 3600) run_sync("update-check", "");
  yaw_goal = 0;
  dirty = true;
}
static void go_back(void) {
  asked = false;
  if (!ny) {
    quit_ = true;
    return;
  }
  page = stack_[--ny];
  transition = -1;
  scroll_y = 0;
  confirm_remove = -1;
  yaw_goal = 0;
  if (avatar_seen && !get_int("avatar_made", 0)) set_int("avatar_made", 1);
  if (page == PG_WELCOME) wipe_form();
  if (page != PG_HOME) ensure_visible();
  dirty = true;
}

static void on_name(const char *s) {
  if (*s) {
    set_str("ad", s);
    theme_dirty = true;
  }
  dirty = true;
}
static void forget_ra_data(void) { // indirilmis RetroAchievements tablolari; baska hesabin bilgisi karismasin
  DIR *d = opendir(DATA_DIR);
  struct dirent *e;
  char p[400];
  while (d && (e = readdir(d)))
    if (!strcmp(e->d_name, "profile.tsv") || !strcmp(e->d_name, "recent.tsv") || !strcmp(e->d_name, "ra_games.tsv") ||
        !strcmp(e->d_name, "friends.tsv") || !strncmp(e->d_name, "ach_", 4)) {
      snprintf(p, sizeof p, DATA_DIR "/%s", e->d_name);
      unlink(p);
    }
  if (d) closedir(d);
  refresh_tables();
}
static void unlink_ra(void) {
  set_str("ra_user", "");
  set_str("ra_key", "");
  set_int("ra_pass_set", 0);
  system_set("global.retroachievements", "0");
  system_set("global.retroachievements.username", "");
  system_set("global.retroachievements.password", "");
  forget_ra_data();
}
static void create_account(void) {
  char t[24];
  if (!*get_str("ad", "") && *get_str("ra_user", "")) set_str("ad", get_str("ra_user", ""));
  if (!*get_str("ad", "")) {
    notify(T("setup_need_name"));
    selection[PG_SETUP] = 0;
    return;
  }
  snprintf(t, sizeof t, "%ld", (long)time(NULL));
  set_str("account_created", t);
  theme_dirty = true;
  page = PG_HOME;
  ny = 0;
  scroll_y = 0;
  transition = 1;
  avatar_do(MOVE_CHEER);
  notify(T("setup_done"));
}
static void delete_account(void) {
  unlink_ra();
  set_str("account_created", "");
  set_str("ad", "");
  set_int("avatar_made", 0);
  for (int i = 0; i < AVATAR_OPTIONS; i++) set_int(AVATAR_OPTION[i].key, AVATAR_OPTION[i].initial);
  unlink(BASE_DIR "/friends.txt");
  unlink(DATA_DIR "/playtime.tsv");
  refresh_tables();
  theme_dirty = true;
  ny = 0;
  memset(selection, 0, sizeof selection);
  page = PG_SETUP;
  scroll_y = 0;
  transition = -1;
  notify(T("deleted"));
}
// ---- sunuculu hesap: karar cloud.tsv'de, burada yalniz ekrana ve ini'ye yansitilir
static void open_page(int s) {
  asked = false;
  ny = 0;
  memset(selection, 0, sizeof selection);
  page = s;
  scroll_y = speed = 0;
  confirm_remove = -1;
  transition = 1;
}
static void signed_out(const char *message) { // oynama sureleri cihazda kalir, hesaba ait olanlar silinir
  unlink_ra();
  set_str("cloud_uid", "");
  set_str("account_created", "");
  set_str("ad", "");
  set_int("avatar_made", 0);
  for (int i = 0; i < AVATAR_OPTIONS; i++) set_int(AVATAR_OPTION[i].key, AVATAR_OPTION[i].initial);
  unlink(BASE_DIR "/friends.txt");
  unlink(DATA_DIR "/people.tsv");
  theme_dirty = true;
  wipe_form();
  *form_mail = 0;
  open_page(PG_WELCOME);
  notify(T(message));
}
static bool by_link(void) { return !strcmp(lookup(&tb_cloud, "verify_by"), "link"); }
static void apply_cloud(void) {
  char uid[130], user[64];
  if (!tb_cloud.n) return; // dosya yok: cikis sayilmaz, hizmet yeniden yazar
  if (!has_account()) {
    bool wait = *lookup(&tb_cloud, "verify") != 0;
    if (wait && page != PG_VERIFY) {
      wipe_form();
      open_page(PG_VERIFY);
      asked = true;
    } else if (!wait && page == PG_VERIFY && !*lookup(&tb_cloud, "uid")) open_page(PG_WELCOME);
  }
  snprintf(uid, sizeof uid, "%s", lookup(&tb_cloud, "uid"));
  if (!*uid) {
    if (!*get_str("cloud_uid", "")) return;
    bool gone = deleting;
    deleting = waiting = false;
    if (gone) unlink(DATA_DIR "/playtime.tsv");
    signed_out(gone ? "deleted" : "logged_out");
    return;
  }
  if (strcmp(uid, get_str("cloud_uid", ""))) {
    AvatarLook l;
    set_str("cloud_uid", uid);
    set_str("account_created", lookup(&tb_cloud, "since"));
    if (*lookup(&tb_cloud, "name")) set_str("ad", lookup(&tb_cloud, "name"));
    if (avatar_from_code(lookup(&tb_cloud, "avatar"), &l)) {
      for (int i = 0; i < AVATAR_OPTIONS; i++) set_int(AVATAR_OPTION[i].key, l.v[i]);
      set_int("avatar_made", 1);
    }
    theme_dirty = true;
    wipe_form();
    open_page(PG_HOME);
    avatar_do(MOVE_CHEER);
    notify(T(waiting ? "setup_done" : "signed_in"));
    waiting = false;
  }
  snprintf(user, sizeof user, "%s", lookup(&tb_cloud, "ra_user"));
  if (strcmp(user, get_str("ra_user", ""))) { // sunucunun onayladigi RetroAchievements hesabi
    if (*get_str("ra_user", "")) unlink_ra();
    set_str("ra_user", user);
    if (*user) system_set("global.retroachievements.username", user);
    if (page == PG_RA) {
      selection[PG_RA] = *user ? 1 : 0;
      scroll_y = 0;
      if (*user) avatar_do(MOVE_CHEER);
      notify(T(*user ? "link_done" : "ra_unlinked"));
    }
    if (linked()) run_sync("account", "");
  }
}
static void push_profile(void) {
  char c[16];
  AvatarLook l = avatar_mine();
  if (!cloud_ || !has_account()) return;
  avatar_code(&l, c);
  if (!strcmp(c, lookup(&tb_cloud, "avatar")) && !strcmp(get_str("ad", ""), lookup(&tb_cloud, "name"))) return;
  set_str("avatar_code", c);
  run_sync("push", "");
}
static void on_mail(const char *s) {
  int n = 0;
  for (; *s && n < (int)sizeof form_mail - 1; s++)
    if (*s != ' ') form_mail[n++] = *s;
  form_mail[n] = 0;
  dirty = true;
}
static void on_form_pass(const char *s) {
  snprintf(form_pass, sizeof form_pass, "%s", s);
  dirty = true;
}
static bool mail_ok(void) {
  const char *a = strchr(form_mail, '@');
  for (const char *p = form_mail; *p; p++)
    if (*p & 0x80) return false;
  return a && a != form_mail && strchr(a, '.') && a[1] != '.' && form_mail[strlen(form_mail) - 1] != '.';
}
static void submit(bool new_) {
  char b[700], c[16];
  AvatarLook l = avatar_mine();
  const char *missing = NULL;
  if (busy()) return;
  if (new_ && !*get_str("ad", "")) selection[page] = 0, missing = "setup_need_name";
  else if (!mail_ok()) selection[page] = new_ ? 2 : 0, missing = "err_mail";
  else if (new_ ? strlen(form_pass) < 8 : !*form_pass) selection[page] = new_ ? 3 : 1, missing = new_ ? "err_weak" : "need_pass";
  if (missing) {
    notify(T(missing));
    return;
  }
  avatar_code(&l, c);
  if (new_) snprintf(b, sizeof b, "%s\n%s\n%s\n%s", form_mail, form_pass, get_str("ad", ""), c);
  else snprintf(b, sizeof b, "%s\n%s", form_mail, form_pass);
  waiting = new_;
  asked = true;
  run_sync_input(new_ ? "register" : "login", b);
  explicit_bzero(b, sizeof b);
  notify(T("signing"));
}
static void on_mail_code(const char *s) {
  if (!*s) return;
  waiting = asked = true;
  run_sync_input("mail-check", s);
  notify(T("link_checking"));
}
static void on_delete_pass(const char *s) {
  if (!*s) return;
  deleting = true;
  sent_at = now_sec();
  run_sync_input("delete-account", s);
  notify(T("signing"));
}
static void on_link_user(const char *s) {
  if (!*s) return;
  asked = true;
  run_sync("link-start", s);
  selection[PG_RA] = 1;
  notify(T("fr_adding"));
}
static void on_friend(const char *s) {
  if (*s) {
    run_sync("friend-add", s);
    notify(T("fr_adding"));
  }
}
static void on_username(const char *s) {
  if (strcasecmp(s, get_str("ra_user", ""))) forget_ra_data();
  set_str("ra_user", s);
  system_set("global.retroachievements.username", s);
  if (*s) system_set("global.retroachievements", "1");
  if (linked()) run_sync("account", "");
  dirty = true;
}
static void on_password(const char *s) {
  if (*s) {
    system_set("global.retroachievements.password", s);
    system_set("global.retroachievements", "1");
    set_str("ra_pass_set", "1");
    notify(T("saved"));
  }
}
static void on_api_key(const char *s) {
  char b[64];
  int n = 0;
  for (; *s && n < 63; s++)
    if (*s != ' ') b[n++] = *s;
  b[n] = 0;
  set_str("ra_key", b);
  if (linked()) run_sync("account", "");
  dirty = true;
}
static void set_avatar(int i, int v) {
  set_int(AVATAR_OPTION[i].key, v);
  theme_dirty = true;
  avatar_do(MOVE_HOP);
}
static void change_avatar(int row, int d) {
  int i = row - 1;
  if (i < 0 || i >= AVATAR_OPTIONS) return;
  set_avatar(i, (avatar_mine().v[i] + d + AVATAR_OPTION[i].count) % AVATAR_OPTION[i].count);
}
static int lang_index(void) {
  for (int i = 0; i < 10; i++)
    if (!strcmp(LANGS[i].kod, lang_)) return i;
  return 1;
}
// text on the right of the update and Chromium rows; progress comes from sync.py through update.tsv / apps.tsv
static const char *update_text(void) {
  static char b[96];
  const char *st = lookup(&tb_update, "state"), *v = lookup(&tb_update, "version"), *cur = lookup(&tb_update, "current");
  if (!strcmp(st, "available")) snprintf(b, sizeof b, T("upd_available"), v);
  else if (!strcmp(st, "downloading")) snprintf(b, sizeof b, T("upd_downloading"), atoi(lookup(&tb_update, "progress")));
  else if (!strcmp(st, "installing") || !strcmp(st, "checking") || !strcmp(st, "offline") || !strcmp(st, "bad") ||
           !strcmp(st, "failed") || !strcmp(st, "off") || !strcmp(st, "done")) {
    char k[32];
    snprintf(k, sizeof k, "upd_%s", st);
    snprintf(b, sizeof b, "%s", T(k));
  } else snprintf(b, sizeof b, T("upd_current"), *cur ? cur : "");
  return b;
}
static const char *browser_text(void) {
  static char b[96];
  const char *st = lookup(&tb_apps, "chromium");
  char k[32];
  if (!*st) st = access("/storage/frieNDS-apps/alpine/usr/bin/chromium", X_OK) && access("/storage/frieNDS-apps/alpine/usr/bin/chromium-browser", X_OK) ? "none" : "installed";
  if (!strcmp(st, "downloading") || !strcmp(st, "installing")) {
    snprintf(k, sizeof k, "br_%s", st);
    snprintf(b, sizeof b, T(k), atoi(lookup(&tb_apps, "chromium_progress")));
  } else {
    snprintf(k, sizeof k, "br_%s", st);
    snprintf(b, sizeof b, "%s", T(k));
  }
  return b;
}
static bool browser_installed(void) { return !strcmp(browser_text(), T("br_installed")); }

static void change_setting(int i, int d) {
  switch (i) {
  case S_LANG: {
    int n = (lang_index() + d + 10) % 10;
    system_set("system.language", LANGS[n].es);
    lang_load();
    lang_changed = true;
    break;
  }
  case S_LOOK:
  case S_ACCENT: { // shown here at once; the menu takes it when Settings is left (it restarts)
    const char *const *keys = i == S_LOOK ? LOOK_KEYS : ACCENT_KEYS;
    int n = i == S_LOOK ? 4 : 8, k = 0;
    char *cur = i == S_LOOK ? look_pending : accent_pending;
    for (int j = 0; j < n; j++)
      if (!strcmp(keys[j], cur)) k = j;
    snprintf(cur, 12, "%s", keys[(k + (d ? d : 1) + n) % n]);
    theme_apply(look_pending, accent_pending);
    es_changed = true;
    break;
  }
  case S_BRIGHT_LINK: set_int("bright_link", !get_int("bright_link", 1)); break;
  case S_BRIGHT_TOP:
  case S_BRIGHT_BOTTOM: {
    int p = i == S_BRIGHT_TOP ? TOP : BOTTOM, v = brightness_get(p);
    v = CLAMP((v + 5) / 10 * 10 + (d ? d : 1) * 10, 10, 100);
    if (!d && v == 100 && brightness_get(p) == 100) v = 10;
    brightness_set(p, v);
    if (get_int("bright_link", 1)) brightness_set(!p, v);
    break;
  }
  case S_HAPTICS:
    set_int("haptics", (get_int("haptics", 2) + d + 4) % 4);
    SDL_Delay(50);
    vibrate(40, 1);
    break;
  case S_MENU: set_int("menu_haptics", !get_int("menu_haptics", 1)); break;
  case S_ANIM: set_int("launch_anim", (get_int("launch_anim", 2) + d + 3) % 3); break;
  case S_SHAKE: set_int("shake", !get_int("shake", 1)); break;
  case S_SCRAPE: set_int("scrape", !get_int("scrape", 1)); break;
  case S_SCRAPE_NOW:
    run_sync("scrape", "force");
    notify(T("scrape_started"));
    break;
  case S_RASYNC: set_int("ra_sync", !get_int("ra_sync", 1)); break;
  case S_PANEL_STYLE: set_int("panel_style", !get_int("panel_style", 0)); break;
  case S_PANEL_ACTIONS: set_int("panel_actions", !get_int("panel_actions", 1)); break;
  case S_UPDATE: {
    const char *st = lookup(&tb_update, "state");
    if (!strcmp(st, "downloading") || !strcmp(st, "installing") || !strcmp(st, "checking")) break;
    if (!strcmp(st, "available")) {
      if (confirm_remove == i) {
        confirm_remove = -1;
        run_sync("update-apply", "");
        notify(T("upd_started"));
      } else {
        confirm_remove = i;
        notify(T("upd_confirm"));
      }
    } else {
      run_sync("update-check", "");
      notify(T("upd_checking"));
    }
    break;
  }
  case S_BROWSER: {
    const char *st = lookup(&tb_apps, "chromium");
    if (!strcmp(st, "downloading") || !strcmp(st, "installing")) break;
    if (confirm_remove == i) {
      confirm_remove = -1;
      bool on = browser_installed();
      run_sync(on ? "app-remove" : "app-install", "chromium");
      notify(T(on ? "br_removed" : "br_started"));
    } else {
      confirm_remove = i;
      notify(T(browser_installed() ? "br_remove_confirm" : "br_install_confirm"));
    }
    break;
  }
  case S_UNINSTALL:
    if (confirm_remove == i) {
      confirm_remove = -1;
      notify(T("uninstall_started"));
      const char *a[] = {"/bin/bash", BASE_DIR "/uninstall.sh", NULL};
      spawn(a);
    } else {
      confirm_remove = i;
      notify(T("uninstall_confirm"));
    }
    break;
  case S_DELETE:
    if (confirm_remove == i) {
      confirm_remove = -1;
      if (cloud_) kb_open(T("del_prompt"), "", true, on_delete_pass);
      else delete_account();
    } else {
      confirm_remove = i;
      notify(T("delete_confirm"));
    }
    break;
  case S_LOGOUT:
    if (confirm_remove == i) {
      run_sync("logout", "");
      signed_out("logged_out");
    } else {
      confirm_remove = i;
      notify(T("logout_confirm"));
    }
    break;
  }
  dirty = true;
}
static void activate_row(int i) { // A ya da dokunma
  if (i < 0 || i >= row_count()) return;
  selection[page] = i;
  vibrate(16, .7f);
  switch (page) {
  case PG_HOME: go_to(TILES[i].s); break;
  case PG_GAMES:
    snprintf(game_id, sizeof game_id, "%s", cell(&tb_games, i, 0));
    snprintf(game_title, sizeof game_title, "%s", cell(&tb_games, i, 1));
    run_sync("game", game_id);
    selection[PG_ACH] = 0;
    refresh_tables();
    go_to(PG_ACH);
    break;
  case PG_FRIENDS:
    if (i == 0) kb_open(T("fr_prompt"), "", false, on_friend);
    else if (confirm_remove == i) {
      run_sync("friend-remove", cell(&tb_friends, i - 1, 0));
      confirm_remove = -1;
    } else {
      confirm_remove = i;
      notify(T("fr_confirm"));
    }
    break;
  case PG_AVATAR:
    if (!i) kb_open(T("av_name"), get_str("ad", ""), false, on_name);
    else change_avatar(i, 1);
    break;
  case PG_SETUP:
    if (i == 0) kb_open(T("av_name"), get_str("ad", ""), false, on_name);
    else if (i == 1) go_to(PG_AVATAR);
    else if (i == 2) go_to(PG_RA);
    else if (i == 3) create_account();
    else go_to(PG_SETTINGS);
    break;
  case PG_WELCOME: go_to(i == 2 ? PG_SETTINGS : i ? PG_LOGIN : PG_REGISTER); break;
  case PG_REGISTER:
    if (i == 0) kb_open(T("av_name"), get_str("ad", ""), false, on_name);
    else if (i == 1) go_to(PG_AVATAR);
    else if (i == 2) kb_open_mail(T("mail"), form_mail, false, on_mail);
    else if (i == 3) kb_open_mail(T("pass_new"), "", true, on_form_pass);
    else submit(true);
    break;
  case PG_LOGIN:
    if (i == 0) kb_open_mail(T("mail"), form_mail, false, on_mail);
    else if (i == 1) kb_open_mail(T("ra_pass"), "", true, on_form_pass);
    else if (i == 2) submit(false);
    else if (!mail_ok()) {
      selection[PG_LOGIN] = 0;
      notify(T("forgot_h"));
    } else if (!busy()) {
      asked = true;
      run_sync_input("reset", form_mail);
      notify(T("signing"));
    }
    break;
  case PG_VERIFY:
    if (busy()) break;
    if (i == 0 && by_link()) on_mail_code("0");
    else if (i == 0) kb_open_mail(T("verify_code"), "", false, on_mail_code);
    else {
      asked = true;
      run_sync(i == 1 ? "mail-send" : "mail-cancel", "");
      notify(T("signing"));
    }
    break;
  case PG_RA: {
    if (link_page()) {
      if (busy()) break;
      if (i == 0) kb_open_mail(T("link_user"), lookup(&tb_cloud, "code_user"), false, on_link_user);
      else if (*link_code()) {
        asked = true;
        run_sync("link-check", "");
        notify(T("link_checking"));
      } else notify(T("link_first"));
      break;
    }
    if (i == 0 && cloud_) notify(T("link_locked"));
    else if (i == 0) kb_open(T("ra_user"), get_str("ra_user", ""), false, on_username);
    else if (i == 1) kb_open(T("ra_pass"), "", true, on_password);
    else if (i == 2) kb_open(T("ra_key"), get_str("ra_key", ""), false, on_api_key);
    else if (i == 3) {
      char h[8];
      system_get("global.retroachievements.hardcore", h, 8);
      system_set("global.retroachievements.hardcore", atoi(h) ? "0" : "1");
    } else if (i == 5) {
      if (confirm_remove == i) {
        confirm_remove = -1;
        if (cloud_) run_sync("link-remove", "");
        else {
          unlink_ra();
          notify(T("ra_unlinked"));
        }
      } else if (*get_str("ra_user", "")) {
        confirm_remove = i;
        notify(T("ra_unlink_confirm"));
      }
    } else if (linked()) {
      run_sync("account", "");
      notify(T("syncing"));
    } else notify(T(cloud_ ? "link_key" : "ra_missing"));
    break;
  }
  case PG_SETTINGS: change_setting(i, 1); break;
  }
  dirty = true;
}

// ---- cizim
static void draw_bg(int p) {
  panel(p);
  box2(-2, -2, 644, 484, 0, theme.bg0, theme.bg1, 0, 0);
}
static void draw_card(float x, float y, float g, float h) {
  box(x, y + 2, g, h, 12, theme.dark_ ? 0x00000050 : 0x3A455526);
  box2(x, y, g, h, 12, theme.card, theme.card, 1.2f, theme.outline);
}
static void progress(float x, float y, float g, float h, float o, Color c) {
  box(x, y, g, h, h / 2, theme.inset);
  if (o > 0) box(x, y, fmaxf(h, g * fminf(o, 1)), h, h / 2, c);
}
static void draw_icon(const char *name_, float x, float y, float b, Color c) {
  draw_rotated(asset(name_), x, y, b, b, 0, 1, 0, 0, c, NULL);
}
static void draw_photo(const char *path, float x, float y, float g, float h) {
  Tex d = tex(path);
  if (!d.id) {
    box(x, y, g, h, 8, theme.inset);
    return;
  }
  float o = fminf(g / d.g, h / d.y);
  draw_tex(d, x + (g - d.g * o) / 2, y + (h - d.y * o) / 2, d.g * o, d.y * o, 0xFFFFFFFF);
}
static void row_bg(float y, float h, bool s) {
  draw_card(14, y + 4, 612, h - 8);
  if (s) box2(12, y + 2, 616, h - 4, 14, fade(theme.accent, .10f), fade(theme.accent, .10f), 3, theme.accent);
}
static void draw_switch(float x, float y, bool a) {
  box(x, y - 13, 50, 26, 13, a ? theme.accent : theme.outline);
  box(x + (a ? 27 : 3), y - 10, 20, 20, 10, 0xFFFFFFFF);
}
static void draw_choice(float y, const char *d, bool s) {
  float g = draw_text(588, y, d, 18, theme.accent, RIGHT, true, 250);
  if (s) {
    draw_rotated(asset("parts/h_back"), 588 - g - 16, y, 15, 15, 0, 1, 0, 0, theme.text_dim, NULL);
    draw_rotated(asset("parts/h_back"), 604, y, 15, 15, M_PI, 1, 0, 0, theme.text_dim, NULL);
  }
}
// daire icinde simge, baslik ve altinda deger; go: sondaki renkli dugme
static void form_row(float y, float h, bool s, const char *icon, const char *title, const char *value, bool done, bool go) {
  float m = y + h / 2;
  if (go) box2(14, y + 4, 612, h - 8, 12, theme.accent, theme.accent_dark, s ? 3 : 0, theme.draw_text);
  box(30, m - 22, 44, 44, 22, go ? 0xFFFFFF33 : done ? theme.accent : theme.inset);
  draw_icon(done && !go ? "parts/h_check" : icon, 52, m, 25, go || done ? 0xFFFFFFFF : theme.text_dim);
  draw_text(92, go ? m : m - 12, title, go ? 21 : 19, go ? 0xFFFFFFFF : theme.draw_text, LEFT, true, 500);
  if (!go) draw_text(92, m + 14, value, 15, theme.text_dim, LEFT, false, 500);
}
static void draw_row(int i, float y, float h, bool s) {
  char b[200], c[64];
  float m = y + h / 2;
  row_bg(y, h, s);
  switch (page) {
  case PG_GAMES: {
    int k = atoi(cell(&tb_games, i, 3)), n = atoi(cell(&tb_games, i, 4));
    draw_photo(cell(&tb_games, i, 6), 24, y + 10, h - 20, h - 20);
    draw_text(80, m - 10, cell(&tb_games, i, 1), 18, theme.draw_text, LEFT, true, 390);
    progress(80, m + 10, 390, 8, n ? (float)k / n : 0, n && k == n ? 0xF2A900FF : theme.accent);
    snprintf(b, sizeof b, "%d / %d", k, n);
    draw_text(612, m - 9, b, 19, theme.draw_text, RIGHT, true, 0);
    percent(b, n ? k * 100 / n : 0);
    draw_text(612, m + 13, b, 14, theme.text_dim, RIGHT, false, 0);
    break;
  }
  case PG_ACH: {
    int e = atoi(cell(&tb_ach, i, 5));
    draw_photo(cell(&tb_ach, i, 4), 24, y + 10, h - 20, h - 20);
    draw_text(80, m - 10, cell(&tb_ach, i, 1), 18, e ? theme.draw_text : theme.text_dim, LEFT, true, 450);
    draw_text(80, m + 12, cell(&tb_ach, i, 2), 14, theme.text_dim, LEFT, false, 450);
    draw_text(612, m - 10, cell(&tb_ach, i, 3), 19, e == 2 ? 0xF2A900FF : e ? theme.accent : theme.text_dim, RIGHT, true, 0);
    draw_icon(e ? "parts/h_check" : "parts/h_lock", 602, m + 12, 18, e == 2 ? 0xF2A900FF : e ? theme.accent : theme.text_dim);
    break;
  }
  case PG_TIME: {
    int k = by_time[i];
    long en = atol(cell(&tb_time, by_time[0], 3));
    snprintf(b, sizeof b, "icons/%s", cell(&tb_time, k, 1));
    Tex d = asset(b);
    draw_tex(d.id ? d : asset("icons/_default"), 24, y + 10, h - 20, h - 20, 0xFFFFFFFF);
    draw_text(80, m - 10, cell(&tb_time, k, 2), 18, theme.draw_text, LEFT, true, 370);
    progress(80, m + 10, 370, 8, en ? (float)atol(cell(&tb_time, k, 3)) / en : 0, theme.accent);
    format_time(cell(&tb_time, k, 3), c, 64);
    draw_text(612, m, c, 18, theme.draw_text, RIGHT, true, 145);
    break;
  }
  case PG_FRIENDS:
    if (i == 0) {
      draw_icon("parts/h_plus", 46, m, 28, theme.accent);
      draw_text(80, m, T("fr_add"), 19, theme.accent, LEFT, true, 500);
      break;
    }
    i--;
    draw_photo(cell(&tb_friends, i, 4), 24, y + 10, h - 20, h - 20);
    draw_text(80, m - 10, cell(&tb_friends, i, 0), 19, theme.draw_text, LEFT, true, 300);
    draw_text(80, m + 12, cell(&tb_friends, i, 5), 14, theme.text_dim, LEFT, false, 360);
    thousands(cell(&tb_friends, i, 1), c);
    if (confirm_remove == i + 1) {
      draw_icon("parts/h_cross", 596, m, 24, 0xD93A3AFF);
      break;
    }
    draw_text(612, m - 9, c, 19, theme.accent, RIGHT, true, 0);
    draw_text(612, m + 12, T("points"), 13, theme.text_dim, RIGHT, false, 0);
    break;
  case PG_AVATAR: {
    int o = i - 1;
    draw_text(30, m,
              T(!i                 ? "av_name"
                : i == AV_CODE_ROW ? "av_code"
                                   : AVATAR_OPTION[o].label),
              17, theme.draw_text, LEFT, true, 185);
    if (!i || i == AV_CODE_ROW) {
      AvatarLook look = avatar_mine();
      avatar_code(&look, c);
      draw_text(612, m, i ? c : player_name(), 18, theme.accent, RIGHT, true, 300);
      break;
    }
    int v = avatar_mine().v[o], n = AVATAR_OPTION[o].count;
    const Color *r = AVATAR_OPTION[o].palette < 0 ? NULL : avatar_palette(AVATAR_OPTION[o].palette, &n);
    for (int k = 0; k < n; k++) {
      float x = 612 - (n - k) * 39 + 4;
      if (r) {
        box2(x, m - 15, 30, 30, 15, r[k], r[k], 1, theme.outline);
        if (k == v) box2(x - 4, m - 19, 38, 38, 19, 0, 0, 3, theme.draw_text);
        continue;
      }
      box2(x, m - 15, 30, 30, 8, k == v ? theme.accent : theme.inset, k == v ? theme.accent : theme.inset, 1,
           k == v ? theme.accent : theme.outline);
      snprintf(b, sizeof b, "%d", k + 1);
      draw_text(x + 15, m, b, 15, k == v ? 0xFFFFFFFF : theme.text_dim, CENTER, true, 0);
    }
    break;
  }
  case PG_SETUP: {
    if (i == 4) {
      form_row(y, h, s, "parts/h_settings", T("acc_settings"), T("settings_noacc_h"), false, false);
      break;
    }
    static const char *A[] = {"setup_name", "setup_avatar", "setup_link", "setup_create"},
                      *IC[] = {"parts/h_person", "parts/h_smile", "parts/h_link", "parts/h_check"};
    const char *name_ = get_str("ad", ""), *user = get_str("ra_user", "");
    bool done = i == 0 ? *name_ != 0 : i == 1 ? get_int("avatar_made", 0) : i == 2 && *user;
    form_row(y, h, s, IC[i], T(A[i]),
             i == 0   ? (*name_ ? name_ : T("not_set"))
             : i == 1 ? T("setup_avatar_h")
             : *user  ? user
                      : T("setup_optional"),
             done, i == 3);
    break;
  }
  case PG_WELCOME:
    if (i == 2) form_row(y, h, s, "parts/h_settings", T("acc_settings"), T("settings_noacc_h"), false, false);
    else
      form_row(y, h, s, i ? "parts/h_person" : "parts/h_plus", T(i ? "sign_in" : "sign_new"), T(i ? "sign_in_h" : "sign_new_h"), false,
               false);
    break;
  case PG_REGISTER: {
    const char *name_ = get_str("ad", "");
    if (i == 0) form_row(y, h, s, "parts/h_person", T("setup_name"), *name_ ? name_ : T("not_set"), *name_, false);
    else if (i == 1) form_row(y, h, s, "parts/h_smile", T("setup_avatar"), T("setup_avatar_h"), get_int("avatar_made", 0), false);
    else if (i == 2) form_row(y, h, s, "parts/h_link", T("mail"), *form_mail ? form_mail : T("mail_h"), mail_ok(), false);
    else if (i == 3)
      form_row(y, h, s, "parts/h_lock", T("ra_pass"), *form_pass ? "••••••••" : T("pass_h"), strlen(form_pass) >= 8, false);
    else form_row(y, h, s, "parts/h_check", T("setup_create"), "", false, true);
    break;
  }
  case PG_LOGIN:
    if (i == 0) form_row(y, h, s, "parts/h_link", T("mail"), *form_mail ? form_mail : T("not_set"), mail_ok(), false);
    else if (i == 1) form_row(y, h, s, "parts/h_lock", T("ra_pass"), *form_pass ? "••••••••" : T("not_set"), *form_pass, false);
    else if (i == 2) form_row(y, h, s, "parts/h_check", T("sign_in"), "", false, true);
    else form_row(y, h, s, "parts/h_settings", T("forgot"), T("forgot_h"), false, false);
    break;
  case PG_VERIFY:
    if (i == 0) form_row(y, h, s, "parts/h_check", T(by_link() ? "verify_link" : "verify_code"), "", false, true);
    else if (i == 1) form_row(y, h, s, "parts/h_link", T("verify_again"), T("verify_again_h"), false, false);
    else form_row(y, h, s, "parts/h_person", T("verify_other"), lookup(&tb_cloud, "verify"), false, false);
    break;
  case PG_RA: {
    if (link_page()) {
      bool w = *link_code();
      if (!i) form_row(y, h, s, "parts/h_person", T("link_user"), w ? lookup(&tb_cloud, "code_user") : T("link_user_h"), w, false);
      else form_row(y, h, s, w ? "parts/h_check" : "parts/h_lock", T("link_check"), T("link_first"), false, w);
      break;
    }
    static const char *A[] = {"ra_user", "ra_pass", "ra_key", "ra_hardcore", "ra_sync_now", "ra_unlink"};
    draw_text(30, m, T(A[i]), 18, i == 4 ? theme.accent : i == 5 ? 0xD93A3AFF : theme.draw_text, LEFT, true, i > 3 ? 560 : 320);
    if (i == 0)
      draw_text(612, m, *get_str("ra_user", "") ? get_str("ra_user", "") : T("not_set"), 17, theme.text_dim, RIGHT, false, 270);
    else if (i == 1)
      draw_text(612, m, get_int("ra_pass_set", 0) ? "••••••••" : T("not_set"), 17, theme.text_dim, RIGHT, false, 270);
    else if (i == 2)
      draw_text(612, m, *get_str("ra_key", "") ? "••••••••••••" : T("not_set"), 17, theme.text_dim, RIGHT, false, 270);
    else if (i == 3) {
      char v[8];
      system_get("global.retroachievements.hardcore", v, 8);
      draw_switch(562, m, atoi(v));
    }
    break;
  }
  case PG_SETTINGS: {
    static const char *A[] = {"set_lang",   "set_look", "set_accent", "set_bright_link", "set_bright_top", "set_bright_bottom", "set_haptics",    "set_menuhaptics", "set_anim",   "set_shake",  "set_scrape",
                              "set_scrape_now", "set_rasync", "set_panel_style", "set_panel_actions", "set_update", "set_browser",
                              "set_uninstall", "set_delete", "set_logout"},
                      *TS[] = {"off", "light", "medium", "strong"}, *AS[] = {"off", "fast", "full"};
    draw_text(30, m, T(A[i]), 18,
              i == S_SCRAPE_NOW ? theme.accent
              : i >= S_UNINSTALL ? 0xD93A3AFF
                                : theme.draw_text,
              LEFT, true, i == S_LANG || i == S_LOOK || i == S_ACCENT || i == S_BRIGHT_TOP || i == S_BRIGHT_BOTTOM || i == S_HAPTICS || i == S_ANIM || i == S_PANEL_STYLE ? 330 : i == S_UPDATE || i == S_BROWSER ? 300 : 520);
    if (i == S_UPDATE)
      draw_text(612, m, update_text(), 16, !strcmp(lookup(&tb_update, "state"), "available") ? theme.accent : theme.text_dim, RIGHT,
                true, 290);
    else if (i == S_BROWSER) draw_text(612, m, browser_text(), 16, theme.text_dim, RIGHT, true, 290);
    if (i == S_LANG) draw_choice(m, LANGS[lang_index()].name_, s);
    else if (i == S_LOOK || i == S_ACCENT) {
      char k[32];
      snprintf(k, sizeof k, i == S_LOOK ? "look_%s" : "accent_%s", i == S_LOOK ? look_pending : accent_pending);
      draw_choice(m, T(k), s);
    } else if (i == S_BRIGHT_LINK) draw_switch(562, m, get_int("bright_link", 1));
    else if (i == S_BRIGHT_TOP || i == S_BRIGHT_BOTTOM) {
      char b[16];
      snprintf(b, sizeof b, "%d%%", brightness_get(i == S_BRIGHT_TOP ? TOP : BOTTOM));
      draw_choice(m, b, s);
    }
    else if (i == S_HAPTICS) draw_choice(m, T(TS[CLAMP(get_int("haptics", 2), 0, 3)]), s);
    else if (i == S_ANIM) draw_choice(m, T(AS[CLAMP(get_int("launch_anim", 2), 0, 2)]), s);
    else if (i == S_MENU) draw_switch(562, m, get_int("menu_haptics", 1));
    else if (i == S_SHAKE) draw_switch(562, m, get_int("shake", 1));
    else if (i == S_SCRAPE) draw_switch(562, m, get_int("scrape", 1));
    else if (i == S_RASYNC) draw_switch(562, m, get_int("ra_sync", 1));
    else if (i == S_PANEL_STYLE) draw_choice(m, T(get_int("panel_style", 0) ? "panel_cards" : "panel_game"), s);
    else if (i == S_PANEL_ACTIONS) draw_switch(562, m, get_int("panel_actions", 1));
    break;
  }
  }
}
static void draw_bottom(void) {
  float kx = transition * 46;
  draw_bg(BOTTOM);
  clip(0, LIST_TOP - 6, 640, 480 - LIST_TOP + 6);
  panel_offset(kx, 0);
  if (page == PG_HOME)
    for (int i = 0; i < 6; i++) {
      float x = 20 + i % 3 * 204, y = 66 + i / 3 * 200;
      bool s = selection[PG_HOME] == i;
      draw_card(x, y, 192, 186);
      if (s) box2(x - 3, y - 3, 198, 192, 15, fade(theme.accent, .10f), fade(theme.accent, .10f), 4, theme.accent);
      box2(x + 56, y + 28, 80, 80, 40, theme.accent, theme.accent_dark, 0, 0);
      draw_icon(TILES[i].ik, x + 96, y + 68, 46, 0xFFFFFFFF);
      draw_text_wrapped(x + 96, y + 138, T(TILES[i].name_), 17, theme.draw_text, CENTER, true, 176, 2);
    }
  else {
    float h = row_height();
    int n = row_count(), i0 = fmaxf(0, scroll_y / h);
    for (int i = i0; i < n && LIST_TOP + i * h - scroll_y < LIST_BOTTOM + 4; i++)
      draw_row(i, LIST_TOP + i * h - scroll_y, h, i == selection[page]);
    if (!n) {
      const char *m = page == PG_TIME ? "empty_time" : !linked() ? (cloud_ ? "link_missing" : "ra_missing") : "empty_ach";
      draw_text_wrapped(320, 230, T(m), 18, theme.text_dim, CENTER, false, 520, 4);
    }
    if (scroll_max() > 0) {
      float o = (LIST_BOTTOM - LIST_TOP) / (scroll_max() + LIST_BOTTOM - LIST_TOP), b = (LIST_BOTTOM - LIST_TOP - 8) * o;
      box(632, LIST_TOP + 4 + (LIST_BOTTOM - LIST_TOP - 8 - b) * scroll_y / scroll_max(), 4, b, 2, fade(theme.text_dim, .6f));
    }
  }
  panel_offset(0, 0);
  clip_reset();
  box2(-2, -2, 644, 46, 0, theme.accent, theme.accent_dark, 0, 0);
  draw_icon("parts/h_back", 26, 22, 24, 0xFFFFFFFF);
  draw_text(320, 22, page == PG_ACH ? game_title : T(PAGE_TITLES[page]), 20, 0xFFFFFFFF, CENTER, true, 500);
  const char *du = cell(&tb_status, 0, 0);
  if (!strcmp(du, "busy")) {
    double z = now_sec() * 5;
    for (int i = 0; i < 3; i++)
      box(590 + i * 12, 18, 8, 8, 4, fade(0xFFFFFFFF, .35f + .6f * (fmod(z, 3) >= i && fmod(z, 3) < i + 1)));
  }
  if (now_sec() < toast_until) {
    float g = fminf(580, text_width(toast, 17, true) + 44);
    box(320 - g / 2, 418, g, 44, 22, 0x20242AF0);
    draw_text(320, 440, toast, 17, 0xFFFFFFFF, CENTER, true, g - 30);
  }
}
static void info_box(float x, float y, float g, const char *k, const char *v) {
  draw_card(x, y, g, 74);
  float size = 22;
  while (size > 14 && text_width(v, size, true) > g - 14) size--;
  draw_text(x + g / 2, y + 27, v, size, theme.draw_text, CENTER, true, g - 14);
  draw_text(x + g / 2, y + 54, k, 13, theme.text_dim, CENTER, false, g - 12);
}
static void draw_stage(const AvatarLook *look, float x, float y, float w, float h) { // avatarin arkasindaki renkli pano
  Color c = avatar_backdrop(look);
  box2(x, y, w, h, 26, c, fade(c, theme.dark_ ? .55f : .72f), 0, 0);
}
// battery in the top-right corner of the top screen, like the menu's status bar (read every 20 s)
static void draw_battery(void) {
  static double at = -100;
  static int level = -1;
  static bool charging;
  if (now_sec() - at > 20) {
    at = now_sec();
    level = -1;
    DIR *d = opendir("/sys/class/power_supply");
    struct dirent *e;
    while (d && level < 0 && (e = readdir(d))) {
      char p[300], v[32] = "";
      snprintf(p, sizeof p, "/sys/class/power_supply/%s/type", e->d_name);
      FILE *f = fopen(p, "r");
      if (!f) continue;
      bool bat = fgets(v, sizeof v, f) && !strncmp(v, "Battery", 7);
      fclose(f);
      if (!bat) continue;
      snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name);
      if ((f = fopen(p, "r"))) {
        if (fgets(v, sizeof v, f)) level = CLAMP(atoi(v), 0, 100);
        fclose(f);
      }
      snprintf(p, sizeof p, "/sys/class/power_supply/%s/status", e->d_name);
      if ((f = fopen(p, "r"))) {
        charging = fgets(v, sizeof v, f) && (!strncmp(v, "Charging", 8) || !strncmp(v, "Full", 4));
        fclose(f);
      }
    }
    if (d) closedir(d);
  }
  if (level < 0) return;
  char n[40], t[16];
  snprintf(n, sizeof n, "parts/battery_%s", charging ? "charging" : level > 87 ? "100" : level > 62 ? "75" : level > 37 ? "50" : level > 12 ? "25" : "0");
  draw_rotated(asset(n), 606, 20, 34, 19, 0, 1, 0, 0, !charging && level <= 15 ? 0xD93A3AFF : theme.draw_text, NULL);
  snprintf(t, sizeof t, "%d%%", level);
  draw_text(584, 20, t, 16, theme.draw_text, RIGHT, true, 0);
}

static void draw_top(void) {
  char b[300], c[64], d[64];
  draw_bg(TOP);
  switch (page) {
  case PG_HOME:
  case PG_RA:
  case PG_WELCOME:
  case PG_REGISTER:
  case PG_LOGIN:
  case PG_VERIFY:
  case PG_SETUP: {
    AvatarLook look = avatar_mine();
    draw_stage(&look, 24, 62, 206, 372);
    avatar_body(0, &look, -8, 20, 270, 440, .28f + .10f * sinf(now_sec() * .6f), move, now_sec() - move_start, 0);
    if (page >= PG_SETUP) {
      static const char *H[] = {"setup_title", "setup_title", "sign_new", "sign_in", "verify_title"},
                        *X[] = {"setup_text", "welcome_text", "register_text", "login_text", "verify_text"};
      const char *e = cell(&tb_status, 0, 1);
      int k = page - PG_SETUP, lines = draw_text_wrapped(262, 96, T(H[k]), 29, theme.draw_text, LEFT, true, 356, 3);
      float ty = 106 + lines * 36;
      if (page == PG_VERIFY) {
        draw_text(262, ty, lookup(&tb_cloud, "verify"), 18, theme.accent, LEFT, true, 356);
        ty += 32;
      }
      draw_text_wrapped(262, ty, T(page == PG_VERIFY && by_link() ? "verify_text_link" : X[k]), 17, theme.text_dim, LEFT, false, 356, 8);
      if (*e && asked && !busy())
        draw_text_wrapped(262, 370, T(e), 17, !strncmp(e, "ok", 2) ? theme.accent : 0xD93A3AFF, LEFT, true, 356, 4);
      break;
    }
    draw_text(258, 46, player_name(), 29, theme.draw_text, LEFT, true, 362);
    const char *u = lookup(&tb_profile, "user"), *err = cell(&tb_status, 0, 1);
    bool live = cloud_ ? *get_str("ra_user", "") != 0 : linked() && *u && !(*err && strcmp(err, "ok"));
    box(258, 73, 16, 16, 8, live ? 0x3DA553FF : theme.outline);
    if (live) draw_icon("parts/h_check", 266, 81, 10, 0xFFFFFFFF);
    snprintf(b, sizeof b, "RetroAchievements: %s", *u ? u : *get_str("ra_user", "") ? get_str("ra_user", "") : T("not_set"));
    draw_text(282, 81, b, 15, theme.text_dim, LEFT, false, 338);
    time_t made = atol(get_str("account_created", "0"));
    if (made) {
      strftime(d, 64, "%d.%m.%Y", localtime(&made));
      snprintf(b, sizeof b, "%s: %s", T("acc_since"), d);
      draw_text(258, 105, b, 14, theme.text_dim, LEFT, false, 362);
    }
    if (link_page()) {
      const char *k = link_code();
      if (*k) {
        long left = atol(lookup(&tb_cloud, "code_until")) - time(NULL);
        draw_text(258, 130, T("link_code"), 16, theme.accent, LEFT, true, 362);
        draw_card(258, 146, 362, 62);
        draw_text(439, 177, k, 30, theme.draw_text, CENTER, true, 340);
        snprintf(b, sizeof b, "%s %ld:%02ld", T("link_left"), left / 60, left % 60);
        draw_text(258, 226, b, 14, theme.text_dim, LEFT, false, 362);
        draw_text_wrapped(258, 254, T("link_steps"), 15, theme.draw_text, LEFT, false, 362, 8);
      } else {
        draw_text(258, 136, T("ra_help_title"), 19, theme.accent, LEFT, true, 362);
        draw_text_wrapped(258, 166, T("link_help"), 16, theme.draw_text, LEFT, false, 362, 11);
      }
      if (*err && asked && !busy()) draw_text_wrapped(258, 416, T(err), 16, 0xD93A3AFF, LEFT, true, 362, 3);
      break;
    }
    if (page == PG_RA) {
      draw_text(258, 150, T("ra_help_title"), 19, theme.accent, LEFT, true, 362);
      draw_text_wrapped(258, 180, T("ra_help"), 15, theme.draw_text, LEFT, false, 362, 12);
      if (*err && strcmp(err, "ok")) draw_text_wrapped(258, 420, T(err), 16, 0xD93A3AFF, LEFT, true, 362, 3);
      break;
    }
    thousands(lookup(&tb_profile, "points"), c);
    info_box(258, 126, 114, T("points"), *u ? c : "–");
    thousands(lookup(&tb_profile, "rank"), d);
    info_box(382, 126, 114, T("rank"), *lookup(&tb_profile, "rank") ? d : "–");
    snprintf(d, 64, "%ld", total_sec);
    format_time(d, c, 64);
    if (total_sec >= 36000) snprintf(c, 64, "%ld %s", total_sec / 3600, T("hour"));
    info_box(506, 126, 114, T("total_time"), c);
    draw_text(258, 226, T(tb_recent.n ? "recent_ach" : "most_played"), 17, theme.accent, LEFT, true, 362);
    for (int i = 0; i < 3; i++) {
      float y = 246 + i * 72;
      if (tb_recent.n) {
        if (i >= tb_recent.n) break;
        draw_card(258, y, 362, 64);
        draw_photo(cell(&tb_recent, i, 3), 267, y + 9, 46, 46);
        draw_text(324, y + 22, cell(&tb_recent, i, 0), 17, theme.draw_text, LEFT, true, 240);
        draw_text(324, y + 44, cell(&tb_recent, i, 4), 13, theme.text_dim, LEFT, false, 240);
        draw_text(608, y + 32, cell(&tb_recent, i, 2), 20, theme.accent, RIGHT, true, 0);
      } else {
        if (i >= tb_time.n) {
          if (!i) draw_text_wrapped(258, y + 20, T("empty_time"), 16, theme.text_dim, LEFT, false, 362, 4);
          break;
        }
        int k = by_time[i];
        draw_card(258, y, 362, 64);
        snprintf(b, sizeof b, "icons/%s", cell(&tb_time, k, 1));
        draw_tex(asset(b), 267, y + 9, 46, 46, 0xFFFFFFFF);
        draw_text(324, y + 32, cell(&tb_time, k, 2), 16, theme.draw_text, LEFT, true, 170);
        format_time(cell(&tb_time, k, 3), c, 64);
        draw_text(608, y + 32, c, 16, theme.accent, RIGHT, true, 0);
      }
    }
    break;
  }
  case PG_GAMES: {
    int i = selection[PG_GAMES];
    if (i >= tb_games.n) {
      draw_text(320, 240, T("acc_ach"), 30, theme.draw_text, CENTER, true, 580);
      break;
    }
    int k = atoi(cell(&tb_games, i, 3)), n = atoi(cell(&tb_games, i, 4)), hc = atoi(cell(&tb_games, i, 5));
    draw_photo(cell(&tb_games, i, 6), 40, 70, 150, 150);
    draw_text_wrapped(216, 92, cell(&tb_games, i, 1), 25, theme.draw_text, LEFT, true, 390, 3);
    draw_text(216, 200, cell(&tb_games, i, 2), 17, theme.text_dim, LEFT, false, 390);
    progress(40, 258, 560, 18, n ? (float)k / n : 0, n && k == n ? 0xF2A900FF : theme.accent);
    snprintf(b, 64, "%d / %d", k, n);
    info_box(40, 306, 178, T("unlocked"), b);
    snprintf(b, 64, "%d", hc);
    info_box(231, 306, 178, T("ra_hardcore"), b);
    percent(b, n ? k * 100 / n : 0);
    info_box(422, 306, 178, T("progress"), b);
    break;
  }
  case PG_ACH: {
    int i = selection[PG_ACH];
    if (i >= tb_ach.n) {
      draw_text(320, 240, T("syncing"), 20, theme.text_dim, CENTER, false, 580);
      break;
    }
    int e = atoi(cell(&tb_ach, i, 5));
    draw_card(242, 44, 156, 156);
    draw_photo(cell(&tb_ach, i, 4), 256, 58, 128, 128);
    draw_text_wrapped(320, 236, cell(&tb_ach, i, 1), 25, theme.draw_text, CENTER, true, 570, 2);
    draw_text_wrapped(320, 304, cell(&tb_ach, i, 2), 17, theme.text_dim, CENTER, false, 560, 3);
    snprintf(b, 64, "%s", cell(&tb_ach, i, 3));
    info_box(40, 382, 178, T("points"), b);
    info_box(231, 382, 178, T("status"), T(e == 2 ? "ra_hardcore" : e ? "unlocked" : "locked"));
    snprintf(b, 64, "%.10s", cell(&tb_ach, i, 6));
    info_box(422, 382, 178, T("date"), *b ? b : "–");
    break;
  }
  case PG_TIME: {
    if (selection[PG_TIME] >= tb_time.n) {
      draw_text(320, 240, T("acc_time"), 30, theme.draw_text, CENTER, true, 580);
      break;
    }
    int k = by_time[selection[PG_TIME]];
    static char rom[600], name_[600], shot[600], thumb[600];
    if (strcmp(rom, cell(&tb_time, k, 0))) {
      snprintf(rom, 600, "%s", cell(&tb_time, k, 0));
      find_game(rom, name_, shot, thumb, 600);
    }
    draw_photo(*thumb ? thumb : shot, 34, 44, 230, 230);
    draw_text_wrapped(290, 76, cell(&tb_time, k, 2), 26, theme.draw_text, LEFT, true, 320, 3);
    {
      char u[40];
      snprintf(u, 40, "%s", cell(&tb_time, k, 1));
      for (char *q = u; *q; q++)
        if (*q >= 'a' && *q <= 'z') *q -= 32;
      draw_text(290, 196, u, 17, theme.text_dim, LEFT, false, 320);
    }
    format_time(cell(&tb_time, k, 3), c, 64);
    draw_text(290, 240, c, 30, theme.accent, LEFT, true, 320);
    info_box(34, 312, 184, T("launches"), cell(&tb_time, k, 4));
    time_t z = atol(cell(&tb_time, k, 5));
    strftime(d, 64, "%d.%m.%Y", localtime(&z));
    info_box(228, 312, 184, T("last_played"), z ? d : "–");
    percent(b, total_sec ? atol(cell(&tb_time, k, 3)) * 100 / total_sec : 0);
    info_box(422, 312, 184, T("share"), b);
    snprintf(d, 64, "%ld", total_sec);
    format_time(d, c, 64);
    snprintf(b, sizeof b, "%s: %s", T("total_time"), c);
    draw_text(320, 432, b, 17, theme.text_dim, CENTER, false, 580);
    break;
  }
  case PG_FRIENDS: {
    int i = selection[PG_FRIENDS] - 1;
    if (i < 0 || i >= tb_friends.n) {
      draw_icon("parts/h_friend", 320, 130, 110, theme.accent);
      draw_text(320, 226, T("acc_friends"), 28, theme.draw_text, CENTER, true, 580);
      draw_text_wrapped(320, 276, T("fr_help"), 17, theme.text_dim, CENTER, false, 540, 5);
      break;
    }
    AvatarLook look;
    if (avatar_from_code(cell(&tb_friends, i, 9), &look)) {
      draw_stage(&look, 34, 20, 176, 206);
      avatar_body(0, &look, 22, 6, 200, 226, .25f, move, now_sec() - move_start, 0);
    } else draw_photo(cell(&tb_friends, i, 4), 34, 44, 170, 170);
    const char *mn = cell(&tb_friends, i, 10); // frieNDS'teki adi; altta kimligi
    draw_text(232, *mn ? 54 : 76, *mn ? mn : cell(&tb_friends, i, 0), 29, theme.draw_text, LEFT, true, 380);
    if (*mn) draw_text(232, 84, cell(&tb_friends, i, 0), 16, theme.accent, LEFT, true, 380);
    draw_text_wrapped(232, 116, cell(&tb_friends, i, 8), 16, theme.text_dim, LEFT, false, 380, 3);
    thousands(cell(&tb_friends, i, 1), c);
    info_box(34, 240, 184, T("points"), c);
    thousands(cell(&tb_friends, i, 3), d);
    info_box(228, 240, 184, T("rank"), atol(cell(&tb_friends, i, 3)) ? d : "–");
    long f = atol(lookup(&tb_profile, "points")) - atol(cell(&tb_friends, i, 1));
    snprintf(b, 64, "%+ld", f);
    info_box(422, 240, 184, T("fr_diff"), b);
    draw_card(34, 336, 572, 110);
    draw_photo(cell(&tb_friends, i, 7), 48, 351, 80, 80);
    draw_text(146, 366, T("last_played"), 14, theme.text_dim, LEFT, false, 440);
    draw_text(146, 391, cell(&tb_friends, i, 5), 19, theme.draw_text, LEFT, true, 440);
    draw_text(146, 419, cell(&tb_friends, i, 6), 14, theme.text_dim, LEFT, false, 440);
    break;
  }
  case PG_AVATAR: {
    AvatarLook look = avatar_mine();
    if (selection[PG_AVATAR] == AV_CODE_ROW) {
      draw_stage(&look, 24, 62, 206, 372);
      avatar_body(0, &look, -8, 20, 270, 440, .28f + yaw, move, now_sec() - move_start, 0);
      avatar_code(&look, c);
      draw_text(258, 110, T("av_code"), 19, theme.accent, LEFT, true, 362);
      draw_text(258, 146, c, 29, theme.draw_text, LEFT, true, 362);
      draw_text_wrapped(258, 196, T("av_code_h"), 17, theme.text_dim, LEFT, false, 362, 9);
      break;
    }
    draw_stage(&look, 130, 18, 380, 396);
    avatar_body(0, &look, 130, 4, 380, 416, yaw + .18f * sinf(now_sec() * .7f), move, now_sec() - move_start, focus);
    draw_text(320, 438, player_name(), 24, theme.draw_text, CENTER, true, 560);
    draw_text(320, 464, T("av_hint"), 14, theme.text_dim, CENTER, false, 600);
    break;
  }
  case PG_SETTINGS: {
    static const char *A[] = {"set_lang",   "set_look", "set_accent", "set_bright_link", "set_bright_top", "set_bright_bottom", "set_haptics",    "set_menuhaptics", "set_anim",   "set_shake",  "set_scrape",
                              "set_scrape_now", "set_rasync", "set_panel_style", "set_panel_actions", "set_update", "set_browser",
                              "set_uninstall", "set_delete", "set_logout"},
                      *H[] = {"set_lang_h",   "set_look_h", "set_accent_h", "set_bright_link_h", "set_bright_h", "set_bright_h", "set_haptics_h", "set_menuhaptics_h", "set_anim_h",    "set_shake_h",  "set_scrape_h",
                              "set_scrape_h", "set_rasync_h",  "set_panel_style_h", "set_panel_actions_h", "set_update_h",      "set_browser_h", "set_uninstall_h", "set_delete_h", "set_logout_h"};
    int i = selection[PG_SETTINGS];
    draw_text_wrapped(320, 150, T(A[i]), 28, theme.draw_text, CENTER, true, 560, 2);
    draw_text_wrapped(320, 230, T(cloud_ && i == S_DELETE ? "set_delete_cloud_h" : H[i]), 18, theme.text_dim, CENTER, false, 540, 6);
    const char *du = lookup(&tb_status, "scrape");
    if (i == S_UPDATE && !strcmp(lookup(&tb_update, "state"), "available") && *lookup(&tb_update, "notes"))
      draw_text_wrapped(320, 340, lookup(&tb_update, "notes"), 16, theme.accent, CENTER, false, 540, 4);
    if ((i == S_SCRAPE || i == S_SCRAPE_NOW) && *du) {
      snprintf(b, sizeof b, "%s: %s", T("scrape_status"), du);
      draw_text(320, 400, b, 17, theme.accent, CENTER, true, 560);
    }
    break;
  }
  }
  draw_battery();
}

// ---- girdi
static struct {
  bool present, scrolled, keys_;
  float x, y, initial_, hy;
  double t;
} touch_;
static void on_dpad(int dx, int dy) {
  int n = row_count(), *s = &selection[page], e = *s;
  confirm_remove = -1;
  if (page == PG_HOME) {
    int x = CLAMP(*s % 3 + dx, 0, 2), y = CLAMP(*s / 3 + dy, 0, 1);
    *s = y * 3 + x;
  } else if (dy) *s = n ? (*s + dy + n) % n : 0;
  else if (page == PG_AVATAR) change_avatar(*s, dx);
  else if (page == PG_SETTINGS && (*s == S_LANG || *s == S_LOOK || *s == S_ACCENT || *s == S_BRIGHT_TOP || *s == S_BRIGHT_BOTTOM || *s == S_HAPTICS || *s == S_ANIM || *s == S_PANEL_STYLE)) change_setting(*s, dx);
  else if (n) *s = CLAMP(*s + dx * 6, 0, n - 1);
  if (*s != e || dx) {
    vibrate_menu();
    if (page == PG_FRIENDS) avatar_do(MOVE_WAVE);
    if (page != PG_HOME) ensure_visible();
  }
  dirty = true;
}
static void dokun(float x, float y) {
  if (y < 46) {
    if (x < 120) {
      vibrate(16, .7f);
      go_back();
    }
    return;
  }
  if (page == PG_HOME) {
    for (int i = 0; i < 6; i++) {
      float a = 20 + i % 3 * 204, b = 66 + i / 3 * 200;
      if (x >= a && x < a + 192 && y >= b && y < b + 186) activate_row(i);
    }
    return;
  }
  int i = (y - LIST_TOP + scroll_y) / row_height();
  if (i < 0 || i >= row_count()) return;
  if (page == PG_AVATAR && i) {
    selection[PG_AVATAR] = i;
    int n = i < AV_CODE_ROW ? AVATAR_OPTION[i - 1].count : 0, k = n - (int)ceilf((612 + 4 - x) / 39);
    if (k >= 0 && k < n) {
      set_avatar(i - 1, k);
      vibrate(16, .7f);
    }
    dirty = true;
    return;
  }
  if ((page == PG_GAMES || page == PG_TIME || page == PG_FRIENDS) && i != selection[page] && i + (page != PG_FRIENDS)) {
    selection[page] = i;
    confirm_remove = -1;
    avatar_do(MOVE_WAVE);
    vibrate_menu();
    return;
  } // ilk dokunus secer, ikincisi acar
  activate_row(i);
}
static double repeat_at;
static int repeat_key;
static void on_event(const SDL_Event *e) {
  int p;
  float x, y;
  bool b;
  last_input = now_sec();
  if (kb_is_open()) {
    kb_event(e);
    dirty = true;
    return;
  }
  if (e->type == SDL_QUIT) {
    es_push_event(e);
    quit_ = true;
    return;
  }
  if (e->type == SDL_MOUSEBUTTONDOWN) {
    if (panel_hit(e->button.x, e->button.y, &p, &x, &y) && p == BOTTOM) {
      touch_.present = true;
      touch_.scrolled = false;
      touch_.x = x;
      touch_.y = touch_.hy = y;
      touch_.initial_ = scroll_y;
      touch_.t = now_sec();
      speed = 0;
    }
    return;
  }
  if (e->type == SDL_MOUSEMOTION && touch_.present) {
    if (panel_hit(e->motion.x, e->motion.y, &p, &x, &y) && p == BOTTOM) {
      if (fabsf(y - touch_.y) > 10) touch_.scrolled = true;
      if (touch_.scrolled && page != PG_HOME) {
        double t = now_sec();
        float v = -(y - touch_.hy) / fmax(.004, t - touch_.t);
        speed = speed * .4f + v * .6f;
        touch_.hy = y;
        touch_.t = t;
        scroll_y = CLAMP(touch_.initial_ - (y - touch_.y), 0, scroll_max());
        dirty = true;
      }
    }
    return;
  }
  if (e->type == SDL_MOUSEBUTTONUP && touch_.present) {
    touch_.present = false;
    if (!touch_.scrolled) dokun(touch_.x, touch_.y);
    else if (now_sec() - touch_.t > .08) speed = 0;
    return;
  }
  int t = button_from_event(e, &b);
  if (!t || (e->type == SDL_KEYDOWN && e->key.repeat)) return;
  if (!b) {
    if (t == repeat_key) repeat_at = 0;
    return;
  }
  if (t >= K_UP && t <= K_RIGHT) {
    repeat_at = now_sec() + .35;
    repeat_key = t;
  }
  switch (t) {
  case K_UP: on_dpad(0, -1); break;
  case K_DOWN: on_dpad(0, 1); break;
  case K_LEFT: on_dpad(-1, 0); break;
  case K_RIGHT: on_dpad(1, 0); break;
  case K_A: activate_row(selection[page]); break;
  case K_B:
    vibrate(16, .7f);
    go_back();
    break;
  case K_X:
    if (page == PG_AVATAR) {
      avatar_random();
      theme_dirty = true;
      avatar_do(MOVE_CHEER);
      vibrate(16, .7f);
    }
    break;
  case K_L:
    if (page == PG_AVATAR) yaw_goal -= .7854f;
    else if (page != PG_HOME) on_dpad(0, -1);
    break;
  case K_R:
    if (page == PG_AVATAR) yaw_goal += .7854f;
    else if (page != PG_HOME) on_dpad(0, 1);
    break;
  }
  dirty = true;
}
static void draw_frame(void) {
  if (!gfx_begin(win_)) return;
  if (kb_is_open()) kb_draw();
  else {
    if (!single_panel) draw_top();
    draw_bottom();
  }
  if (volume_osd_active()) volume_osd_draw();
  gfx_end();
  REAL(SDL_GL_SwapWindow)(win_);
}
static void theme_reload(void) { // ES menzilindeki ad ve avatar resimleri yazilir, F5 temayi yeniden yukler
  if (gfx_begin(win_)) {
    avatar_save_images();
    gfx_end();
  }
  SDL_Event e = {0};
  e.type = SDL_KEYDOWN;
  e.key.keysym.sym = SDLK_F5;
  es_push_event(&e);
  e.type = SDL_KEYUP;
  es_push_event(&e);
}
void profile_write(SDL_Window *w) {
  win_ = w;
  theme_reload();
} // ilk acilista varsayilan avatar
void account_run(SDL_Window *w) {
  win_ = w;
  quit_ = theme_dirty = lang_changed = es_changed = false;
  es_setting("subset.gorunum", "acik", look_pending, sizeof look_pending);
  es_setting("ThemeColorSet", "turkuaz", accent_pending, sizeof accent_pending);
  cloud_ = server_ready();
  deleting = waiting = asked = false;
  *form_mail = 0;
  page = has_account() ? PG_HOME : !cloud_ ? PG_SETUP : *lookup(&tb_cloud, "verify") ? PG_VERIFY : PG_WELCOME;
  ny = 0;
  transition = 0;
  yaw = yaw_goal = focus = 0;
  last_input = now_sec();
  avatar_do(MOVE_WAVE);
  repeat_at = 0;
  touch_.present = false;
  vibrate(16, .7f);
  refresh_tables();
  struct stat s;
  if ((linked() || (cloud_ && has_account())) && (stat(DATA_DIR "/profile.tsv", &s) || time(NULL) - s.st_mtime > 120)) run_sync("account", "");
  double once = now_sec();
  while (!quit_) {
    SDL_Event e;
    bool active_ = dirty || transition != 0 || fabsf(speed) > 1 || kb_is_open() || repeat_at ||
                   !strcmp(cell(&tb_status, 0, 0), "busy") || now_sec() < toast_until;
    // canli avatar: bir dakika dokunulmazsa durur, pil harcamaz
    active_ |= !single_panel && page != PG_GAMES && page != PG_ACH && page != PG_TIME && page != PG_SETTINGS &&
               now_sec() - last_input < 60;
    if (!active_ && REAL(SDL_WaitEventTimeout)(&e, 250)) on_event(&e);
    while (REAL(SDL_PollEvent)(&e)) on_event(&e);
    double z = now_sec();
    float dt = fmin(z - once, .05);
    once = z;
    if (repeat_at && z > repeat_at) {
      repeat_at = z + .075;
      on_dpad(repeat_key == K_RIGHT ? 1 : repeat_key == K_LEFT ? -1 : 0, repeat_key == K_DOWN ? 1 : repeat_key == K_UP ? -1 : 0);
    }
    if (!touch_.present && fabsf(speed) > 1) {
      scroll_y += speed * dt;
      speed *= expf(-4.5f * dt);
      if (scroll_y < 0 || scroll_y > scroll_max()) {
        scroll_y = CLAMP(scroll_y, 0, scroll_max());
        speed = 0;
      }
    }
    float face = page == PG_AVATAR && selection[PG_AVATAR] >= 1 && selection[PG_AVATAR] <= 8;
    yaw += (yaw_goal - yaw) * (1 - expf(-9 * dt));
    focus += (face - focus) * (1 - expf(-7 * dt));
    if (page == PG_AVATAR) avatar_seen = true;
    if (transition != 0) {
      transition *= expf(-16 * dt);
      if (fabsf(transition) < .01f) transition = 0;
    }
    if (z - last_refresh > .4) {
      last_refresh = z;
      refresh_tables();
    }
    if (active_ || dirty || volume_osd_active()) {
      dirty = false;
      draw_frame();
    }
  }
  wipe_form();
  push_profile();
  if (lang_changed || es_changed) {
    const char *a[] = {"/bin/sh", BASE_DIR "/restart-ui.sh", es_changed ? "set" : NULL, "subset.gorunum", look_pending, "ThemeColorSet", accent_pending, NULL};
    if (gfx_begin(win_)) {
      avatar_save_images();
      gfx_end();
    }
    spawn(a);
    return;
  }
  if (theme_dirty) theme_reload();
  capture_frame();
}
