#pragma once
#include <string>
#include <vector>

//Games on several discs. All paths are in UTF-8.
class DiscList
{
public:
	static bool IsListFile(const std::string& path);

	//Files of all the discs of a game: the contents of a .m3u file, or the files with the same name (Disc 1, Disc 2...)
	static std::vector<std::string> GetDiscs(const std::string& path);
};
