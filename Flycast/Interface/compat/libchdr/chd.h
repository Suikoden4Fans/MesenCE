#pragma once
//The few functions of libchdr that Flycast uses. ChdReader.cpp has them, with the CHD reader that the Saturn's engine already has:
//this project doesn't need libchdr and its 3 compression libraries.
#include <cstdint>
#include <cstdio>

#define CHD_OPEN_READ 1

#define CHD_MAKE_TAG(a, b, c, d) (((a) << 24) | ((b) << 16) | ((c) << 8) | (d))
#define CDROM_TRACK_METADATA_TAG CHD_MAKE_TAG('C', 'H', 'T', 'R')
#define CDROM_TRACK_METADATA_FORMAT "TRACK:%d TYPE:%s SUBTYPE:%s FRAMES:%d"
#define CDROM_TRACK_METADATA2_TAG CHD_MAKE_TAG('C', 'H', 'T', '2')
#define CDROM_TRACK_METADATA2_FORMAT "TRACK:%d TYPE:%s SUBTYPE:%s FRAMES:%d PREGAP:%d PGTYPE:%s PGSUB:%s POSTGAP:%d"
#define GDROM_OLD_METADATA_TAG CHD_MAKE_TAG('C', 'H', 'G', 'T')
#define GDROM_TRACK_METADATA_TAG CHD_MAKE_TAG('C', 'H', 'G', 'D')
#define GDROM_TRACK_METADATA_FORMAT "TRACK:%d TYPE:%s SUBTYPE:%s FRAMES:%d PAD:%d PREGAP:%d PGTYPE:%s PGSUB:%s POSTGAP:%d"

struct chd_core_file
{
	void* argp;
	uint64_t (*fsize)(chd_core_file*);
	size_t (*fread)(void*, size_t, size_t, chd_core_file*);
	int (*fclose)(chd_core_file*);
	int (*fseek)(chd_core_file*, int64_t, int);
};

struct chd_header
{
	uint32_t version;
	uint32_t hunkbytes;
	uint8_t sha1[20];
};

struct chd_file;

enum chd_error
{
	CHDERR_NONE,
	CHDERR_INVALID_FILE,
	CHDERR_READ_ERROR,
	CHDERR_METADATA_NOT_FOUND
};

//Closes the file, even when there is an error
chd_error chd_open_core_file(chd_core_file* file, int mode, chd_file* parent, chd_file** chd);
void chd_close(chd_file* chd);
const chd_header* chd_get_header(chd_file* chd);
chd_error chd_read(chd_file* chd, uint32_t hunk, void* buffer);
chd_error chd_get_metadata(chd_file* chd, uint32_t tag, uint32_t index, void* output, uint32_t outputLength, uint32_t* resultLength, uint32_t* resultTag, uint8_t* resultFlags);
