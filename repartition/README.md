# MITO T10 — repartisi `/system` ke 2 GB (MT6582, eMMC MBR/EBR)

Toolkit untuk memperbesar partisi **system (`ANDROID`)** dari ~700 MB menjadi
**2 GB**, dengan mengambil ruang dari partisi data/internal di belakangnya.

## BACA DULU — ini operasi berisiko tinggi

- Salah sektor MBR/EBR = **hard brick**. Bootloader MT6582 menyimpan tata letak
  partisi di sektor MBR/EBR (bukan partisi GPT seperti HP modern).
- Tool ini **tidak menebak**. Ia hanya menulis byte yang sudah diverifikasi
  terhadap **dump dari device Anda sendiri**, dengan backup + verifikasi tulis.
- **`patches.txt` di `01-repartition-2gb.zip` saat ini adalah CONTOH dari dump
  sintetis. JANGAN di-flash apa adanya.** Wajib ganti dengan patch hasil dump
  device Anda (langkah 2–3 di bawah).
- Operasi ini **menghapus `/data` dan internal storage**. Back up dulu.

## Mengapa tidak bisa langsung bikin zip statis

Dua sumber di workspace kita **bertentangan** soal ukuran partisi:

| Sumber | system | data |
|---|---|---|
| `kernel-3.10.108/project/common/partition_define.h` | 700 MB | 1 GB |
| `BoardConfig.mk` (`BOARD_*_PARTITION_SIZE`) | 1 GB | 4.76 GB |

Itu wajar: header kernel adalah template MT6582 generik, sedangkan nilai
BoardConfig sudah disesuaikan. **Kita tidak punya dump partisi device Anda.**
Karena itu zip ini harus dibuat dari dump asli — bukan dari angka tebakan.

## Isi toolkit

| File | Fungsi |
|---|---|
| `00-dump-partitions-v2.zip` | **Read-only.** Salin MBR/EBR + `/proc/dumchar_info` ke `/sdcard/mito-repart/dump/`. **Versi v2 menolak sektor nol** dan menulis `dump_report.txt` berisi LBA asli. Gunakan ini, bukan v1. |
| `01-repartition-2gb.zip` | Terapkan patch terverifikasi (4 gate + backup + auto-restore). |
| `02-restore-partitions.zip` | Kembalikan MBR/EBR dari backup kalau ada masalah. |
| `src/mtkrepart.c` | Helper ARM statis: `dump`, `verify`, `check`, `apply`, `restore`. |
| `src/make_patches.py` | Generator patch dari dump (Python 3, jalan di PC). |
| `bin/mtkrepart` | Binary ARM statis hasil compile. |

## Prosedur (3 sesi)

### Sesi 1 — dump (aman)
1. Boot ke TWRP.
2. Flash `00-dump-partitions.zip`.
3.Tanpa reboot, salin folder `/sdcard/mito-repart/dump/` ke PC (via MTP atau
   `adb pull /sdcard/mito-repart/dump ./dump`).
4. Kirim folder `dump/` itu ke saya.

Isi dump yang diharapkan: `MBR.bin`, `EBR1.bin`, `dump_report.txt`,
`dumchar_info.txt`, `proc_partitions.txt`.

**Cek cepat sebelum mengirim:** `MBR.bin` harus 512 byte dan 2 byte terakhirnya
`55 aa`, bukan `00 00`. Kalau `dump_report.txt` tidak ada atau berisi
`mbr_sig=0000`, dump itu gagal — jangan dikirim. v2 otomatis menolak kasus ini
dan akan mencari sektor tabel partisi yang valid (mode `scan`).

### Sesi 2 — saya buatkan patch
Saya jalankan:
```
python3 src/make_patches.py <dump> 2048 /tmp/patches.txt
```
Script akan:
- mencetak tabel partisi hasil dump,
- mengidentifikasi `system` (dari `dumchar_info`, atau heuristik ukuran),
- memvalidasi bahwa partisi data **kontigu** (kalau tidak → **refuse**),
- menghitung patch: system membesar, partisi di antaranya bergeser, donor
  mengecil, pointer EBR ikut bergeser,
- menolak kalau donor tidak cukup ruang.

Saya kirim `patches.txt` + zip `01` yang sudah diisi patch final.

### Sesi 3 — terapkan
1. Pastikan backup penuh sudah dibuat.
2. Di TWRP, buat file penanda:
   ```
   adb shell touch /sdcard/mito-repart/I_UNDERSTAND_DATA_WILL_BE_WIPED
   ```
   (atau lewat file manager TWRP / terminal emulator).
3. Flash `01-repartition-2gb.zip`.
4. Kalau semua gate hijau → sukses.
5. **Format `/system`**: Wipe → Advanced Wipe → centang System → Repair or
   Change Filesystem → `ext4`. Jangan lupa wipe Data/Cache juga.
6. Flash ROM (ViperOS 7.1.2 yang sudah di-port).
7. Kalau boot gagal / partisi ngaco → flash `02-restore-partitions.zip`.

## Gate keamanan di `01-repartition-2gb.zip`

1. `verify` — tabel live harus **masih sama persis** dengan dump. Kalau Anda
   sudah flash ROM atau mengubah partisi sejak dump, ini gagal → harus dump ulang.
2. `check` — setiap patch dicocokkan byte-per-byte dengan device. Kalau tidak
   cocok, **tidak ada satu byte pun yang ditulis**.
3. File penanda konfirmasi harus ada.
4. `apply` — backup tiap sektor yang disentuh, tulis, lalu baca ulang untuk
   verifikasi. Kalau gagal → auto-restore.

## Detail teknis

- MBR @ LBA `12288` (0x600000), EBR1 @ LBA `13312` (0x680000).
- Entri partisi: 4 × 16 byte di offset 446, signature `0x55 0xAA`.
  Layout MTK: `[0]=flag [4]=type [8..11]=LBA [12..15]=jumlah sektor`.
- MTK **tidak menyimpan nama partisi** di MBR; identitas lewat `partition_idx`
  yang dikompilasi ke preloader. Karena itu tool mencocokkan partisi lewat
  `dumchar_info` + kontiguitas, bukan lewat nama di MBR.
- Delta 700 → 2048 MB = 1348 MB = 2.760.704 sektor.

## Build ulang

```sh
arm-linux-gnueabi-gcc -static -O2 -o bin/mtkrepart src/mtkrepart.c
cp bin/mtkrepart zip/00-dump/mtkrepart
cp bin/mtkrepart zip/01-apply/mtkrepart
cp bin/mtkrepart zip/02-restore/mtkrepart
# isi zip/01-apply/patches.txt dari hasil make_patches.py, lalu:
(cd zip/00-dump && zip -r ../../00-dump-partitions.zip META-INF mtkrepart)
(cd zip/01-apply && zip -r ../../01-repartition-2gb.zip META-INF mtkrepart patches.txt)
(cd zip/02-restore && zip -r ../../02-restore-partitions.zip META-INF mtkrepart)
```

## Catatan jujur

Memperbesar system ke 2 GB **tidak membuat Android 16 bisa jalan** di MITO T10.
Penghalangnya bukan ukuran partisi, tapi MT6582 vs MSM8916, RAM 1 GB, kernel
3.10, dan tidak ada vendor blob/HAL modern. Repartisi ini hanya memberi ruang
untuk ROM 7.1 yang lebih besar + GApps.
