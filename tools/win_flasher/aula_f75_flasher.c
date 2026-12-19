#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "resources.h"

#define DEVICE_NAME     "aula-f75"
#define FIRMWARE_SIZE   61440u /* 0xF000: application + settings/keymap/marker */
#define FULL_FLASH_SIZE 65536u /* 0x10000: full flash including 4 KB bootloader */
#define KEEP_START      58368u /* 0xE400: dynamic keymap + settings start */
#define KEEP_END        60928u /* 0xEE00: end exclusive (before boot marker) */
#define KEYMAP_START    58368u /* 0xE400: 4 x 512 B dynamic keymap / Vial store */
#define KEYMAP_END      60416u /* 0xEC00 */
#define SETTINGS_START  60416u /* 0xEC00: 1 x 512 B user_settings sector */
#define SETTINGS_END    60928u /* 0xEE00 */

#define BACKUP_FW_PREFIX   "f75_backup_firmware"
#define BACKUP_FULL_PREFIX "f75_backup_full"
#define BACKUP_EXT         ".bin"

#define MAX_BACKUPS 256
#define PATH_CAP    1024

typedef struct {
    char  path[PATH_CAP];
    char  name[MAX_PATH];
    DWORD size;
} backup_entry_t;

typedef struct {
    char exe_dir[PATH_CAP];
    char backup_dir[PATH_CAP];
    char temp_dir[PATH_CAP];
    char sinowisp_path[PATH_CAP];
    char firmware_hex_path[PATH_CAP];
    bool temp_ready;
} app_ctx_t;

/* -------------------------------------------------------------------------- */
/* Console / string helpers                                                   */
/* -------------------------------------------------------------------------- */

static void enable_vt_console(void)
{
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(hOut, &mode)) {
            SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
}

static bool read_line(char *buf, size_t cap)
{
    if (!fgets(buf, (int)cap, stdin)) {
        return false;
    }
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
        buf[--len] = '\0';
    }
    /* Trim leading and trailing whitespace */
    size_t start = 0;
    while (start < len && isspace((unsigned char)buf[start])) {
        start++;
    }
    while (len > start && isspace((unsigned char)buf[len - 1])) {
        len--;
    }
    if (start > 0) {
        memmove(buf, buf + start, len - start);
    }
    buf[len - start] = '\0';
    return true;
}

static bool ask_yes_no(const char *prompt)
{
    char line[64];
    for (;;) {
        printf("%s [y/N]: ", prompt);
        fflush(stdout);
        if (!read_line(line, sizeof(line))) {
            return false;
        }
        if (line[0] == '\0') {
            return false;
        }
        if (_stricmp(line, "y") == 0 || _stricmp(line, "yes") == 0) {
            return true;
        }
        if (_stricmp(line, "n") == 0 || _stricmp(line, "no") == 0) {
            return false;
        }
        printf("Please enter 'y' or 'n'.\n");
    }
}

static bool ask_confirm_exact_confirm(const char *prompt)
{
    char line[64];
    printf("%s\nType CONFIRM (all caps) to proceed, or press Enter to cancel: ", prompt);
    fflush(stdout);
    if (!read_line(line, sizeof(line))) {
        return false;
    }
    return strcmp(line, "CONFIRM") == 0;
}

static void wait_before_exit(void)
{
    char line[16];
    printf("\nPress Enter to exit...");
    fflush(stdout);
    (void)fgets(line, sizeof(line), stdin);
}

/* -------------------------------------------------------------------------- */
/* Filesystem & path utilities                                                */
/* -------------------------------------------------------------------------- */

static bool file_exists(const char *path)
{
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static bool get_file_size_u32(const char *path, DWORD *out_size)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
        return false;
    }
    if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
        return false;
    }
    if (fad.nFileSizeHigh != 0) {
        return false;
    }
    *out_size = fad.nFileSizeLow;
    return true;
}

static bool read_all_file(const char *path, uint8_t **out_buf, size_t *out_len)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return false;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return false;
    }
    rewind(fp);

    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(fp);
        return false;
    }
    size_t n = (sz > 0) ? fread(buf, 1, (size_t)sz, fp) : 0;
    fclose(fp);
    if (n != (size_t)sz) {
        free(buf);
        return false;
    }
    buf[n]   = '\0';
    *out_buf = buf;
    *out_len = n;
    return true;
}

static bool write_all_file(const char *path, const uint8_t *data, size_t len)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return false;
    }
    size_t n   = (len > 0) ? fwrite(data, 1, len, fp) : 0;
    int    err = ferror(fp);
    if (fclose(fp) != 0 || err || n != len) {
        return false;
    }
    return true;
}

static void strip_trailing_seps(char *path)
{
    size_t len = strlen(path);
    /* Keep drive root like "C:\" intact */
    while (len > 3 && (path[len - 1] == '\\' || path[len - 1] == '/')) {
        path[--len] = '\0';
    }
    if (len == 3 && isalpha((unsigned char)path[0]) && path[1] == ':' && (path[2] == '\\' || path[2] == '/')) {
        return;
    }
    while (len > 1 && (path[len - 1] == '\\' || path[len - 1] == '/') && !(len == 3 && path[1] == ':')) {
        path[--len] = '\0';
    }
}

static void join_path(char *out, size_t cap, const char *dir, const char *name)
{
    size_t dlen    = strlen(dir);
    size_t nlen    = strlen(name);
    bool   has_sep = (dlen > 0 && (dir[dlen - 1] == '\\' || dir[dlen - 1] == '/'));
    size_t need    = dlen + (has_sep ? 0u : 1u) + nlen + 1u;
    if (need > cap) {
        if (cap > 0) {
            out[0] = '\0';
        }
        return;
    }
    memcpy(out, dir, dlen);
    size_t pos = dlen;
    if (!has_sep) {
        out[pos++] = '\\';
    }
    memcpy(out + pos, name, nlen + 1u);
}

static void delete_dir_recursive(const char *dir)
{
    char pattern[PATH_CAP];
    join_path(pattern, sizeof(pattern), dir, "*");

    WIN32_FIND_DATAA fd;
    HANDLE           h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) {
                continue;
            }
            char child[PATH_CAP];
            join_path(child, sizeof(child), dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                delete_dir_recursive(child);
            } else {
                SetFileAttributesA(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileA(child);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryA(dir);
}

/* -------------------------------------------------------------------------- */
/* Embedded resource handling                                                 */
/* -------------------------------------------------------------------------- */

static bool load_embedded_resource(WORD res_id, const uint8_t **out_ptr, DWORD *out_size)
{
    HRSRC hRes = FindResourceA(NULL, MAKEINTRESOURCEA(res_id), RT_RCDATA);
    if (!hRes) {
        return false;
    }
    DWORD size = SizeofResource(NULL, hRes);
    if (size == 0) {
        return false;
    }
    HGLOBAL hMem = LoadResource(NULL, hRes);
    if (!hMem) {
        return false;
    }
    const void *ptr = LockResource(hMem);
    if (!ptr) {
        return false;
    }
    *out_ptr  = (const uint8_t *)ptr;
    *out_size = size;
    return true;
}

static bool init_app_context(app_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));

    char  exe_path[MAX_PATH];
    DWORD len = GetModuleFileNameA(NULL, exe_path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        fprintf(stderr, "error: could not resolve executable path (err=%lu)\n", GetLastError());
        return false;
    }

    char *last_bs = strrchr(exe_path, '\\');
    char *last_fs = strrchr(exe_path, '/');
    char *sep     = (last_bs > last_fs) ? last_bs : last_fs;
    if (!sep) {
        snprintf(ctx->exe_dir, sizeof(ctx->exe_dir), ".");
    } else if (sep == exe_path + 2 && exe_path[1] == ':') {
        snprintf(ctx->exe_dir, sizeof(ctx->exe_dir), "%.*s", 3, exe_path);
    } else {
        *sep = '\0';
        snprintf(ctx->exe_dir, sizeof(ctx->exe_dir), "%s", exe_path);
    }

    snprintf(ctx->backup_dir, sizeof(ctx->backup_dir), "%s", ctx->exe_dir);

    char  temp_base[MAX_PATH];
    DWORD tlen = GetTempPathA(MAX_PATH, temp_base);
    if (tlen == 0 || tlen >= MAX_PATH) {
        fprintf(stderr, "error: GetTempPathA failed\n");
        return false;
    }
    strip_trailing_seps(temp_base);

    snprintf(ctx->temp_dir, sizeof(ctx->temp_dir), "%s\\aula-f75-flasher-%lu-%lu", temp_base, (unsigned long)GetCurrentProcessId(), (unsigned long)GetTickCount());
    if (!CreateDirectoryA(ctx->temp_dir, NULL)) {
        fprintf(stderr, "error: could not create temp dir %s (err=%lu)\n", ctx->temp_dir, GetLastError());
        return false;
    }
    ctx->temp_ready = true;

    join_path(ctx->sinowisp_path, sizeof(ctx->sinowisp_path), ctx->temp_dir, "sinowisp.exe");
    join_path(ctx->firmware_hex_path, sizeof(ctx->firmware_hex_path), ctx->temp_dir, "aula-f75_default_smk.hex");

    const uint8_t *data = NULL;
    DWORD          size = 0;

    if (!load_embedded_resource(IDR_SINOWISP_EXE, &data, &size) || !write_all_file(ctx->sinowisp_path, data, size)) {
        fprintf(stderr, "error: failed to extract embedded sinowisp.exe\n");
        return false;
    }

    if (!load_embedded_resource(IDR_FIRMWARE_HEX, &data, &size) || !write_all_file(ctx->firmware_hex_path, data, size)) {
        fprintf(stderr, "error: failed to extract embedded firmware hex\n");
        return false;
    }

    return true;
}

static void cleanup_app_context(app_ctx_t *ctx)
{
    if (ctx->temp_ready && ctx->temp_dir[0] != '\0') {
        delete_dir_recursive(ctx->temp_dir);
        ctx->temp_ready = false;
    }
}

/* -------------------------------------------------------------------------- */
/* Intel HEX parser/writer (matching tools/flash.py & utils/flash_keep.py)    */
/* -------------------------------------------------------------------------- */

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static bool hex_byte(const char *p, uint8_t *out)
{
    int hi = hex_nibble(p[0]);
    int lo = hex_nibble(p[1]);
    if (hi < 0 || lo < 0) {
        return false;
    }
    *out = (uint8_t)((hi << 4) | lo);
    return true;
}

static bool parse_ihex(const uint8_t *raw, size_t raw_len, uint8_t mem[65536], bool present[65536])
{
    memset(mem, 0xFF, 65536);
    memset(present, 0, 65536);

    uint32_t base    = 0;
    size_t   pos     = 0;
    size_t   line_no = 0;

    while (pos < raw_len) {
        line_no++;
        size_t start = pos;
        while (pos < raw_len && raw[pos] != '\n' && raw[pos] != '\r') {
            pos++;
        }
        size_t end = pos;
        while (pos < raw_len && (raw[pos] == '\n' || raw[pos] == '\r')) {
            pos++;
        }

        while (start < end && isspace((unsigned char)raw[start])) {
            start++;
        }
        while (end > start && isspace((unsigned char)raw[end - 1])) {
            end--;
        }
        if (start == end) {
            continue;
        }

        if (raw[start] != ':') {
            fprintf(stderr, "error: Intel HEX line %zu does not start with ':'\n", line_no);
            return false;
        }
        size_t hex_chars = end - (start + 1);
        if (hex_chars < 10 || (hex_chars % 2) != 0) {
            fprintf(stderr, "error: Intel HEX line %zu has invalid length\n", line_no);
            return false;
        }

        size_t  rec_len = hex_chars / 2;
        uint8_t rec[260];
        if (rec_len > sizeof(rec)) {
            fprintf(stderr, "error: Intel HEX line %zu record too long\n", line_no);
            return false;
        }

        uint8_t sum = 0;
        for (size_t i = 0; i < rec_len; i++) {
            if (!hex_byte((const char *)(raw + start + 1 + i * 2), &rec[i])) {
                fprintf(stderr, "error: Intel HEX line %zu contains non-hex characters\n", line_no);
                return false;
            }
            sum = (uint8_t)(sum + rec[i]);
        }
        if (sum != 0) {
            fprintf(stderr, "error: Intel HEX line %zu bad checksum\n", line_no);
            return false;
        }

        uint8_t  count = rec[0];
        uint16_t addr  = (uint16_t)(((uint16_t)rec[1] << 8) | rec[2]);
        uint8_t  rtype = rec[3];
        if ((size_t)(count + 5) != rec_len) {
            fprintf(stderr, "error: Intel HEX line %zu byte count mismatch\n", line_no);
            return false;
        }

        if (rtype == 0x00) {
            for (uint8_t i = 0; i < count; i++) {
                uint32_t full_addr = base + (uint32_t)addr + i;
                if (full_addr >= 65536u) {
                    fprintf(stderr, "error: Intel HEX address 0x%X out of 64 KiB range\n", (unsigned)full_addr);
                    return false;
                }
                mem[full_addr]     = rec[4 + i];
                present[full_addr] = true;
            }
        } else if (rtype == 0x01) {
            break;
        } else if (rtype == 0x02) {
            if (count != 2) {
                return false;
            }
            base = (uint32_t)(((uint32_t)rec[4] << 8) | rec[5]) << 4;
        } else if (rtype == 0x04) {
            if (count != 2) {
                return false;
            }
            base = (uint32_t)(((uint32_t)rec[4] << 8) | rec[5]) << 16;
        }
    }

    return true;
}

static bool write_ihex(const char *path, const uint8_t mem[65536], const bool present[65536])
{
    FILE *fp = fopen(path, "w");
    if (!fp) {
        return false;
    }

    uint32_t a = 0;
    while (a < 65536u) {
        if (!present[a]) {
            a++;
            continue;
        }
        uint32_t start = a;
        uint8_t  count = 0;
        while (a < 65536u && present[a] && count < 16u) {
            count++;
            a++;
        }

        uint8_t sum = (uint8_t)(count + ((start >> 8) & 0xFFu) + (start & 0xFFu) + 0x00u);
        fprintf(fp, ":%02X%04X00", count, (unsigned)start);
        for (uint8_t i = 0; i < count; i++) {
            uint8_t b = mem[start + i];
            sum       = (uint8_t)(sum + b);
            fprintf(fp, "%02X", b);
        }
        fprintf(fp, "%02X\n", (uint8_t)(-sum));
    }
    fprintf(fp, ":00000001FF\n");

    int err = ferror(fp);
    if (fclose(fp) != 0 || err) {
        return false;
    }
    return true;
}

/* -------------------------------------------------------------------------- */
/* Process execution                                                          */
/* -------------------------------------------------------------------------- */

static int run_sinowisp(const app_ctx_t *ctx, const char *args_str)
{
    char cmdline[4096];
    snprintf(cmdline, sizeof(cmdline), "\"%s\" %s", ctx->sinowisp_path, args_str);

    printf("\n> sinowisp %s\n", args_str);
    fflush(stdout);

    STARTUPINFOA        si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessA(ctx->sinowisp_path, cmdline, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        fprintf(stderr, "error: failed to launch sinowisp.exe (err=%lu)\n", GetLastError());
        return -1;
    }

    WaitForSingleObject(pi.hProcess, INFINITE);

    DWORD exit_code = 1;
    if (!GetExitCodeProcess(pi.hProcess, &exit_code)) {
        exit_code = 1;
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)exit_code;
}

/* -------------------------------------------------------------------------- */
/* Backup discovery & auto-increment                                          */
/* -------------------------------------------------------------------------- */

static void compute_next_backup_paths(const char *backup_dir, char *out_fw, size_t fw_cap, char *out_full, size_t full_cap)
{
    char fw_base[PATH_CAP];
    char full_base[PATH_CAP];
    join_path(fw_base, sizeof(fw_base), backup_dir, BACKUP_FW_PREFIX BACKUP_EXT);
    join_path(full_base, sizeof(full_base), backup_dir, BACKUP_FULL_PREFIX BACKUP_EXT);

    if (!file_exists(fw_base) && !file_exists(full_base)) {
        snprintf(out_fw, fw_cap, "%s", fw_base);
        snprintf(out_full, full_cap, "%s", full_base);
        return;
    }

    for (unsigned idx = 1; idx < 100000u; idx++) {
        char fw_name[128];
        char full_name[128];
        snprintf(fw_name, sizeof(fw_name), "%s_%u%s", BACKUP_FW_PREFIX, idx, BACKUP_EXT);
        snprintf(full_name, sizeof(full_name), "%s_%u%s", BACKUP_FULL_PREFIX, idx, BACKUP_EXT);

        join_path(fw_base, sizeof(fw_base), backup_dir, fw_name);
        join_path(full_base, sizeof(full_base), backup_dir, full_name);

        if (!file_exists(fw_base) && !file_exists(full_base)) {
            snprintf(out_fw, fw_cap, "%s", fw_base);
            snprintf(out_full, full_cap, "%s", full_base);
            return;
        }
    }
}

static size_t list_backups_in_dir(const char *backup_dir, const char *prefix, backup_entry_t *out, size_t max_entries)
{
    char pattern[PATH_CAP];
    char glob_name[128];
    snprintf(glob_name, sizeof(glob_name), "%s*%s", prefix, BACKUP_EXT);
    join_path(pattern, sizeof(pattern), backup_dir, glob_name);

    size_t           count = 0;
    WIN32_FIND_DATAA fd;
    HANDLE           h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                continue;
            }
            if (count >= max_entries) {
                break;
            }
            snprintf(out[count].name, sizeof(out[count].name), "%s", fd.cFileName);
            join_path(out[count].path, sizeof(out[count].path), backup_dir, fd.cFileName);
            out[count].size = fd.nFileSizeLow;
            count++;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    return count;
}

/* -------------------------------------------------------------------------- */
/* Warnings & interactive actions                                             */
/* -------------------------------------------------------------------------- */

static void print_close_software_notice(void)
{
    printf("+-----------------------------------------------------------------------------+\n");
    printf("| IMPORTANT: CLOSE ALL KEYBOARD / RGB SOFTWARE BEFORE PROCEEDING              |\n");
    printf("|                                                                             |\n");
    printf("| Fully close (including system tray / background services):                  |\n");
    printf("|   - AULA F75 official / vendor software                                     |\n");
    printf("|   - OpenRGB (including any background OpenRGB SDK service)                  |\n");
    printf("|   - SignalRGB                                                               |\n");
    printf("|   - Vial (vial.rocks) or VIA browser tabs                                   |\n");
    printf("|   - Any other keyboard, macro, or RGB control software                      |\n");
    printf("|                                                                             |\n");
    printf("| Leaving these open can hold the USB/HID interface busy and cause flashing   |\n");
    printf("| to fail or stall.                                                           |\n");
    printf("+-----------------------------------------------------------------------------+\n\n");
}

static void print_banner_and_warning(const app_ctx_t *ctx)
{
    printf("===============================================================================\n");
    printf("  AULA F75 Vial Firmware Backup / Flash / Restore Tool (Bundled)\n");
    printf("===============================================================================\n");
    printf("Executable folder : %s\n", ctx->exe_dir);
    printf("Backup folder     : %s\n", ctx->backup_dir);
#ifdef FW_VERSION
    printf("Embedded firmware : %s\n", FW_VERSION);
#endif
    printf("\n");
    print_close_software_notice();
    printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!  WARNING  !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");
    printf("  This tool reads, erases, and overwrites the SH68F90A microcontroller flash\n");
    printf("  on your Epomaker x AULA F75 over USB ISP.\n");
    printf("\n");
    printf("  BEFORE PROCEEDING:\n");
    printf("    1. Connect the keyboard directly with its USB cable.\n");
    printf("    2. Set the keyboard mode switch to WIRED.\n");
    printf("    3. DO NOT unplug the cable or turn off your PC while flashing.\n");
    printf("    4. Keep your full backup safely; hardware revisions may differ.\n");
    printf("\n");
    printf("  RECOVERY IF SOMETHING GOES WRONG:\n");
    printf("    If flashing fails or is interrupted and the keyboard stops appearing over\n");
    printf("    USB (becomes unflashable via USB ISP), software tools cannot recover it.\n");
    printf("    You will need to open the case and use an ESP32 (e.g. ESP32-S3),\n");
    printf("    Raspberry Pi, or Arduino Nano with sinodude on the PCB's JTAG / ICP pads\n");
    printf("    to restore the full firmware dump (f75_backup_full*.bin).\n");
    printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n\n");
}

static bool do_backup(const app_ctx_t *ctx)
{
    char fw_dest[PATH_CAP];
    char full_dest[PATH_CAP];
    compute_next_backup_paths(ctx->backup_dir, fw_dest, sizeof(fw_dest), full_dest, sizeof(full_dest));

    printf("\n--- Firmware Backup ---\n");
    print_close_software_notice();
    printf("Backups will be saved to:\n");
    printf("  Full flash (64 KB, for hardware JTAG/ICP): %s\n", full_dest);
    printf("  Firmware   (60 KB, for USB ISP restore)  : %s\n\n", fw_dest);

    if (!ask_yes_no("Ensure the USB cable is plugged in and switch is on WIRED. Start backup?")) {
        printf("Backup cancelled.\n");
        return false;
    }

    char tmp_full[PATH_CAP];
    char tmp_fw[PATH_CAP];
    join_path(tmp_full, sizeof(tmp_full), ctx->temp_dir, "backup_full.bin");
    join_path(tmp_fw, sizeof(tmp_fw), ctx->temp_dir, "backup_fw.bin");
    DeleteFileA(tmp_full);
    DeleteFileA(tmp_fw);

    char args[2048];
    snprintf(args, sizeof(args), "read -d %s -s full --format bin \"%s\"", DEVICE_NAME, tmp_full);
    int rc = run_sinowisp(ctx, args);
    if (rc != 0) {
        fprintf(stderr, "error: sinowisp full backup failed (exit %d). Check cable, WIRED mode, and permissions.\n", rc);
        DeleteFileA(tmp_full);
        return false;
    }

    DWORD full_sz = 0;
    if (!get_file_size_u32(tmp_full, &full_sz) || full_sz != FULL_FLASH_SIZE) {
        fprintf(stderr, "error: full backup size mismatch (got %lu bytes, expected %u). Nothing saved.\n", (unsigned long)full_sz, FULL_FLASH_SIZE);
        DeleteFileA(tmp_full);
        return false;
    }

    snprintf(args, sizeof(args), "read -d %s -s firmware --format bin \"%s\"", DEVICE_NAME, tmp_fw);
    rc = run_sinowisp(ctx, args);
    if (rc != 0) {
        fprintf(stderr, "error: sinowisp firmware backup failed (exit %d). Nothing saved.\n", rc);
        DeleteFileA(tmp_full);
        DeleteFileA(tmp_fw);
        return false;
    }

    DWORD fw_sz = 0;
    if (!get_file_size_u32(tmp_fw, &fw_sz) || fw_sz != FIRMWARE_SIZE) {
        fprintf(stderr, "error: firmware backup size mismatch (got %lu bytes, expected %u). Nothing saved.\n", (unsigned long)fw_sz, FIRMWARE_SIZE);
        DeleteFileA(tmp_full);
        DeleteFileA(tmp_fw);
        return false;
    }

    if (!CopyFileA(tmp_full, full_dest, TRUE)) {
        fprintf(stderr, "error: could not save full backup to %s (err=%lu)\n", full_dest, GetLastError());
        DeleteFileA(tmp_full);
        DeleteFileA(tmp_fw);
        return false;
    }
    if (!CopyFileA(tmp_fw, fw_dest, TRUE)) {
        fprintf(stderr, "error: could not save firmware backup to %s (err=%lu)\n", fw_dest, GetLastError());
        DeleteFileA(full_dest);
        DeleteFileA(tmp_full);
        DeleteFileA(tmp_fw);
        return false;
    }

    DeleteFileA(tmp_full);
    DeleteFileA(tmp_fw);

    printf("\nBackup completed and verified successfully:\n");
    printf("  [OK] %s (%lu bytes)\n", full_dest, (unsigned long)full_sz);
    printf("  [OK] %s (%lu bytes)\n", fw_dest, (unsigned long)fw_sz);
    return true;
}

static bool has_smk_keymap_header(const uint8_t *fw, size_t len)
{
    return len >= KEYMAP_END && fw[KEYMAP_START] == 0x56u && fw[KEYMAP_START + 1u] == 0x49u && fw[KEYMAP_START + 7u] == 0xA5u;
}

static bool has_smk_settings_header(const uint8_t *fw, size_t len)
{
    return len >= SETTINGS_END && fw[SETTINGS_START] == 0x5Au && fw[SETTINGS_START + 1u] == 0xA5u;
}

static bool build_merged_keep_hex(const uint8_t *hex_raw, size_t hex_len, const uint8_t *current_fw, size_t current_len, const char *out_merged_hex)
{
    if (current_len < KEEP_END) {
        fprintf(stderr, "error: current firmware dump too small (%zu bytes, need >= %u)\n", current_len, KEEP_END);
        return false;
    }

    uint8_t *mem     = (uint8_t *)malloc(65536u);
    bool    *present = (bool *)malloc(65536u * sizeof(bool));
    if (!mem || !present) {
        free(mem);
        free(present);
        fprintf(stderr, "error: out of memory\n");
        return false;
    }

    if (!parse_ihex(hex_raw, hex_len, mem, present)) {
        free(mem);
        free(present);
        return false;
    }

    for (uint32_t a = KEEP_START; a < KEEP_END; a++) {
        if (present[a]) {
            fprintf(stderr, "error: patched firmware has code at 0x%04X inside kept range 0x%04X-0x%04X; aborting.\n", (unsigned)a, KEEP_START, KEEP_END - 1u);
            free(mem);
            free(present);
            return false;
        }
    }

    bool keep_keymap   = has_smk_keymap_header(current_fw, current_len);
    bool keep_settings = has_smk_settings_header(current_fw, current_len);

    if (!keep_keymap && !keep_settings) {
        printf("Note: No existing SMK/Vial saved data detected (normal when upgrading from stock firmware).\n");
        printf("      Flashing cleanly with Vial defaults.\n");
    } else {
        if (keep_keymap) {
            printf("Preserving %u bytes from 0x%04X-0x%04X (SMK/Vial keymap & macros).\n", KEYMAP_END - KEYMAP_START, KEYMAP_START, KEYMAP_END - 1u);
            for (uint32_t a = KEYMAP_START; a < KEYMAP_END; a++) {
                mem[a]     = current_fw[a];
                present[a] = true;
            }
        } else {
            printf("Note: No SMK/Vial keymap header at 0x%04X; keymap will reset to defaults.\n", KEYMAP_START);
        }

        if (keep_settings) {
            printf("Preserving %u bytes from 0x%04X-0x%04X (SMK user settings).\n", SETTINGS_END - SETTINGS_START, SETTINGS_START, SETTINGS_END - 1u);
            for (uint32_t a = SETTINGS_START; a < SETTINGS_END; a++) {
                mem[a]     = current_fw[a];
                present[a] = true;
            }
        } else {
            printf("Note: No SMK settings header at 0x%04X; settings will reset to defaults.\n", SETTINGS_START);
        }
    }

    bool ok = write_ihex(out_merged_hex, mem, present);
    free(mem);
    free(present);
    if (!ok) {
        fprintf(stderr, "error: failed to write temporary merged hex %s\n", out_merged_hex);
    }
    return ok;
}

static bool do_flash_patched(const app_ctx_t *ctx, bool keep_settings)
{
    printf("\n--- Flash Bundled Vial Firmware (%s) ---\n", keep_settings ? "Keep keymap & settings" : "Clean flash - reset settings");
    print_close_software_notice();
    printf("WARNING: This will erase and overwrite the firmware on your connected AULA F75.\n");
    printf("Make sure the USB cable is plugged in, switch is on WIRED, and do not unplug.\n");
    printf("If flashing is interrupted or fails and the keyboard becomes unflashable over USB,\n");
    printf("you must open the case and use an ESP32, Raspberry Pi, or Arduino Nano with\n");
    printf("sinodude on the JTAG/ICP pads to restore your full backup.\n\n");

    if (!ask_confirm_exact_confirm("Ready to flash the bundled patched Vial firmware?")) {
        printf("Flash cancelled. Nothing was written to the keyboard.\n");
        return false;
    }

    char args[2048];
    if (!keep_settings) {
        snprintf(args, sizeof(args), "write -d %s --format ihex --reboot true --force \"%s\"", DEVICE_NAME, ctx->firmware_hex_path);
        int rc = run_sinowisp(ctx, args);
        if (rc != 0) {
            fprintf(stderr, "\nerror: flash failed (exit %d). Do not unplug if in ISP bootloader; retry flashing or use JTAG/ICP recovery.\n", rc);
            return false;
        }
        printf("\nFlash succeeded! Keyboard is rebooting into the patched Vial firmware.\n");
        return true;
    }

    /* Keep settings: read current firmware first, merge 0xE400..0xEDFF, then write */
    char tmp_cur[PATH_CAP];
    char tmp_merged[PATH_CAP];
    join_path(tmp_cur, sizeof(tmp_cur), ctx->temp_dir, "keep_current.bin");
    join_path(tmp_merged, sizeof(tmp_merged), ctx->temp_dir, "keep_merged.hex");
    DeleteFileA(tmp_cur);
    DeleteFileA(tmp_merged);

    printf("\nStep 1/2: Reading current flash to preserve 0x%04X-0x%04X...\n", KEEP_START, KEEP_END - 1u);
    snprintf(args, sizeof(args), "read -d %s -s firmware --format bin \"%s\"", DEVICE_NAME, tmp_cur);
    int rc = run_sinowisp(ctx, args);
    if (rc != 0) {
        fprintf(stderr, "\nerror: failed to read current flash (exit %d) -- nothing was written.\n", rc);
        DeleteFileA(tmp_cur);
        return false;
    }

    uint8_t *cur_buf = NULL;
    size_t   cur_len = 0;
    if (!read_all_file(tmp_cur, &cur_buf, &cur_len)) {
        fprintf(stderr, "\nerror: failed to read %s -- nothing was written.\n", tmp_cur);
        DeleteFileA(tmp_cur);
        return false;
    }
    DeleteFileA(tmp_cur);

    const uint8_t *hex_raw = NULL;
    DWORD          hex_len = 0;
    if (!load_embedded_resource(IDR_FIRMWARE_HEX, &hex_raw, &hex_len)) {
        free(cur_buf);
        fprintf(stderr, "\nerror: failed to load embedded firmware hex.\n");
        return false;
    }

    bool merged_ok = build_merged_keep_hex(hex_raw, (size_t)hex_len, cur_buf, cur_len, tmp_merged);
    free(cur_buf);
    if (!merged_ok) {
        DeleteFileA(tmp_merged);
        return false;
    }

    printf("\nStep 2/2: Writing merged Vial firmware + kept settings...\n");
    snprintf(args, sizeof(args), "write -d %s --format ihex --reboot true --force \"%s\"", DEVICE_NAME, tmp_merged);
    rc = run_sinowisp(ctx, args);
    DeleteFileA(tmp_merged);
    if (rc != 0) {
        fprintf(stderr, "\nerror: write failed (exit %d). Keyboard may remain in ISP mode; retry flashing or use JTAG/ICP recovery.\n", rc);
        return false;
    }

    printf("\nFlash succeeded! Your keymap and settings were preserved.\n");
    return true;
}

static bool do_restore(const app_ctx_t *ctx)
{
    printf("\n--- Restore Firmware From Backup ---\n");
    printf("Looking in backup folder: %s\n", ctx->backup_dir);

    backup_entry_t backups[MAX_BACKUPS];
    size_t         count = list_backups_in_dir(ctx->backup_dir, BACKUP_FW_PREFIX, backups, MAX_BACKUPS);

    if (count > 0) {
        printf("\nAvailable firmware backups (61,440 bytes for USB ISP restore):\n");
        for (size_t i = 0; i < count; i++) {
            printf("  [%zu] %s (%lu bytes)\n", i + 1, backups[i].name, (unsigned long)backups[i].size);
        }
    } else {
        printf("\nNo %s*.bin files found in %s.\n", BACKUP_FW_PREFIX, ctx->backup_dir);
    }
    printf("  [C] Enter a custom .bin firmware backup path\n");
    printf("  [B] Back to main menu\n");

    char selected_path[PATH_CAP];
    selected_path[0] = '\0';

    char line[PATH_CAP];
    for (;;) {
        printf("\nSelect backup to restore: ");
        fflush(stdout);
        if (!read_line(line, sizeof(line))) {
            return false;
        }
        if (_stricmp(line, "b") == 0 || line[0] == '\0') {
            printf("Restore cancelled.\n");
            return false;
        }
        if (_stricmp(line, "c") == 0) {
            printf("Enter full path to 61,440-byte firmware backup (.bin): ");
            fflush(stdout);
            if (!read_line(selected_path, sizeof(selected_path)) || selected_path[0] == '\0') {
                printf("Restore cancelled.\n");
                return false;
            }
            /* Strip surrounding quotes if user dragged/dropped a path */
            size_t slen = strlen(selected_path);
            if (slen >= 2 && selected_path[0] == '"' && selected_path[slen - 1] == '"') {
                memmove(selected_path, selected_path + 1, slen - 2);
                selected_path[slen - 2] = '\0';
            }
            break;
        }

        char *endp = NULL;
        errno      = 0;
        long idx   = strtol(line, &endp, 10);
        if (errno == 0 && endp && *endp == '\0' && idx >= 1 && (size_t)idx <= count) {
            snprintf(selected_path, sizeof(selected_path), "%s", backups[idx - 1].path);
            break;
        }
        printf("Invalid choice.\n");
    }

    DWORD sz = 0;
    if (!get_file_size_u32(selected_path, &sz)) {
        fprintf(stderr, "error: file not found: %s\n", selected_path);
        return false;
    }
    if (sz == FULL_FLASH_SIZE) {
        fprintf(stderr,
                "\nerror: %s is %lu bytes (a FULL flash dump including the 4 KB bootloader).\n"
                "sinowisp over USB ISP cannot write the full dump and only accepts the %u-byte\n"
                "firmware backup (%s*.bin). To restore a full 64 KB dump, use an ESP32,\n"
                "Raspberry Pi, or Arduino Nano with sinodude on the JTAG/ICP pads.\n",
                selected_path, (unsigned long)sz, FIRMWARE_SIZE, BACKUP_FW_PREFIX);
        return false;
    }
    if (sz != FIRMWARE_SIZE) {
        fprintf(stderr, "\nerror: expected %u-byte firmware .bin image, but %s is %lu bytes.\n", FIRMWARE_SIZE, selected_path, (unsigned long)sz);
        return false;
    }

    printf("\nAbout to restore backup:\n  %s (%lu bytes)\n\n", selected_path, (unsigned long)sz);
    print_close_software_notice();
    printf("WARNING: If restore fails or is interrupted and the keyboard becomes unflashable\n");
    printf("over USB, you must use an ESP32, Raspberry Pi, or Arduino Nano with sinodude\n");
    printf("on the PCB's JTAG/ICP pads to recover.\n\n");

    if (!ask_confirm_exact_confirm("Overwrite the keyboard firmware with this backup?")) {
        printf("Restore cancelled. Nothing was written to the keyboard.\n");
        return false;
    }

    char args[2048];
    snprintf(args, sizeof(args), "write -d %s --format bin --reboot true --force \"%s\"", DEVICE_NAME, selected_path);
    int rc = run_sinowisp(ctx, args);
    if (rc != 0) {
        fprintf(stderr, "\nerror: restore failed (exit %d). Do not unplug if in ISP mode; retry or use JTAG/ICP recovery.\n", rc);
        return false;
    }

    printf("\nBackup restored successfully! Keyboard is rebooting.\n");
    return true;
}

static void show_detected_backups(const app_ctx_t *ctx)
{
    backup_entry_t fw_list[MAX_BACKUPS];
    backup_entry_t full_list[MAX_BACKUPS];
    size_t         fw_cnt   = list_backups_in_dir(ctx->backup_dir, BACKUP_FW_PREFIX, fw_list, MAX_BACKUPS);
    size_t         full_cnt = list_backups_in_dir(ctx->backup_dir, BACKUP_FULL_PREFIX, full_list, MAX_BACKUPS);

    printf("Existing backups in %s:\n", ctx->backup_dir);
    if (fw_cnt == 0 && full_cnt == 0) {
        printf("  (none yet)\n");
    } else {
        for (size_t i = 0; i < fw_cnt; i++) {
            printf("  - %s (%lu bytes)\n", fw_list[i].name, (unsigned long)fw_list[i].size);
        }
        for (size_t i = 0; i < full_cnt; i++) {
            printf("  - %s (%lu bytes)\n", full_list[i].name, (unsigned long)full_list[i].size);
        }
    }
    printf("\n");
}

static void first_time_run_flow(const app_ctx_t *ctx)
{
    printf("No existing firmware backup was found in:\n  %s\n\n", ctx->backup_dir);
    printf("First-time setup: your keyboard's current firmware should be backed up to the\n");
    printf("same folder as this flasher before flashing the patched Vial firmware.\n\n");

    if (!ask_yes_no("Start first-time firmware backup now?")) {
        printf("Skipped automatic first-time backup. Entering main menu.\n\n");
        return;
    }

    if (!do_backup(ctx)) {
        printf("\nFirst-time backup did not complete. Entering main menu.\n\n");
        return;
    }

    printf("\nBackup complete! Would you like to flash the bundled patched Vial firmware now?\n");
    printf("  [1] Flash patched Vial firmware (keep existing SMK/Vial keymap & settings; stock firmware resets to defaults)\n");
    printf("  [2] Flash patched Vial firmware (clean flash - reset settings to defaults)\n");
    printf("  [N] Do not flash now (go to main menu)\n\n");

    char line[32];
    for (;;) {
        printf("Choose option [1/2/N]: ");
        fflush(stdout);
        if (!read_line(line, sizeof(line))) {
            return;
        }
        if (strcmp(line, "1") == 0) {
            (void)do_flash_patched(ctx, true);
            break;
        } else if (strcmp(line, "2") == 0) {
            (void)do_flash_patched(ctx, false);
            break;
        } else if (line[0] == '\0' || _stricmp(line, "n") == 0 || _stricmp(line, "no") == 0) {
            printf("Skipping flash for now. Entering main menu.\n\n");
            break;
        } else {
            printf("Please enter 1, 2, or N.\n");
        }
    }
}

static void interactive_menu(const app_ctx_t *ctx)
{
    char line[32];
    for (;;) {
        printf("\n-------------------------------------------------------------------------------\n");
        show_detected_backups(ctx);
        printf("Choose an action:\n");
        printf("  [1] Backup current keyboard firmware (auto-increments if backup exists)\n");
        printf("  [2] Flash bundled Vial firmware - Keep keymap & settings (SMK/Vial upgrades; stock resets to defaults)\n");
        printf("  [3] Flash bundled Vial firmware - Clean flash (reset settings to defaults)\n");
        printf("  [4] Restore firmware from backup\n");
        printf("  [Q] Quit\n");
        printf("\nSelection: ");
        fflush(stdout);

        if (!read_line(line, sizeof(line))) {
            break;
        }
        if (_stricmp(line, "q") == 0 || _stricmp(line, "quit") == 0 || _stricmp(line, "exit") == 0) {
            break;
        } else if (strcmp(line, "1") == 0) {
            (void)do_backup(ctx);
        } else if (strcmp(line, "2") == 0) {
            (void)do_flash_patched(ctx, true);
        } else if (strcmp(line, "3") == 0) {
            (void)do_flash_patched(ctx, false);
        } else if (strcmp(line, "4") == 0) {
            (void)do_restore(ctx);
        } else if (line[0] != '\0') {
            printf("Unknown selection '%s'. Please choose 1, 2, 3, 4, or Q.\n", line);
        }
    }
}

/* -------------------------------------------------------------------------- */
/* Non-destructive self-test & CLI info                                       */
/* -------------------------------------------------------------------------- */

static int run_self_test(const app_ctx_t *ctx)
{
    printf("Running bundled flasher self-test...\n");
    printf("  exe_dir    = %s\n", ctx->exe_dir);
    printf("  backup_dir = %s\n", ctx->backup_dir);
    printf("  temp_dir   = %s\n", ctx->temp_dir);

    if (strcmp(ctx->backup_dir, ctx->exe_dir) != 0) {
        fprintf(stderr, "FAIL: backup_dir (%s) != exe_dir (%s)\n", ctx->backup_dir, ctx->exe_dir);
        return 1;
    }

    DWORD sw_sz = 0, hex_sz = 0;
    if (!get_file_size_u32(ctx->sinowisp_path, &sw_sz) || sw_sz == 0) {
        fprintf(stderr, "FAIL: extracted sinowisp.exe invalid\n");
        return 1;
    }
    if (!get_file_size_u32(ctx->firmware_hex_path, &hex_sz) || hex_sz == 0) {
        fprintf(stderr, "FAIL: extracted firmware hex invalid\n");
        return 1;
    }
    printf("  sinowisp.exe extracted       : %lu bytes\n", (unsigned long)sw_sz);
    printf("  aula-f75_default_smk.hex     : %lu bytes\n", (unsigned long)hex_sz);

    /* Validate embedded Intel HEX parses cleanly & handles both stock and SMK keep-merge */
    const uint8_t *hex_raw = NULL;
    DWORD          hex_len = 0;
    if (!load_embedded_resource(IDR_FIRMWARE_HEX, &hex_raw, &hex_len)) {
        fprintf(stderr, "FAIL: load IDR_FIRMWARE_HEX\n");
        return 1;
    }

    /* 1) Stock/non-SMK dump: no SMK magic at 0xE400 or 0xEC00 -> keep range must NOT be copied */
    uint8_t stock_cur[FIRMWARE_SIZE];
    memset(stock_cur, 0xAA, sizeof(stock_cur));
    char test_stock_merged[PATH_CAP];
    join_path(test_stock_merged, sizeof(test_stock_merged), ctx->temp_dir, "test_stock_merged.hex");
    if (!build_merged_keep_hex(hex_raw, (size_t)hex_len, stock_cur, sizeof(stock_cur), test_stock_merged)) {
        fprintf(stderr, "FAIL: build_merged_keep_hex (stock)\n");
        return 1;
    }
    uint8_t *stock_raw = NULL;
    size_t   stock_len = 0;
    uint8_t *chk_mem   = (uint8_t *)malloc(65536u);
    bool    *chk_pres  = (bool *)malloc(65536u * sizeof(bool));
    if (!chk_mem || !chk_pres || !read_all_file(test_stock_merged, &stock_raw, &stock_len) || !parse_ihex(stock_raw, stock_len, chk_mem, chk_pres)) {
        free(stock_raw);
        free(chk_mem);
        free(chk_pres);
        fprintf(stderr, "FAIL: verify stock merged hex\n");
        return 1;
    }
    free(stock_raw);
    for (uint32_t a = KEEP_START; a < KEEP_END; a++) {
        if (chk_pres[a]) {
            free(chk_mem);
            free(chk_pres);
            fprintf(stderr, "FAIL: stock firmware keep-merge copied 0x%04X without SMK header\n", (unsigned)a);
            return 1;
        }
    }
    printf("  stock keep-merge check       : OK (skipped non-SMK range)\n");

    /* 2) Valid SMK dump: magic at 0xE400 & 0xEC00 -> full kept range must be preserved */
    uint8_t smk_cur[FIRMWARE_SIZE];
    memset(smk_cur, 0xA5, sizeof(smk_cur));
    smk_cur[KEYMAP_START]        = 0x56u;
    smk_cur[KEYMAP_START + 1u]   = 0x49u;
    smk_cur[KEYMAP_START + 7u]   = 0xA5u;
    smk_cur[SETTINGS_START]      = 0x5Au;
    smk_cur[SETTINGS_START + 1u] = 0xA5u;
    char test_smk_merged[PATH_CAP];
    join_path(test_smk_merged, sizeof(test_smk_merged), ctx->temp_dir, "test_smk_merged.hex");
    if (!build_merged_keep_hex(hex_raw, (size_t)hex_len, smk_cur, sizeof(smk_cur), test_smk_merged)) {
        free(chk_mem);
        free(chk_pres);
        fprintf(stderr, "FAIL: build_merged_keep_hex (smk)\n");
        return 1;
    }
    uint8_t *smk_raw = NULL;
    size_t   smk_len = 0;
    if (!read_all_file(test_smk_merged, &smk_raw, &smk_len) || !parse_ihex(smk_raw, smk_len, chk_mem, chk_pres)) {
        free(smk_raw);
        free(chk_mem);
        free(chk_pres);
        fprintf(stderr, "FAIL: verify smk merged hex\n");
        return 1;
    }
    free(smk_raw);
    for (uint32_t a = KEEP_START; a < KEEP_END; a++) {
        if (!chk_pres[a] || chk_mem[a] != smk_cur[a]) {
            free(chk_mem);
            free(chk_pres);
            fprintf(stderr, "FAIL: smk keep-merge mismatch at 0x%04X\n", (unsigned)a);
            return 1;
        }
    }
    free(chk_mem);
    free(chk_pres);
    printf("  SMK keep-merge check         : OK (preserved 0x%04X-0x%04X)\n", KEEP_START, KEEP_END - 1u);

    /* Test backup filename auto-incrementing in an isolated temp subfolder */
    char inc_dir[PATH_CAP];
    join_path(inc_dir, sizeof(inc_dir), ctx->temp_dir, "inc_test");
    if (!CreateDirectoryA(inc_dir, NULL)) {
        fprintf(stderr, "FAIL: CreateDirectory inc_test\n");
        return 1;
    }

    char          fw_p[PATH_CAP], full_p[PATH_CAP];
    const uint8_t z = 0;
    compute_next_backup_paths(inc_dir, fw_p, sizeof(fw_p), full_p, sizeof(full_p));
    if (!strstr(fw_p, "f75_backup_firmware.bin") || !strstr(full_p, "f75_backup_full.bin")) {
        fprintf(stderr, "FAIL: first backup name mismatch: %s / %s\n", fw_p, full_p);
        return 1;
    }
    write_all_file(fw_p, &z, 1);
    write_all_file(full_p, &z, 1);

    compute_next_backup_paths(inc_dir, fw_p, sizeof(fw_p), full_p, sizeof(full_p));
    if (!strstr(fw_p, "f75_backup_firmware_1.bin") || !strstr(full_p, "f75_backup_full_1.bin")) {
        fprintf(stderr, "FAIL: incremented #1 name mismatch: %s / %s\n", fw_p, full_p);
        return 1;
    }
    write_all_file(fw_p, &z, 1);
    write_all_file(full_p, &z, 1);

    compute_next_backup_paths(inc_dir, fw_p, sizeof(fw_p), full_p, sizeof(full_p));
    if (!strstr(fw_p, "f75_backup_firmware_2.bin") || !strstr(full_p, "f75_backup_full_2.bin")) {
        fprintf(stderr, "FAIL: incremented #2 name mismatch: %s / %s\n", fw_p, full_p);
        return 1;
    }
    printf("  backup auto-increment check  : OK (base -> _1 -> _2)\n");

    /* Verify sinowisp.exe runs (--version) */
    int rc = run_sinowisp(ctx, "--version");
    printf("  sinowisp.exe --version exit  : %d\n", rc);
    if (rc != 0) {
        fprintf(stderr, "FAIL: sinowisp.exe --version failed\n");
        return 1;
    }

    printf("All self-tests passed.\n");
    return 0;
}

static void print_help(const char *argv0)
{
    printf("Usage: %s [--help] [--self-test] [--no-pause]\n", argv0);
    printf("  Interactive bundled tool to backup, flash (keep/clean), and restore\n");
    printf("  Epomaker x AULA F75 firmware via embedded sinowisp.exe.\n");
}

int main(int argc, char **argv)
{
    bool no_pause  = false;
    bool self_test = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_help(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--self-test") == 0) {
            self_test = true;
            no_pause  = true;
        } else if (strcmp(argv[i], "--no-pause") == 0) {
            no_pause = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            print_help(argv[0]);
            return 2;
        }
    }

    enable_vt_console();

    app_ctx_t ctx;
    if (!init_app_context(&ctx)) {
        cleanup_app_context(&ctx);
        if (!no_pause) {
            wait_before_exit();
        }
        return 1;
    }

    if (self_test) {
        int rc = run_self_test(&ctx);
        cleanup_app_context(&ctx);
        return rc;
    }

    print_banner_and_warning(&ctx);

    backup_entry_t existing_fw[MAX_BACKUPS];
    size_t         existing_cnt = list_backups_in_dir(ctx.backup_dir, BACKUP_FW_PREFIX, existing_fw, MAX_BACKUPS);
    if (existing_cnt == 0) {
        first_time_run_flow(&ctx);
    }

    interactive_menu(&ctx);

    cleanup_app_context(&ctx);
    if (!no_pause) {
        wait_before_exit();
    }
    return 0;
}
