/*
 * MAWAX OS - mawax-install (Phase 6A)
 *
 * Freestanding interactive installer carried by the MAWAX live ISO:
 *   1. Lists candidate target block devices from /sys/block
 *   2. Prompts for target disk, new user username and password (no-echo)
 *      and explicit YES confirmation
 *   3. Writes Protective MBR + Primary & Backup GPT (40 MiB FAT32 ESP +
 *      Linux ext4 root partition) with IEEE CRC32 checksums and random GUIDs
 *   4. Formats Partition 1 as FAT32, mounts vfat and installs the signed
 *      kernel EFI stub to /EFI/BOOT/BOOTX64.EFI
 *   5. Writes the MAWAX ext4 root filesystem to Partition 2, mounts it,
 *      enrolls the new Argon2id account (replacing fixed development
 *      credentials), creates the user home directory (1000:1000) and sets
 *      the desktop session
 *   6. Creates the UEFI Boot0001 entry and updates BootOrder via efivarfs
 *
 * Raw Linux x86_64 syscalls only; no libc. Uses pinned PHC Argon2id.
 */

#include "mawax_argon2.h"

#define ISO_BOOT_EFI "/media/iso/mawax/BOOTX64.EFI"
#define ISO_ROOTFS   "/media/iso/mawax/rootfs.ext4"
#define EFIVAR_DIR   "/run/mawax/efivars"

#define NX_BLKRRPART    0x125FUL
#define NX_BLKGETSIZE64 0x80081272UL
#define NX_FS_IOC_GETFLAGS 0x80086601UL
#define NX_FS_IOC_SETFLAGS 0x40086602UL
#define NX_FS_IMMUTABLE_FL 0x00000010UL

#define ESP_START_LBA    2048UL
#define ESP_SECTORS      81920UL  /* 40 MiB FAT32 ESP */
#define SLOT_A_START_LBA (ESP_START_LBA + ESP_SECTORS)
#define SLOT_A_SECTORS   147456UL /* 72 MiB Slot A ext4 root */
#define SLOT_B_START_LBA (SLOT_A_START_LBA + SLOT_A_SECTORS)
#define MIN_DISK_BYTES   (220UL * 1024UL * 1024UL)

struct nx_dirent64 {
    unsigned long d_ino;
    long d_off;
    unsigned short d_reclen;
    unsigned char d_type;
    char d_name[];
};

static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static void wipe(void *p, nx_ulong n)
{
    volatile unsigned char *v = (volatile unsigned char *)p;
    while (n-- > 0)
        *v++ = 0;
}

static void put_le16(unsigned char *p, uint16_t v)
{
    p[0] = (unsigned char)(v & 0xFFU);
    p[1] = (unsigned char)((v >> 8) & 0xFFU);
}

static void put_le32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v & 0xFFU);
    p[1] = (unsigned char)((v >> 8) & 0xFFU);
    p[2] = (unsigned char)((v >> 16) & 0xFFU);
    p[3] = (unsigned char)((v >> 24) & 0xFFU);
}

static void put_le64(unsigned char *p, uint64_t v)
{
    put_le32(p, (uint32_t)(v & 0xFFFFFFFFUL));
    put_le32(p + 4, (uint32_t)(v >> 32));
}

static uint32_t crc32_ieee(const unsigned char *data, nx_ulong len)
{
    uint32_t crc = 0xFFFFFFFFU;
    nx_ulong i;
    int b;

    for (i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (b = 0; b < 8; b++) {
            if (crc & 1U)
                crc = (crc >> 1) ^ 0xEDB88320U;
            else
                crc >>= 1;
        }
    }
    return ~crc;
}

static int fill_random(unsigned char *buf, nx_ulong len)
{
    nx_ulong done = 0;

    while (done < len) {
        long r = nx_getrandom(buf + done, len - done);
        if (r <= 0)
            return -1;
        done += (nx_ulong)r;
    }
    return 0;
}

static int make_random_guid(unsigned char guid[16])
{
    if (fill_random(guid, 16) != 0)
        return -1;
    guid[7] = (unsigned char)((guid[7] & 0x0FU) | 0x40U);
    guid[8] = (unsigned char)((guid[8] & 0x3FU) | 0x80U);
    return 0;
}

static int write_all(int fd, const void *buf, nx_ulong len)
{
    const unsigned char *p = (const unsigned char *)buf;
    nx_ulong done = 0;

    while (done < len) {
        long w = nx_write(fd, p + done, len - done);
        if (w <= 0) {
            if (w == -NX_EINTR)
                continue;
            return -1;
        }
        done += (nx_ulong)w;
    }
    return 0;
}

static int copy_stream(const char *src, const char *dst, int dst_flags, int mode)
{
    static unsigned char buf[65536];
    int in_fd;
    int out_fd;

    in_fd = nx_open(src, NX_O_RDONLY | NX_O_CLOEXEC);
    if (in_fd < 0)
        return -1;
    out_fd = nx_open_mode(dst, dst_flags | NX_O_CLOEXEC, mode);
    if (out_fd < 0) {
        nx_close(in_fd);
        return -1;
    }

    for (;;) {
        long r = nx_read(in_fd, buf, sizeof(buf));
        if (r == 0)
            break;
        if (r < 0) {
            if (r == -NX_EINTR)
                continue;
            nx_close(out_fd);
            nx_close(in_fd);
            return -1;
        }
        if (write_all(out_fd, buf, (nx_ulong)r) != 0) {
            nx_close(out_fd);
            nx_close(in_fd);
            return -1;
        }
    }

    (void)nx_fsync(out_fd);
    nx_close(out_fd);
    nx_close(in_fd);
    return 0;
}

static int valid_username(const char *u)
{
    nx_ulong len = nx_strlen(u);
    nx_ulong i;

    if (len < 1 || len > 31)
        return 0;
    if (nx_strcmp(u, "root") == 0)
        return 0;
    if (u[0] < 'a' || u[0] > 'z')
        return 0;
    for (i = 1; i < len; i++) {
        char c = u[i];
        int ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                 c == '_' || c == '-';
        if (!ok)
            return 0;
    }
    return 1;
}

static void list_candidate_disks(void)
{
    char dents[4096];
    int dir_fd = nx_open("/sys/block", NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
    int found = 0;

    nx_puts_fd(1, "MAWAX-INSTALL: detected target disks:\n");
    if (dir_fd < 0)
        return;

    for (;;) {
        long n = nx_syscall3(NX_SYS_getdents64, dir_fd, (long)dents, sizeof(dents));
        long off = 0;

        if (n <= 0)
            break;
        while (off < n) {
            struct nx_dirent64 *d = (struct nx_dirent64 *)(dents + off);
            const char *name = d->d_name;

            off += d->d_reclen;
            if (name[0] == '.' || nx_startswith(name, "loop") ||
                nx_startswith(name, "sr") || nx_startswith(name, "ram"))
                continue;

            {
                char spath[128];
                char sbuf[64];
                unsigned long sectors = 0;
                nx_ulong pos = 0;

                nx_append(spath, sizeof(spath), &pos, "/sys/block/");
                nx_append(spath, sizeof(spath), &pos, name);
                nx_append(spath, sizeof(spath), &pos, "/size");
                if (nx_read_file(spath, sbuf, sizeof(sbuf)) > 0) {
                    (void)nx_trim_trailing(sbuf, nx_strlen(sbuf));
                    (void)nx_parse_ulong(sbuf, &sectors);
                }
                nx_puts_fd(1, "  /dev/");
                nx_puts_fd(1, name);
                nx_puts_fd(1, " (");
                nx_put_ulong_fd(1, sectors / 2048UL);
                nx_puts_fd(1, " MiB)\n");
                found++;
            }
        }
    }
    nx_close(dir_fd);
    if (found == 0)
        nx_puts_fd(1, "  (none found)\n");
}

static void part_path(const char *disk, int num, char *out, nx_ulong cap)
{
    nx_ulong len = nx_strlen(disk);
    nx_ulong pos = 0;

    nx_append(out, cap, &pos, disk);
    if (len > 0 && disk[len - 1] >= '0' && disk[len - 1] <= '9')
        nx_append(out, cap, &pos, "p");
    nx_append_ulong(out, cap, &pos, (unsigned long)num);
}

static void write_utf16le(unsigned char *dst, const char *ascii, nx_ulong max_units)
{
    nx_ulong i = 0;
    while (i + 1 < max_units && ascii[i] != '\0') {
        dst[i * 2] = (unsigned char)ascii[i];
        dst[i * 2 + 1] = 0;
        i++;
    }
}

static int write_gpt_layout(const char *disk, uint64_t disk_bytes,
                            unsigned char esp_guid[16])
{
    static const unsigned char type_esp[16] = {
        0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
        0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B
    };
    static const unsigned char type_linux[16] = {
        0xAF, 0x3D, 0xC6, 0x0F, 0x83, 0x84, 0x72, 0x47,
        0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4
    };
    static unsigned char entries[128 * 128];
    unsigned char mbr[512];
    unsigned char hdr[512];
    unsigned char disk_guid[16];
    unsigned char root_a_guid[16];
    unsigned char root_b_guid[16];
    uint64_t total_sectors = disk_bytes / 512UL;
    uint64_t last_lba = total_sectors - 1UL;
    uint64_t first_usable = 34UL;
    uint64_t last_usable = total_sectors - 34UL;
    uint32_t entries_crc;
    uint32_t hdr_crc;
    int fd;

    if (total_sectors < SLOT_B_START_LBA + 131072UL + 64UL)
        return -1;
    if (make_random_guid(disk_guid) != 0 ||
        make_random_guid(esp_guid) != 0 ||
        make_random_guid(root_a_guid) != 0 ||
        make_random_guid(root_b_guid) != 0)
        return -1;

    /* Protective MBR at LBA 0. */
    memset(mbr, 0, sizeof(mbr));
    mbr[446 + 1] = 0x00;
    mbr[446 + 2] = 0x02;
    mbr[446 + 3] = 0x00;
    mbr[446 + 4] = 0xEE;
    mbr[446 + 5] = 0xFF;
    mbr[446 + 6] = 0xFF;
    mbr[446 + 7] = 0xFF;
    put_le32(mbr + 446 + 8, 1U);
    put_le32(mbr + 446 + 12,
             (total_sectors - 1UL > 0xFFFFFFFFUL)
                 ? 0xFFFFFFFFU
                 : (uint32_t)(total_sectors - 1UL));
    mbr[510] = 0x55;
    mbr[511] = 0xAA;

    /* GPT partition entries (128 * 128 bytes). */
    memset(entries, 0, sizeof(entries));

    /* Entry 0: ESP */
    memcpy(entries + 0, type_esp, 16);
    memcpy(entries + 16, esp_guid, 16);
    put_le64(entries + 32, ESP_START_LBA);
    put_le64(entries + 40, ESP_START_LBA + ESP_SECTORS - 1UL);
    put_le64(entries + 48, 0UL);
    write_utf16le(entries + 56, "MAWAX_ESP", 36);

    /* Entry 1: Linux Root Slot A (72 MiB) */
    memcpy(entries + 128 + 0, type_linux, 16);
    memcpy(entries + 128 + 16, root_a_guid, 16);
    put_le64(entries + 128 + 32, SLOT_A_START_LBA);
    put_le64(entries + 128 + 40, SLOT_A_START_LBA + SLOT_A_SECTORS - 1UL);
    put_le64(entries + 128 + 48, 0UL);
    write_utf16le(entries + 128 + 56, "MAWAX_ROOT_A", 36);

    /* Entry 2: Linux Root Slot B (Recovery / A-B update slot) */
    memcpy(entries + 256 + 0, type_linux, 16);
    memcpy(entries + 256 + 16, root_b_guid, 16);
    put_le64(entries + 256 + 32, SLOT_B_START_LBA);
    put_le64(entries + 256 + 40, last_usable);
    put_le64(entries + 256 + 48, 0UL);
    write_utf16le(entries + 256 + 56, "MAWAX_ROOT_B", 36);

    entries_crc = crc32_ieee(entries, sizeof(entries));

    /* Primary GPT header at LBA 1. */
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr + 0, "EFI PART", 8);
    put_le32(hdr + 8, 0x00010000U);
    put_le32(hdr + 12, 92U);
    put_le32(hdr + 16, 0U);
    put_le32(hdr + 20, 0U);
    put_le64(hdr + 24, 1UL);
    put_le64(hdr + 32, last_lba);
    put_le64(hdr + 40, first_usable);
    put_le64(hdr + 48, last_usable);
    memcpy(hdr + 56, disk_guid, 16);
    put_le64(hdr + 72, 2UL);
    put_le32(hdr + 80, 128U);
    put_le32(hdr + 84, 128U);
    put_le32(hdr + 88, entries_crc);
    hdr_crc = crc32_ieee(hdr, 92);
    put_le32(hdr + 16, hdr_crc);

    fd = nx_open(disk, NX_O_RDWR | NX_O_CLOEXEC);
    if (fd < 0)
        return -1;

    if (nx_lseek(fd, 0, NX_SEEK_SET) < 0 ||
        write_all(fd, mbr, sizeof(mbr)) != 0 ||
        write_all(fd, hdr, sizeof(hdr)) != 0 ||
        write_all(fd, entries, sizeof(entries)) != 0) {
        nx_close(fd);
        return -1;
    }

    /* Backup GPT entries + header at end of disk. */
    put_le32(hdr + 16, 0U);
    put_le64(hdr + 24, last_lba);
    put_le64(hdr + 32, 1UL);
    put_le64(hdr + 72, total_sectors - 33UL);
    hdr_crc = crc32_ieee(hdr, 92);
    put_le32(hdr + 16, hdr_crc);

    if (nx_lseek(fd, (long)((total_sectors - 33UL) * 512UL), NX_SEEK_SET) < 0 ||
        write_all(fd, entries, sizeof(entries)) != 0 ||
        write_all(fd, hdr, sizeof(hdr)) != 0) {
        nx_close(fd);
        return -1;
    }

    (void)nx_fsync(fd);
    (void)nx_ioctl(fd, NX_BLKRRPART, 0);
    nx_close(fd);
    return 0;
}

static int wait_for_path(const char *path, unsigned long timeout_ms)
{
    unsigned long waited = 0;

    for (;;) {
        if (nx_path_exists(path))
            return 0;
        if (waited >= timeout_ms)
            return -1;
        nx_sleep_ms(100);
        waited += 100;
    }
}

static int format_fat32_esp(const char *part_dev)
{
    static unsigned char zero_chunk[65536];
    unsigned char vbr[512];
    unsigned char fsinfo[512];
    unsigned char fat_sec[512];
    const uint32_t rsvd = 32U;
    const uint32_t fatsz = 640U;
    const uint32_t total_sec = (uint32_t)ESP_SECTORS;
    const uint32_t data_sec = total_sec - rsvd - 2U * fatsz;
    nx_ulong clear_bytes = (nx_ulong)(rsvd + 2U * fatsz + 16U) * 512UL;
    nx_ulong written = 0;
    int fd;

    fd = nx_open(part_dev, NX_O_RDWR | NX_O_CLOEXEC);
    if (fd < 0)
        return -1;

    memset(zero_chunk, 0, sizeof(zero_chunk));
    while (written < clear_bytes) {
        nx_ulong n = clear_bytes - written;
        if (n > sizeof(zero_chunk))
            n = sizeof(zero_chunk);
        if (write_all(fd, zero_chunk, n) != 0) {
            nx_close(fd);
            return -1;
        }
        written += n;
    }

    /* FAT32 Volume Boot Record. */
    memset(vbr, 0, sizeof(vbr));
    vbr[0] = 0xEB;
    vbr[1] = 0x58;
    vbr[2] = 0x90;
    memcpy(vbr + 3, "MAWAX  ", 8);
    put_le16(vbr + 11, 512U);
    vbr[13] = 1U;
    put_le16(vbr + 14, (uint16_t)rsvd);
    vbr[16] = 2U;
    put_le16(vbr + 17, 0U);
    put_le16(vbr + 19, 0U);
    vbr[21] = 0xF8U;
    put_le16(vbr + 22, 0U);
    put_le16(vbr + 24, 63U);
    put_le16(vbr + 26, 255U);
    put_le32(vbr + 28, (uint32_t)ESP_START_LBA);
    put_le32(vbr + 32, total_sec);
    put_le32(vbr + 36, fatsz);
    put_le16(vbr + 40, 0U);
    put_le16(vbr + 42, 0U);
    put_le32(vbr + 44, 2U); /* RootClus */
    put_le16(vbr + 48, 1U); /* FSInfo */
    put_le16(vbr + 50, 6U); /* BkBootSec */
    vbr[64] = 0x80U;
    vbr[66] = 0x29U;
    put_le32(vbr + 67, 0x4E584F53U);
    memcpy(vbr + 71, "MAWAX_ESP ", 11);
    memcpy(vbr + 82, "FAT32   ", 8);
    vbr[510] = 0x55;
    vbr[511] = 0xAA;

    /* FSInfo sector. */
    memset(fsinfo, 0, sizeof(fsinfo));
    put_le32(fsinfo + 0, 0x41615252U);
    put_le32(fsinfo + 484, 0x61417272U);
    put_le32(fsinfo + 488, data_sec - 1U);
    put_le32(fsinfo + 492, 3U);
    put_le32(fsinfo + 508, 0xAA550000U);

    /* Initial FAT sector (media + EOC + root dir cluster 2 EOC). */
    memset(fat_sec, 0, sizeof(fat_sec));
    put_le32(fat_sec + 0, 0x0FFFFFF8U);
    put_le32(fat_sec + 4, 0x0FFFFFFFU);
    put_le32(fat_sec + 8, 0x0FFFFFFFU);

    if (nx_lseek(fd, 0, NX_SEEK_SET) < 0 ||
        write_all(fd, vbr, 512) != 0 ||
        write_all(fd, fsinfo, 512) != 0 ||
        nx_lseek(fd, 6L * 512L, NX_SEEK_SET) < 0 ||
        write_all(fd, vbr, 512) != 0 ||
        write_all(fd, fsinfo, 512) != 0 ||
        nx_lseek(fd, (long)rsvd * 512L, NX_SEEK_SET) < 0 ||
        write_all(fd, fat_sec, 512) != 0 ||
        nx_lseek(fd, (long)(rsvd + fatsz) * 512L, NX_SEEK_SET) < 0 ||
        write_all(fd, fat_sec, 512) != 0) {
        nx_close(fd);
        return -1;
    }

    (void)nx_fsync(fd);
    nx_close(fd);
    return 0;
}

static void clear_immutable_if_exists(const char *path)
{
    int fd = nx_open(path, NX_O_RDONLY | NX_O_CLOEXEC);
    unsigned long flags = 0;

    if (fd < 0)
        return;
    if (nx_ioctl(fd, NX_FS_IOC_GETFLAGS, (unsigned long)&flags) == 0) {
        if (flags & NX_FS_IMMUTABLE_FL) {
            flags &= ~NX_FS_IMMUTABLE_FL;
            (void)nx_ioctl(fd, NX_FS_IOC_SETFLAGS, (unsigned long)&flags);
        }
    }
    nx_close(fd);
}

static int create_uefi_boot_entry(const unsigned char esp_guid[16])
{
    const char *boot0001_path =
        EFIVAR_DIR "/Boot0001-8be4df61-93ca-11d2-aa0d-00e098032b8c";
    const char *bootorder_path =
        EFIVAR_DIR "/BootOrder-8be4df61-93ca-11d2-aa0d-00e098032b8c";
    const char *desc = "MAWAX OS";
    const char *efi_path = "\\EFI\\BOOT\\BOOTX64.EFI";
    unsigned char buf[256];
    unsigned char order_in[128];
    unsigned char order_out[128];
    nx_ulong pos = 0;
    nx_ulong dp_len;
    nx_ulong efi_units = nx_strlen(efi_path) + 1UL;
    nx_ulong desc_units = nx_strlen(desc) + 1UL;
    nx_ulong i;
    int fd;

    /* FilePathListLength = HD(42) + FilePath(4 + efi_units*2) + End(4). */
    dp_len = 42UL + (4UL + efi_units * 2UL) + 4UL;

    memset(buf, 0, sizeof(buf));
    /* efivarfs attributes: NV | BS | RT = 0x00000007 */
    put_le32(buf + pos, 0x00000007U); pos += 4;
    /* EFI_LOAD_OPTION.Attributes = LOAD_OPTION_ACTIVE (1) */
    put_le32(buf + pos, 0x00000001U); pos += 4;
    /* EFI_LOAD_OPTION.FilePathListLength */
    put_le16(buf + pos, (uint16_t)dp_len); pos += 2;
    /* Description (UTF-16LE + NUL) */
    for (i = 0; i < desc_units; i++) {
        buf[pos++] = (unsigned char)desc[i];
        buf[pos++] = 0;
    }
    /* Hard Drive Media Device Path (42 bytes) */
    buf[pos++] = 0x04;
    buf[pos++] = 0x01;
    put_le16(buf + pos, 42U); pos += 2;
    put_le32(buf + pos, 1U); pos += 4;
    put_le64(buf + pos, ESP_START_LBA); pos += 8;
    put_le64(buf + pos, ESP_SECTORS); pos += 8;
    memcpy(buf + pos, esp_guid, 16); pos += 16;
    buf[pos++] = 0x02; /* GPT */
    buf[pos++] = 0x02; /* GUID signature */
    /* File Path Media Device Path */
    buf[pos++] = 0x04;
    buf[pos++] = 0x04;
    put_le16(buf + pos, (uint16_t)(4UL + efi_units * 2UL)); pos += 2;
    for (i = 0; i < efi_units; i++) {
        buf[pos++] = (unsigned char)efi_path[i];
        buf[pos++] = 0;
    }
    /* End of Hardware Device Path */
    buf[pos++] = 0x7F;
    buf[pos++] = 0xFF;
    put_le16(buf + pos, 4U); pos += 2;

    clear_immutable_if_exists(boot0001_path);
    fd = nx_open_mode(boot0001_path,
                      NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC,
                      0644);
    if (fd < 0)
        return -1;
    if (write_all(fd, buf, pos) != 0) {
        nx_close(fd);
        return -1;
    }
    nx_close(fd);

    /* Update BootOrder to put 0x0001 first. */
    pos = 0;
    put_le32(order_out + pos, 0x00000007U); pos += 4;
    put_le16(order_out + pos, 0x0001U); pos += 2;

    fd = nx_open(bootorder_path, NX_O_RDONLY | NX_O_CLOEXEC);
    if (fd >= 0) {
        long r = nx_read(fd, order_in, sizeof(order_in));
        nx_close(fd);
        if (r >= 6) {
            long off;
            for (off = 4; off + 1 < r && pos + 2 <= sizeof(order_out); off += 2) {
                uint16_t entry = (uint16_t)order_in[off] |
                                 ((uint16_t)order_in[off + 1] << 8);
                if (entry != 0x0001U) {
                    put_le16(order_out + pos, entry);
                    pos += 2;
                }
            }
        }
    }

    clear_immutable_if_exists(bootorder_path);
    fd = nx_open_mode(bootorder_path,
                      NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC,
                      0644);
    if (fd < 0)
        return -1;
    if (write_all(fd, order_out, pos) != 0) {
        nx_close(fd);
        return -1;
    }
    nx_close(fd);
    return 0;
}

__attribute__((used)) void mawax_main(long argc, char **argv)
{
    char disk[64];
    char user[40];
    char pass1[160];
    char pass2[160];
    char confirm[16];
    char p1[80];
    char p2[80];
    char p3[80];
    char phc[NX_ARGON2_PHC_MAX];
    unsigned char salt[NX_ARGON2_SALT_LEN];
    unsigned char esp_guid[16];
    uint64_t disk_bytes = 0;
    int eof = 0;
    int fd;

    int batch = 0;

    if (argc == 5 && nx_strcmp(argv[1], "--batch") == 0) {
        batch = 1;
        (void)nx_strlcpy(disk, argv[2], sizeof(disk));
        (void)nx_strlcpy(user, argv[3], sizeof(user));
        (void)nx_strlcpy(pass1, argv[4], sizeof(pass1));
    }

    if (nx_geteuid() != 0) {
        nx_puts_fd(2, "MAWAX-INSTALL: error: installer requires root\n");
        exit_now(1);
    }

    if (!nx_path_exists(ISO_BOOT_EFI) || !nx_path_exists(ISO_ROOTFS)) {
        nx_puts_fd(2, "MAWAX-INSTALL: error: installer media not found under /media/iso/mawax\n");
        exit_now(1);
    }

    nx_puts_fd(1, "\n=== MAWAX OS Installer (Phase 6A) ===\n");
    list_candidate_disks();

    if (!batch) {
        nx_puts_fd(1, "Target disk (e.g. /dev/vda): ");
        if (nx_read_line(0, disk, sizeof(disk), &eof) <= 0 || !nx_startswith(disk, "/dev/")) {
            nx_puts_fd(2, "MAWAX-INSTALL: error: invalid target disk\n");
            exit_now(2);
        }
    } else if (!nx_startswith(disk, "/dev/")) {
        nx_puts_fd(2, "MAWAX-INSTALL: error: invalid target disk\n");
        exit_now(2);
    }

    fd = nx_open(disk, NX_O_RDWR | NX_O_CLOEXEC);
    if (fd < 0 || nx_ioctl(fd, NX_BLKGETSIZE64, (unsigned long)&disk_bytes) != 0) {
        if (fd >= 0)
            nx_close(fd);
        nx_puts_fd(2, "MAWAX-INSTALL: error: cannot open target disk\n");
        exit_now(2);
    }
    nx_close(fd);
    if (disk_bytes < MIN_DISK_BYTES) {
        nx_puts_fd(2, "MAWAX-INSTALL: error: target disk must be at least 128 MiB\n");
        exit_now(2);
    }

    if (!batch) {
        nx_puts_fd(1, "Create username: ");
        if (nx_read_line(0, user, sizeof(user), &eof) <= 0 || !valid_username(user)) {
            nx_puts_fd(2, "MAWAX-INSTALL: error: invalid username (use lowercase letters/digits, not root)\n");
            exit_now(2);
        }

        (void)nx_tty_set_echo(0, 0);
        nx_puts_fd(1, "Password: ");
        (void)nx_read_line(0, pass1, sizeof(pass1), &eof);
        nx_puts_fd(1, "\nConfirm password: ");
        (void)nx_read_line(0, pass2, sizeof(pass2), &eof);
        (void)nx_tty_set_echo(0, 1);
        nx_puts_fd(1, "\n");

        if (pass1[0] == '\0' || nx_strcmp(pass1, pass2) != 0) {
            wipe(pass1, sizeof(pass1));
            wipe(pass2, sizeof(pass2));
            nx_puts_fd(2, "MAWAX-INSTALL: error: password empty or mismatch\n");
            exit_now(2);
        }
        wipe(pass2, sizeof(pass2));

        nx_puts_fd(1, "Confirm erase and install to ");
        nx_puts_fd(1, disk);
        nx_puts_fd(1, " (type YES): ");
        if (nx_read_line(0, confirm, sizeof(confirm), &eof) <= 0 ||
            nx_strcmp(confirm, "YES") != 0) {
            wipe(pass1, sizeof(pass1));
            nx_puts_fd(1, "MAWAX-INSTALL: aborted by user\n");
            exit_now(1);
        }
    } else {
        if (!valid_username(user) || pass1[0] == '\0') {
            wipe(pass1, sizeof(pass1));
            nx_puts_fd(2, "MAWAX-INSTALL: error: invalid batch username or empty password\n");
            exit_now(2);
        }
    }

    nx_puts_fd(1, "MAWAX-INSTALL: writing GPT partition table to ");
    nx_puts_fd(1, disk);
    nx_puts_fd(1, "\n");
    if (write_gpt_layout(disk, disk_bytes, esp_guid) != 0) {
        wipe(pass1, sizeof(pass1));
        nx_puts_fd(2, "MAWAX-INSTALL: error: failed to write GPT layout\n");
        exit_now(1);
    }

    part_path(disk, 1, p1, sizeof(p1));
    part_path(disk, 2, p2, sizeof(p2));
    part_path(disk, 3, p3, sizeof(p3));
    if (wait_for_path(p1, 5000) != 0 || wait_for_path(p2, 5000) != 0 ||
        wait_for_path(p3, 5000) != 0) {
        wipe(pass1, sizeof(pass1));
        nx_puts_fd(2, "MAWAX-INSTALL: error: kernel did not expose GPT partitions\n");
        exit_now(1);
    }

    nx_puts_fd(1, "MAWAX-INSTALL: formatting ESP ");
    nx_puts_fd(1, p1);
    nx_puts_fd(1, " as FAT32\n");
    if (format_fat32_esp(p1) != 0) {
        wipe(pass1, sizeof(pass1));
        nx_puts_fd(2, "MAWAX-INSTALL: error: failed to format FAT32 ESP\n");
        exit_now(1);
    }

    (void)nx_mkdir("/mnt", 0755);
    (void)nx_mkdir("/mnt/mawax-esp", 0755);
    if (nx_mount(p1, "/mnt/mawax-esp", "vfat", 0, NULL) < 0) {
        wipe(pass1, sizeof(pass1));
        nx_puts_fd(2, "MAWAX-INSTALL: error: failed to mount ESP as vfat\n");
        exit_now(1);
    }
    if (nx_mkdir("/mnt/mawax-esp/EFI", 0755) != 0 ||
        nx_mkdir("/mnt/mawax-esp/EFI/BOOT", 0755) != 0 ||
        nx_mkdir("/mnt/mawax-esp/EFI/MAWAX", 0755) != 0 ||
        copy_stream(ISO_BOOT_EFI, "/mnt/mawax-esp/EFI/BOOT/BOOTX64.EFI",
                    NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC, 0644) != 0) {
        (void)nx_umount2("/mnt/mawax-esp", 0);
        wipe(pass1, sizeof(pass1));
        nx_puts_fd(2, "MAWAX-INSTALL: error: failed to install BOOTX64.EFI\n");
        exit_now(1);
    }
    /* Write A/B slot metadata (active=A, tries=0, recovery=0). */
    fd = nx_open_mode("/mnt/mawax-esp/EFI/MAWAX/slot.conf",
                      NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC,
                      0644);
    if (fd >= 0) {
        const char *sc = "active=A\ntries=0\nrecovery=0\n";
        (void)write_all(fd, sc, nx_strlen(sc));
        (void)nx_fsync(fd);
        nx_close(fd);
    }
    nx_sync();
    (void)nx_umount2("/mnt/mawax-esp", 0);
    nx_puts_fd(1, "MAWAX-INSTALL: esp formatted and EFI/BOOT/BOOTX64.EFI installed\n");

    nx_puts_fd(1, "MAWAX-INSTALL: writing root filesystem to ");
    nx_puts_fd(1, p2);
    nx_puts_fd(1, "\n");
    if (copy_stream(ISO_ROOTFS, p2, NX_O_WRONLY, 0) != 0) {
        wipe(pass1, sizeof(pass1));
        nx_puts_fd(2, "MAWAX-INSTALL: error: failed to write rootfs to partition 2\n");
        exit_now(1);
    }

    (void)nx_mkdir("/mnt/mawax-target", 0755);
    if (nx_mount(p2, "/mnt/mawax-target", "ext4", 0, NULL) < 0) {
        wipe(pass1, sizeof(pass1));
        nx_puts_fd(2, "MAWAX-INSTALL: error: failed to mount installed ext4 root\n");
        exit_now(1);
    }

    if (fill_random(salt, sizeof(salt)) != 0 ||
        nx_argon2id_hash(pass1, salt, sizeof(salt),
                         NX_ARGON2_DEFAULT_M_KIB, NX_ARGON2_DEFAULT_T,
                         NX_ARGON2_DEFAULT_P, phc, sizeof(phc)) != 0 ||
        nx_argon2id_verify(phc, pass1) != 1) {
        wipe(pass1, sizeof(pass1));
        (void)nx_umount2("/mnt/mawax-target", 0);
        nx_puts_fd(2, "MAWAX-INSTALL: error: Argon2id password enrollment failed\n");
        exit_now(1);
    }
    wipe(pass1, sizeof(pass1));

    {
        char users_buf[512];
        char home_path[128];
        char meta_buf[256];
        nx_ulong pos = 0;

        nx_append(users_buf, sizeof(users_buf), &pos,
                  "# MAWAX OS installed account database (Phase 6A)\n");
        nx_append(users_buf, sizeof(users_buf), &pos,
                  "# Format: <name>:<uid>:<gid>:<home>:<PHC Argon2id string>\n");
        nx_append(users_buf, sizeof(users_buf), &pos, user);
        nx_append(users_buf, sizeof(users_buf), &pos, ":1000:1000:/home/");
        nx_append(users_buf, sizeof(users_buf), &pos, user);
        nx_append(users_buf, sizeof(users_buf), &pos, ":");
        nx_append(users_buf, sizeof(users_buf), &pos, phc);
        nx_append(users_buf, sizeof(users_buf), &pos, "\n");
        wipe(phc, sizeof(phc));

        fd = nx_open_mode("/mnt/mawax-target/etc/mawax/users.conf",
                          NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC,
                          0600);
        if (fd < 0 || write_all(fd, users_buf, pos) != 0) {
            if (fd >= 0)
                nx_close(fd);
            wipe(users_buf, sizeof(users_buf));
            (void)nx_umount2("/mnt/mawax-target", 0);
            nx_puts_fd(2, "MAWAX-INSTALL: error: failed to write users.conf\n");
            exit_now(1);
        }
        (void)nx_fsync(fd);
        nx_close(fd);
        wipe(users_buf, sizeof(users_buf));
        (void)nx_syscall2(NX_SYS_chmod,
                          (long)"/mnt/mawax-target/etc/mawax/users.conf",
                          0600);

        pos = 0;
        nx_append(home_path, sizeof(home_path), &pos, "/mnt/mawax-target/home/");
        nx_append(home_path, sizeof(home_path), &pos, user);
        (void)nx_mkdir(home_path, 0755);
        (void)nx_chown(home_path, 1000, 1000);

        fd = nx_open_mode("/mnt/mawax-target/etc/mawax/session.conf",
                          NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC,
                          0644);
        if (fd >= 0) {
            (void)write_all(fd, "desktop\n", 8);
            (void)nx_fsync(fd);
            nx_close(fd);
        }

        pos = 0;
        nx_append(meta_buf, sizeof(meta_buf), &pos, "installed=1\ntarget=");
        nx_append(meta_buf, sizeof(meta_buf), &pos, disk);
        nx_append(meta_buf, sizeof(meta_buf), &pos, "\nuser=");
        nx_append(meta_buf, sizeof(meta_buf), &pos, user);
        nx_append(meta_buf, sizeof(meta_buf), &pos, "\n");
        fd = nx_open_mode("/mnt/mawax-target/etc/mawax/installed.conf",
                          NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC,
                          0644);
        if (fd >= 0) {
            (void)write_all(fd, meta_buf, pos);
            (void)nx_fsync(fd);
            nx_close(fd);
        }

        (void)nx_unlink("/mnt/mawax-target/var/lib/mawax/boot-count");
    }

    nx_sync();
    (void)nx_umount2("/mnt/mawax-target", 0);
    /* Mirror the enrolled Slot A rootfs into Slot B as initial A/B recovery slot. */
    if (copy_stream(p2, p3, NX_O_WRONLY, 0) == 0)
        nx_puts_fd(1, "MAWAX-INSTALL: A/B slot B initialized from enrolled slot A\n");
    nx_puts_fd(1, "MAWAX-INSTALL: rootfs written and account enrolled user=");
    nx_puts_fd(1, user);
    nx_puts_fd(1, "\n");

    if (create_uefi_boot_entry(esp_guid) == 0) {
        nx_puts_fd(1, "MAWAX-INSTALL: uefi boot entry created Boot0001\n");
    } else {
        nx_puts_fd(1, "MAWAX-INSTALL: warning: efivarfs write unavailable; fallback EFI/BOOT/BOOTX64.EFI remains active\n");
    }

    nx_sync();
    nx_puts_fd(1, "MAWAX-INSTALL: complete target=");
    nx_puts_fd(1, disk);
    nx_puts_fd(1, " user=");
    nx_puts_fd(1, user);
    nx_puts_fd(1, "\n");
    exit_now(0);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "and $-16, %%rsp\n"
        "call mawax_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
