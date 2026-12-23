/*
 * boot_import.c - 导入 boot 镜像：登记、解析头部、提取内核、落盘指纹
 * 设计参照 KernelPatch/APatch 的 "import boot image" 流程：
 *   1) 读入镜像，校验 ANDROID! 魔数
 *   2) 解析 v0-v4 头部，算出 kernel/ramdisk 布局
 *   3) 解析 AVB footer，记录 vbmeta 位置与原始镜像大小
 *   4) 把内核单独落地，写 boot.prop 供 rinuxd / status 读取
 */
#include "rinux.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint64_t be64(const uint8_t *p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = (v << 8) | p[i]; return v; }

static int read_all(const char *path, uint8_t **out, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); return -1; }
    uint8_t *b = malloc((size_t)n);
    if (!b) { fclose(f); return -1; }
    if (fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); fclose(f); return -1; }
    fclose(f);
    *out = b; *len = (size_t)n;
    return 0;
}

static int write_all(const char *path, const void *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int ok = fwrite(data, 1, n, f) == n;
    fclose(f);
    return ok ? 0 : -1;
}

static void mkdirs(const char *path)
{
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    }
    mkdir(tmp, 0755);
}

typedef struct {
    uint32_t version, hdr_size, kernel_size, ramdisk_size, second_size;
    uint64_t kernel_off, ramdisk_off, second_off;
    uint64_t name_off;
    int has_avb;
    uint64_t avb_orig, vbmeta_off, vbmeta_size;
} binfo;

static int parse(const uint8_t *d, size_t n, binfo *bi)
{
    if (n < 512 || memcmp(d, "ANDROID!", 8) != 0) return -1;
    memset(bi, 0, sizeof *bi);
    bi->kernel_size  = le32(d + 8);
    bi->kernel_off   = le32(d + 12);
    bi->ramdisk_size = le32(d + 16);
    bi->ramdisk_off  = le32(d + 20);
    bi->second_size  = le32(d + 24);
    bi->second_off   = le32(d + 28);
    bi->name_off     = 576;

    uint32_t page = le32(d + 36);
    bi->version = le32(d + 40);
    bi->hdr_size = le32(d + 20 + 16);   /* header_size 位于 offset 20 的字段区之后，v3+ 为 1580/1584 */

    /* 部分厂商（ColorOS/一加）把 os_version 放在 0x10，ramdisk_size 字段被占用，
     * 因此这里对 ramdisk 做范围校验：异常值直接按“无 ramdisk”处理。 */
    if (bi->ramdisk_size > (64u << 20)) bi->ramdisk_size = 0;

    if (bi->version >= 3) {
        bi->hdr_size = le32(d + 20);
        bi->kernel_off = 4096;
        bi->ramdisk_off = bi->kernel_off + ((bi->kernel_size + 4095ULL) & ~4095ULL);
        bi->second_off = bi->ramdisk_off + ((bi->ramdisk_size + 4095ULL) & ~4095ULL);
        if (bi->hdr_size < 512 || bi->hdr_size > 4096) bi->hdr_size = 1584;
    } else {
        if (page == 0) page = 2048;
        bi->hdr_size = page;
        bi->kernel_off = page;
        bi->ramdisk_off = bi->kernel_off + ((bi->kernel_size + page - 1) / page) * page;
        bi->second_off = bi->ramdisk_off + ((bi->ramdisk_size + page - 1) / page) * page;
    }

    if (n >= 64 && memcmp(d + n - 64, "AVBf", 4) == 0) {
        const uint8_t *ft = d + n - 64;
        bi->has_avb = 1;
        bi->avb_orig = be64(ft + 12);
        bi->vbmeta_off = be64(ft + 20);
        bi->vbmeta_size = be64(ft + 28);
    }
    return 0;
}

int boot_import(const char *src)
{
    uint8_t *d = NULL; size_t n = 0;
    if (read_all(src, &d, &n) != 0) {
        fprintf(stderr, "error: cannot read %s\n", src);
        return 1;
    }
    binfo bi;
    if (parse(d, n, &bi) != 0) {
        fprintf(stderr, "error: not an Android boot image\n");
        free(d);
        return 1;
    }
    if (bi.kernel_off + bi.kernel_size > n) {
        fprintf(stderr, "error: kernel range out of file\n");
        free(d);
        return 1;
    }

    char dir[512], path[600];
    rinux_path(dir, sizeof dir, "boot");
    mkdirs(dir);
    rinux_path(path, sizeof path, "boot/boot.img");
    if (write_all(path, d, n) != 0) { fprintf(stderr, "error: cannot store boot.img\n"); free(d); return 1; }

    char kp[600];
    rinux_path(kp, sizeof kp, "boot/kernel.img");
    if (write_all(kp, d + bi.kernel_off, bi.kernel_size) != 0) { fprintf(stderr, "error: cannot store kernel\n"); free(d); return 1; }

    printf("boot      : imported %s\n", src);
    printf("stored    : %s (%zu bytes)\n", path, n);
    printf("header    : v%u\n", bi.version);
    printf("kernel    : offset 0x%llx, %u bytes -> %s\n",
           (unsigned long long)bi.kernel_off, bi.kernel_size, kp);
    printf("ramdisk   : offset 0x%llx, %u bytes%s\n",
           (unsigned long long)bi.ramdisk_off, bi.ramdisk_size,
           bi.ramdisk_size ? "" : " (none, in init_boot)");
    if (bi.has_avb)
        printf("avb       : orig 0x%llx, vbmeta 0x%llx +%llu\n",
               (unsigned long long)bi.avb_orig,
               (unsigned long long)bi.vbmeta_off,
               (unsigned long long)bi.vbmeta_size);
    else
        printf("avb       : no footer\n");

    rinux_path(path, sizeof path, "boot/boot.prop");
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "version=%u\n", bi.version);
        fprintf(f, "size=%zu\n", n);
        fprintf(f, "kernel_offset=0x%llx\n", (unsigned long long)bi.kernel_off);
        fprintf(f, "kernel_size=%u\n", bi.kernel_size);
        fprintf(f, "ramdisk_size=%u\n", bi.ramdisk_size);
        fprintf(f, "avb=%d\n", bi.has_avb);
        fprintf(f, "vbmeta_offset=0x%llx\n", (unsigned long long)bi.vbmeta_off);
        fprintf(f, "vbmeta_size=%llu\n", (unsigned long long)bi.vbmeta_size);
        fclose(f);
    }

    /* SELinux context for the module tree, same as other rinux data */
    audit_write("boot", 0, "boot-import", src, bi.kernel_size ? "ok" : "empty-kernel");
    free(d);
    return 0;
}

void boot_report(void)
{
    char path[600];
    rinux_path(path, sizeof path, "boot/boot.prop");
    FILE *f = fopen(path, "r");
    if (!f) { printf("boot      : not imported\n"); return; }
    char line[256];
    unsigned ver = 0; unsigned long long ksz = 0, koff = 0; unsigned long long vsz = 0; int avb = 0;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "version=%u", &ver) == 1) {}
        else if (sscanf(line, "kernel_size=%llu", &ksz) == 1) {}
        else if (sscanf(line, "kernel_offset=0x%llx", &koff) == 1) {}
        else if (sscanf(line, "avb=%d", &avb) == 1) {}
        else if (sscanf(line, "vbmeta_size=%llu", &vsz) == 1) {}
    }
    fclose(f);
    printf("boot      : imported (v%u, kernel %llu bytes @ 0x%llx%s)\n",
           ver, ksz, koff, avb ? ", avb signed" : "");
}
