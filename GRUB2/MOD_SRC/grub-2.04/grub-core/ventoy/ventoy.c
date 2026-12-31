/******************************************************************************
 * ventoy.c
 *
 * Copyright (c) 2020, longpanda <admin@ventoy.net>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 3 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://www.gnu.org/licenses/>.
 *
 */

#include <grub/types.h>
#include <grub/misc.h>
#include <grub/mm.h>
#include <grub/err.h>
#include <grub/dl.h>
#include <grub/disk.h>
#include <grub/device.h>
#include <grub/term.h>
#include <grub/partition.h>
#include <grub/file.h>
#include <grub/normal.h>
#include <grub/extcmd.h>
#include <grub/datetime.h>
#include <grub/net.h>
#include <grub/misc.h>
#include <grub/kernel.h>
#include <grub/time.h>
#include <grub/memory.h>
#ifdef GRUB_MACHINE_EFI
#include <grub/efi/efi.h>
#include <grub/efi/memory.h>
#endif
#if defined(__i386__) || defined(__x86_64__)
#include <grub/i386/cpuid.h>
#endif
#include <grub/ventoy.h>
#include "ventoy_def.h"

GRUB_MOD_LICENSE ("GPLv3+");

int g_ventoy_debug = 0;
static int g_efi_os = 0xFF;
grub_uint32_t g_ventoy_plat_data;
char g_ventoy_plat_text[32];

static grub_uint8_t g_timeout_lock = 0;
static grub_uint8_t g_theme_lock = 0;
static char *g_lock_theme = NULL;

#ifdef GRUB_MACHINE_EFI
static VTOY_SHIM *g_vtoy_shim = NULL;
#endif

void ventoy_debug(const char *fmt, ...)
{
    va_list args;

    va_start (args, fmt);
    if (g_ventoy_debug)
    {
        grub_vprintf (fmt, args);   /* also goes into the boot log */
    }
    else
    {
        ventoy_log_debug (fmt, args);
    }
    va_end (args);
}

void ventoy_str_tolower(char *str)
{
    while (*str)
    {
        *str = grub_tolower(*str);
        str++;
    }
}

void ventoy_str_toupper(char *str)
{
    while (*str)
    {
        *str = grub_toupper(*str);
        str++;
    }
}

char *ventoy_str_last(char *str, char ch)
{
    char *pos = NULL;
    char *last = NULL;

    if (!str)
    {
        return NULL;
    }

    for (pos = str; *pos; pos++)
    {
        if (*pos == ch)
        {
            last = pos;
        }
    }

    return last;
}

int ventoy_str_all_digit(const char *str)
{
    if (NULL == str || 0 == *str)
    {
        return 0;
    }

    while (*str)
    {
        if (*str < '0' || *str > '9')
        {
            return 0;
        }
    }

    return 1;
}

int ventoy_str_all_alnum(const char *str)
{
    if (NULL == str || 0 == *str)
    {
        return 0;
    }

    while (*str)
    {
        if (!grub_isalnum(*str))
        {
            return 0;
        }
    }

    return 1;
}

int ventoy_str_len_alnum(const char *str, int len)
{
    int i;
    int slen;

    if (NULL == str || 0 == *str)
    {
        return 0;
    }

    slen = grub_strlen(str);
    if (slen <= len)
    {
        return 0;
    }

    for (i = 0; i < len; i++)
    {
        if (!grub_isalnum(str[i]))
        {
            return 0;
        }
    }

    if (str[len] == 0 || grub_isspace(str[len]))
    {
        return 1;
    }

    return 0;
}

char * ventoy_str_basename(char *path)
{
    char *pos = NULL;

    pos = grub_strrchr(path, '/');
    if (pos)
    {
        pos++;
    }
    else
    {
        pos = path;
    }

    return pos;
}

int ventoy_str_chrcnt(const char *str, char c)
{
    int n = 0;

    if (str)
    {
        while (*str)
        {
            if (*str == c)
            {
                n++;
            }
            str++;
        }
    }

    return n;
}

int ventoy_strcmp(const char *pattern, const char *str)
{
    while (*pattern && *str)
    {
        if ((*pattern != *str) && (*pattern != '*'))
            break;

        pattern++;
        str++;
    }

    return (int)(grub_uint8_t)*pattern - (int)(grub_uint8_t)*str;
}

int ventoy_strncmp (const char *pattern, const char *str, grub_size_t n)
{
    if (n == 0)
        return 0;

    while (*pattern && *str && --n)
    {
        if ((*pattern != *str) && (*pattern != '*'))
            break;

        pattern++;
        str++;
    }

    return (int)(grub_uint8_t)*pattern - (int)(grub_uint8_t)*str;
}

void ventoy_timeout_lock(int lock)
{
    g_timeout_lock = lock ? 1 : 0;
}

void ventoy_theme_lock(int lock)
{
    const char *env = NULL;

    g_theme_lock = 0;
    grub_check_free(g_lock_theme);

    if (lock)
    {
        env = grub_env_get("theme");
        if (env)
        {
            g_lock_theme = grub_strdup(env);
            g_theme_lock = 1;
        }
    }
}

grub_err_t ventoy_env_int_set(const char *name, int value)
{
    char buf[16];

    grub_snprintf(buf, sizeof(buf), "%d", value);
    return grub_env_set(name, buf);
}

void ventoy_debug_dump_guid(const char *prefix, grub_uint8_t *guid)
{
    int i;

    if (!g_ventoy_debug)
    {
        return;
    }

    debug("%s", prefix);
    for (i = 0; i < 16; i++)
    {
        grub_printf("%02x ", guid[i]);
    }
    grub_printf("\n");
}

int ventoy_is_efi_os(void)
{
    if (g_efi_os > 1)
    {
        g_efi_os = (grub_strstr(GRUB_PLATFORM, "efi")) ? 1 : 0;
    }

    return g_efi_os;
}

void * ventoy_alloc_chain(grub_size_t size)
{
    void *p = NULL;

    p = grub_malloc(size);
#ifdef GRUB_MACHINE_EFI
    if (!p)
    {
        p = grub_efi_allocate_any_pages(GRUB_EFI_BYTES_TO_PAGES(size));
    }
#endif

    return p;
}

void ventoy_memfile_env_set(const char *prefix, const void *buf, unsigned long long len)
{
    char name[128];
    char val[64];

    grub_snprintf(name, sizeof(name), "%s_addr", prefix);
    grub_snprintf(val, sizeof(val), "0x%llx", (ulonglong)(ulong)buf);
    grub_env_set(name, val);

    grub_snprintf(name, sizeof(name), "%s_size", prefix);
    grub_snprintf(val, sizeof(val), "%llu", len);
    grub_env_set(name, val);

    return;
}

#ifdef GRUB_MACHINE_EFI
static void ventoy_get_uefi_version(char *str, grub_size_t len)
{
    grub_efi_uint8_t uefi_minor_1, uefi_minor_2;

    uefi_minor_1 = (grub_efi_system_table->hdr.revision & 0xffff) / 10;
    uefi_minor_2 = (grub_efi_system_table->hdr.revision & 0xffff) % 10;
    grub_snprintf(str, len, "%d.%d", (grub_efi_system_table->hdr.revision >> 16), uefi_minor_1);
    if (uefi_minor_2)
        grub_snprintf(str, len, "%s.%d", str, uefi_minor_2);
}

static void ventoy_get_pi_version(char *str, grub_size_t len)
{
    grub_uint32_t data = 0;
    grub_efi_uintn_t i = 0;
    grub_efi_guid_t dxest =
        { 0x05ad34ba, 0x6f02, 0x4214, {0x95, 0x2e, 0x4d, 0xa0, 0x39, 0x8e, 0x2b, 0xb9 } };

    for (i = 0; i < grub_efi_system_table->num_table_entries; i++)
    {
        if (grub_memcmp(&dxest, &grub_efi_system_table->configuration_table[i].vendor_guid, 16) == 0)
        {
            grub_memcpy(&data, (char *)grub_efi_system_table->configuration_table[i].vendor_table + 8, 4);
            break;
        }
    }

    grub_snprintf(str, len, "%d.%d", (data >> 16) & 0xFFFF, (data & 0xFFFF) / 10);
}

int ventoy_set_sb_policy(void)
{
    const char *env = NULL;
    static int set_once = 0;

    /* no need when SecureBoot is disabled */
    if (g_sys_sb == 0)
    {
        return 0;
    }

    /* can only set once */
    if (set_once > 0)
    {
        return 0;
    }
    set_once = 1;

    /* VTOY_SECURE_BOOT_POLICY only take affect once during init */
    env = grub_env_get("VTOY_SECURE_BOOT_POLICY");
    if (env)
    {
        g_sb_policy = (grub_uint8_t)(env[0] - '0');
    }

    if (g_sb_policy == VTOY_SB_POLICY_BYPASS)
    {
        if (g_vtoy_shim && g_vtoy_shim->ByPassSB)
        {
            g_vtoy_shim->ByPassSB();
        }
    }
    else if (g_sb_policy == VTOY_SB_POLICY_CHECK)
    {
        if (g_vtoy_shim && g_vtoy_shim->CheckSB)
        {
            g_vtoy_shim->CheckSB();
        }
    }

    return 0;
}

static void ventoy_get_uefi_sb(void)
{
    grub_uint8_t secure_boot = 0;
    grub_uint8_t setup_mode = 0;
    grub_uint8_t *var = NULL;
    grub_size_t size = 0;
    grub_efi_guid_t global = GRUB_EFI_GLOBAL_VARIABLE_GUID;

    var = grub_efi_get_variable("SecureBoot", &global, &size);
    if (var && size == 1 && *var == 1)
    {
        secure_boot = 1;
    }
    grub_check_free(var);

    size = 0;
    var = grub_efi_get_variable("SetupMode", &global, &size);
    if (var && size == 1 && *var == 1)
    {
        setup_mode = 1;
    }

    if (secure_boot == 1 && setup_mode == 0)
    {
        g_sys_sb = 1;
    }

    grub_check_free(var);
}

static int ventoy_secure_boot_init(void)
{
    grub_efi_guid_t ProtGuid = VTOY_SHIM_POLICY_GUID;

    ventoy_get_uefi_sb();

    if (g_sys_sb == 0)
    {
        return 0;
    }


    if (g_ventoy_plat_data == VTOY_PLAT_X86_64_UEFI)
    {
        g_vtoy_shim = grub_efi_locate_protocol(&ProtGuid, NULL);
        if (g_vtoy_shim == NULL || g_vtoy_shim->ByPassSB == NULL ||
            g_vtoy_shim->CheckSB == NULL || g_vtoy_shim->Launched == NULL)
        {
            /*
             * Generally when SecureBoot enabled, Ventoy grub must be launched by Ventoy Shim.
             * But there are some exceptions:
             *   1. Ventoy key was enrolled directly to the UEFI DB
             *   2. Some UEFI firmware (MSI) has Image Execution Policy as Always Execute which
             *      means Secure Boot is effectively disabled.
             */
        }
        else
        {
            g_vtoy_shim->Launched();
        }
    }

    return 0;
}


#endif

#if defined(__i386__) || defined(__x86_64__)
/* Not grub_cpuid(), because leaf 7 also needs a value in ecx. r is eax, ebx, ecx, edx. */
static void ventoy_cpuid(grub_uint32_t leaf, grub_uint32_t *r)
{
    asm volatile ("cpuid" : "=a" (r[0]), "=b" (r[1]), "=c" (r[2]), "=d" (r[3]) : "0" (leaf), "2" (0));
}

/*
 * What the processor can run, not what GRUB was compiled for. Some distributions need
 * a level of x86-64. The levels: table "Micro-Architecture Levels" in the x86-64 psABI,
 * https://gitlab.com/x86-psABIs/x86-64-ABI. The bits: CPUID in Intel's manual, volume 2A.
 * OSXSAVE is set by an operating system, so this looks at XSAVE in its place.
 */
static const char * ventoy_cpu_name(void)
{
    const grub_uint32_t v2_1  = (1U << 0) | (1U << 9) | (1U << 13) | (1U << 19) | (1U << 20) | (1U << 23); /* ecx: SSE3 SSSE3 CX16 SSE4.1 SSE4.2 POPCNT */
    const grub_uint32_t v3_1  = (1U << 12) | (1U << 22) | (1U << 26) | (1U << 28) | (1U << 29);            /* ecx: FMA MOVBE XSAVE AVX F16C */
    const grub_uint32_t v3_7  = (1U << 3) | (1U << 5) | (1U << 8);                                         /* ebx: BMI1 AVX2 BMI2 */
    const grub_uint32_t v4_7  = (1U << 16) | (1U << 17) | (1U << 28) | (1U << 30) | (1U << 31);            /* ebx: AVX512 F DQ CD BW VL */
    grub_uint32_t r[4], max, ecx1, ecx81, ebx7 = 0;

    if (!grub_cpu_is_cpuid_supported())
    {
        return "x86-32";
    }

    ventoy_cpuid(0x80000000, r);
    if (r[0] < 0x80000001 || r[0] > 0x8000ffff)
    {
        return "x86-32";
    }

    ventoy_cpuid(0x80000001, r);
    if ((r[3] & (1U << 29)) == 0) /* long mode */
    {
        return "x86-32";
    }
    ecx81 = r[2];

    ventoy_cpuid(0, r);
    max = r[0];
    ventoy_cpuid(1, r);
    ecx1 = r[2];
    if (max >= 7)
    {
        ventoy_cpuid(7, r);
        ebx7 = r[1];
    }

    if ((ecx1 & v2_1) != v2_1 || (ecx81 & (1U << 0)) == 0) /* LAHF */
    {
        return "x86-64-v1";
    }

    if ((ecx1 & v3_1) != v3_1 || (ebx7 & v3_7) != v3_7 || (ecx81 & (1U << 5)) == 0) /* LZCNT */
    {
        return "x86-64-v2";
    }

    return (ebx7 & v4_7) == v4_7 ? "x86-64-v4" : "x86-64-v3";
}
#elif defined(__aarch64__)
/*
 * Windows 11 24H2 and later need ARMv8.1 and crash on ARMv8.0. The processor does not
 * name its version. This looks for the atomic instructions (FEAT_LSE), which every
 * processor has from ARMv8.1 on: ID_AA64ISAR0_EL1, bits 23 to 20, in Arm's register
 * reference. No finer version, because nothing that starts from a stick needs one.
 */
static const char * ventoy_cpu_name(void)
{
    grub_uint64_t isar0;

    asm volatile ("mrs %0, ID_AA64ISAR0_EL1" : "=r" (isar0));
    return ((isar0 >> 20) & 0xf) >= 2 ? "ARM64-v8.1+" : "ARM64-v8.0";
}
#else
static const char * ventoy_cpu_name(void)
{
    return "MIPS64";
}
#endif

/* The firmware and the processor, for the menu and the boot log. */
static void ventoy_plat_text_init(void)
{
    const char *firmware = "UEFI";

    if (g_ventoy_plat_data == VTOY_PLAT_X86_LEGACY)
    {
        firmware = "BIOS";
    }
    else if (g_ventoy_plat_data == VTOY_PLAT_I386_UEFI)
    {
        firmware = "UEFI32"; /* 32-bit firmware, often with a 64-bit processor */
    }

    grub_snprintf(g_ventoy_plat_text, sizeof(g_ventoy_plat_text), "%s %s", firmware, ventoy_cpu_name());
    ventoy_env_export("VTOY_PLAT_TEXT", g_ventoy_plat_text);
}

static int ventoy_arch_mode_init(void)
{
    #ifdef GRUB_MACHINE_EFI

    if (grub_strcmp(GRUB_TARGET_CPU, "i386") == 0)
    {
        g_ventoy_plat_data = VTOY_PLAT_I386_UEFI;
        grub_snprintf(g_arch_mode_suffix, sizeof(g_arch_mode_suffix), "%s", "ia32");
    }
    else if (grub_strcmp(GRUB_TARGET_CPU, "arm64") == 0)
    {
        g_ventoy_plat_data = VTOY_PLAT_ARM64_UEFI;
        grub_snprintf(g_arch_mode_suffix, sizeof(g_arch_mode_suffix), "%s", "aa64");
    }
    else if (grub_strcmp(GRUB_TARGET_CPU, "mips64el") == 0)
    {
        g_ventoy_plat_data = VTOY_PLAT_MIPS_UEFI;
        grub_snprintf(g_arch_mode_suffix, sizeof(g_arch_mode_suffix), "%s", "mips");
    }
    else
    {
        g_ventoy_plat_data = VTOY_PLAT_X86_64_UEFI;
        grub_snprintf(g_arch_mode_suffix, sizeof(g_arch_mode_suffix), "%s", "uefi");
    }
#else
    g_ventoy_plat_data = VTOY_PLAT_X86_LEGACY;
    grub_snprintf(g_arch_mode_suffix, sizeof(g_arch_mode_suffix), "%s", "legacy");
#endif

    return 0;
}

static int ventoy_calc_totalmem(grub_uint64_t addr, grub_uint64_t size, grub_memory_type_t type, void *data)
{
    grub_uint64_t *total_mem = (grub_uint64_t *)data;

    (void)addr;
    (void)type;

    *total_mem += size;

    return 0;
}

static int ventoy_hwinfo_init(void)
{
    char str[256];
    grub_uint64_t total_mem = 0;

    grub_machine_mmap_iterate(ventoy_calc_totalmem, &total_mem);

    grub_snprintf(str, sizeof(str), "%ld", (long)(total_mem / VTOY_SIZE_1MB));
    ventoy_env_export("grub_total_ram", str);

#ifdef GRUB_MACHINE_EFI
    ventoy_get_uefi_version(str, sizeof(str));
    ventoy_env_export("grub_uefi_version", str);

    ventoy_get_pi_version(str, sizeof(str));
    ventoy_env_export("grub_pi_version", str);
#else
    ventoy_env_export("grub_uefi_version", "NA");
    ventoy_env_export("grub_pi_version", "NA");
#endif

    return 0;
}

static global_var_cfg g_global_vars[] =
{
    { "gfxmode",            "1024x768",   NULL },
    { ventoy_left_key,      "5%",         NULL },
    { ventoy_top_key,       "95%",        NULL },
    { ventoy_color_key,     "#0000ff",    NULL },
    { NULL,                 NULL,         NULL }
};

static const char * ventoy_global_var_read_hook(struct grub_env_var *var, const char *val)
{
    int i;

    for (i = 0; g_global_vars[i].name; i++)
    {
        if (grub_strcmp(g_global_vars[i].name, var->name) == 0)
        {
            return g_global_vars[i].value;
        }
    }

    return val;
}

static char * ventoy_global_var_write_hook(struct grub_env_var *var, const char *val)
{
    int i;

    for (i = 0; g_global_vars[i].name; i++)
    {
        if (grub_strcmp(g_global_vars[i].name, var->name) == 0)
        {
            grub_check_free(g_global_vars[i].value);
            g_global_vars[i].value = grub_strdup(val);
            break;
        }
    }

    return grub_strdup(val);
}

static char * ventoy_timeout_write_hook(struct grub_env_var *var, const char *val)
{
    (void)var;
    return grub_strdup(g_timeout_lock ? "-1" : val);
}

static char * ventoy_theme_write_hook(struct grub_env_var *var, const char *val)
{
    (void)var;
    return grub_strdup(g_theme_lock ? g_lock_theme : val);
}


int ventoy_global_var_init(void)
{
    int i;

    for (i = 0; g_global_vars[i].name; i++)
    {
        g_global_vars[i].value = grub_strdup(g_global_vars[i].defval);
        ventoy_env_export(g_global_vars[i].name, g_global_vars[i].defval);
        grub_register_variable_hook(g_global_vars[i].name, ventoy_global_var_read_hook, ventoy_global_var_write_hook);
    }

    grub_register_variable_hook("timeout", NULL, ventoy_timeout_write_hook);
    grub_register_variable_hook("theme", NULL, ventoy_theme_write_hook);

    return 0;
}

static ctrl_var_cfg g_ctrl_vars[] =
{
    { "VTOY_WIN11_BYPASS_CHECK",  "1" },
    { "VTOY_WIN11_BYPASS_NRO",    "1" },
    { "VTOY_LINUX_REMOUNT",       "0" },
    { "VTOY_SECONDARY_BOOT_MENU", "1" },
    { "VTOY_WIN_UEFI_RES_LOCK",   "3" },
    { "VTOY_BOOT_LOG",            "1" },     /* 0: off  1: on  2: on, with details */
    { "VTOY_ISO_CHECK",           "1" },     /* see ventoy_isocheck.c */
    { NULL, "" }
};

static const char * ventoy_ctrl_var_read_hook(struct grub_env_var *var, const char *val)
{
    int i;

    for (i = 0; g_ctrl_vars[i].name; i++)
    {
        if (grub_strcmp(g_ctrl_vars[i].name, var->name) == 0)
        {
            return g_ctrl_vars[i].szval;
        }
    }

    return val;
}

static char * ventoy_ctrl_var_write_hook(struct grub_env_var *var, const char *val)
{
    int i;

    for (i = 0; g_ctrl_vars[i].name; i++)
    {
        if (grub_strcmp(g_ctrl_vars[i].name, var->name) == 0)
        {
            if (val && grub_isdigit(val[0]) && val[1] == 0)
            {
                g_ctrl_vars[i].szval[0] = val[0];
                return grub_strdup(val);
            }
            else
            {
                g_ctrl_vars[i].szval[0] = '0';
                return grub_strdup("0");
            }
        }
    }

    return grub_strdup(val);
}

int ventoy_ctrl_var_init(void)
{
    ctrl_var_cfg *cfg = g_ctrl_vars;

    while (cfg->name)
    {
        ventoy_env_export(cfg->name, cfg->szval);
        grub_register_variable_hook(cfg->name, ventoy_ctrl_var_read_hook, ventoy_ctrl_var_write_hook);
        cfg++;
    }

    return 0;
}

GRUB_MOD_INIT(ventoy)
{
    ventoy_hwinfo_init();
    ventoy_env_init();
    ventoy_arch_mode_init();
    ventoy_plat_text_init();

#ifdef GRUB_MACHINE_EFI
    ventoy_secure_boot_init();
#endif

    ventoy_register_all_cmd();
    ventoy_log_init();
}

GRUB_MOD_FINI(ventoy)
{
    ventoy_log_fini();
    ventoy_unregister_all_cmd();
}

