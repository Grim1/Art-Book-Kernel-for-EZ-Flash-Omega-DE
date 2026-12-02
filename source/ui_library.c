//Game library index for the genre / year view and the random pick.
//LIBRARY_FILE lists every .gba on the SD card (outside /SYSTEM and /BACKUP) with its
//game code and the year and genre from /SYSTEM/META/<code>.txt (made by the PC tool).
//It is built the first time it's needed and again when the user asks for a rescan.
#include <gba_base.h>
#include <gba_input.h>
#include <gba_systemcalls.h>
#include <string.h>
#include <stdio.h>

#include "ez_define.h"
#include "ff.h"
#include "ezkernel.h"
#include "ui_browser.h"

#define LIB_MAGIC     "LIB1"
#define LIB_MAX_DEPTH 6
#define LIB_CHUNK     16                        //records read at a time
#define PATH_BUF      ((char*)(pReadCache + 0x1000))   //game paths of one group
#define PATH_MAX_N    200
#define PATH_STRIDE   256

#define MAX_GROUPS    64
#define GROUP_LEN     24

//Work buffers in pReadCache, past the cover (0x10000) and metadata (0x16000) areas.
#define lib_buf      ((LIB_REC*)(pReadCache + 0x1A000))                   //LIB_CHUNK records
#define group_name   ((char (*)[GROUP_LEN])(pReadCache + 0x1B000))        //MAX_GROUPS names
#define group_count  ((u16*)(pReadCache + 0x1B000 + MAX_GROUPS * GROUP_LEN))
static FILINFO lib_fi EWRAM_BSS;
static char lib_path[MAX_path_len] EWRAM_BSS;
static FIL lib_out;
static u32 lib_n;

//---------------------------------------------------------------------------------
static u32 is_gba_name(const char *n)
{
	const char *dot = strrchr(n, '.');
	return dot && !strcasecmp(dot, ".gba");
}

//year and first genre from /SYSTEM/META/<code>.txt
static void meta_fields(const char *code, LIB_REC *r)
{
	FIL f;
	UINT br = 0;
	char path[40], buf[512];
	char *p;
	sprintf(path, "/SYSTEM/META/%.4s.txt", code);
	if(f_open(&f, path, FA_READ) != FR_OK) return;
	f_read(&f, buf, sizeof(buf) - 1, &br);
	f_close(&f);
	buf[br] = 0;
	for(p = buf; *p; ){
		char *line = p;
		while(*p && *p != '\n') p++;
		if(*p) *p++ = 0;
		u32 len = strlen(line);
		if(len && line[len-1] == '\r') line[--len] = 0;
		if(!strncmp(line, "year=", 5)){
			u32 y = 0, i;
			for(i = 5; i < 9 && line[i] >= '0' && line[i] <= '9'; i++) y = y * 10 + line[i] - '0';
			if(i == 9) r->year = y;
		}
		else if(!strncmp(line, "genre=", 6)){
			//first genre only: "Role-Playing (RPG), Action" -> "Role-Playing (RPG)"
			u32 i;
			const char *g = line + 6;
			for(i = 0; i < sizeof(r->genre) - 1 && g[i] && g[i] != ',' && g[i] != '/' && g[i] != '>' && g[i] != ';'; i++)
				r->genre[i] = g[i];
			while(i && r->genre[i-1] == ' ') i--;
			r->genre[i] = 0;
		}
	}
}

static void lib_add(const char *path)
{
	FIL f;
	UINT br = 0, bw;
	LIB_REC r;
	memset(&r, 0, sizeof(r));
	strncpy(r.path, path, sizeof(r.path) - 1);
	if(f_open(&f, path, FA_READ) == FR_OK){
		f_lseek(&f, 0xAC);
		f_read(&f, r.code, 4, &br);
		f_close(&f);
	}
	u32 i, ok = (br == 4);
	for(i = 0; i < 4 && ok; i++){
		char c = r.code[i];
		if(!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) ok = 0;
	}
	if(!ok) memset(r.code, 0, 4);
	else meta_fields(r.code, &r);
	f_write(&lib_out, &r, sizeof(r), &bw);
	lib_n++;
	if((lib_n & 7) == 0){
		char msg[32];
		sprintf(msg, "Finding games... %lu", lib_n);
		UI_status(msg, C_ACCENT);
	}
}

//lib_path holds the folder; children are appended and cut off again.
static void lib_scan(u32 depth)
{
	DIR d;
	u32 len = strlen(lib_path);
	if(f_opendir(&d, len ? lib_path : "/") != FR_OK) return;
	while(f_readdir(&d, &lib_fi) == FR_OK && lib_fi.fname[0]){
		if(lib_fi.fattrib & (AM_HID | AM_SYS)) continue;
		if(lib_fi.fname[0] == '.') continue;
		u32 is_dir = (lib_fi.fattrib & AM_DIR) != 0;
		if(!is_dir && !is_gba_name(lib_fi.fname)) continue;
		if(len + 1 + strlen(lib_fi.fname) >= sizeof(((LIB_REC*)0)->path)) continue;
		lib_path[len] = '/';
		strcpy(lib_path + len + 1, lib_fi.fname);
		if(is_dir){
			if(depth == 0 && (!strcasecmp(lib_fi.fname, "SYSTEM") || !strcasecmp(lib_fi.fname, "BACKUP"))){
				lib_path[len] = 0;
				continue;
			}
			if(depth + 1 < LIB_MAX_DEPTH) lib_scan(depth + 1);
		}
		else lib_add(lib_path);
		lib_path[len] = 0;
	}
	f_closedir(&d);
}

u32 LIB_build(void)
{
	UINT bw;
	u32 head[2] = { 0, 0 };
	memcpy(head, LIB_MAGIC, 4);
	if(f_open(&lib_out, LIBRARY_FILE, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return 0;
	f_write(&lib_out, head, sizeof(head), &bw);
	lib_n = 0;
	lib_path[0] = 0;
	UI_status("Finding games...", C_ACCENT);
	lib_scan(0);
	head[1] = lib_n;
	f_lseek(&lib_out, 0);
	f_write(&lib_out, head, sizeof(head), &bw);
	f_close(&lib_out);
	return lib_n;
}

//Number of games in the index; builds it first if there is none.
u32 LIB_count(void)
{
	FIL f;
	UINT br = 0;
	u32 head[2];
	if(f_open(&f, LIBRARY_FILE, FA_READ) == FR_OK){
		f_read(&f, head, sizeof(head), &br);
		f_close(&f);
		if(br == sizeof(head) && !memcmp(head, LIB_MAGIC, 4)) return head[1];
	}
	return LIB_build();
}

u32 LIB_read(u32 index, LIB_REC *rec)
{
	FIL f;
	UINT br = 0;
	if(f_open(&f, LIBRARY_FILE, FA_READ) != FR_OK) return 0;
	f_lseek(&f, 8 + index * sizeof(LIB_REC));
	f_read(&f, rec, sizeof(LIB_REC), &br);
	f_close(&f);
	rec->path[sizeof(rec->path) - 1] = 0;
	return br == sizeof(LIB_REC);
}

//Calls fn for every record; stops early when fn returns non-zero.
u32 LIB_each(u32 (*fn)(const LIB_REC *r, void *arg), void *arg)
{
	FIL f;
	UINT br;
	u32 i, stop = 0;
	if(f_open(&f, LIBRARY_FILE, FA_READ) != FR_OK) return 0;
	f_lseek(&f, 8);
	while(!stop && f_read(&f, lib_buf, LIB_CHUNK * sizeof(LIB_REC), &br) == FR_OK && br >= sizeof(LIB_REC)){
		for(i = 0; i < br / sizeof(LIB_REC) && !stop; i++){
			lib_buf[i].path[sizeof(lib_buf[i].path) - 1] = 0;
			stop = fn(&lib_buf[i], arg);
		}
	}
	f_close(&f);
	return stop;
}

//---------------------------------------------------------------------------------
//Groups
static u32 by_year;
static u32 n_groups;

static void group_label(const LIB_REC *r, char *out)
{
	if(by_year){
		if(r->year >= 1980 && r->year < 2100) sprintf(out, "%u", r->year);
		else strcpy(out, "Unknown");
	}
	else{
		strncpy(out, r->genre[0] ? r->genre : "Unknown", GROUP_LEN - 1);
		out[GROUP_LEN - 1] = 0;
	}
}

static u32 add_group(const LIB_REC *r, void *arg)
{
	char label[GROUP_LEN];
	u32 i;
	(void)arg;
	group_label(r, label);
	for(i = 0; i < n_groups; i++)
		if(!strcasecmp(group_name[i], label)){ group_count[i]++; return 0; }
	if(n_groups < MAX_GROUPS){
		strcpy(group_name[n_groups], label);
		group_count[n_groups++] = 1;
	}
	return 0;
}

//"Unknown" sorts last; years by number, genres by name.
static int group_cmp(u32 a, u32 b)
{
	u32 ua = !strcmp(group_name[a], "Unknown"), ub = !strcmp(group_name[b], "Unknown");
	if(ua != ub) return ua ? 1 : -1;
	return strcasecmp(group_name[a], group_name[b]);
}

static void sort_groups(void)
{
	u32 i, j;
	char t[GROUP_LEN];
	for(i = 1; i < n_groups; i++){
		for(j = i; j > 0 && group_cmp(j - 1, j) > 0; j--){
			u16 c = group_count[j]; group_count[j] = group_count[j-1]; group_count[j-1] = c;
			strcpy(t, group_name[j]); strcpy(group_name[j], group_name[j-1]); strcpy(group_name[j-1], t);
		}
	}
}

typedef struct { const char *label; u32 n; } PICK_ARG;

static u32 add_path(const LIB_REC *r, void *arg)
{
	PICK_ARG *a = (PICK_ARG*)arg;
	char label[GROUP_LEN];
	group_label(r, label);
	if(strcasecmp(label, a->label)) return 0;
	strcpy(PATH_BUF + a->n * PATH_STRIDE, r->path);
	return ++a->n >= PATH_MAX_N;
}

static int path_cmp(const char *a, const char *b)
{
	const char *x = strrchr(a, '/'), *y = strrchr(b, '/');
	return strcasecmp(x ? x + 1 : a, y ? y + 1 : b);
}

static void sort_paths(u32 n)
{
	char t[PATH_STRIDE];
	u32 i, j;
	for(i = 1; i < n; i++){
		for(j = i; j > 0 && path_cmp(PATH_BUF + (j-1) * PATH_STRIDE, PATH_BUF + j * PATH_STRIDE) > 0; j--){
			memcpy(t, PATH_BUF + j * PATH_STRIDE, PATH_STRIDE);
			memcpy(PATH_BUF + j * PATH_STRIDE, PATH_BUF + (j-1) * PATH_STRIDE, PATH_STRIDE);
			memcpy(PATH_BUF + (j-1) * PATH_STRIDE, t, PATH_STRIDE);
		}
	}
}

//Genre / year view. Returns UI_PLAY_PATH with UI_launch_path set, or 0xBB for B.
u32 UI_browse_groups(void)
{
	static u32 last_group[2];
	u32 rescan = 0;
	while(1){
		if(rescan){ LIB_build(); rescan = 0; }
		if(!LIB_count()){
			UI_dialog("LIBRARY", 2);
			UI_dialog_line(0, "No .gba games found", C_TEXT);
			UI_dialog_line(1, "on the SD card.", C_TEXT);
			UI_dialog_hint("B OK");
			while(1){ VBlankIntrWait(); scanKeys(); if(keysDown() & (KEY_A | KEY_B)) break; }
			return 0xBB;
		}
		n_groups = 0;
		LIB_each(add_group, 0);
		sort_groups();
		u32 g = UI_show_groups(by_year ? "By year     SELECT genre" : "By genre    SELECT year",
		                       group_name[0], GROUP_LEN, group_count, n_groups, last_group[by_year]);
		if(g == 0xBB) return 0xBB;
		if(g == UI_GROUPS_SWITCH){ by_year = !by_year; continue; }
		if(g == UI_GROUPS_RESCAN){ rescan = 1; continue; }
		last_group[by_year] = g;

		PICK_ARG a = { group_name[g], 0 };
		char title[GROUP_LEN];
		strcpy(title, group_name[g]);
		LIB_each(add_path, &a);
		sort_paths(a.n);
		u32 r = UI_show_list(title, PATH_BUF, PATH_STRIDE, a.n);
		if(r != 0xBB){
			strncpy(UI_launch_path, PATH_BUF + r * PATH_STRIDE, sizeof(UI_launch_path) - 1);
			UI_launch_path[sizeof(UI_launch_path) - 1] = 0;
			return UI_PLAY_PATH;
		}
	}
}
