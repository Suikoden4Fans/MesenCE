#include <algorithm>
#include <cstring>
#include <vector>
#include <formats/rchd.h>
#include "compat/libchdr/chd.h"

struct chd_file
{
	rchd_t* Reader = nullptr;
	chd_core_file* File = nullptr;
	chd_header Header = {};
	std::vector<uint8_t> Buffer;

	~chd_file()
	{
		if(Reader) {
			rchd_free(Reader);
		}
		File->fclose(File);
	}

	//Gives the bytes that the reader asks for
	bool Feed(const rchd_request_t& request)
	{
		if(request.source != RCHD_SOURCE_SELF || File->fseek(File, (int64_t)request.offset, SEEK_SET) != 0) {
			return false;
		}
		Buffer.resize(request.length);
		size_t count = File->fread(Buffer.data(), 1, request.length, File);
		return count > 0 && rchd_feed(Reader, Buffer.data(), count) == RCHD_OK;
	}

	bool Open()
	{
		Reader = rchd_new();
		if(!Reader) {
			return false;
		}

		rchd_request_t request = {};
		int result;
		while((result = rchd_open_step(Reader, &request)) == RCHD_PENDING) {
			if(!Feed(request)) {
				return false;
			}
		}
		const rchd_info_t* info = rchd_info(Reader);
		if(result != RCHD_OK || !info || info->has_parent || info->hunk_bytes == 0) {
			return false;
		}
		Header.version = info->version;
		Header.hunkbytes = info->hunk_bytes;
		memcpy(Header.sha1, info->sha1, sizeof(Header.sha1));
		return true;
	}
};

chd_error chd_open_core_file(chd_core_file* file, int mode, chd_file* parent, chd_file** chd)
{
	*chd = new chd_file();
	(*chd)->File = file;
	if(!(*chd)->Open()) {
		delete *chd;
		*chd = nullptr;
		return CHDERR_INVALID_FILE;
	}
	return CHDERR_NONE;
}

void chd_close(chd_file* chd)
{
	delete chd;
}

const chd_header* chd_get_header(chd_file* chd)
{
	return &chd->Header;
}

chd_error chd_read(chd_file* chd, uint32_t hunk, void* buffer)
{
	int result = rchd_read_hunk_begin(chd->Reader, hunk, buffer);
	if(result != RCHD_OK) {
		return CHDERR_READ_ERROR;
	}

	rchd_request_t request = {};
	while((result = rchd_read_step(chd->Reader, &request)) == RCHD_PENDING) {
		if(!chd->Feed(request)) {
			return CHDERR_READ_ERROR;
		}
	}
	return result == RCHD_OK ? CHDERR_NONE : CHDERR_READ_ERROR;
}

chd_error chd_get_metadata(chd_file* chd, uint32_t tag, uint32_t index, void* output, uint32_t outputLength, uint32_t* resultLength, uint32_t* resultTag, uint8_t* resultFlags)
{
	const rchd_metadata_t* data = rchd_metadata_find(chd->Reader, tag, index);
	if(!data || outputLength == 0) {
		return CHDERR_METADATA_NOT_FOUND;
	}

	//Text: always with a 0 at the end
	uint32_t length = std::min(data->length, outputLength - 1);
	memcpy(output, data->data, length);
	((char*)output)[length] = 0;
	*resultLength = data->length;
	*resultTag = data->tag;
	*resultFlags = data->flags;
	return CHDERR_NONE;
}
